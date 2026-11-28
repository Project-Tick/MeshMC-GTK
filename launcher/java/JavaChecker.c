#include "java/JavaChecker.h"
#include "Commandline.h"

typedef struct
{
    GSubprocess *process;
    MeshJavaCheckResult *result;
    GSource *timer;
    gulong cancel_handler;
    GCancellable *cancellable;
} JavaCheck;

void mesh_java_check_result_free(MeshJavaCheckResult *result)
{
    if (!result)
        return;
    g_free(result->path);
    g_free(result->architecture);
    mesh_java_version_clear(&result->version);
    g_free(result->vendor);
    g_free(result->stdout_log);
    g_free(result->stderr_log);
    g_free(result);
}

static void check_free(gpointer data)
{
    JavaCheck *check = data;
    if (check->timer)
    {
        g_source_destroy(check->timer);
        g_source_unref(check->timer);
    }
    if (check->cancel_handler)
        g_cancellable_disconnect(check->cancellable, check->cancel_handler);
    g_clear_object(&check->cancellable);
    g_clear_object(&check->process);
    mesh_java_check_result_free(check->result);
    g_free(check);
}

#if defined(__linux__) || defined(__FreeBSD__)
static gchar *clean_library_path(const gchar *value, const gchar *binary_directory)
{
    if (!binary_directory)
        return g_strdup(value);
    g_auto(GStrv) entries = g_strsplit(value, ":", -1);
    g_autoptr(GFile) bin = g_file_new_for_path(binary_directory);
    g_autoptr(GPtrArray) kept = g_ptr_array_new();
    for (gchar **entry = entries; *entry; ++entry)
    {
        g_autoptr(GFile) path = g_file_new_for_path(**entry ? *entry : ".");
        if (!g_file_equal(bin, path))
            g_ptr_array_add(kept, *entry);
    }
    g_ptr_array_add(kept, NULL);
    return g_strjoinv(":", (gchar **)kept->pdata);
}
#endif

static gchar **clean_environment(const gchar *binary_directory)
{
    static const gchar *const ignored[] = {
        "JAVA_ARGS", "CLASSPATH", "CONFIGPATH", "JAVA_HOME", "JRE_HOME",
        "_JAVA_OPTIONS", "JAVA_OPTIONS", "JAVA_TOOL_OPTIONS", NULL,
    };
    g_auto(GStrv) names = g_listenv();
    gchar **environment = g_get_environ();
    for (gchar **name = names; *name; ++name)
    {
        if (g_strv_contains(ignored, *name) || g_str_has_prefix(*name, "QT_")
#if defined(__linux__) || defined(__FreeBSD__)
            || g_str_has_prefix(*name, "LD_")
#endif
        )
            environment = g_environ_unsetenv(environment, *name);
    }
#if defined(__linux__) || defined(__FreeBSD__)
    const gchar *modifiers = g_environ_getenv(environment, "XMODIFIERS");
    if (modifiers && strstr(modifiers, "@im=ibus"))
    {
        g_auto(GStrv) parts = g_strsplit(modifiers, "@im=ibus", -1);
        g_autofree gchar *updated = g_strjoinv("", parts);
        environment = g_environ_setenv(environment, "XMODIFIERS", updated, TRUE);
    }
    const gchar *game_preload = g_environ_getenv(environment, "GAME_PRELOAD");
    if (game_preload)
    {
        g_autofree gchar *value = g_strdup(game_preload);
        environment = g_environ_unsetenv(environment, "GAME_PRELOAD");
        environment = g_environ_setenv(environment, "LD_PRELOAD", value, TRUE);
    }
    const gchar *game_library_path = g_environ_getenv(environment, "GAME_LIBRARY_PATH");
    if (game_library_path)
    {
        g_autofree gchar *value = clean_library_path(game_library_path, binary_directory);
        environment = g_environ_unsetenv(environment, "GAME_LIBRARY_PATH");
        environment = g_environ_setenv(environment, "LD_LIBRARY_PATH", value, TRUE);
    }
#ifdef __linux__
    else
        environment = g_environ_setenv(environment, "LD_LIBRARY_PATH", "", TRUE);
#endif
#else
    (void)binary_directory;
#endif
    return environment;
}

static gchar *format_architecture(const gchar *arch)
{
    const gchar *const x86[] = {"x86", "i386", "i486", "i586", "i686", NULL};
    if (g_strv_contains(x86, arch))
        return g_strdup("x86");
    if (g_str_equal(arch, "x86_64") || g_str_equal(arch, "amd64"))
        return g_strdup("amd64");
    if (g_str_equal(arch, "aarch64") || g_str_equal(arch, "arm64"))
        return g_strdup("aarch64");
    return g_strdup_printf("Unknown(%s)", arch);
}

static void parse_output(MeshJavaCheckResult *result)
{
    g_auto(GStrv) lines = g_strsplit(result->stdout_log, "\n", -1);
    const gchar *arch = NULL;
    const gchar *version = NULL;
    const gchar *vendor = NULL;
    for (gchar **line = lines; *line; ++line)
    {
        gchar *text = g_strstrip(*line);
        if (strstr(text, "/bedrock/strata"))
            continue;
        gchar *value = strchr(text, '=');
        if (!value || !value[1] || strchr(value + 1, '='))
            continue;
        *value++ = 0;
        if (g_str_equal(text, "os.arch"))
            arch = value;
        else if (g_str_equal(text, "java.version"))
            version = value;
        else if (g_str_equal(text, "java.vendor"))
            vendor = value;
    }
    if (!arch || !version || !vendor)
    {
        result->validity = MESH_JAVA_CHECK_INVALID_DATA;
        return;
    }
    result->architecture = format_architecture(arch);
    result->version = mesh_java_version_parse(version);
    result->vendor = g_strdup(vendor);
    result->validity = MESH_JAVA_CHECK_VALID;
}

static gchar *log_text(GBytes *bytes)
{
    gsize length = 0;
    const gchar *raw = bytes ? g_bytes_get_data(bytes, &length) : NULL;
    if (!length)
        return g_strdup("");
    g_autofree gchar *locale = g_locale_to_utf8(raw, length, NULL, NULL, NULL);
    if (!locale)
        locale = g_utf8_make_valid(raw, length);
    g_auto(GStrv) lines = g_strsplit(locale, "\r", -1);
    return g_strjoinv("", lines);
}

static gboolean timeout_check(gpointer data)
{
    JavaCheck *check = data;
    g_subprocess_force_exit(check->process);
    return G_SOURCE_REMOVE;
}

static void cancel_check(GCancellable *cancellable, gpointer data)
{
    (void)cancellable;
    g_subprocess_force_exit(data);
}

static void checked(GObject *source, GAsyncResult *async, gpointer data)
{
    g_autoptr(GTask) task = data;
    JavaCheck *check = g_task_get_task_data(task);
    g_source_destroy(check->timer);
    g_autoptr(GBytes) out = NULL;
    g_autoptr(GBytes) err = NULL;
    g_autoptr(GError) error = NULL;
    GSubprocess *process = G_SUBPROCESS(source);
    if (!g_subprocess_communicate_finish(process, async, &out, &err, &error))
    {
        g_task_return_error(task, g_steal_pointer(&error));
        return;
    }
    check->result->stdout_log = log_text(out);
    check->result->stderr_log = log_text(err);
    if (g_subprocess_get_if_exited(process) && g_subprocess_get_exit_status(process) != 1)
        parse_output(check->result);
    g_task_return_pointer(task, g_steal_pointer(&check->result), (GDestroyNotify)mesh_java_check_result_free);
}

void mesh_java_check_async(const MeshJavaCheckOptions *options, GCancellable *cancellable,
                           GAsyncReadyCallback callback, gpointer data)
{
    g_autoptr(GTask) task = g_task_new(NULL, cancellable, callback, data);
    if (g_task_return_error_if_cancelled(task))
        return;
    if (!options || !options->path || !options->checker_jar)
    {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Java executable or checker JAR is missing");
        return;
    }
    g_autoptr(GPtrArray) args = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(args, g_strdup(options->path));
    if (options->args && *options->args)
    {
        g_auto(GStrv) extra = mesh_command_split(options->args);
        for (gchar **arg = extra; *arg; ++arg)
            g_ptr_array_add(args, g_strdup(*arg));
    }
    if (options->minimum_memory)
        g_ptr_array_add(args, g_strdup_printf("-Xms%dm", options->minimum_memory));
    if (options->maximum_memory)
        g_ptr_array_add(args, g_strdup_printf("-Xmx%dm", options->maximum_memory));
    if (options->permgen && options->permgen != 64)
        g_ptr_array_add(args, g_strdup_printf("-XX:PermSize=%dm", options->permgen));
    g_ptr_array_add(args, g_strdup("-jar"));
    g_ptr_array_add(args, g_strdup(options->checker_jar));
    g_ptr_array_add(args, NULL);

    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
    g_auto(GStrv) environment = clean_environment(options->launcher_binary_directory);
    g_subprocess_launcher_set_environ(launcher, environment);
    g_autoptr(GError) error = NULL;
    GSubprocess *process = g_subprocess_launcher_spawnv(launcher, (const gchar *const *)args->pdata, &error);
    if (!process)
    {
        g_task_return_error(task, g_steal_pointer(&error));
        return;
    }
    JavaCheck *check = g_new0(JavaCheck, 1);
    check->process = process;
    check->cancellable = cancellable ? g_object_ref(cancellable) : NULL;
    check->result = g_new0(MeshJavaCheckResult, 1);
    check->result->path = g_strdup(options->path);
    check->result->id = options->id;
    check->timer = g_timeout_source_new_seconds(15);
    g_source_set_callback(check->timer, timeout_check, check, NULL);
    g_source_attach(check->timer, g_task_get_context(task));
    if (cancellable)
        check->cancel_handler = g_cancellable_connect(cancellable, G_CALLBACK(cancel_check), process, NULL);
    g_task_set_task_data(task, check, check_free);
    g_subprocess_communicate_async(process, NULL, cancellable, checked, g_object_ref(task));
}

MeshJavaCheckResult *mesh_java_check_finish(GAsyncResult *result, GError **error)
{
    return g_task_propagate_pointer(G_TASK(result), error);
}

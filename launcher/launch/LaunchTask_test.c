#include "launch/LaunchTask.h"
#include "launch/steps/CheckJava.h"
#include "launch/steps/LookupServerAddress.h"
#include "launch/steps/PostLaunchCommand.h"
#include "launch/steps/PreLaunchCommand.h"
#include "launch/steps/TextPrint.h"
#include "launch/steps/Update.h"
#include "settings/INISettingsObject.h"
#include "tasks/SequentialTask.h"
#include <stdio.h>
#include <string.h>

typedef struct { MeshInstance parent; gboolean online; } TestInstance;
typedef struct { MeshInstanceClass parent; } TestInstanceClass;

G_DEFINE_TYPE(TestInstance, test_instance, MESH_TYPE_INSTANCE)
static MeshTask *create_update(MeshInstance *instance, gboolean online)
{
    ((TestInstance *)instance)->online = online;
    return MESH_TASK(mesh_sequential_task_new());
}
static void test_instance_class_init(TestInstanceClass *klass)
{
    MESH_INSTANCE_CLASS(klass)->create_update_task = create_update;
}
static void test_instance_init(TestInstance *instance) { (void)instance; }

typedef struct
{
    gboolean ready;
    gboolean requested;
    gboolean abort;
    GMainLoop *loop;
} Run;
static gchar *test_executable;

static void ready(MeshLaunchTask *task, Run *run)
{
    g_assert_true(mesh_launch_task_waiting(task));
    g_assert_cmpint(mesh_launch_task_pid(task), >, 0);
    run->ready = TRUE;
    if (run->abort)
        g_assert_true(mesh_task_abort(MESH_TASK(task)));
    else
        mesh_launch_task_proceed(task);
}
static void requested(MeshLaunchTask *task, MeshTask *child, Run *run)
{
    g_assert_true(mesh_launch_task_waiting(task));
    g_assert_cmpint(mesh_task_state(child), ==, MESH_TASK_IDLE);
    run->requested = TRUE;
    mesh_launch_task_proceed(task);
}
static void finished(MeshTask *task, Run *run)
{
    g_assert_false(mesh_instance_is_running(mesh_launch_task_instance(MESH_LAUNCH_TASK(task))));
    g_main_loop_quit(run->loop);
}

static void pipeline(gboolean abort)
{
    g_autoptr(GError) error = NULL;
    g_autofree gchar *root = g_dir_make_tmp("meshmc-launch-XXXXXX", &error);
    g_assert_no_error(error);
    g_autofree gchar *config = g_build_filename(root, "instance.cfg", NULL);
    g_autoptr(MeshSettings) settings = mesh_ini_settings_new(config, &error);
    g_assert_no_error(error);
    g_autofree gchar *pre = g_strdup_printf("\"%s\" --command-hook pre", test_executable);
    g_autofree gchar *post = g_strdup_printf("\"%s\" --command-hook post", test_executable);
    mesh_settings_register_key(settings, "PreLaunchCommand", g_variant_new_string(pre));
    mesh_settings_register_key(settings, "PostExitCommand", g_variant_new_string(post));
    mesh_settings_register_key(settings, "lastLaunchTime", g_variant_new_int64(0));
    const gchar *checker = g_getenv("MESH_TEST_JAVA_JAR");
    g_autofree gchar *java = checker ? g_find_program_in_path("java") : NULL;
    if (java)
    {
        mesh_settings_register_key(settings, "JavaPath", g_variant_new_string(java));
        mesh_settings_register_key(settings, "JavaVersion", g_variant_new_string(""));
        mesh_settings_register_key(settings, "JavaArchitecture", g_variant_new_string(""));
        mesh_settings_register_key(settings, "JavaVendor", g_variant_new_string(""));
        mesh_settings_register_key(settings, "JavaTimestamp", g_variant_new_int64(0));
    }
    g_autoptr(MeshInstance) instance = g_object_new(test_instance_get_type(), NULL);
    const MeshInstanceSettings backend = mesh_settings_instance_backend(settings);
    mesh_instance_initialize(instance, root, &backend);

    g_autoptr(MeshLaunchTask) launch = mesh_launch_task_new(instance);
    g_autoptr(GHashTable) censor = g_hash_table_new(g_str_hash, g_str_equal);
    g_hash_table_insert(censor, "SECRET", "[redacted]");
    mesh_launch_task_set_censor(launch, censor);
    g_autoptr(MeshQuickPlayTarget) address = mesh_quick_play_multiplayer("[2001:db8::1]:25566");
    g_assert_cmpstr(mesh_quick_play_address(address), ==, "2001:db8::1");
    g_assert_cmpuint(mesh_quick_play_port(address), ==, 25566);
    g_autoptr(MeshLaunchStep) lookup = mesh_launch_server_lookup_new(address);
    g_autoptr(MeshLaunchStep) update = mesh_launch_update_step_new(MESH_NET_ONLINE);
    g_autoptr(MeshLaunchStep) before = mesh_launch_pre_command_new(root);
    g_autoptr(MeshLaunchStep) after = mesh_launch_post_command_new(root);
    g_autoptr(MeshLaunchStep) text = mesh_launch_text_line_step_new("Preparation", MESH_LOG_LAUNCHER);
    const gchar *argv[] = {test_executable, "--game-fixture", NULL};
    g_autoptr(GBytes) script = g_bytes_new_static("setup\n", 6);
    g_autoptr(GBytes) activate = g_bytes_new_static("launch\n", 7);
    const MeshLaunchProcessOptions process = {.argv = argv, .working_directory = root,
                                               .initial_input = script, .activation_input = activate};
    g_autoptr(MeshLaunchStep) game = mesh_launch_game_process_new(&process);
    g_autoptr(MeshLaunchStep) check_java = java ? mesh_launch_check_java_new(checker, NULL) : NULL;
    if (check_java)
        g_assert_true(mesh_launch_task_append(launch, check_java));
    g_assert_true(mesh_launch_task_append(launch, lookup));
    g_assert_true(mesh_launch_task_append(launch, update));
    g_assert_true(mesh_launch_task_append(launch, before));
    g_assert_true(mesh_launch_task_append(launch, game));
    g_assert_true(mesh_launch_task_append(launch, after));
    g_assert_true(mesh_launch_task_prepend(launch, text));

    g_autoptr(GMainLoop) loop = g_main_loop_new(NULL, FALSE);
    Run run = {.abort = abort, .loop = loop};
    g_signal_connect(launch, "ready-for-launch", G_CALLBACK(ready), &run);
    g_signal_connect(launch, "request-progress", G_CALLBACK(requested), &run);
    g_signal_connect(launch, "finished", G_CALLBACK(finished), &run);
    g_assert_true(mesh_task_start(MESH_TASK(launch)));
    g_main_loop_run(loop);
    g_assert_true(run.ready);
    g_assert_true(run.requested);
    g_assert_true(((TestInstance *)instance)->online);
    g_assert_null(mesh_instance_launch_task(instance));
    g_assert_false(mesh_instance_has_crashed(instance));
    g_assert_cmpint(mesh_instance_last_launch(instance), >, 0);
    if (check_java)
        g_assert_cmpint(mesh_instance_setting_integer(instance, "JavaTimestamp"), >, 0);
    g_assert_cmpint(mesh_launch_task_pid(launch), ==, -1);
    g_autoptr(GPtrArray) snapshots = mesh_task_steps(MESH_TASK(launch));
    g_assert_cmpuint(snapshots->len, >=, 5);

    g_autofree gchar *log = mesh_log_model_to_text(mesh_launch_task_log_model(launch));
    g_assert_nonnull(strstr(log, "Preparation\n"));
    g_assert_nonnull(strstr(log, "hook pre\n"));
    if (abort)
    {
        g_assert_cmpint(mesh_task_state(MESH_TASK(launch)), ==, MESH_TASK_ABORTED);
        g_assert_null(strstr(log, "hook post\n"));
    }
    else
    {
        g_assert_cmpint(mesh_task_state(MESH_TASK(launch)), ==, MESH_TASK_SUCCEEDED);
        g_assert_nonnull(strstr(log, "hello [redacted]\n"));
        g_assert_null(strstr(log, "SECRET"));
        g_assert_nonnull(strstr(log, "hook post\n"));
        GListModel *lines = mesh_log_model_items(mesh_launch_task_log_model(launch));
        gboolean marker_found = FALSE;
        for (guint i = 0; i < g_list_model_get_n_items(lines); ++i)
        {
            g_autoptr(MeshLogLine) line = g_list_model_get_item(lines, i);
            if (g_str_equal(mesh_log_line_text(line), "hello [redacted]"))
            {
                g_assert_cmpint(mesh_log_line_level(line), ==, MESH_LOG_WARNING);
                marker_found = TRUE;
            }
        }
        g_assert_true(marker_found);
    }
    g_assert_true(mesh_fs_remove(root, &error));
    g_assert_no_error(error);
}

static void success(void) { pipeline(FALSE); }
static void aborted(void) { pipeline(TRUE); }

int main(int argc, char **argv)
{
    if (argc == 2 && g_str_equal(argv[1], "--game-fixture"))
    {
        char line[64];
        if (!fgets(line, sizeof(line), stdin) || strcmp(line, "setup\n") ||
            !fgets(line, sizeof(line), stdin) || strcmp(line, "launch\n"))
            return 3;
        puts("!![Warning]!hello SECRET");
        return 0;
    }
    if (argc == 3 && g_str_equal(argv[1], "--command-hook"))
    {
        g_print("hook %s\n", argv[2]);
        return 0;
    }
    test_executable = g_canonicalize_filename(argv[0], NULL);
#ifdef G_OS_WIN32
    g_strdelimit(test_executable, "\\", '/');
#endif
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/launch/success", success);
    g_test_add_func("/launch/aborted", aborted);
    const int status = g_test_run();
    g_free(test_executable);
    return status;
}

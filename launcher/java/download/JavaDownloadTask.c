#ifndef _WIN32
#define _XOPEN_SOURCE 700
#endif

#include "java/download/JavaDownloadTask.h"
#include "java/JavaUtils.h"
#include "FileSystem.h"
#include "Json.h"
#include "net/Download.h"
#include <archive.h>
#include <archive_entry.h>
#include <errno.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    gchar *path;
    gchar *target;
    gboolean hard;
} RuntimeLink;

typedef struct
{
    SoupSession *session;
    MeshJavaRuntime *runtime;
    gchar *destination;
    gchar *staging;
    gchar *root;
    gchar *archive;
    GPtrArray *links;
    GPtrArray *executable;
    MeshJavaDownloadProgress progress;
    gpointer progress_data;
    MeshJavaDownloadStage stage;
    gboolean preserve_staging;
} Install;

static void link_free(gpointer data)
{
    RuntimeLink *link = data;
    g_free(link->path);
    g_free(link->target);
    g_free(link);
}

static void install_free(gpointer data)
{
    Install *install = data;
    if (install->staging && !install->preserve_staging)
        mesh_fs_remove(install->staging, NULL);
    g_clear_object(&install->session);
    mesh_java_runtime_free(install->runtime);
    g_free(install->destination);
    g_free(install->staging);
    g_free(install->root);
    g_free(install->archive);
    g_ptr_array_unref(install->links);
    g_ptr_array_unref(install->executable);
    g_free(install);
}

static gboolean path_error(GError **error, const gchar *message, const gchar *path)
{
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "%s: %s", message, path ? path : "(missing)");
    return FALSE;
}

static gboolean path_fragment(const gchar *path, gboolean allow_parent)
{
    if (!path || !*path || !g_utf8_validate(path, -1, NULL) || g_path_is_absolute(path) || strpbrk(path, "\\:"))
        return FALSE;
    g_auto(GStrv) parts = g_strsplit(path, "/", -1);
    for (gchar **part = parts; *part; ++part)
    {
        if (g_str_equal(*part, "..") && !allow_parent)
            return FALSE;
#ifdef G_OS_WIN32
        if (!**part || g_str_equal(*part, ".") || g_str_equal(*part, ".."))
            continue;
        gsize len = strlen(*part);
        if (strpbrk(*part, "<>\"|?*") || (*part)[len - 1] == ' ' || (*part)[len - 1] == '.')
            return FALSE;
        g_autofree gchar *base = g_ascii_strup(*part, strcspn(*part, "."));
        if (g_str_equal(base, "CON") || g_str_equal(base, "PRN") || g_str_equal(base, "AUX") ||
            g_str_equal(base, "NUL") || (strlen(base) == 4 && g_ascii_isdigit(base[3]) &&
            (g_str_has_prefix(base, "COM") || g_str_has_prefix(base, "LPT"))))
            return FALSE;
#endif
    }
    return TRUE;
}

static gchar *entry_path(Install *install, const gchar *relative, GError **error)
{
    g_autofree gchar *path = path_fragment(relative, FALSE) ? mesh_fs_path_inside(install->root, relative) : NULL;
    if (!path || g_str_equal(path, install->root))
    {
        path_error(error, "Invalid Java runtime entry path", relative);
        return NULL;
    }
    return g_steal_pointer(&path);
}

static gboolean add_link(Install *install, const gchar *path, const gchar *target, gboolean hard, GError **error)
{
    g_autofree gchar *parent = g_path_get_dirname(path);
    g_autoptr(GFile) root_file = g_file_new_for_path(install->root);
    g_autoptr(GFile) parent_file = g_file_new_for_path(parent);
    g_autofree gchar *relative = hard || g_file_equal(root_file, parent_file) ? g_strdup("") :
        g_file_get_relative_path(root_file, parent_file);
    g_autofree gchar *joined = path_fragment(target, !hard) ? g_build_filename(relative, target, NULL) : NULL;
    g_autofree gchar *inside = joined ? mesh_fs_path_inside(install->root, joined) : NULL;
    if (!inside)
        return path_error(error, "Invalid Java runtime link target", target);
    RuntimeLink *link = g_new0(RuntimeLink, 1);
    link->path = g_strdup(path);
    link->target = hard ? g_steal_pointer(&inside) : g_strdup(target);
    link->hard = hard;
    g_ptr_array_add(install->links, link);
    return TRUE;
}

static gboolean valid_https(const gchar *url)
{
    g_autoptr(GUri) uri = url ? g_uri_parse(url, G_URI_FLAGS_NONE, NULL) : NULL;
    return uri && g_strcmp0(g_uri_get_scheme(uri), "https") == 0 &&
        g_uri_get_host(uri) && *g_uri_get_host(uri) && !g_uri_get_userinfo(uri);
}

static gboolean valid_hash(const gchar *hash, gsize length)
{
    return hash && strlen(hash) == length && strspn(hash, "0123456789abcdefABCDEF") == length;
}

static gboolean set_executable(const gchar *path, guint bits, GError **error)
{
#ifdef G_OS_WIN32
    (void)path; (void)bits; (void)error;
    return TRUE;
#else
    g_autoptr(GFile) file = g_file_new_for_path(path);
    g_autoptr(GFileInfo) info = g_file_query_info(file, G_FILE_ATTRIBUTE_UNIX_MODE, 0, NULL, error);
    if (!info)
        return FALSE;
    const guint32 mode = g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_UNIX_MODE);
    return g_file_set_attribute_uint32(file, G_FILE_ATTRIBUTE_UNIX_MODE, (mode & 0777) | bits, 0, NULL, error);
#endif
}

static gboolean archive_error_for(struct archive *reader, GError **error)
{
    return path_error(error, "Could not read Java archive", archive_error_string(reader));
}

static gboolean extract_file(struct archive *reader, const gchar *path, GCancellable *cancellable, GError **error)
{
    if (!mesh_fs_ensure_parent(path, error))
        return FALSE;
    g_autoptr(GFile) file = g_file_new_for_path(path);
    g_autoptr(GFileOutputStream) out = g_file_create(file, G_FILE_CREATE_NONE, cancellable, error);
    if (!out)
        return FALSE;
    gchar buffer[64 * 1024];
    la_ssize_t count;
    while ((count = archive_read_data(reader, buffer, sizeof(buffer))) > 0)
        if (!g_output_stream_write_all(G_OUTPUT_STREAM(out), buffer, count, NULL, cancellable, error))
            return FALSE;
    if (count < 0)
        return archive_error_for(reader, error);
    return g_output_stream_close(G_OUTPUT_STREAM(out), cancellable, error);
}

static void runtime_archive_free(struct archive *reader)
{
    archive_read_free(reader);
}

typedef struct archive struct_archive;
G_DEFINE_AUTOPTR_CLEANUP_FUNC(struct_archive, runtime_archive_free)

G_LOCK_DEFINE_STATIC(activation);

static gboolean extract_archive(Install *install, GCancellable *cancellable, GError **error)
{
    g_autoptr(struct_archive) reader = archive_read_new();
    archive_read_support_format_zip(reader);
    archive_read_support_format_tar(reader);
    archive_read_support_filter_gzip(reader);
#ifdef G_OS_WIN32
    g_autofree gunichar2 *wide = g_utf8_to_utf16(install->archive, -1, NULL, NULL, error);
    if (!wide)
        return FALSE;
    const gint opened = archive_read_open_filename_w(reader, (const wchar_t *)wide, 64 * 1024);
#else
    const gint opened = archive_read_open_filename(reader, install->archive, 64 * 1024);
#endif
    if (opened != ARCHIVE_OK)
        return archive_error_for(reader, error);
    struct archive_entry *entry;
    gint status;
    while ((status = archive_read_next_header(reader, &entry)) == ARCHIVE_OK)
    {
        if (g_cancellable_set_error_if_cancelled(cancellable, error))
            return FALSE;
        const gchar *relative = archive_entry_pathname_utf8(entry);
        if (!relative)
            relative = archive_entry_pathname(entry);
        const gint type = archive_entry_filetype(entry);
        if (type == AE_IFDIR && relative && (g_str_equal(relative, ".") || g_str_equal(relative, "./")))
            continue;
        g_autofree gchar *path = entry_path(install, relative, error);
        if (!path)
            return FALSE;
        const gchar *hard = archive_entry_hardlink_utf8(entry);
        if (!hard)
            hard = archive_entry_hardlink(entry);
        if (hard)
        {
            if (!add_link(install, path, hard, TRUE, error))
                return FALSE;
        }
        else if (type == AE_IFLNK)
        {
            const gchar *target = archive_entry_symlink_utf8(entry);
            if (!target)
                target = archive_entry_symlink(entry);
            if (!add_link(install, path, target, FALSE, error))
                return FALSE;
        }
        else if (type == AE_IFDIR)
        {
            if (!mesh_fs_ensure_directory(path, error))
                return FALSE;
        }
        else if (type == AE_IFREG)
        {
            if (!extract_file(reader, path, cancellable, error))
                return FALSE;
            const guint executable = archive_entry_perm(entry) & 0111;
            if (executable && !set_executable(path, executable, error))
                return FALSE;
        }
        else
            return path_error(error, "Unsupported Java archive entry", relative);
    }
    return status == ARCHIVE_EOF || archive_error_for(reader, error);
}

#ifndef G_OS_WIN32
static gboolean resolves_inside(const gchar *root, const gchar *path)
{
    g_autofree gchar *resolved_root = realpath(root, NULL);
    g_autofree gchar *resolved_path = realpath(path, NULL);
    if (!resolved_root || !resolved_path)
        return FALSE;
    g_autoptr(GFile) base = g_file_new_for_path(resolved_root);
    g_autoptr(GFile) child = g_file_new_for_path(resolved_path);
    return g_file_equal(base, child) || g_file_has_prefix(child, base);
}
#endif

static gboolean install_links(Install *install, GCancellable *cancellable, GError **error)
{
    g_autoptr(GPtrArray) copies = g_ptr_array_new();
    for (guint i = 0; i < install->links->len; ++i)
    {
        RuntimeLink *link = install->links->pdata[i];
        if (!mesh_fs_ensure_parent(link->path, error))
            return FALSE;
#ifndef G_OS_WIN32
        if (!link->hard)
            continue;
#endif
        g_ptr_array_add(copies, link);
    }
    while (copies->len)
    {
        gboolean changed = FALSE;
        for (guint i = copies->len; i > 0; --i)
        {
            if (g_cancellable_set_error_if_cancelled(cancellable, error))
                return FALSE;
            RuntimeLink *link = copies->pdata[i - 1];
            g_autofree gchar *parent = g_path_get_dirname(link->path);
            g_autofree gchar *target = link->hard ? g_strdup(link->target) : g_build_filename(parent, link->target, NULL);
            g_autoptr(GFile) from = g_file_new_for_path(target);
            const GFileType type = g_file_query_file_type(from, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, cancellable);
            if (type == G_FILE_TYPE_UNKNOWN)
                continue;
            g_autoptr(GFile) to = g_file_new_for_path(link->path);
            if (type == G_FILE_TYPE_REGULAR)
            {
                if (!g_file_copy(from, to, G_FILE_COPY_NOFOLLOW_SYMLINKS, cancellable, NULL, NULL, error))
                    return FALSE;
            }
#ifdef G_OS_WIN32
            else if (!link->hard && type == G_FILE_TYPE_DIRECTORY && !g_file_has_prefix(to, from) &&
                     !g_file_equal(to, from) && !g_file_query_exists(to, cancellable))
            {
                if (!mesh_fs_copy(target, link->path, FALSE, NULL, NULL, error))
                    return FALSE;
            }
#endif
            else
                return path_error(error, "Unsupported Java runtime link", link->path);
            g_ptr_array_remove_index_fast(copies, i - 1);
            changed = TRUE;
        }
        if (!changed)
            return path_error(error, "Missing Java runtime link target", ((RuntimeLink *)copies->pdata[0])->target);
    }
#ifndef G_OS_WIN32
    for (guint i = 0; i < install->links->len; ++i)
    {
        RuntimeLink *link = install->links->pdata[i];
        g_autoptr(GFile) file = g_file_new_for_path(link->path);
        if (!link->hard && !g_file_make_symbolic_link(file, link->target, cancellable, error))
            return FALSE;
    }
    for (guint i = 0; i < install->links->len; ++i)
    {
        RuntimeLink *link = install->links->pdata[i];
        if (!link->hard && !resolves_inside(install->root, link->path))
            return path_error(error, "Java runtime link does not resolve within the installation", link->path);
    }
#endif
    return TRUE;
}

static gboolean move_directory(const gchar *from, const gchar *to, GError **error)
{
    g_autoptr(GFile) source = g_file_new_for_path(from);
    g_autoptr(GFile) target = g_file_new_for_path(to);
    return g_file_move(source, target, G_FILE_COPY_NOFOLLOW_SYMLINKS | G_FILE_COPY_NO_FALLBACK_FOR_MOVE,
                       NULL, NULL, NULL, error);
}

static gchar *activate(Install *install, GCancellable *cancellable, GError **error)
{
    g_autofree gchar *binary = mesh_java_find_binary(install->root);
    if (!binary)
    {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "The downloaded runtime has no Java executable");
        return NULL;
    }
#ifndef G_OS_WIN32
    if (!resolves_inside(install->root, binary))
    {
        path_error(error, "Java executable is outside the installation", binary);
        return NULL;
    }
#endif
    if (!set_executable(binary, 0100, error) || g_cancellable_set_error_if_cancelled(cancellable, error))
        return NULL;

    g_autoptr(GFile) destination = g_file_new_for_path(install->destination);
    const GFileType type = g_file_query_file_type(destination, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL);
    const gboolean replacing = type == G_FILE_TYPE_DIRECTORY;
    if (type != G_FILE_TYPE_UNKNOWN && !replacing)
    {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY, "Java installation destination is not a directory");
        return NULL;
    }
    g_autofree gchar *backup = g_build_filename(install->staging, "previous", NULL);
    if (replacing && !move_directory(install->destination, backup, error))
        return NULL;
    if (!move_directory(install->root, install->destination, error))
    {
        if (replacing && !move_directory(backup, install->destination, NULL))
        {
            install->preserve_staging = TRUE;
            g_prefix_error(error, "The previous Java installation is available at %s. ", backup);
        }
        return NULL;
    }
    g_autoptr(GFile) root = g_file_new_for_path(install->root);
    g_autoptr(GFile) source = g_file_new_for_path(binary);
    g_autofree gchar *relative = g_file_get_relative_path(root, source);
    return g_build_filename(install->destination, relative, NULL);
}

static void install_worker(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable)
{
    (void)source;
    Install *install = task_data;
    g_autoptr(GError) error = NULL;
    if ((install->archive && !extract_archive(install, cancellable, &error)) ||
        !install_links(install, cancellable, &error))
    {
        g_task_return_error(task, g_steal_pointer(&error));
        return;
    }
    for (guint i = 0; i < install->executable->len; ++i)
        if (!set_executable(install->executable->pdata[i], 0111, &error))
        {
            g_task_return_error(task, g_steal_pointer(&error));
            return;
        }
    G_LOCK(activation);
    gchar *java = activate(install, cancellable, &error);
    G_UNLOCK(activation);
    if (java)
        g_task_return_pointer(task, java, g_free);
    else
        g_task_return_error(task, g_steal_pointer(&error));
}

static void net_progress(guint index, MeshNetPartState state, guint attempt, guint64 received, gint64 total, gpointer data)
{
    (void)attempt;
    Install *install = data;
    if (install->progress)
        install->progress(install->stage, index, state, received, total, install->progress_data);
}

static MeshNetAction *download(Install *install, const gchar *uri, const gchar *path, GChecksumType algorithm,
                                const gchar *checksum, guint64 maximum_size)
{
    const MeshDownloadOptions options = {
        .uri = uri,
        .destination = path,
        .flags = MESH_DOWNLOAD_NO_MIRRORS,
        .validation = {
            .has_maximum_size = maximum_size > 0,
            .maximum_size = maximum_size,
            .algorithm = algorithm,
            .expected_digest = checksum,
        }
    };
    return mesh_download_new(install->session, &options);
}

static void files_downloaded(GObject *source, GAsyncResult *response, gpointer data)
{
    (void)source;
    g_autoptr(GTask) task = data;
    g_autoptr(GError) error = NULL;
    g_autoptr(GPtrArray) results = mesh_net_job_run_finish(response, NULL, &error);
    if (!results)
    {
        g_task_return_error(task, g_steal_pointer(&error));
        return;
    }
    Install *install = g_task_get_task_data(task);
    install->stage = MESH_JAVA_DOWNLOAD_INSTALLING;
    net_progress(0, MESH_NET_PART_RUNNING, 0, 0, -1, install);
    g_task_run_in_thread(task, install_worker);
}

static const gchar *json_string(JsonObject *object, const gchar *key)
{
    return object ? mesh_json_require_string(json_object_get_member(object, key), key, NULL) : NULL;
}

static JsonObject *json_object(JsonObject *object, const gchar *key)
{
    return object ? mesh_json_require_object(json_object_get_member(object, key), key, NULL) : NULL;
}

static gboolean prepare_manifest(Install *install, GBytes *body, GPtrArray *actions, GError **error)
{
    g_autoptr(JsonNode) document = mesh_json_parse(body, TRUE, error);
    if (!document)
        return FALSE;
    JsonObject *object = mesh_json_require_object(document, "Java manifest", error);
    if (!object)
        return FALSE;
    JsonObject *files = json_object(object, "files");
    if (!files || !json_object_get_size(files))
        return path_error(error, "Java runtime manifest has no files", install->runtime->name);
    g_autoptr(GHashTable) seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    JsonObjectIter iter;
    json_object_iter_init(&iter, files);
    const gchar *name;
    JsonNode *node;
    while (json_object_iter_next(&iter, &name, &node))
    {
        g_autofree gchar *path = entry_path(install, name, error);
        if (!path)
            return FALSE;
#ifdef G_OS_WIN32
        gchar *identity = g_utf8_casefold(path, -1);
#else
        gchar *identity = g_strdup(path);
#endif
        if (!g_hash_table_add(seen, identity))
            return path_error(error, "Duplicate Java runtime entry", name);
        JsonObject *entry = mesh_json_require_object(node, name, error);
        if (!entry)
            return FALSE;
        const gchar *type = json_string(entry, "type");
        if (g_strcmp0(type, "file") == 0)
        {
            JsonObject *raw = json_object(json_object(entry, "downloads"), "raw");
            const gchar *hash = json_string(raw, "sha1");
            const gchar *url = json_string(raw, "url");
            if (!valid_https(url) || !valid_hash(hash, 40))
                return path_error(error, "Invalid Java runtime file download or checksum", name);
            if (!mesh_fs_ensure_parent(path, error))
                return FALSE;
            gboolean executable = FALSE;
            mesh_json_require_boolean(json_object_get_member(entry, "executable"), "executable", &executable, NULL);
            if (executable)
                g_ptr_array_add(install->executable, g_strdup(path));
            g_ptr_array_add(actions, download(install, url, path, G_CHECKSUM_SHA1, hash, 0));
        }
        else if (g_strcmp0(type, "directory") == 0)
        {
            if (!mesh_fs_ensure_directory(path, error))
                return FALSE;
        }
        else if (g_strcmp0(type, "link") == 0)
        {
            if (!add_link(install, path, json_string(entry, "target"), FALSE, error))
                return FALSE;
        }
        else
            return path_error(error, "Unknown Java runtime entry type", name);
    }
    return TRUE;
}

static void manifest_downloaded(GObject *source, GAsyncResult *response, gpointer data)
{
    (void)source;
    g_autoptr(GTask) task = data;
    Install *install = g_task_get_task_data(task);
    g_autoptr(GError) error = NULL;
    g_autoptr(GPtrArray) results = mesh_net_job_run_finish(response, NULL, &error);
    g_autoptr(GPtrArray) actions = g_ptr_array_new_with_free_func(g_object_unref);
    if (!results || !prepare_manifest(install, ((MeshNetResponse *)results->pdata[0])->body, actions, &error))
    {
        g_task_return_error(task, g_steal_pointer(&error));
        return;
    }
    install->stage = MESH_JAVA_DOWNLOAD_FILES;
    mesh_net_job_run_async("Java runtime files", actions, g_task_get_cancellable(task),
                           net_progress, install, files_downloaded, g_object_ref(task));
}

static gboolean start_install(GTask *task, Install *install, GError **error)
{
    const MeshJavaRuntime *runtime = install->runtime;
    if (!valid_https(runtime->url))
        return path_error(error, "Invalid Java runtime download address", runtime->url);
    const gboolean manifest = g_strcmp0(runtime->download_type, "manifest") == 0;
    GChecksumType algorithm = G_CHECKSUM_SHA1;
    const gchar *hash = runtime->checksum_hash;
    if (hash && *hash)
    {
        if (g_strcmp0(runtime->checksum_type, "sha256") == 0 && valid_hash(hash, 64))
            algorithm = G_CHECKSUM_SHA256;
        else if (g_strcmp0(runtime->checksum_type, "sha1") != 0 || !valid_hash(hash, 40))
            return path_error(error, "Invalid Java runtime checksum", runtime->name);
    }
    else if (!manifest)
        return path_error(error, "Missing Java runtime checksum", runtime->name);
    else
        hash = NULL;

    g_autofree gchar *parent = g_path_get_dirname(install->destination);
    if (g_str_equal(parent, install->destination))
        return path_error(error, "Invalid Java installation destination", install->destination);
    if (!mesh_fs_ensure_directory(parent, error))
        return FALSE;
    g_autofree gchar *staging = g_build_filename(parent, ".installing-XXXXXX", NULL);
    if (!g_mkdtemp(staging))
    {
        const gint code = errno;
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(code), "Could not stage Java installation: %s", g_strerror(code));
        return FALSE;
    }
    install->staging = g_steal_pointer(&staging);
    install->root = g_build_filename(install->staging, "runtime", NULL);
    if (!mesh_fs_ensure_directory(install->root, error))
        return FALSE;

    if (!manifest)
    {
        g_autoptr(GUri) uri = g_uri_parse(runtime->url, G_URI_FLAGS_NONE, NULL);
        g_autofree gchar *path = g_ascii_strdown(g_uri_get_path(uri), -1);
        if (g_str_has_suffix(path, ".zip"))
            install->archive = g_build_filename(install->staging, "runtime.zip", NULL);
        else if (g_str_has_suffix(path, ".tar.gz") || g_str_has_suffix(path, ".tgz"))
            install->archive = g_build_filename(install->staging, "runtime.tar.gz", NULL);
        else
            return path_error(error, "Unsupported Java archive format", path);
    }

    install->stage = manifest ? MESH_JAVA_DOWNLOAD_MANIFEST : MESH_JAVA_DOWNLOAD_ARCHIVE;
    g_autoptr(GPtrArray) actions = g_ptr_array_new_with_free_func(g_object_unref);
    g_ptr_array_add(actions, download(install, runtime->url, install->archive, algorithm, hash, manifest ? 32 * 1024 * 1024 : 0));
    mesh_net_job_run_async(manifest ? "Java manifest download" : "Java archive download", actions,
                           g_task_get_cancellable(task), net_progress, install,
                           manifest ? manifest_downloaded : files_downloaded, g_object_ref(task));
    return TRUE;
}

void mesh_java_download_async(SoupSession *session, const MeshJavaRuntime *runtime, const gchar *destination,
                              GCancellable *cancellable, MeshJavaDownloadProgress progress, gpointer progress_data,
                              GAsyncReadyCallback callback, gpointer data)
{
    g_autoptr(GTask) task = g_task_new(NULL, cancellable, callback, data);
    g_task_set_check_cancellable(task, FALSE);
    if (g_task_return_error_if_cancelled(task))
        return;
    if (!session || !runtime || !destination || !*destination)
    {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "The Java installation request is incomplete");
        return;
    }
    Install *install = g_new0(Install, 1);
    install->session = g_object_ref(session);
    install->runtime = mesh_java_runtime_copy(runtime);
    install->destination = g_canonicalize_filename(destination, NULL);
    install->links = g_ptr_array_new_with_free_func(link_free);
    install->executable = g_ptr_array_new_with_free_func(g_free);
    install->progress = progress;
    install->progress_data = progress_data;
    g_task_set_task_data(task, install, install_free);
    g_autoptr(GError) error = NULL;
    if (!start_install(task, install, &error))
        g_task_return_error(task, g_steal_pointer(&error));
}

gchar *mesh_java_download_finish(GAsyncResult *result, GError **error)
{
    return g_task_propagate_pointer(G_TASK(result), error);
}

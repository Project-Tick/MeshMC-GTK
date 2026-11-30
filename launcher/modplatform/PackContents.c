#include "modplatform/PackContents.h"
#include "Json.h"
#include "MMCZip.h"
#include "minecraft/PackProfile.h"
#include "settings/INIFile.h"

#ifdef MESH_MODPLATFORM_HTTP
#include "flame/FlameApi.h"
#include "net/Download.h"
#include "net/JsonPost.h"
#endif

gchar *
mesh_pack_contents_path (const gchar *root)
{
  return g_build_filename (root, "pack-contents.json", NULL);
}

gchar *
mesh_pack_contents_normalize (const gchar *path)
{
  if (!path || !*path)
    return NULL;
  g_autofree gchar *slashed = g_strdup (path);
  for (gchar *p = slashed; *p; ++p)
    if (*p == '\\')
      *p = '/';
  if (g_path_is_absolute (slashed) || slashed[0] == '/' || strchr (slashed, ':'))
    return NULL;
  g_autofree gchar *clean = mesh_fs_combine (".", slashed);
  if (g_str_equal (clean, ".") || g_str_equal (clean, "..") || g_str_has_prefix (clean, "../"))
    return NULL;
  return g_steal_pointer (&clean);
}

static gint
compare_paths (gconstpointer left, gconstpointer right)
{
  return g_strcmp0 (*(const gchar *const *) left, *(const gchar *const *) right);
}

static GPtrArray *
normalize_all (GPtrArray *paths)
{
  GPtrArray *cleaned = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);
  for (guint i = 0; paths && i < paths->len; ++i)
    {
      g_autofree gchar *path = mesh_pack_contents_normalize (paths->pdata[i]);
      if (path && !g_hash_table_contains (seen, path))
        {
          g_hash_table_add (seen, path);
          g_ptr_array_add (cleaned, g_steal_pointer (&path));
        }
    }
  g_ptr_array_sort (cleaned, compare_paths);
  return cleaned;
}

GPtrArray *
mesh_pack_contents_read (const gchar *root, GError **error)
{
  g_autofree gchar *path = mesh_pack_contents_path (root);
  g_autoptr (JsonNode) node = mesh_json_read (path, TRUE, error);
  JsonObject *object = node ? mesh_json_require_object (node, "Pack contents", error) : NULL;
  if (!object)
    return NULL;
  gint64 format;
  JsonNode *format_node = json_object_get_member (object, "formatVersion");
  if (!mesh_json_require_integer (format_node, "Pack contents formatVersion", 1, 1, &format, error))
    return NULL;
  JsonArray *array = mesh_json_require_array (json_object_get_member (object, "paths"), "Pack contents paths", error);
  if (!array)
    return NULL;
  g_autoptr (GPtrArray) paths = g_ptr_array_new ();
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      const gchar *text = mesh_json_require_string (json_array_get_element (array, i), NULL, NULL);
      if (text)
        g_ptr_array_add (paths, (gpointer) text);
    }
  return normalize_all (paths);
}

gboolean
mesh_pack_contents_write (const gchar *root, GPtrArray *paths, GError **error)
{
  g_autoptr (GPtrArray) normalized = normalize_all (paths);
  JsonArray *array = json_array_new ();
  for (guint i = 0; i < normalized->len; ++i)
    json_array_add_string_element (array, normalized->pdata[i]);
  JsonObject *object = json_object_new ();
  json_object_set_int_member (object, "formatVersion", 1);
  json_object_set_array_member (object, "paths", array);
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, object);
  g_autofree gchar *path = mesh_pack_contents_path (root);
  return mesh_json_write (node, path, error);
}

gchar *
mesh_pack_contents_canonical (const gchar *path)
{
  static const gchar suffix[] = ".disabled";
  if (g_str_has_suffix (path, suffix))
    return g_strndup (path, strlen (path) - strlen (suffix));
  return g_strdup (path);
}

static gchar *
counterpart (const gchar *path)
{
  static const gchar suffix[] = ".disabled";
  const gsize length = strlen (path);
  if (length < sizeof (suffix) - 1 ||
      g_ascii_strcasecmp (path + length - (sizeof (suffix) - 1), suffix) != 0)
    return g_strconcat (path, suffix, NULL);
  const gsize stem = length - (sizeof (suffix) - 1);
  return stem && path[stem - 1] != '/' ? g_strndup (path, stem) : NULL;
}

GPtrArray *
mesh_pack_contents_stale (GPtrArray *previous, GPtrArray *incoming)
{
  g_autoptr (GPtrArray) old = normalize_all (previous);
  g_autoptr (GPtrArray) current = normalize_all (incoming);
  g_autoptr (GHashTable) shipped = g_hash_table_new (g_str_hash, g_str_equal);
  for (guint i = 0; i < current->len; ++i)
    g_hash_table_add (shipped, current->pdata[i]);

  g_autoptr (GPtrArray) stale = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < old->len; ++i)
    {
      const gchar *path = old->pdata[i];
      if (g_hash_table_contains (shipped, path))
        continue;
      g_ptr_array_add (stale, g_strdup (path));
      g_autofree gchar *other = counterpart (path);
      if (other && !g_hash_table_contains (shipped, other))
        g_ptr_array_add (stale, g_steal_pointer (&other));
    }
  return normalize_all (stale);
}

typedef struct
{
  MeshInstanceTask parent_instance;
  MeshPackInstaller install;
  gpointer data;
  GDestroyNotify destroy;
} MeshPackInstallTask;
typedef MeshInstanceTaskClass MeshPackInstallTaskClass;

G_DEFINE_FINAL_TYPE (MeshPackInstallTask, mesh_pack_install_task, MESH_TYPE_INSTANCE_TASK)

static gboolean
install_pack (MeshInstanceTask *task, GCancellable *cancel, GError **error)
{
  MeshPackInstallTask *pack = (MeshPackInstallTask *) task;
  return pack->install (task, pack->data, cancel, error);
}

static void
mesh_pack_install_task_finalize (GObject *object)
{
  MeshPackInstallTask *pack = (MeshPackInstallTask *) object;
  if (pack->destroy)
    pack->destroy (pack->data);
  G_OBJECT_CLASS (mesh_pack_install_task_parent_class)->finalize (object);
}

static void
mesh_pack_install_task_class_init (MeshPackInstallTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_pack_install_task_finalize;
  klass->execute = install_pack;
}

static void
mesh_pack_install_task_init (MeshPackInstallTask *task)
{
  (void) task;
}

MeshInstanceTask *
mesh_pack_install_task_new (MeshPackInstaller install, gpointer data, GDestroyNotify destroy)
{
  MeshPackInstallTask *task = g_object_new (mesh_pack_install_task_get_type (), NULL);
  task->install = install;
  task->data = data;
  task->destroy = destroy;
  return MESH_INSTANCE_TASK (task);
}

gboolean
mesh_pack_write_profile (MeshInstanceTask *task, GHashTable *components, GError **error)
{
  const gchar *minecraft = g_hash_table_lookup (components, "net.minecraft");
  if (!minecraft || !*minecraft)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "The pack does not specify a Minecraft version");
      return FALSE;
    }
  const gchar *root = mesh_instance_task_options (task)->staging_path;
  g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (root, NULL, NULL);
  if (!mesh_pack_profile_set_version (profile, "net.minecraft", minecraft, TRUE, error))
    return FALSE;
  g_autoptr (GList) uids = g_hash_table_get_keys (components);
  uids = g_list_sort (g_steal_pointer (&uids), (GCompareFunc) g_strcmp0);
  for (GList *uid = uids; uid; uid = uid->next)
    if (!g_str_equal (uid->data, "net.minecraft") &&
        !mesh_pack_profile_set_version (profile, uid->data, g_hash_table_lookup (components, uid->data), TRUE, error))
      return FALSE;
  return mesh_pack_profile_save (profile, error) && mesh_instance_task_write_config (task, "OneSix", FALSE, error);
}

gboolean
mesh_pack_record_source (MeshInstanceTask *task, const gchar *provider, const gchar *id, const gchar *name, const gchar *version, const gchar *version_label, const gchar *uri, GError **error)
{
  const gchar *root = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *path = g_build_filename (root, "instance.cfg", NULL);
  g_autoptr (GHashTable) settings = mesh_ini_read (path, error);
  if (!settings)
    return FALSE;
  const gchar *keys[] = { "PackProvider", "PackId", "PackName", "PackVersionId", "PackVersionLabel", "PackSourceUrl" };
  const gchar *values[] = { provider, id, name, version, version_label, uri };
  for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
    if (values[i] && *values[i])
      g_hash_table_replace (settings, g_strdup (keys[i]), g_strdup (values[i]));
  g_autoptr (GDateTime) now = g_date_time_new_now_utc ();
  g_hash_table_replace (settings, g_strdup ("PackInstalledAt"), g_date_time_format_iso8601 (now));
  return mesh_ini_write (settings, path, error);
}

gboolean
mesh_pack_record_contents (MeshInstanceTask *task, GError **error)
{
  const gchar *root = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *game = g_build_filename (root, ".minecraft", NULL);
  if (!mesh_fs_ensure_directory (game, error))
    return FALSE;
  g_autoptr (GPtrArray) files = mesh_zip_collect_files (game, NULL, NULL, error);
  if (!files)
    return FALSE;
  for (guint i = files->len; i > 0; --i)
    {
      g_autofree gchar *path = g_build_filename (game, files->pdata[i - 1], NULL);
      if (!g_file_test (path, G_FILE_TEST_IS_REGULAR))
        g_ptr_array_remove_index (files, i - 1);
    }
  return mesh_pack_contents_write (root, files, error);
}

gboolean
mesh_pack_check_shipped_mods (const gchar *game, gboolean approved, GError **error)
{
  if (approved || !g_file_test (game, G_FILE_TEST_IS_DIR))
    return TRUE;
  const gchar *const folders[] = { "mods", "coremods", "jarmods", "plugins" };
  for (guint i = 0; i < G_N_ELEMENTS (folders); ++i)
    {
      g_autofree gchar *folder = g_build_filename (game, folders[i], NULL);
      if (!g_file_test (folder, G_FILE_TEST_IS_DIR))
        continue;
      g_autoptr (GPtrArray) files = mesh_zip_collect_files (folder, NULL, NULL, error);
      if (!files)
        return FALSE;
      for (guint j = 0; j < files->len; ++j)
        {
          g_autofree gchar *path = g_build_filename (folder, files->pdata[j], NULL);
          if (!g_file_test (path, G_FILE_TEST_IS_REGULAR))
            continue;
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Pack contains an unapproved file: %s/%s",
                       folders[i], (const gchar *) files->pdata[j]);
          return FALSE;
        }
    }
  return TRUE;
}

#ifdef MESH_MODPLATFORM_HTTP
typedef struct
{
  GMainLoop *loop;
  MeshNetResponse *response;
  GError *error;
} Fetch;

static void
fetch_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  Fetch *fetch = data;
  fetch->response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &fetch->error);
  g_main_loop_quit (fetch->loop);
}

static MeshNetResponse *
fetch (const MeshDownloadOptions *options, gboolean curseforge, GCancellable *cancel, GError **error)
{
  g_autoptr (GMainContext) context = g_main_context_new ();
  g_main_context_push_thread_default (context);
  g_autoptr (GMainLoop) loop = g_main_loop_new (context, FALSE);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshNetAction) action = curseforge ? mesh_curseforge_get (session, options->uri) : mesh_download_new (session, options);
  Fetch request = { .loop = loop };
  mesh_net_action_run_async (action, cancel, NULL, NULL, fetch_finished, &request);
  g_main_loop_run (loop);
  g_main_context_pop_thread_default (context);
  if (request.error)
    g_propagate_error (error, request.error);
  return request.response;
}
#endif

gboolean
mesh_pack_download_file (const gchar *uri, const gchar *const *mirrors, const gchar *destination, const MeshNetValidation *check, GCancellable *cancel, GError **error)
{
  if (!uri || !*uri)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing pack file URL");
      return FALSE;
    }
#ifdef MESH_MODPLATFORM_HTTP
  const MeshDownloadOptions options = {
    .uri = uri,
    .destination = destination,
    .explicit_mirrors = mirrors,
    .validation = check ? *check : (MeshNetValidation){ 0 },
  };
  g_autoptr (MeshNetResponse) result = fetch (&options, FALSE, cancel, error);
  return result != NULL;
#else
  (void) mirrors;
  (void) destination;
  (void) check;
  (void) cancel;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Pack downloads require HTTP support");
  return FALSE;
#endif
}

GBytes *
mesh_pack_fetch_bytes (const gchar *uri, gboolean curseforge, GCancellable *cancel, GError **error)
{
#ifdef MESH_MODPLATFORM_HTTP
  const MeshDownloadOptions options = {
    .uri = uri,
    .validation = { .has_maximum_size = TRUE, .maximum_size = 32 * 1024 * 1024 },
  };
  g_autoptr (MeshNetResponse) result = fetch (&options, curseforge, cancel, error);
  return result ? g_steal_pointer (&result->body) : NULL;
#else
  (void) uri;
  (void) curseforge;
  (void) cancel;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Pack catalogues require HTTP support");
  return NULL;
#endif
}

#ifdef MESH_MODPLATFORM_HTTP
typedef struct
{
  GMainLoop *loop;
  GBytes *response;
  GError *error;
} Post;

static void
post_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  Post *post = data;
  post->response = mesh_json_post_finish (SOUP_SESSION (source), result, &post->error);
  g_main_loop_quit (post->loop);
}
#endif

GBytes *
mesh_pack_post_json (const gchar *uri, gboolean curseforge, GBytes *body, GCancellable *cancel, GError **error)
{
#ifdef MESH_MODPLATFORM_HTTP
  g_autoptr (GMainContext) context = g_main_context_new ();
  g_main_context_push_thread_default (context);
  g_autoptr (GMainLoop) loop = g_main_loop_new (context, FALSE);
  g_autoptr (SoupSession) session = soup_session_new ();
  Post post = { .loop = loop };
  if (curseforge)
    mesh_curseforge_post_async (session, uri, body, cancel, post_finished, &post);
  else
    {
      const MeshJsonPostOptions options = { .uri = uri };
      mesh_json_post_async (session, &options, body, cancel, NULL, NULL, post_finished, &post);
    }
  g_main_loop_run (loop);
  g_main_context_pop_thread_default (context);
  if (post.error)
    g_propagate_error (error, post.error);
  return post.response;
#else
  (void) uri;
  (void) curseforge;
  (void) body;
  (void) cancel;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Pack lookup requires HTTP support");
  return NULL;
#endif
}

typedef struct
{
  MeshTask parent_instance;
  MeshPackExportOptions options;
  MeshPackExporter exporter;
} MeshPackExportTask;
typedef MeshTaskClass MeshPackExportTaskClass;

G_DEFINE_FINAL_TYPE (MeshPackExportTask, mesh_pack_export_task, MESH_TYPE_TASK)

static void
export_worker (GTask *task, gpointer object, gpointer data, GCancellable *cancel)
{
  (void) data;
  MeshPackExportTask *self = object;
  g_autoptr (GError) error = NULL;
  if (self->exporter (&self->options, cancel, &error))
    g_task_return_boolean (task, TRUE);
  else if (error)
    g_task_return_error (task, g_steal_pointer (&error));
  else
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_FAILED, "Pack export failed");
}

static void
export_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  MeshTask *task = MESH_TASK (source);
  g_autoptr (GError) error = NULL;
  if (g_task_propagate_boolean (G_TASK (result), &error))
    mesh_task_succeed (task);
  else if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (task);
  else
    mesh_task_fail (task, error);
}

static void
export_execute (MeshTask *task)
{
  g_autoptr (GTask) work = g_task_new (task, mesh_task_cancellable (task), export_finished, NULL);
  g_task_run_in_thread (work, export_worker);
}

static gboolean
export_abort (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
mesh_pack_export_task_finalize (GObject *object)
{
  MeshPackExportTask *self = (MeshPackExportTask *) object;
  if (self->options.filter_destroy)
    self->options.filter_destroy (self->options.filter_data);
  g_free ((gchar *) self->options.instance_root);
  g_free ((gchar *) self->options.game_root);
  g_free ((gchar *) self->options.output);
  g_free ((gchar *) self->options.name);
  g_free ((gchar *) self->options.version);
  g_free ((gchar *) self->options.description);
  g_free ((gchar *) self->options.author);
  G_OBJECT_CLASS (mesh_pack_export_task_parent_class)->finalize (object);
}

static void
mesh_pack_export_task_class_init (MeshPackExportTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_pack_export_task_finalize;
  klass->execute = export_execute;
  klass->abort = export_abort;
}

static void
mesh_pack_export_task_init (MeshPackExportTask *self)
{
  (void) self;
}

MeshTask *
mesh_pack_export_task_new (const MeshPackExportOptions *options, MeshPackExporter exporter)
{
  g_return_val_if_fail (options && options->instance_root && options->game_root && options->output && exporter, NULL);
  MeshPackExportTask *task = g_object_new (mesh_pack_export_task_get_type (), NULL);
  task->options = *options;
  task->options.instance_root = mesh_fs_absolute (options->instance_root);
  task->options.game_root = mesh_fs_absolute (options->game_root);
  task->options.output = mesh_fs_absolute (options->output);
  task->options.name = g_strdup (options->name ? options->name : "");
  task->options.version = g_strdup (options->version ? options->version : "");
  task->options.description = g_strdup (options->description);
  task->options.author = g_strdup (options->author);
  task->exporter = exporter;
  return MESH_TASK (task);
}

GHashTable *
mesh_pack_export_components (const gchar *root, GError **error)
{
  g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (root, NULL, NULL);
  if (!mesh_pack_profile_reload (profile, error))
    return NULL;
  g_autoptr (GHashTable) components = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  GListModel *model = mesh_pack_profile_model (profile);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (model, i);
      const gchar *version = mesh_component_version (component);
      if ((!version || !*version))
        version = mesh_component_requested_version (component);
      if (mesh_component_enabled (component) && version && *version)
        g_hash_table_insert (components, g_strdup (mesh_component_uid (component)), g_strdup (version));
    }
  if (!g_hash_table_contains (components, "net.minecraft"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "The instance has no Minecraft version");
      return NULL;
    }
  return g_steal_pointer (&components);
}

gboolean
mesh_pack_hash_file (const gchar *path, GCancellable *cancel, gchar **sha1, gchar **sha512, guint64 *size, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInputStream) stream = g_file_read (file, cancel, error);
  if (!stream)
    return FALSE;
  g_autoptr (GChecksum) digest = sha1 ? g_checksum_new (G_CHECKSUM_SHA1) : NULL;
  g_autoptr (GChecksum) strong = sha512 ? g_checksum_new (G_CHECKSUM_SHA512) : NULL;
  gssize n;
  guint64 length = 0;
  guint8 buffer[64 * 1024];
  while ((n = g_input_stream_read (G_INPUT_STREAM (stream), buffer, sizeof buffer, cancel, error)) > 0)
    {
      length += n;
      if (digest)
        g_checksum_update (digest, buffer, n);
      if (strong)
        g_checksum_update (strong, buffer, n);
    }
  if (n < 0)
    return FALSE;
  if (sha1)
    *sha1 = g_strdup (g_checksum_get_string (digest));
  if (sha512)
    *sha512 = g_strdup (g_checksum_get_string (strong));
  if (size)
    *size = length;
  return TRUE;
}

gboolean
mesh_pack_write_export (const MeshPackExportOptions *options, GPtrArray *paths, GHashTable *downloaded, const gchar *manifest_name, GBytes *manifest, GBytes *modlist, GCancellable *cancel, GError **error)
{
  g_autoptr (GArray) records = g_array_new (FALSE, FALSE, sizeof (MeshZipEntry));
  g_autoptr (GPtrArray) owners = g_ptr_array_new_with_free_func (g_free);
  MeshZipEntry header = { .name = manifest_name, .contents = manifest };
  g_array_append_val (records, header);
  if (modlist)
    {
      MeshZipEntry list = { .name = "modlist.html", .contents = modlist };
      g_array_append_val (records, list);
    }
  for (guint i = 0; i < paths->len; ++i)
    {
      const gchar *path = paths->pdata[i];
      if (downloaded && g_hash_table_contains (downloaded, path))
        continue;
      g_autofree gchar *source = g_build_filename (options->game_root, path, NULL);
      if (!g_file_test (source, G_FILE_TEST_IS_REGULAR) || g_str_equal (source, options->output))
        continue;
      g_autofree gchar *name = g_strconcat ("overrides/", path, NULL);
      MeshZipEntry entry = { .name = name, .source = source };
      g_ptr_array_add (owners, g_steal_pointer (&source));
      g_ptr_array_add (owners, g_steal_pointer (&name));
      g_array_append_val (records, entry);
    }
  return mesh_zip_write (options->output, (const MeshZipEntry *) records->data, records->len, cancel, NULL, NULL, error);
}

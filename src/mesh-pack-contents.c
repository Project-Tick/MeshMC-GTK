/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-pack-contents.h"
#include "mesh-i18n.h"
#include "mesh-ini-file.h"
#include "mesh-json.h"
#include "mesh-net-job.h"
#include "mesh-pack-profile.h"
#include "mesh-zip.h"

#ifdef MESH_MODPLATFORM_HTTP
#include "mesh-download.h"
#include "mesh-flame-api.h"
#include "mesh-json-post.h"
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

typedef struct
{
  GMainContext *context;
  MeshPackPromptFunc callback;
  gpointer data;
  GDestroyNotify destroy;
} PromptHandler;

static void
prompt_handler_free (gpointer data)
{
  PromptHandler *handler = data;
  if (handler->destroy)
    handler->destroy (handler->data);
  g_main_context_unref (handler->context);
  g_free (handler);
}

void
mesh_pack_set_prompt (MeshInstanceTask *task, MeshPackPromptFunc callback, gpointer data, GDestroyNotify destroy)
{
  PromptHandler *handler = g_new (PromptHandler, 1);
  *handler = (PromptHandler){ g_main_context_ref_thread_default (), callback, data, destroy };
  g_object_set_data_full (G_OBJECT (task), "mesh-pack-prompt-handler", handler, prompt_handler_free);
}

void
mesh_pack_inherit_prompt (MeshInstanceTask *child, MeshInstanceTask *parent)
{
  g_object_set_data_full (G_OBJECT (child), "mesh-pack-prompt-parent", g_object_ref (parent), g_object_unref);
}

static MeshInstanceTask *
pack_owner (MeshInstanceTask *task)
{
  MeshInstanceTask *parent = g_object_get_data (G_OBJECT (task), "mesh-pack-prompt-parent");
  return parent ? parent : task;
}

static PromptHandler *
prompt_handler (MeshInstanceTask *task)
{
  return g_object_get_data (G_OBJECT (pack_owner (task)), "mesh-pack-prompt-handler");
}

gboolean
mesh_pack_has_prompt (MeshInstanceTask *task)
{
  return prompt_handler (task) != NULL;
}

typedef struct
{
  GMainContext *context;
  GWeakRef owner;
} PackProgress;

typedef struct
{
  MeshTask *owner;
  MeshTaskStepProgress step;
} ProgressReport;

static void
pack_progress_free (gpointer data)
{
  PackProgress *progress = data;
  g_main_context_unref (progress->context);
  g_weak_ref_clear (&progress->owner);
  g_free (progress);
}

void
mesh_pack_set_progress_task (MeshInstanceTask *task, MeshTask *owner)
{
  PackProgress *progress = g_new0 (PackProgress, 1);
  progress->context = g_main_context_ref_thread_default ();
  g_weak_ref_init (&progress->owner, owner);
  g_object_set_data_full (G_OBJECT (task), "mesh-pack-progress", progress, pack_progress_free);
}

static void
progress_report_free (gpointer data)
{
  ProgressReport *report = data;
  g_object_unref (report->owner);
  g_free (report->step.id);
  g_free (report->step.status);
  g_free (report->step.details);
  g_free (report);
}

static gboolean
deliver_progress (gpointer data)
{
  ProgressReport *report = data;
  MeshTask *owner = report->owner;
  const MeshTaskStepProgress *step = &report->step;
  if (mesh_task_state (owner) == MESH_TASK_RUNNING)
    {
      if (step->id)
        mesh_task_update_step (owner, step);
      else
        {
          if (step->status)
            mesh_task_set_status (owner, step->status);
          mesh_task_set_details (owner, step->details);
          mesh_task_set_progress (owner, step->current, step->total);
        }
    }
  return G_SOURCE_REMOVE;
}

static void
post_progress (MeshInstanceTask *task, const gchar *id, const gchar *status, const gchar *details, gint64 current, gint64 total, MeshTaskState state)
{
  PackProgress *progress = g_object_get_data (G_OBJECT (pack_owner (task)), "mesh-pack-progress");
  if (!progress)
    return;
  MeshTask *owner = g_weak_ref_get (&progress->owner);
  if (!owner)
    return;
  ProgressReport *report = g_new (ProgressReport, 1);
  *report = (ProgressReport){ owner, { g_strdup (id), g_strdup (status), g_strdup (details), state, current, total } };
  g_autoptr (GSource) source = g_idle_source_new ();
  g_source_set_priority (source, G_PRIORITY_DEFAULT);
  g_source_set_callback (source, deliver_progress, report, progress_report_free);
  g_source_attach (source, progress->context);
}

void
mesh_pack_report_progress (MeshInstanceTask *task, const gchar *status, const gchar *details, gint64 current, gint64 total)
{
  post_progress (task, NULL, status, details, current, total, MESH_TASK_RUNNING);
}

void
mesh_pack_report_files (MeshInstanceTask *task, const gchar *status, guint completed, guint total)
{
  g_autofree gchar *details = mesh_net_file_count_details (completed, total);
  mesh_pack_report_progress (task, status, details, completed, total);
}

typedef struct
{
  PromptHandler *handler;
  const MeshPackPrompt *prompt;
  GMainLoop *loop;
  GError *error;
  gboolean approved;
} PromptRequest;

static gboolean
present_prompt (gpointer data)
{
  GTask *reply = data;
  PromptRequest *request = g_task_get_task_data (reply);
  if (!g_task_return_error_if_cancelled (reply))
    request->handler->callback (request->prompt, reply, request->handler->data);
  return G_SOURCE_REMOVE;
}

static void
prompt_completed (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  PromptRequest *request = data;
  request->approved = g_task_propagate_boolean (G_TASK (result), &request->error);
  g_main_loop_quit (request->loop);
}

gboolean
mesh_pack_prompt (MeshInstanceTask *task, const MeshPackPrompt *prompt, GCancellable *cancel, GError **error)
{
  PromptHandler *handler = prompt_handler (task);
  if (!handler)
    {
      if (prompt->untrusted)
        g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Pack contains an unapproved file: %s", prompt->untrusted[0]);
      else
        g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Manual download required for %s", prompt->blocked[0].filename);
      return FALSE;
    }
  g_autoptr (GMainContext) context = g_main_context_new ();
  g_autoptr (GMainLoop) loop = g_main_loop_new (context, FALSE);
  PromptRequest request = { .handler = handler, .prompt = prompt, .loop = loop };
  g_main_context_push_thread_default (context);
  g_autoptr (GTask) reply = g_task_new (NULL, cancel, prompt_completed, &request);
  g_task_set_task_data (reply, &request, NULL);
  g_main_context_invoke_full (handler->context, G_PRIORITY_DEFAULT, present_prompt, g_object_ref (reply), g_object_unref);
  g_main_loop_run (loop);
  g_main_context_pop_thread_default (context);
  if (request.error)
    g_propagate_error (error, request.error);
  else if (!request.approved)
    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_CANCELLED, "Modpack installation cancelled");
  return request.approved;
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
  return mesh_pack_profile_save (profile, error) && mesh_instance_task_write_config (task, "OneSix", MESH_INSTANCE_CONFIG_NONE, error);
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
mesh_pack_collect_shipped_mods (const gchar *game, GPtrArray *untrusted, GError **error)
{
  if (!g_file_test (game, G_FILE_TEST_IS_DIR))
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
          g_ptr_array_add (untrusted, g_build_filename (folders[i], files->pdata[j], NULL));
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
fetch (const MeshDownloadOptions *options, gboolean curseforge, MeshNetProgress progress, gpointer data, GCancellable *cancel, GError **error)
{
  g_autoptr (GMainContext) context = g_main_context_new ();
  g_main_context_push_thread_default (context);
  g_autoptr (GMainLoop) loop = g_main_loop_new (context, FALSE);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshNetAction) action = curseforge ? mesh_curseforge_get (session, options->uri) : mesh_download_new (session, options);
  Fetch request = { .loop = loop };
  mesh_net_action_run_async (action, cancel, progress, data, fetch_finished, &request);
  g_main_loop_run (loop);
  g_main_context_pop_thread_default (context);
  if (request.error)
    g_propagate_error (error, request.error);
  return request.response;
}

typedef struct
{
  MeshInstanceTask *task;
  const gchar *id, *name;
  gint64 last_report;
  gboolean overall;
} PackTransfer;

static void
transfer_progress (guint64 current, gint64 total, gpointer data)
{
  PackTransfer *transfer = data;
  gint64 now = g_get_monotonic_time ();
  if (current && current != (guint64) total && now - transfer->last_report < 100 * G_TIME_SPAN_MILLISECOND)
    return;
  transfer->last_report = now;
  g_autofree gchar *details = mesh_net_transfer_details (current, total);
  post_progress (transfer->task, transfer->id, transfer->name, details,
                 (gint64) MIN (current, (guint64) G_MAXINT64), total, MESH_TASK_RUNNING);
  if (transfer->overall)
    mesh_pack_report_progress (transfer->task, NULL, NULL, (gint64) MIN (current, (guint64) G_MAXINT64), total);
}
#endif

static gboolean
download_file (MeshInstanceTask *task, const gchar *name, const gchar *uri, const gchar *const *mirrors, const gchar *destination, const MeshNetValidation *check, gboolean overall, GCancellable *cancel, GError **error)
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
  gboolean tracked = task && g_object_get_data (G_OBJECT (pack_owner (task)), "mesh-pack-progress");
  g_autofree gchar *id = tracked ? g_uuid_string_random () : NULL;
  PackTransfer transfer = { .task = task, .id = id, .name = name, .overall = overall };
  if (tracked)
    transfer_progress (0, -1, &transfer);
  g_autoptr (MeshNetResponse) result = fetch (&options, FALSE, tracked ? transfer_progress : NULL, &transfer, cancel, error);
  if (tracked)
    post_progress (task, id, name, NULL, 0, 0, result ? MESH_TASK_SUCCEEDED : MESH_TASK_FAILED);
  return result != NULL;
#else
  (void) task;
  (void) name;
  (void) overall;
  (void) mirrors;
  (void) destination;
  (void) check;
  (void) cancel;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Pack downloads require HTTP support");
  return FALSE;
#endif
}

gboolean
mesh_pack_download_file (const gchar *uri, const gchar *const *mirrors, const gchar *destination, const MeshNetValidation *check, GCancellable *cancel, GError **error)
{
  return download_file (NULL, NULL, uri, mirrors, destination, check, FALSE, cancel, error);
}

gboolean
mesh_pack_download_tracked (MeshInstanceTask *task, const gchar *name, const gchar *uri, const gchar *const *mirrors, const gchar *destination, const MeshNetValidation *check, GCancellable *cancel, GError **error)
{
  return download_file (task, name, uri, mirrors, destination, check, FALSE, cancel, error);
}

gboolean
mesh_pack_download_archive (MeshInstanceTask *task, const gchar *uri, const gchar *destination, GCancellable *cancel, GError **error)
{
  g_autofree gchar *status = mesh_format (C_ ("InstanceImportTask|", "Downloading modpack:\n%1"), (const gchar *const[]){ uri, NULL });
  mesh_pack_report_progress (task, status, NULL, 0, 0);
  return download_file (task, C_ ("InstanceImportTask|", "Modpack download"), uri, NULL, destination, NULL, TRUE, cancel, error);
}

GBytes *
mesh_pack_fetch_bytes (const gchar *uri, gboolean curseforge, GCancellable *cancel, GError **error)
{
#ifdef MESH_MODPLATFORM_HTTP
  const MeshDownloadOptions options = {
    .uri = uri,
    .validation = { .has_maximum_size = TRUE, .maximum_size = 32 * 1024 * 1024 },
  };
  g_autoptr (MeshNetResponse) result = fetch (&options, curseforge, NULL, NULL, cancel, error);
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
  g_autofree gchar *name = g_strstrip (g_strdup (self->options.name));
  g_autofree gchar *version = g_strstrip (g_strdup (self->options.version));
  if (!*name || !*version)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "The pack needs a name and a version");
      return;
    }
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

gchar *
mesh_pack_export_filename (const gchar *path, gboolean modrinth)
{
  const gchar *suffix = modrinth ? ".mrpack" : ".zip";
  if (g_str_has_suffix (path, suffix))
    return g_strdup (path);
  gsize length = strlen (path);
  const gchar *extension = strrchr (path, '.');
  if (extension && (g_ascii_strcasecmp (extension, ".zip") == 0 ||
                    g_ascii_strcasecmp (extension, ".mrpack") == 0))
    length = extension - path;
  g_autofree gchar *base = g_strndup (path, length);
  return g_strconcat (base, suffix, NULL);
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
  if (g_hash_table_contains (components, "org.quiltmc.quilt-loader"))
    g_hash_table_remove (components, "net.fabricmc.fabric-loader");
  const gchar *loaders[] = { "net.minecraftforge", "net.neoforged", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" };
  guint count = 0;
  for (guint i = 0; i < G_N_ELEMENTS (loaders); ++i)
    count += g_hash_table_contains (components, loaders[i]);
  if (count > 1)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "The pack has incompatible mod loaders");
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
      const MeshZipEntry overrides = { .name = "overrides/", .directory = TRUE };
      g_array_append_val (records, overrides);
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

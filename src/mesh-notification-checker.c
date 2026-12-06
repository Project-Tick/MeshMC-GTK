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

#include "mesh-notification-checker.h"
#include "mesh-config.h"

#include "mesh-json.h"
#ifdef MESH_NOTIFICATION_HTTP
#include "mesh-download.h"
#endif

#define MAX_FEED_SIZE (1024 * 1024)

struct _MeshNotificationEntry
{
  GObject parent_instance;
  gchar *message;
  gint id;
  MeshNotificationSeverity severity;
};

G_DEFINE_FINAL_TYPE (MeshNotificationEntry, mesh_notification_entry, G_TYPE_OBJECT)

static void
entry_finalize (GObject *object)
{
  MeshNotificationEntry *entry = MESH_NOTIFICATION_ENTRY (object);
  g_free (entry->message);
  G_OBJECT_CLASS (mesh_notification_entry_parent_class)->finalize (object);
}

static void
mesh_notification_entry_class_init (MeshNotificationEntryClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = entry_finalize;
}

static void
mesh_notification_entry_init (MeshNotificationEntry *entry)
{
  (void) entry;
}

gint
mesh_notification_entry_id (MeshNotificationEntry *entry)
{
  return entry->id;
}

const gchar *
mesh_notification_entry_message (MeshNotificationEntry *entry)
{
  return entry->message;
}

MeshNotificationSeverity
mesh_notification_entry_severity (MeshNotificationEntry *entry)
{
  return entry->severity;
}

static const gchar *
optional_string (JsonObject *entry, const gchar *name, GError **error)
{
  JsonNode *node = json_object_get_member (entry, name);
  return node ? mesh_json_require_string (node, name, error) : "";
}

static gint64
component (const gchar *start, const gchar *end)
{
  g_autofree gchar *number = end ? g_strndup (start, end - start) : g_strdup (start);
  gint64 parsed;
  return g_ascii_string_to_signed (g_strstrip (number), 10, G_MININT, G_MAXINT, &parsed, NULL) ? parsed : 0;
}

static gboolean
version_less_than (const gchar *a, const gchar *b)
{
  /* A bound such as 1.2 covers every 1.2.x when the remaining sections are omitted. */
  for (;;)
    {
      const gchar *next_a = strchr (a, '.');
      const gchar *next_b = strchr (b, '.');
      const gint64 left = component (a, next_a);
      const gint64 right = component (b, next_b);
      if (left != right)
        return left < right;
      if (!next_a || !next_b)
        return FALSE;
      a = next_a + 1;
      b = next_b + 1;
    }
}

static gboolean
applies (const MeshNotificationOptions *target, const gchar *channel, const gchar *platform, const gchar *from, const gchar *to)
{
  const gchar *version = target && target->version ? target->version : "";
  const gchar *app_channel = target && target->channel ? target->channel : "develop";
  const gchar *app_platform = target && target->platform ? target->platform : "";
  return (!*channel || g_str_equal (channel, app_channel)) &&
         (!*platform || g_str_equal (platform, app_platform)) &&
         (!*from || !version_less_than (version, from)) &&
         (!*to || !version_less_than (to, version));
}

GPtrArray *
mesh_notification_parse (GBytes *bytes, const MeshNotificationOptions *target, GError **error)
{
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, error);
  if (!node)
    return NULL;
  JsonArray *feed = mesh_json_require_array (node, "Notification feed", error);
  if (!feed)
    return NULL;

  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < json_array_get_length (feed); ++i)
    {
      JsonObject *record = mesh_json_require_object (json_array_get_element (feed, i), "Notification", error);
      if (!record)
        return NULL;
      gint64 id;
      if (!mesh_json_require_integer (json_object_get_member (record, "id"), "id", G_MININT, G_MAXINT, &id, error))
        return NULL;
      const gchar *message = mesh_json_require_string (json_object_get_member (record, "message"), "message", error);
      if (!message)
        return NULL;
      const gchar *fields[] = { "channel", "platform", "from", "to", "type" };
      const gchar *values[G_N_ELEMENTS (fields)];
      for (guint j = 0; j < G_N_ELEMENTS (fields); ++j)
        {
          values[j] = optional_string (record, fields[j], error);
          if (!values[j])
            return NULL;
        }
      if (!applies (target, values[0], values[1], values[2], values[3]))
        continue;

      const gchar *type = values[4];
      MeshNotificationSeverity severity = MESH_NOTIFICATION_CRITICAL;
      if (g_str_equal (type, "warning"))
        severity = MESH_NOTIFICATION_WARNING;
      else if (g_str_equal (type, "information"))
        severity = MESH_NOTIFICATION_INFORMATION;
      else if (*type && !g_str_equal (type, "critical"))
        continue;

      MeshNotificationEntry *entry = g_object_new (MESH_TYPE_NOTIFICATION_ENTRY, NULL);
      entry->id = id;
      entry->message = g_strdup (message);
      entry->severity = severity;
      g_ptr_array_add (entries, entry);
    }
  return g_steal_pointer (&entries);
}

struct _MeshNotificationChecker
{
  GObject parent_instance;
  SoupSession *session;
  MeshHttpCache *cache;
  GListStore *entries;
  MeshNotificationOptions options;
  gboolean loading;
};

enum
{
  FINISHED,
  FAILED,
  N_SIGNALS
};
static guint signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE (MeshNotificationChecker, mesh_notification_checker, G_TYPE_OBJECT)

static void
checker_finalize (GObject *object)
{
  MeshNotificationChecker *checker = MESH_NOTIFICATION_CHECKER (object);
  g_clear_object (&checker->session);
  g_clear_object (&checker->cache);
  g_clear_object (&checker->entries);
  g_free ((gchar *) checker->options.uri);
  g_free ((gchar *) checker->options.channel);
  g_free ((gchar *) checker->options.platform);
  g_free ((gchar *) checker->options.version);
  G_OBJECT_CLASS (mesh_notification_checker_parent_class)->finalize (object);
}

static void
mesh_notification_checker_class_init (MeshNotificationCheckerClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = checker_finalize;
  GType type = G_TYPE_FROM_CLASS (klass);
  signals[FINISHED] = g_signal_new ("notification-check-finished", type, G_SIGNAL_RUN_LAST,
                                    0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[FAILED] = g_signal_new ("notification-check-failed", type, G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
mesh_notification_checker_init (MeshNotificationChecker *checker)
{
  checker->entries = g_list_store_new (MESH_TYPE_NOTIFICATION_ENTRY);
}

MeshNotificationChecker *
mesh_notification_checker_new (SoupSession *session, MeshHttpCache *cache, const MeshNotificationOptions *options)
{
  MeshNotificationChecker *checker = g_object_new (MESH_TYPE_NOTIFICATION_CHECKER, NULL);
  checker->session = session ? g_object_ref (session) : NULL;
  checker->cache = cache ? g_object_ref (cache) : NULL;
  checker->options.uri = g_strdup (options && options->uri ? options->uri : mesh_build_config.notification_url);
  checker->options.channel = g_strdup (options ? options->channel : NULL);
  checker->options.platform = g_strdup (options && options->platform ? options->platform : mesh_build_config.build_platform);
  checker->options.version = g_strdup (options && options->version ? options->version : mesh_build_config.full_version);
  return checker;
}

GListModel *
mesh_notification_checker_entries (MeshNotificationChecker *checker)
{
  return G_LIST_MODEL (checker->entries);
}

gboolean
mesh_notification_checker_loading (MeshNotificationChecker *checker)
{
  return checker->loading;
}

#ifdef MESH_NOTIFICATION_HTTP
typedef struct
{
  MeshCacheEntry *cache_entry;
  const MeshNotificationOptions *target;
  GPtrArray *parsed;
} Check;

static void
check_free (gpointer data)
{
  Check *check = data;
  g_clear_pointer (&check->cache_entry, mesh_cache_entry_unref);
  g_clear_pointer (&check->parsed, g_ptr_array_unref);
  g_free (check);
}

static gboolean
validate_feed (GBytes *bytes, gpointer data, GError **error)
{
  Check *check = data;
  g_clear_pointer (&check->parsed, g_ptr_array_unref);
  check->parsed = mesh_notification_parse (bytes, check->target, error);
  return check->parsed != NULL;
}

static GPtrArray *
read_cached_feed (Check *check, GCancellable *cancellable, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (mesh_cache_entry_path (check->cache_entry));
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, MAX_FEED_SIZE, cancellable, error);
  return bytes ? mesh_notification_parse (bytes, check->target, error) : NULL;
}

static gchar *
cache_resource (const gchar *uri)
{
  if (g_str_equal (uri, mesh_build_config.notification_url))
    return g_strdup ("notifications.json");
  g_autofree gchar *digest = g_compute_checksum_for_string (G_CHECKSUM_SHA256, uri, -1);
  return g_strdup_printf ("notifications-%s.json", digest);
}

static void
checked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  MeshNotificationChecker *checker = g_task_get_source_object (task);
  Check *check = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  checker->loading = FALSE;
  if (g_task_return_error_if_cancelled (task))
    return;

  g_autoptr (GPtrArray) entries = NULL;
  if (response)
    {
      if (response->used_local_file && check->cache_entry)
        entries = read_cached_feed (check, g_task_get_cancellable (task), &error);
      else if (check->parsed)
        entries = g_steal_pointer (&check->parsed);
      else if (response->body)
        entries = mesh_notification_parse (response->body, check->target, &error);
    }
  if (g_task_return_error_if_cancelled (task))
    return;
  if (!entries)
    {
      if (!error)
        g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Empty notification response");
      g_signal_emit (checker, signals[FAILED], 0, error->message);
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }

  g_task_set_check_cancellable (task, FALSE);
  GListModel *model = mesh_notification_checker_entries (checker);
  g_list_store_splice (checker->entries, 0, g_list_model_get_n_items (model), entries->pdata, entries->len);
  g_signal_emit (checker, signals[FINISHED], 0);
  g_task_return_boolean (task, TRUE);
}
#endif

void
mesh_notification_checker_check_async (MeshNotificationChecker *checker, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (checker, cancellable, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
#ifdef MESH_NOTIFICATION_HTTP
  if (!checker->session)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "No notification HTTP session is configured");
      return;
    }
  if (checker->loading)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_PENDING, "Notification check is already running");
      return;
    }
  g_autoptr (GUri) uri = g_uri_parse (checker->options.uri, G_URI_FLAGS_NONE, NULL);
  const gchar *scheme = uri ? g_uri_get_scheme (uri) : NULL;
  if (!scheme || (!g_str_equal (scheme, "https") && !g_str_equal (scheme, "http") && !g_str_equal (scheme, "file")))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid notification feed URL");
      return;
    }

  Check *check = g_new0 (Check, 1);
  check->target = &checker->options;
  g_autofree gchar *resource = cache_resource (checker->options.uri);
  if (checker->cache && mesh_http_cache_base_path (checker->cache, "root"))
    check->cache_entry = mesh_http_cache_resolve (checker->cache, "root", resource, NULL);
  MeshDownloadFlags flags = MESH_DOWNLOAD_DEFAULT;
  if (check->cache_entry)
    {
      g_autoptr (GPtrArray) cached = read_cached_feed (check, cancellable, NULL);
      if (!cached)
        flags |= MESH_DOWNLOAD_IGNORE_CACHE;
      mesh_cache_entry_set_stale (check->cache_entry, TRUE);
    }

  g_task_set_task_data (task, check, check_free);
  const MeshDownloadOptions options = {
    .uri = checker->options.uri,
    .flags = flags,
    .cache = check->cache_entry ? checker->cache : NULL,
    .entry = check->cache_entry,
    .validation = { .has_maximum_size = TRUE, .maximum_size = MAX_FEED_SIZE },
    .validate_body = validate_feed,
    .validation_data = check,
  };
  checker->loading = TRUE;
  g_autoptr (MeshNetAction) action = mesh_download_new (checker->session, &options);
  mesh_net_action_run_async (action, cancellable, NULL, NULL, checked, g_object_ref (task));
#else
  g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Notification checks require HTTP support");
#endif
}

gboolean
mesh_notification_checker_check_finish (MeshNotificationChecker *checker, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, checker), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}

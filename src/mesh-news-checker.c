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

#include "mesh-news-checker.h"
#include "mesh-config.h"
#include "mesh-download.h"
#include "mesh-net-job.h"
#include "mesh-i18n.h"

struct _MeshNewsChecker
{
  GObject parent;
  SoupSession *session;
  GListStore *items;
  gchar *uri;
  gchar *error;
  gboolean loading;
};

enum
{
  LOADED,
  FAILED,
  N_SIGNALS
};
static guint signals[N_SIGNALS];
G_DEFINE_TYPE (MeshNewsChecker, mesh_news_checker, G_TYPE_OBJECT)
static void
finalize (GObject *object)
{
  MeshNewsChecker *news = MESH_NEWS_CHECKER (object);
  g_object_unref (news->session);
  g_object_unref (news->items);
  g_free (news->uri);
  g_free (news->error);
  G_OBJECT_CLASS (mesh_news_checker_parent_class)->finalize (object);
}
static void
mesh_news_checker_class_init (MeshNewsCheckerClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  signals[LOADED] = g_signal_new ("news-loaded", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[FAILED] = g_signal_new ("news-loading-failed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}
static void
mesh_news_checker_init (MeshNewsChecker *news)
{
  news->items = g_list_store_new (MESH_TYPE_NEWS_ENTRY);
}

MeshNewsChecker *
mesh_news_checker_new (SoupSession *session, const gchar *uri)
{
  MeshNewsChecker *news = g_object_new (MESH_TYPE_NEWS_CHECKER, NULL);
  news->session = g_object_ref (session);
  news->uri = g_strdup (uri ? uri : mesh_build_config.news_rss_url);
  return news;
}
GListModel *
mesh_news_checker_items (MeshNewsChecker *news)
{
  return G_LIST_MODEL (news->items);
}
gboolean
mesh_news_checker_loading (MeshNewsChecker *news)
{
  return news->loading;
}
const gchar *
mesh_news_checker_error (MeshNewsChecker *news)
{
  return news->error;
}

static void
downloaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  MeshNewsChecker *news = g_task_get_source_object (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) results = mesh_net_job_run_finish (result, NULL, &error);
  GBytes *body = results ? ((MeshNetResponse *) results->pdata[0])->body : NULL;
  g_autoptr (GPtrArray) entries = body ? mesh_news_parse_feed (body, &error) : NULL;
  news->loading = FALSE;
  if (g_task_return_error_if_cancelled (task))
    return;
  g_clear_pointer (&news->error, g_free);
  if (entries)
    {
      g_list_store_splice (news->items, 0, g_list_model_get_n_items (G_LIST_MODEL (news->items)), entries->pdata, entries->len);
      g_signal_emit (news, signals[LOADED], 0);
      g_task_return_boolean (task, TRUE);
    }
  else
    {
      if (!error)
        error = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Empty news response");
      news->error = mesh_format (C_ ("NewsChecker|", "Failed to load news RSS feed:\n%1"), (const gchar *const[]){ error->message, NULL });
      g_signal_emit (news, signals[FAILED], 0, news->error);
      g_task_return_error (task, g_steal_pointer (&error));
    }
}

void
mesh_news_checker_reload_async (MeshNewsChecker *news, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (news, cancel, callback, data);
  g_task_set_source_tag (task, mesh_news_checker_reload_async);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (news->loading)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_PENDING, "News feed is already loading");
      return;
    }
  news->loading = TRUE;
  const MeshDownloadOptions options = { .uri = news->uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = 4 * 1024 * 1024 } };
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (actions, mesh_download_new (news->session, &options));
  mesh_net_job_run_async ("News feed", actions, cancel, NULL, NULL, downloaded, g_object_ref (task));
}
gboolean
mesh_news_checker_reload_finish (MeshNewsChecker *news, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, news), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}

#pragma once
#include "mesh-news-entry.h"

typedef struct _SoupSession SoupSession;

#define MESH_TYPE_NEWS_CHECKER (mesh_news_checker_get_type ())
G_DECLARE_FINAL_TYPE (MeshNewsChecker, mesh_news_checker, MESH, NEWS_CHECKER, GObject)

MeshNewsChecker *mesh_news_checker_new (SoupSession *session, const gchar *feed_uri);
GListModel *mesh_news_checker_items (MeshNewsChecker *news);
gboolean mesh_news_checker_loading (MeshNewsChecker *news);
const gchar *mesh_news_checker_error (MeshNewsChecker *news);
/* Signals: news-loaded (), news-loading-failed (message). The previous feed survives failure. */
void mesh_news_checker_reload_async (MeshNewsChecker *news, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_news_checker_reload_finish (MeshNewsChecker *news, GAsyncResult *result, GError **error);

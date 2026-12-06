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

#include "mesh-content-provider-model.h"

#include "mesh-flame-api.h"
#include "mesh-flame-content-model.h"
#include "mesh-flame-pack-index.h"
#include "mesh-icon-utils.h"
#include "mesh-modrinth-api.h"
#include "mesh-modrinth-content-model.h"

#ifdef MESH_MODPLATFORM_HTTP
#include "mesh-download.h"
#endif

struct _MeshContentProject
{
  GObject parent_instance;
  MeshContentProjectInfo info;
  gchar *normalized;
  GPtrArray *versions;
  gchar *body;
  GdkTexture *icon;
  gboolean installed;
  gboolean selected;
  gboolean versions_loading;
  gboolean body_loading;
  gboolean icon_loading;
};
G_DEFINE_FINAL_TYPE (MeshContentProject, mesh_content_project, G_TYPE_OBJECT)
static guint icon_changed;

static void
mesh_content_project_finalize (GObject *object)
{
  MeshContentProject *self = MESH_CONTENT_PROJECT (object);
  g_free ((gchar *) self->info.id);
  g_free ((gchar *) self->info.name);
  g_free ((gchar *) self->info.slug);
  g_free ((gchar *) self->info.description);
  g_free ((gchar *) self->info.authors);
  g_free ((gchar *) self->info.website);
  g_free ((gchar *) self->info.icon);
  g_free (self->normalized);
  g_free (self->body);
  g_clear_pointer (&self->versions, g_ptr_array_unref);
  g_clear_object (&self->icon);
  G_OBJECT_CLASS (mesh_content_project_parent_class)->finalize (object);
}

static void
mesh_content_project_class_init (MeshContentProjectClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_content_project_finalize;
  icon_changed = g_signal_new ("icon-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                               NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_content_project_init (MeshContentProject *self)
{
  (void) self;
}

MeshContentProject *
mesh_content_project_new (const MeshContentProjectInfo *info)
{
  MeshContentProject *self = g_object_new (MESH_TYPE_CONTENT_PROJECT, NULL);
  self->info = (MeshContentProjectInfo){
    g_strdup (info->id), g_strdup (info->name), g_strdup (info->slug),
    g_strdup (info->description), g_strdup (info->authors), g_strdup (info->website), g_strdup (info->icon)
  };
  self->normalized = mesh_mod_normalize_name (info->name);
  return self;
}

const MeshContentProjectInfo *
mesh_content_project_info (MeshContentProject *self)
{
  return &self->info;
}

gboolean
mesh_content_project_installed (MeshContentProject *self)
{
  return self->installed;
}

gboolean
mesh_content_project_selected (MeshContentProject *self)
{
  return self->selected;
}

const GPtrArray *
mesh_content_project_versions (MeshContentProject *self)
{
  return self->versions;
}

const gchar *
mesh_content_project_body (MeshContentProject *self)
{
  return self->body;
}

GdkTexture *
mesh_content_project_icon (MeshContentProject *self)
{
  return self->icon;
}

#ifdef MESH_MODPLATFORM_HTTP
static void
icon_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  GWeakRef *target = data;
  g_autoptr (MeshContentProject) row = g_weak_ref_get (target);
  g_weak_ref_clear (target);
  g_free (target);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  if (!row)
    return;
  row->icon_loading = FALSE;
  if (response)
    row->icon = mesh_icon_texture_from_bytes (response->body, &error);
  if (row->icon)
    g_signal_emit (row, icon_changed, 0);
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    g_debug ("Could not load icon for %s: %s", row->info.id, error->message);
}
#endif

void
mesh_content_project_load_icon (MeshContentProject *row, SoupSession *session, GCancellable *cancel)
{
#ifdef MESH_MODPLATFORM_HTTP
  if (!session || row->icon || row->icon_loading || !row->info.icon)
    return;
  g_autoptr (GUri) uri = g_uri_parse (row->info.icon, G_URI_FLAGS_PARSE_RELAXED, NULL);
  if (!uri || g_strcmp0 (g_uri_get_scheme (uri), "https") || !g_uri_get_host (uri) || g_uri_get_userinfo (uri))
    return;
  const MeshDownloadOptions options = {
    .uri = row->info.icon,
    .flags = MESH_DOWNLOAD_NO_MIRRORS,
    .validation = { .has_maximum_size = TRUE, .maximum_size = 8 * 1024 * 1024 },
  };
  g_autoptr (MeshNetAction) action = mesh_download_new (session, &options);
  GWeakRef *target = g_new0 (GWeakRef, 1);
  g_weak_ref_init (target, row);
  row->icon_loading = TRUE;
  mesh_net_action_run_async (action, cancel, NULL, NULL, icon_finished, target);
#else
  (void) row;
  (void) session;
  (void) cancel;
#endif
}

void
mesh_content_category_free (MeshContentCategory *category)
{
  g_free (category->id);
  g_free (category->name);
  g_free (category);
}

const gchar *
mesh_content_provider_id (MeshContentProvider provider)
{
  return provider == MESH_CONTENT_CURSEFORGE ? "curseforge" : "modrinth";
}

const gchar *
mesh_content_provider_name (MeshContentProvider provider)
{
  return provider == MESH_CONTENT_CURSEFORGE ? "CurseForge" : "Modrinth";
}

const MeshContentSort *
mesh_content_provider_sorts (MeshContentProvider provider, gsize *length)
{
  return provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_sorts (length) : mesh_modrinth_sorts (length);
}

gboolean
mesh_content_provider_has_extended_filters (MeshContentProvider provider)
{
  return provider == MESH_CONTENT_MODRINTH;
}

MeshDownloadItem *
mesh_content_version_download (MeshContentProvider provider, JsonObject *version, const MeshContentProjectInfo *project)
{
  return provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_parse_version (version, project) : mesh_modrinth_parse_version (version, project);
}

struct _MeshContentProviderModel
{
  GObject parent_instance;
  SoupSession *session;
  MeshContentProvider provider;
  MeshContentType type;
  GListStore *view;
  GPtrArray *rows;
  GPtrArray *categories;
  GHashTable *ids;
  GHashTable *selected;
  MeshModMetadataIndex *installed;
  GCancellable *search_cancel;
  MeshContentSearch query;
  gchar *project;
  gboolean hide;
  gboolean packs;
  gboolean has_more;
  gboolean loading;
  gboolean loading_categories;
};

G_DEFINE_FINAL_TYPE (MeshContentProviderModel, mesh_content_provider_model, G_TYPE_OBJECT)

enum
{
  CHANGED,
  FAILED,
  N_SIGNALS
};
static guint signals[N_SIGNALS];

static void
clear_query (MeshContentProviderModel *self)
{
  g_free ((gchar *) self->query.term);
  g_strfreev ((gchar **) self->query.filters.game_versions);
  g_strfreev ((gchar **) self->query.filters.loaders);
  g_strfreev ((gchar **) self->query.filters.category_ids);
  self->query = (MeshContentSearch){ 0 };
  g_clear_pointer (&self->project, g_free);
}

static void
mesh_content_provider_model_finalize (GObject *object)
{
  MeshContentProviderModel *self = MESH_CONTENT_PROVIDER_MODEL (object);
  if (self->search_cancel)
    g_cancellable_cancel (self->search_cancel);
  g_clear_object (&self->search_cancel);
  g_clear_object (&self->view);
  g_clear_object (&self->installed);
  g_clear_object (&self->session);
  g_ptr_array_unref (self->rows);
  g_clear_pointer (&self->categories, g_ptr_array_unref);
  g_hash_table_unref (self->ids);
  g_hash_table_unref (self->selected);
  clear_query (self);
  G_OBJECT_CLASS (mesh_content_provider_model_parent_class)->finalize (object);
}

static void
mesh_content_provider_model_class_init (MeshContentProviderModelClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_content_provider_model_finalize;
  signals[CHANGED] = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[FAILED] = g_signal_new ("request-failed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_ERROR);
}

static void
mesh_content_provider_model_init (MeshContentProviderModel *self)
{
  self->rows = g_ptr_array_new_with_free_func (g_object_unref);
  self->view = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
  self->ids = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  self->selected = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
}

MeshContentProviderModel *
mesh_content_provider_model_new (SoupSession *session, MeshContentProvider provider, MeshContentType type)
{
  MeshContentProviderModel *self = g_object_new (MESH_TYPE_CONTENT_PROVIDER_MODEL, NULL);
  self->session = session ? g_object_ref (session) : NULL;
  self->provider = provider;
  self->type = type;
  return self;
}

MeshContentProviderModel *
mesh_content_provider_model_new_packs (SoupSession *session, MeshContentProvider provider)
{
  MeshContentProviderModel *model = mesh_content_provider_model_new (session, provider, MESH_CONTENT_MOD);
  model->packs = TRUE;
  return model;
}

GListModel *
mesh_content_provider_model_items (MeshContentProviderModel *self)
{
  return G_LIST_MODEL (self->view);
}

static void
publish (MeshContentProviderModel *self)
{
  g_autoptr (GPtrArray) visible = g_ptr_array_new ();
  for (guint i = 0; i < self->rows->len; ++i)
    {
      MeshContentProject *project = self->rows->pdata[i];
      g_autoptr (MeshModOrigin) origin = self->installed ? mesh_mod_metadata_index_find_project (self->installed, mesh_content_provider_id (self->provider), project->info.id) : NULL;
      if (!origin && self->installed && *project->normalized)
        origin = mesh_mod_metadata_index_find_name (self->installed, project->normalized);
      project->installed = origin != NULL;
      project->selected = g_hash_table_contains (self->selected, project->normalized);
      if (!self->hide || !project->installed)
        g_ptr_array_add (visible, project);
    }
  guint existing = g_list_model_get_n_items (G_LIST_MODEL (self->view));
  guint common = 0;
  while (common < existing && common < visible->len)
    {
      g_autoptr (MeshContentProject) project = g_list_model_get_item (G_LIST_MODEL (self->view), common);
      if (project != visible->pdata[common])
        break;
      ++common;
    }
  if (common != existing || common != visible->len)
    {
      gpointer *additions = common < visible->len ? visible->pdata + common : NULL;
      g_list_store_splice (self->view, common, existing - common, additions, visible->len - common);
    }
  g_signal_emit (self, signals[CHANGED], 0);
}

void
mesh_content_provider_model_set_installed (MeshContentProviderModel *self, MeshModMetadataIndex *index, gboolean hide)
{
  g_set_object (&self->installed, index);
  self->hide = hide;
  publish (self);
}

void
mesh_content_provider_model_set_selected (MeshContentProviderModel *self, const gchar *const *names)
{
  g_hash_table_remove_all (self->selected);
  for (guint i = 0; names && names[i]; ++i)
    g_hash_table_add (self->selected, mesh_mod_normalize_name (names[i]));
  publish (self);
}

gboolean
mesh_content_provider_model_has_more (MeshContentProviderModel *self)
{
  return self->has_more && !self->loading;
}

gboolean
mesh_content_provider_model_loading (MeshContentProviderModel *self)
{
  return self->loading;
}

const GPtrArray *
mesh_content_provider_model_categories (MeshContentProviderModel *self)
{
  return self->categories;
}

#ifdef MESH_MODPLATFORM_HTTP
typedef enum
{
  SEARCH,
  SINGLE,
  VERSIONS,
  BODY,
  CATEGORIES
} RequestKind;
typedef struct
{
  RequestKind kind;
  GWeakRef model;
  MeshContentProject *row;
  GCancellable *cancel;
} Request;

static void
request_free (Request *request)
{
  g_weak_ref_clear (&request->model);
  g_clear_object (&request->row);
  g_clear_object (&request->cancel);
  g_free (request);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (Request, request_free)

static JsonNode *
member (JsonNode *node, const gchar *key)
{
  return node && JSON_NODE_HOLDS_OBJECT (node) ? json_object_get_member (json_node_get_object (node), key) : NULL;
}

static void
append_project (MeshContentProviderModel *self, JsonNode *node)
{
  JsonObject *object = mesh_json_require_object (node, "project", NULL);
  if (!object)
    return;
  g_autoptr (MeshContentProject) row = self->provider == MESH_CONTENT_CURSEFORGE ? (self->packs ? mesh_flame_index_pack (object) : mesh_curseforge_parse_project (object)) : mesh_modrinth_parse_project (object);
  if (row && g_hash_table_add (self->ids, g_strdup (row->info.id)))
    g_ptr_array_add (self->rows, g_steal_pointer (&row));
}

static gboolean
apply_rows (MeshContentProviderModel *self, JsonNode *root, RequestKind kind, GError **error)
{
  const gboolean flame = self->provider == MESH_CONTENT_CURSEFORGE;
  JsonNode *records = member (root, flame ? "data" : "hits");
  if (kind == SINGLE)
    {
      append_project (self, flame && records ? records : root);
      self->has_more = FALSE;
      return TRUE;
    }
  JsonArray *entries = mesh_json_require_array (records ? records : root, "provider search results", error);
  if (!entries)
    return FALSE;
  for (guint i = 0; i < json_array_get_length (entries); ++i)
    append_project (self, json_array_get_element (entries, i));
  JsonObject *page = flame ? mesh_json_require_object (member (root, "pagination"), "pagination", NULL) : mesh_json_require_object (root, "search response", NULL);
  const gint64 total = page ? json_object_get_int_member_with_default (page, flame ? "totalCount" : "total_hits", -1) : -1;
  const guint page_size = flame ? MESH_CURSEFORGE_PAGE_SIZE : MESH_MODRINTH_PAGE_SIZE;
  const guint count = json_array_get_length (entries);
  self->query.offset += count;
  self->has_more = count > 0 && (total >= 0 ? self->query.offset < (guint64) total : count >= page_size);
  return TRUE;
}

static gboolean
apply_categories (MeshContentProviderModel *self, JsonNode *root, GError **error)
{
  const gboolean flame = self->provider == MESH_CONTENT_CURSEFORGE;
  JsonArray *array = mesh_json_require_array (flame ? member (root, "data") : root, "provider categories", error);
  if (!array)
    return FALSE;
  self->categories = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_content_category_free);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *object = mesh_json_require_object (json_array_get_element (array, i), "category", NULL);
      if (!object)
        continue;
      const gchar *name = json_object_get_string_member_with_default (object, "name", NULL);
      if (!name || (!flame && g_strcmp0 (json_object_get_string_member_with_default (object, "project_type", NULL), mesh_content_type_id (self->type)) != 0))
        continue;
      MeshContentCategory *category = g_new0 (MeshContentCategory, 1);
      category->name = g_strdup (name);
      category->id = flame ? g_strdup_printf ("%" G_GINT64_FORMAT, json_object_get_int_member_with_default (object, "id", 0)) : g_strdup (name);
      g_ptr_array_add (self->categories, category);
    }
  return TRUE;
}

static gboolean
apply_row (MeshContentProviderModel *self, MeshContentProject *row, JsonNode *root, RequestKind kind, GError **error)
{
  const gboolean flame = self->provider == MESH_CONTENT_CURSEFORGE;
  if (kind == BODY)
    {
      const gchar *body = mesh_json_require_string (member (root, flame ? "data" : "body"), "project description", NULL);
      row->body = flame ? g_strdup (body ? body : "") : mesh_modrinth_render_description (body);
      return TRUE;
    }
  JsonNode *data = flame ? member (root, "data") : NULL;
  JsonArray *versions = mesh_json_require_array (data ? data : root, "provider versions", error);
  if (!versions)
    return FALSE;
  row->versions = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
  for (guint i = 0; i < json_array_get_length (versions); ++i)
    {
      JsonObject *object = mesh_json_require_object (json_array_get_element (versions, i), "version", NULL);
      MeshDownloadItem *item = object ? mesh_content_version_download (self->provider, object, &row->info) : NULL;
      if (item)
        g_ptr_array_add (row->versions, item);
    }
  return TRUE;
}

static void
finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (Request) request = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  g_autoptr (MeshContentProviderModel) self = g_weak_ref_get (&request->model);
  if (!self || (request->cancel && request->cancel != self->search_cancel))
    return;
  const RequestKind kind = request->kind;
  if (kind <= SINGLE)
    self->loading = FALSE;
  else if (kind == CATEGORIES)
    self->loading_categories = FALSE;
  else if (kind == VERSIONS)
    request->row->versions_loading = FALSE;
  else if (kind == BODY)
    request->row->body_loading = FALSE;
  if (response)
    {
      g_autoptr (JsonNode) root = mesh_json_parse (response->body, TRUE, &error);
      if (root && kind <= SINGLE)
        apply_rows (self, root, kind, &error);
      else if (root && kind == CATEGORIES)
        apply_categories (self, root, &error);
      else if (root)
        apply_row (self, request->row, root, kind, &error);
    }
  if (kind == VERSIONS && !request->row->versions)
    request->row->versions = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
  if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    g_signal_emit (self, signals[FAILED], 0, error);
  if (kind <= SINGLE)
    publish (self);
  else
    g_signal_emit (self, signals[CHANGED], 0);
}

static void
start (MeshContentProviderModel *self, RequestKind kind, MeshContentProject *row, const gchar *uri)
{
  Request *request = g_new0 (Request, 1);
  g_weak_ref_init (&request->model, self);
  request->kind = kind;
  request->row = row ? g_object_ref (row) : NULL;
  request->cancel = kind == CATEGORIES ? NULL : g_object_ref (self->search_cancel);
  const MeshDownloadOptions options = {
    .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = 32 * 1024 * 1024 }
  };
  g_autoptr (MeshNetAction) action = self->provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_get (self->session, uri) : mesh_download_new (self->session, &options);
  mesh_net_action_run_async (action, request->cancel, NULL, NULL, finished, request);
}
#endif

static void
reset (MeshContentProviderModel *self)
{
  if (self->search_cancel)
    g_cancellable_cancel (self->search_cancel);
  g_clear_object (&self->search_cancel);
  self->search_cancel = g_cancellable_new ();
  self->loading = FALSE;
  self->has_more = TRUE;
  g_hash_table_remove_all (self->ids);
  g_ptr_array_set_size (self->rows, 0);
  publish (self);
}

void
mesh_content_provider_model_search (MeshContentProviderModel *self, const MeshContentSearch *query)
{
  clear_query (self);
  self->query = *query;
  self->query.type = self->type;
  self->query.term = g_strdup (query->term);
  self->query.filters.game_versions = (const gchar *const *) g_strdupv ((gchar **) query->filters.game_versions);
  self->query.filters.loaders = (const gchar *const *) g_strdupv ((gchar **) query->filters.loaders);
  self->query.filters.category_ids = (const gchar *const *) g_strdupv ((gchar **) query->filters.category_ids);
  reset (self);
  mesh_content_provider_model_fetch_more (self);
}

void
mesh_content_provider_model_fetch_more (MeshContentProviderModel *self)
{
#ifdef MESH_MODPLATFORM_HTTP
  if (!self->session || !mesh_content_provider_model_has_more (self))
    return;
  const gboolean flame = self->provider == MESH_CONTENT_CURSEFORGE;
  g_autofree gchar *uri = NULL;
  if (self->project)
    uri = flame ? mesh_curseforge_project_uri (self->project) : mesh_modrinth_project_uri (self->project);
  else if (self->packs)
    uri = flame ? mesh_curseforge_modpack_search_uri (self->query.term, self->query.sort, self->query.offset) : mesh_modrinth_modpack_search_uri (self->query.term, self->query.sort, self->query.offset);
  else
    uri = flame ? mesh_curseforge_search_uri (&self->query) : mesh_modrinth_search_uri (&self->query);
  self->loading = TRUE;
  start (self, self->project ? SINGLE : SEARCH, NULL, uri);
  g_signal_emit (self, signals[CHANGED], 0);
#else
  (void) self;
#endif
}

void
mesh_content_provider_model_search_project_filtered (MeshContentProviderModel *self, const gchar *id, const MeshContentFilters *filters)
{
  clear_query (self);
  self->query.type = self->type;
  if (filters)
    {
      self->query.filters.game_versions = (const gchar *const *) g_strdupv ((gchar **) filters->game_versions);
      self->query.filters.loaders = (const gchar *const *) g_strdupv ((gchar **) filters->loaders);
    }
  self->project = g_strdup (id);
  reset (self);
  if (id && *id)
    mesh_content_provider_model_fetch_more (self);
}

void
mesh_content_provider_model_search_project (MeshContentProviderModel *self, const gchar *id)
{
  mesh_content_provider_model_search_project_filtered (self, id, NULL);
}

void
mesh_content_provider_model_load_icon (MeshContentProviderModel *self, MeshContentProject *row)
{
  if (self->search_cancel)
    mesh_content_project_load_icon (row, self->session, self->search_cancel);
}

void
mesh_content_provider_model_load_entry (MeshContentProviderModel *self, MeshContentProject *row)
{
#ifdef MESH_MODPLATFORM_HTTP
  if (!self->session || !self->search_cancel || !g_hash_table_contains (self->ids, row->info.id))
    return;
  const gboolean flame = self->provider == MESH_CONTENT_CURSEFORGE;
  if (!row->versions && !row->versions_loading)
    {
      const MeshContentVersions query = { self->type, row->info.id, self->query.filters.game_versions, self->query.filters.loaders };
      g_autofree gchar *uri = flame ? mesh_curseforge_versions_uri (&query) : mesh_modrinth_versions_uri (&query);
      row->versions_loading = TRUE;
      start (self, VERSIONS, row, uri);
    }
  if (!row->body && !row->body_loading)
    {
      g_autofree gchar *uri = flame ? mesh_curseforge_description_uri (row->info.id) : mesh_modrinth_project_uri (row->info.id);
      row->body_loading = TRUE;
      start (self, BODY, row, uri);
    }
  mesh_content_provider_model_load_icon (self, row);
#else
  (void) self;
  (void) row;
#endif
}

void
mesh_content_provider_model_load_categories (MeshContentProviderModel *self)
{
#ifdef MESH_MODPLATFORM_HTTP
  if (!self->session || self->loading_categories || self->categories)
    return;
  g_autofree gchar *flame = self->provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_categories_uri (self->type) : NULL;
  self->loading_categories = TRUE;
  start (self, CATEGORIES, NULL, flame ? flame : mesh_modrinth_categories_uri ());
#else
  (void) self;
#endif
}

#pragma once

#include "POTranslator.h"
#include "net/HttpMetaCache.h"
#include "settings/SettingsObject.h"

typedef struct _SoupSession SoupSession;

#define MESH_DEFAULT_LANGUAGE "en_US"
#define MESH_TRANSLATION_INDEX "index_v3.json"

#define MESH_TYPE_LANGUAGE (mesh_language_get_type())
G_DECLARE_FINAL_TYPE(MeshLanguage, mesh_language, MESH, LANGUAGE, GObject)
#define MESH_TYPE_TRANSLATIONS_MODEL (mesh_translations_model_get_type())
G_DECLARE_FINAL_TYPE(MeshTranslationsModel, mesh_translations_model, MESH, TRANSLATIONS_MODEL, GObject)

const gchar *mesh_language_key(MeshLanguage *language);
const gchar *mesh_language_name(MeshLanguage *language);
gdouble mesh_language_completeness(MeshLanguage *language);
gchar *mesh_language_tooltip(MeshLanguage *language);
gboolean mesh_language_available(MeshLanguage *language);

/* Signals: language-changed (locale key), including catalog updates for that locale. */
MeshTranslationsModel *mesh_translations_model_new(const gchar *directory, const gchar *bundled_directory,
                                                    MeshSettings *settings, GError **error);
GListModel *mesh_translations_items(MeshTranslationsModel *model);
MeshLanguage *mesh_translations_find(MeshTranslationsModel *model, const gchar *key);
const gchar *mesh_translations_selected(MeshTranslationsModel *model);
gint mesh_translations_selected_index(MeshTranslationsModel *model);
gboolean mesh_translations_select(MeshTranslationsModel *model, const gchar *key, GError **error);
gboolean mesh_translations_reload(MeshTranslationsModel *model, GError **error);

/* A NULL key refreshes the index and then refreshes the selected language when needed. */
void mesh_translations_update_async(MeshTranslationsModel *model, SoupSession *session,
                                     MeshHttpCache *cache, const gchar *base_uri, const gchar *key,
                                     GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_translations_update_finish(MeshTranslationsModel *model, GAsyncResult *result, GError **error);

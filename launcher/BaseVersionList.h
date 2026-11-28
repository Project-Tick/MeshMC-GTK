#pragma once

#include <gio/gio.h>
#include "BaseVersion.h"

G_BEGIN_DECLS

#define MESH_TYPE_VERSION_LIST (mesh_version_list_get_type())
G_DECLARE_DERIVABLE_TYPE(MeshVersionList, mesh_version_list, MESH, VERSION_LIST, GObject)

struct _MeshVersionListClass
{
    GObjectClass parent_class;
    void (*load_async)(MeshVersionList *list, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
    gboolean (*load_finish)(MeshVersionList *list, GAsyncResult *result, GError **error);
    MeshBaseVersion *(*get_recommended)(MeshVersionList *list);
    void (*sort)(MeshVersionList *list);
};

void mesh_version_list_load_async(MeshVersionList *list, GCancellable *cancellable,
                                  GAsyncReadyCallback callback, gpointer data);
gboolean mesh_version_list_load_finish(MeshVersionList *list, GAsyncResult *result, GError **error);
gboolean mesh_version_list_is_loaded(MeshVersionList *list);
/* The list model is borrowed. Lookup and recommendation return a new reference. */
GListModel *mesh_version_list_model(MeshVersionList *list);
MeshBaseVersion *mesh_version_list_find(MeshVersionList *list, const gchar *descriptor);
MeshBaseVersion *mesh_version_list_get_recommended(MeshVersionList *list);
void mesh_version_list_replace(MeshVersionList *list, GPtrArray *versions);
void mesh_version_list_sort(MeshVersionList *list);

G_END_DECLS

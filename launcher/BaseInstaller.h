#pragma once

#include "BaseVersion.h"
#include <gio/gio.h>

G_BEGIN_DECLS

#define MESH_TYPE_INSTALLER (mesh_installer_get_type())
G_DECLARE_DERIVABLE_TYPE(MeshInstaller, mesh_installer, MESH, INSTALLER, GObject)

struct _MeshInstallerClass
{
    GObjectClass parent_class;
    const gchar *(*id)(MeshInstaller *installer);
    gboolean (*add)(MeshInstaller *installer, const gchar *root, GError **error);
    gboolean (*remove)(MeshInstaller *installer, const gchar *root, GError **error);
    void (*install_async)(MeshInstaller *installer, const gchar *root, MeshBaseVersion *version,
                          GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
    gboolean (*install_finish)(MeshInstaller *installer, GAsyncResult *result, GError **error);
};

gchar *mesh_installer_patches_directory(const gchar *root);
gchar *mesh_installer_path(MeshInstaller *installer, const gchar *root);
gboolean mesh_installer_is_applied(MeshInstaller *installer, const gchar *root);
gboolean mesh_installer_add(MeshInstaller *installer, const gchar *root, GError **error);
gboolean mesh_installer_remove(MeshInstaller *installer, const gchar *root, GError **error);
void mesh_installer_install_async(MeshInstaller *installer, const gchar *root, MeshBaseVersion *version,
                                  GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_installer_install_finish(MeshInstaller *installer, GAsyncResult *result, GError **error);

G_END_DECLS

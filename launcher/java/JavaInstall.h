#pragma once

#include "BaseVersion.h"
#include "VersionProxyModel.h"
#include "java/JavaVersion.h"

#define MESH_TYPE_JAVA_INSTALL (mesh_java_install_get_type())
G_DECLARE_FINAL_TYPE(MeshJavaInstall, mesh_java_install, MESH, JAVA_INSTALL, MeshBaseVersion)

MeshJavaInstall *mesh_java_install_new(const gchar *path, const gchar *version,
                                       const gchar *architecture, const gchar *vendor);
const gchar *mesh_java_install_path(MeshJavaInstall *install);
const gchar *mesh_java_install_vendor(MeshJavaInstall *install);
const MeshJavaVersion *mesh_java_install_version(MeshJavaInstall *install);
void mesh_java_install_set_recommended(MeshJavaInstall *install, gboolean recommended);
GVariant *mesh_java_install_read_field(MeshBaseVersion *version, MeshVersionField field, gpointer data);
gint mesh_java_install_compare(MeshBaseVersion *left, MeshBaseVersion *right, gpointer data);

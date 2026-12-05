#pragma once

#include "mesh-base-version-list.h"
#include "mesh-java-checker-job.h"
#include "mesh-java-install.h"
#include "mesh-settings-object.h"

#define MESH_TYPE_JAVA_INSTALL_LIST (mesh_java_install_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshJavaInstallList, mesh_java_install_list, MESH, JAVA_INSTALL_LIST, MeshVersionList)

/* Emits progress (finished, total) as probes complete. Loading again refreshes the model. */
MeshJavaInstallList *mesh_java_install_list_new (MeshSettings *settings, const gchar *checker_jar, const gchar *launcher_binary_directory);
MeshVersionProxy *mesh_java_install_list_proxy (MeshJavaInstallList *list);

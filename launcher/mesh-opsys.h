#pragma once
#include <glib.h>

G_BEGIN_DECLS

typedef enum
{
  MESH_OS_OTHER,
  MESH_OS_WINDOWS,
  MESH_OS_FREEBSD,
  MESH_OS_LINUX,
  MESH_OS_MACOS,
  MESH_OS_MACOS_ARM64
} MeshOpSys;

MeshOpSys mesh_os_from_string (const gchar *name);
const gchar *mesh_os_to_string (MeshOpSys system);
MeshOpSys mesh_os_current (void);
MeshOpSys mesh_os_library_system (const gchar *java_architecture);

G_END_DECLS

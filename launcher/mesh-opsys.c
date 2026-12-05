#include "mesh-opsys.h"

static const gchar *const names[] = { "other", "windows", "freebsd", "linux", "osx", "osx-arm64" };

MeshOpSys
mesh_os_from_string (const gchar *name)
{
  for (guint i = 1; i < G_N_ELEMENTS (names); ++i)
    if (g_strcmp0 (name, names[i]) == 0)
      return i;
  return MESH_OS_OTHER;
}

const gchar *
mesh_os_to_string (MeshOpSys system)
{
  return (guint) system < G_N_ELEMENTS (names) ? names[system] : names[MESH_OS_OTHER];
}

MeshOpSys
mesh_os_current (void)
{
#if defined(G_OS_WIN32)
  return MESH_OS_WINDOWS;
#elif defined(__APPLE__)
  return MESH_OS_MACOS;
#elif defined(__FreeBSD__)
  return MESH_OS_FREEBSD;
#elif defined(__linux__)
  return MESH_OS_LINUX;
#else
  return MESH_OS_OTHER;
#endif
}

MeshOpSys
mesh_os_library_system (const gchar *java_architecture)
{
  if (mesh_os_current () != MESH_OS_MACOS)
    return mesh_os_current ();
  if (java_architecture && *java_architecture)
    return g_str_equal (java_architecture, "aarch64") || g_str_equal (java_architecture, "arm64")
               ? MESH_OS_MACOS_ARM64
               : MESH_OS_MACOS;
#if defined(__aarch64__) || defined(__arm64__)
  return MESH_OS_MACOS_ARM64;
#else
  return MESH_OS_MACOS;
#endif
}

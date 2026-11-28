#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
    gchar *text;
    gchar *prerelease;
    gint major;
    gint minor;
    gint security;
    gboolean parseable;
} MeshJavaVersion;

MeshJavaVersion mesh_java_version_parse(const gchar *text);
void mesh_java_version_clear(MeshJavaVersion *version);
gboolean mesh_java_version_requires_permgen(const MeshJavaVersion *version);
gint mesh_java_version_compare(const MeshJavaVersion *left, const MeshJavaVersion *right);

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(MeshJavaVersion, mesh_java_version_clear)

G_END_DECLS

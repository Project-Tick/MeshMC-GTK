#pragma once

#include "mesh-version-file.h"

G_BEGIN_DECLS

typedef struct _MeshLaunchProfile MeshLaunchProfile;

MeshLaunchProfile *mesh_launch_profile_new (MeshOpSys system);
void mesh_launch_profile_free (MeshLaunchProfile *profile);
void mesh_launch_profile_clear (MeshLaunchProfile *profile);
void mesh_launch_profile_apply (MeshLaunchProfile *profile, MeshVersionFile *patch);

/* String fields include version, type, mainClass, appletClass and minecraftArguments. */
const gchar *mesh_launch_profile_string (const MeshLaunchProfile *profile, const gchar *key);
GStrv mesh_launch_profile_traits (const MeshLaunchProfile *profile);
gboolean mesh_launch_profile_has_trait (const MeshLaunchProfile *profile, const gchar *trait);
const GPtrArray *mesh_launch_profile_tweakers (const MeshLaunchProfile *profile);
const GPtrArray *mesh_launch_profile_warnings (const MeshLaunchProfile *profile);
const MeshMojangDownloadInfo *mesh_launch_profile_assets (const MeshLaunchProfile *profile);
const GPtrArray *mesh_launch_profile_libraries (const MeshLaunchProfile *profile, MeshVersionLibraryKind kind);
const GPtrArray *mesh_launch_profile_natives (const MeshLaunchProfile *profile);
MeshLibrary *mesh_launch_profile_main_jar (const MeshLaunchProfile *profile);

/* Replaces both arrays' contents with newly allocated paths. */
void mesh_launch_profile_collect_classpath (const MeshLaunchProfile *profile, guint java_bits, const gchar *library_directory, const gchar *override_directory, const gchar *temp_directory, GPtrArray *jars, GPtrArray *natives);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshLaunchProfile, mesh_launch_profile_free)

G_END_DECLS

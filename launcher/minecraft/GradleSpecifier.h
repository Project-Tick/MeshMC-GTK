#pragma once
#include <glib.h>

G_BEGIN_DECLS

typedef struct _MeshGradleSpecifier MeshGradleSpecifier;

MeshGradleSpecifier *mesh_gradle_specifier_new (const gchar *value);
void mesh_gradle_specifier_free (MeshGradleSpecifier *spec);
gboolean mesh_gradle_specifier_valid (const MeshGradleSpecifier *spec);
const gchar *mesh_gradle_specifier_artifact (const MeshGradleSpecifier *spec);
const gchar *mesh_gradle_specifier_version (const MeshGradleSpecifier *spec);
const gchar *mesh_gradle_specifier_classifier (const MeshGradleSpecifier *spec);
gchar *mesh_gradle_specifier_prefix (const MeshGradleSpecifier *spec);
gchar *mesh_gradle_specifier_serialize (const MeshGradleSpecifier *spec);
gchar *mesh_gradle_specifier_path (const MeshGradleSpecifier *spec, const gchar *classifier_override, const gchar *filename_override);
gboolean mesh_gradle_specifier_match_name (const MeshGradleSpecifier *left, const MeshGradleSpecifier *right);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshGradleSpecifier, mesh_gradle_specifier_free)

G_END_DECLS

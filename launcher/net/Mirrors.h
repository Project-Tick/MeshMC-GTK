#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct _MeshMirrors MeshMirrors;
typedef void (*MeshMirrorsShuffle) (GPtrArray *group);

MeshMirrors *mesh_mirrors_new (void);
MeshMirrors *mesh_mirrors_ref (MeshMirrors *mirrors);
void mesh_mirrors_unref (MeshMirrors *mirrors);
/* NULL-terminated arrays of NULL-terminated URL lists. */
void mesh_mirrors_set_sites (MeshMirrors *mirrors, const gchar *const *const *sites);
void mesh_mirrors_set_list (MeshMirrors *mirrors, const gchar *site, const gchar *const *const *groups);
void mesh_mirrors_set_shuffle (MeshMirrors *mirrors, MeshMirrorsShuffle shuffle);
gchar **mesh_mirrors_candidates (MeshMirrors *mirrors, const gchar *url);
void mesh_mirrors_mark_unreachable (MeshMirrors *mirrors, const gchar *url);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshMirrors, mesh_mirrors_unref)

G_END_DECLS

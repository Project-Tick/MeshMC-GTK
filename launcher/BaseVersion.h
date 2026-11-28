#pragma once

#include <glib-object.h>

G_BEGIN_DECLS

#define MESH_TYPE_BASE_VERSION (mesh_base_version_get_type())
G_DECLARE_DERIVABLE_TYPE(MeshBaseVersion, mesh_base_version, MESH, BASE_VERSION, GObject)

struct _MeshBaseVersionClass
{
    GObjectClass parent_class;
    const gchar *(*descriptor)(MeshBaseVersion *version);
    const gchar *(*name)(MeshBaseVersion *version);
    const gchar *(*type_name)(MeshBaseVersion *version);
    gint (*compare)(MeshBaseVersion *version, MeshBaseVersion *other);
};

const gchar *mesh_base_version_descriptor(MeshBaseVersion *version);
const gchar *mesh_base_version_name(MeshBaseVersion *version);
const gchar *mesh_base_version_type_name(MeshBaseVersion *version);
gint mesh_base_version_compare(MeshBaseVersion *version, MeshBaseVersion *other);

G_END_DECLS

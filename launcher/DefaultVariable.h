#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
    GVariant *default_value;
    GVariant *current;
} MeshDefaultVariable;

static inline void mesh_default_variable_init(MeshDefaultVariable *variable, GVariant *default_value)
{
    variable->default_value = g_variant_ref_sink(default_value);
    variable->current = NULL;
}

static inline GVariant *mesh_default_variable_get(const MeshDefaultVariable *variable)
{
    return variable->current ? variable->current : variable->default_value;
}

static inline void mesh_default_variable_set(MeshDefaultVariable *variable, GVariant *value)
{
    GVariant *owned = g_variant_ref_sink(value);
    g_clear_pointer(&variable->current, g_variant_unref);
    variable->current = owned;
}

static inline gboolean mesh_default_variable_is_default(const MeshDefaultVariable *variable)
{
    return !variable->current || g_variant_equal(variable->current, variable->default_value);
}

static inline gboolean mesh_default_variable_is_explicit(const MeshDefaultVariable *variable)
{
    return variable->current != NULL;
}

static inline void mesh_default_variable_clear(MeshDefaultVariable *variable)
{
    g_clear_pointer(&variable->current, g_variant_unref);
    g_clear_pointer(&variable->default_value, g_variant_unref);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(MeshDefaultVariable, mesh_default_variable_clear)

G_END_DECLS

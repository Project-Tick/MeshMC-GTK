/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
  GVariant *default_value;
  GVariant *current;
} MeshDefaultVariable;

static inline void
mesh_default_variable_init (MeshDefaultVariable *variable, GVariant *default_value)
{
  variable->default_value = g_variant_ref_sink (default_value);
  variable->current = NULL;
}

static inline GVariant *
mesh_default_variable_get (const MeshDefaultVariable *variable)
{
  return variable->current ? variable->current : variable->default_value;
}

static inline void
mesh_default_variable_set (MeshDefaultVariable *variable, GVariant *value)
{
  GVariant *owned = g_variant_ref_sink (value);
  g_clear_pointer (&variable->current, g_variant_unref);
  variable->current = owned;
}

static inline gboolean
mesh_default_variable_is_default (const MeshDefaultVariable *variable)
{
  return !variable->current || g_variant_equal (variable->current, variable->default_value);
}

static inline gboolean
mesh_default_variable_is_explicit (const MeshDefaultVariable *variable)
{
  return variable->current != NULL;
}

static inline void
mesh_default_variable_clear (MeshDefaultVariable *variable)
{
  g_clear_pointer (&variable->current, g_variant_unref);
  g_clear_pointer (&variable->default_value, g_variant_unref);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (MeshDefaultVariable, mesh_default_variable_clear)

G_END_DECLS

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

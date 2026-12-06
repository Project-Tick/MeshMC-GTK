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

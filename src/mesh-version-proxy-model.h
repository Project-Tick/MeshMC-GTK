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

#include <gtk/gtk.h>

#include "mesh-base-version-list.h"
#include "mesh-filter.h"

G_BEGIN_DECLS

#define MESH_TYPE_VERSION_PROXY (mesh_version_proxy_get_type ())
G_DECLARE_FINAL_TYPE (MeshVersionProxy, mesh_version_proxy, MESH, VERSION_PROXY, GObject)

typedef enum
{
  MESH_VERSION_NAME,
  MESH_VERSION_ID,
  MESH_VERSION_PARENT,
  MESH_VERSION_ARCHITECTURE,
  MESH_VERSION_PATH,
  MESH_VERSION_TIME,
  MESH_VERSION_BRANCH,
  MESH_VERSION_TYPE,
  MESH_VERSION_RECOMMENDED,
  MESH_VERSION_LATEST,
  MESH_VERSION_FIELD_COUNT
} MeshVersionField;

#define MESH_VERSION_FIELD_MASK(field) (G_GUINT64_CONSTANT (1) << (field))

typedef GVariant *(*MeshVersionFieldFunc) (MeshBaseVersion *version, MeshVersionField field, gpointer data);
typedef gint (*MeshVersionCompareFunc) (MeshBaseVersion *left, MeshBaseVersion *right, gpointer data);

/* The getter returns an owned variant. Using NULL uses the base name, ID and type fields. */
MeshVersionProxy *mesh_version_proxy_new (guint64 fields, MeshVersionFieldFunc get_field, MeshVersionCompareFunc compare, gpointer data, GDestroyNotify destroy);
void mesh_version_proxy_set_source (MeshVersionProxy *proxy, GListModel *source);
GListModel *mesh_version_proxy_model (MeshVersionProxy *proxy);
void mesh_version_proxy_set_filter (MeshVersionProxy *proxy, MeshVersionField field, MeshFilter *filter);
void mesh_version_proxy_clear_filters (MeshVersionProxy *proxy);
gint mesh_version_proxy_find (MeshVersionProxy *proxy, const gchar *version);
gint mesh_version_proxy_recommended (MeshVersionProxy *proxy);
void mesh_version_proxy_set_current (MeshVersionProxy *proxy, const gchar *version);
const MeshVersionField *mesh_version_proxy_columns (MeshVersionProxy *proxy, guint *length);
const gchar *mesh_version_proxy_title (MeshVersionField column);
const gchar *mesh_version_proxy_column_tooltip (MeshVersionField column);
gchar *mesh_version_proxy_text (MeshVersionProxy *proxy, MeshBaseVersion *version, MeshVersionField column);
const gchar *mesh_version_proxy_indicator (MeshVersionProxy *proxy, MeshBaseVersion *version, guint position);
gchar *mesh_version_proxy_tooltip (MeshVersionProxy *proxy, MeshBaseVersion *version, guint position);

G_END_DECLS

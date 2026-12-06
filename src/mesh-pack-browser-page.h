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

#include "mesh-pages.h"

MeshPageSpec mesh_pack_browser_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache, MeshContentProvider provider, const gchar *id, const gchar *title, const gchar *help, const gchar *context, const gchar *const *sorts);

typedef struct
{
  GtkWidget *widget;
  GtkWidget *header;
  GtkWidget *details;
  GtkWidget *scroll;
  GtkWidget *search_button;
  GtkSearchEntry *search;
  GtkSpinner *busy;
  GtkSingleSelection *selection;
  GtkDropDown *versions;
} MeshPackCatalogControls;

MeshPackCatalogControls mesh_pack_catalog_controls_new (GListModel *items, SoupSession *session, MeshHttpCache *cache, const gchar *context, const gchar *bucket, gboolean search, gboolean versions);
void mesh_pack_catalog_message (const MeshPackCatalogControls *controls, const gchar *plain);

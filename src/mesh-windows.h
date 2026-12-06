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

#include "mesh-base-profiler.h"
#include "mesh-dialogs.h"
#include "mesh-instance-view-api.h"
#include "mesh-theme.h"

typedef struct _MeshApplication MeshApplication;

typedef struct
{
  GtkApplication *gtk;
  MeshSettings *settings;
  MeshThemeManager *themes;
  MeshInstanceList *instances;
  MeshIconList *icons;
  MeshMetaIndex *metadata;
  SoupSession *session;
  MeshHttpCache *cache;
  MeshAccountList *accounts;
  MeshSkinsModel *skins;
  MeshCapeCache *capes;
  MeshNewsChecker *news;
  MeshNotificationChecker *notifications;
  MeshJavaInstallList *runtimes;
  const gchar *data_directory, *binary_directory, *program, *resources, *checker_jar;
  gint ram;
} MeshServices;

GtkWindow *mesh_main_window_new (MeshApplication *app, const MeshServices *services);
void mesh_main_window_add_instance (GtkWindow *window, const gchar *uri);
void mesh_main_window_select (GtkWindow *window, const gchar *id);
void mesh_main_window_refresh (GtkWindow *window);

GtkWindow *mesh_instance_window_new (MeshApplication *app, const MeshServices *services, MeshInstance *instance);
gboolean mesh_instance_window_select (GtkWindow *window, const gchar *page);
void mesh_instance_window_reload_settings (GtkWindow *window);
gboolean mesh_instance_window_save (GtkWindow *window, GError **error);

void mesh_mac_menu_bar_update (GtkApplication *app, MeshSettings *settings, GMenuModel *model);

void mesh_application_show_settings (MeshApplication *app, GtkWindow *parent, const gchar *page);
void mesh_application_show_accounts (MeshApplication *app, GtkWindow *parent);
GtkWindow *mesh_application_show_instance (MeshApplication *app, MeshInstance *instance, const gchar *page);
void mesh_application_launch (MeshApplication *app, MeshInstance *instance, GtkWindow *parent, gboolean online, gboolean demo, const gchar *profile, const gchar *offline_name, MeshQuickPlayTarget *quick_play);
void mesh_application_launch_profiled (MeshApplication *app, MeshInstance *instance, GtkWindow *parent, gboolean online, MeshProfiler *profiler);
void mesh_application_kill (MeshApplication *app, MeshInstance *instance);
void mesh_application_restart (gpointer data);

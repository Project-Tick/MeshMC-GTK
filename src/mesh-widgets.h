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

#include <adwaita.h>

#include "mesh-content-provider-model.h"
#include "mesh-i18n.h"
#include "mesh-index.h"
#include "mesh-java-install-list.h"
#include "mesh-log-model.h"
#include "mesh-mod.h"
#include "mesh-settings-object.h"
#include "mesh-task.h"
#include "mesh-version-proxy-model.h"

G_BEGIN_DECLS

GtkWidget *mesh_progress_widget_new (void);
void mesh_progress_widget_start (GtkWidget *widget, MeshTask *task);
gboolean mesh_progress_widget_exec (GtkWidget *widget, MeshTask *task);

GtkWidget *mesh_task_step_progress_bar_new (void);
void mesh_task_step_progress_bar_set_step (GtkWidget *widget, const MeshTaskStepProgress *step);

/* Shared by the task progress widgets. */
void mesh_task_progress_bar_update (GtkProgressBar *bar, gint64 current, gint64 total, gboolean busy);

GtkWidget *mesh_custom_commands_new (gboolean checkable, gboolean checked, const gchar *prelaunch, const gchar *wrapper, const gchar *postexit);
gboolean mesh_custom_commands_checked (GtkWidget *widget);
const gchar *mesh_custom_commands_prelaunch (GtkWidget *widget);
const gchar *mesh_custom_commands_wrapper (GtkWidget *widget);
const gchar *mesh_custom_commands_postexit (GtkWidget *widget);

GtkWidget *mesh_detail_row_delegate_new (GtkWidget *picture, const gchar *title, const gchar *details);

GtkWidget *mesh_log_view_new (void);
void mesh_log_view_set_model (GtkWidget *widget, MeshLogModel *model);
MeshLogModel *mesh_log_view_model (GtkWidget *widget);
void mesh_log_view_set_wrap (GtkWidget *widget, gboolean wrap);
void mesh_log_view_scroll_to_bottom (GtkWidget *widget);
gboolean mesh_log_view_find (GtkWidget *widget, const gchar *query, gboolean reverse);
/* colors maps level names to GdkRGBA values. The widget copies the entries. */
void mesh_log_view_bind_font (GtkWidget *widget, MeshSettings *settings);

typedef struct
{
  const gchar *id;
  const gchar *title;
  const gchar *help;
  GIcon *icon;
  GtkWidget *content;
  gboolean (*should_display) (GtkWidget *);
  gboolean (*apply) (GtkWidget *, GError **);
  void (*opened) (GtkWidget *);
  void (*closed) (GtkWidget *);
  const gchar *icon_name;
} MeshPageSpec;

typedef struct _MeshThemeManager MeshThemeManager;

GtkWidget *mesh_page_container_new (void);
GtkWidget *mesh_page_container_new_navigation (GtkWindow *window, const gchar *title, AdwHeaderBar **header);
void mesh_page_container_set_adaptive_size (GtkWidget *container);
void mesh_page_container_set_theme (GtkWidget *container, MeshThemeManager *themes);
void mesh_page_container_add (GtkWidget *container, const MeshPageSpec *spec);
gboolean mesh_page_container_select (GtkWidget *container, const gchar *id);
void mesh_page_container_refresh (GtkWidget *container);
void mesh_page_container_set_sidebar_visible (GtkWidget *container, gboolean visible);
void mesh_page_container_prepend_content (GtkWidget *container, GtkWidget *content);
void mesh_page_container_add_buttons (GtkWidget *container, GtkWidget *buttons);
void mesh_page_container_set_callbacks (GtkWidget *container,
                                        void (*changed) (GtkWidget *, GtkWidget *, GtkWidget *, gpointer),
                                        gboolean (*request_close) (GtkWidget *, gpointer),
                                        gpointer data);
gboolean mesh_page_container_request_close (GtkWidget *container);
gboolean mesh_page_container_save (GtkWidget *container, GError **error);
gboolean mesh_page_container_prepare_close (GtkWidget *container, GError **error);
gboolean mesh_page_container_help (GtkWidget *container, GError **error);


GtkWidget *mesh_version_list_view_new (MeshVersionProxy *proxy);
void mesh_version_list_view_set_empty_text (GtkWidget *widget, const gchar *text);
GtkSingleSelection *mesh_version_list_view_selection (GtkWidget *widget);
void mesh_version_list_view_select (GtkWidget *widget, guint position);
void mesh_version_list_view_expand_column (GtkWidget *widget, guint index);

GtkWidget *mesh_version_select_widget_new (MeshVersionProxy *proxy);
void mesh_version_select_widget_initialize (GtkWidget *widget, MeshVersionList *source);
void mesh_version_select_widget_reload (GtkWidget *widget);
void mesh_version_select_widget_set_current (GtkWidget *widget, const gchar *version);
void mesh_version_select_widget_set_empty_text (GtkWidget *widget, const gchar *empty, const gchar *error);
GtkSingleSelection *mesh_version_select_widget_selection (GtkWidget *widget);
MeshBaseVersion *mesh_version_select_widget_selected (GtkWidget *widget);
void mesh_version_select_widget_expand_column (GtkWidget *widget, guint index);
gboolean mesh_version_select_widget_has_versions (GtkWidget *widget);

GtkWidget *mesh_error_frame_new (void);
void mesh_error_frame_set (GtkWidget *widget, const gchar *title, const gchar *description);

void mesh_error_frame_set_title_markup (GtkWidget *widget, const gchar *title, const gchar *description);
GtkWidget *mesh_mc_mod_info_frame_new (void);
void mesh_mc_mod_info_frame_update (GtkWidget *widget, MeshMod *mod);

GtkWidget *mesh_check_combo_box_new (const gchar *placeholder);
GStrv mesh_check_combo_box_checked (GtkWidget *widget);
void mesh_check_combo_box_set_items (GtkWidget *widget, const gchar *const *items);
void mesh_check_combo_box_set_checked (GtkWidget *widget, const gchar *const *items);
void mesh_check_combo_box_set_text (GtkWidget *widget, const gchar *placeholder, const gchar *separator);
void mesh_check_combo_box_set_changed (GtkWidget *widget, void (*changed) (GtkWidget *, const gchar *const *, gpointer), gpointer data);

typedef void (*MeshContentFilterChanged) (GtkWidget *widget, gboolean search_changed, gpointer data);
GtkWidget *mesh_content_filter_widget_new (MeshContentType type, const gchar *version, const gchar *loader, gboolean extended, MeshMetaIndex *metadata);
void mesh_content_filter_widget_set_changed (GtkWidget *widget, MeshContentFilterChanged changed, gpointer data);
void mesh_content_filter_widget_set_categories (GtkWidget *widget, GPtrArray *categories);
/* Returned arrays are borrowed until the next search snapshot or instance disposal. */
MeshContentFilters mesh_content_filter_widget_search (GtkWidget *widget);
gboolean mesh_content_filter_widget_allows_channel (GtkWidget *widget, const gchar *channel);
gboolean mesh_content_filter_widget_hides_installed (GtkWidget *widget);

GtkListItemFactory *mesh_project_item_delegate_new (MeshContentProviderModel *model, SoupSession *session, const gchar *fallback_icon, void (*toggle) (MeshContentProject *, gboolean, gpointer), gpointer data);

typedef enum
{
  MESH_JAVA_WIDGET_UNSET,
  MESH_JAVA_WIDGET_PENDING,
  MESH_JAVA_WIDGET_VALID,
  MESH_JAVA_WIDGET_NOT_FOUND,
  MESH_JAVA_WIDGET_INVALID,
} MeshJavaWidgetStatus;

GtkWidget *mesh_java_settings_widget_new (MeshJavaInstallList *list, const gchar *jar, const gchar *directory, gint available_memory, gint min, gint max, gint permgen);
void mesh_java_settings_widget_refresh (GtkWidget *widget);
MeshJavaWidgetStatus mesh_java_settings_widget_status (GtkWidget *widget);
const gchar *mesh_java_settings_widget_path (GtkWidget *widget);
void mesh_java_settings_widget_memory (GtkWidget *widget, gint *min, gint *max, gint *permgen);

typedef enum
{
  MESH_JAVA_VALIDATE_BLOCKED,
  MESH_JAVA_VALIDATE_WITHOUT_JAVA,
  MESH_JAVA_VALIDATE_READY,
} MeshJavaValidation;

void mesh_java_settings_widget_validate_async (GtkWidget *widget, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
MeshJavaValidation mesh_java_settings_widget_validate_finish (GtkWidget *widget, GAsyncResult *result, GError **error);

typedef void (*MeshDescriptionLinkActivated) (GtkWidget *, const gchar *, gpointer);
GtkWidget *mesh_project_description_page_new (SoupSession *session, MeshHttpCache *cache);
void mesh_project_description_page_set_html (GtkWidget *widget, const gchar *html, const gchar *base_uri);
void mesh_project_description_page_set_cache_bucket (GtkWidget *widget, const gchar *bucket);
void mesh_project_description_page_set_link_handler (GtkWidget *widget, MeshDescriptionLinkActivated callback, gpointer data);

GtkWidget *mesh_action_bar_new (GtkBox *page, GtkWidget *content, const gchar *name);
GtkWidget *mesh_action_bar_add_action (GtkWidget *bar, const gchar *label, const gchar *icon_name, const gchar *tooltip, const gchar *detailed_action, gboolean toggle, GMenuModel *menu);
void mesh_action_bar_set_action_icon (GtkWidget *button, GIcon *icon);
void mesh_action_bar_add_separator (GtkWidget *bar);
void mesh_action_bar_promote (GtkWidget *bar, GtkWidget *button);
GMenuModel *mesh_action_bar_create_context_menu (GtkWidget *bar);

G_END_DECLS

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

#include "mesh-account-list.h"
#include "mesh-content-list-export.h"
#include "mesh-dependency-resolver.h"
#include "mesh-file-ignore-proxy.h"
#include "mesh-icon-list.h"
#include "mesh-instance-list.h"
#include "mesh-minecraft-instance.h"
#include "mesh-news-checker.h"
#include "mesh-notification-checker.h"
#include "mesh-pack-contents.h"
#include "mesh-skins-model.h"
#include "mesh-ui.h"

G_BEGIN_DECLS

AdwAlertDialog *mesh_custom_message_box_new (const gchar *title, const gchar *text, gboolean markup);
void mesh_custom_message_box_show (GtkWidget *parent, const gchar *title, const gchar *text);

void mesh_progress_dialog_run_async (GtkWidget *parent, MeshTask *task, const gchar *skip_label, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_progress_dialog_run_finish (GAsyncResult *result, GError **error);

void mesh_offline_name_dialog_choose (GtkWidget *parent, const gchar *current_name, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_offline_name_dialog_finish (GAsyncResult *result, gboolean *retry_online, GError **error);

void mesh_notification_dialog_choose (GtkWidget *parent, MeshNotificationEntry *entry, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_notification_dialog_finish (GAsyncResult *result, GError **error);

void mesh_untrusted_mods_dialog_choose (GtkWidget *parent, const gchar *const *paths, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_untrusted_mods_dialog_finish (GAsyncResult *result, GError **error);

typedef struct
{
  gchar *name;
  gchar *uid;
} MeshComponentIdentity;
void mesh_component_identity_free (MeshComponentIdentity *identity);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshComponentIdentity, mesh_component_identity_free)
void mesh_new_component_dialog_choose (GtkWidget *parent, const gchar *name, const gchar *uid, const gchar *const *blacklist, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
MeshComponentIdentity *mesh_new_component_dialog_finish (GAsyncResult *result, GError **error);

typedef struct
{
  const gchar *title;
  const gchar *current;
  const gchar *empty;
  const gchar *empty_error;
  gint expand_column;
  gboolean require_selection;
} MeshVersionDialogOptions;
void mesh_version_select_dialog_choose (GtkWidget *parent, MeshVersionList *versions, MeshVersionProxy *proxy, const MeshVersionDialogOptions *options, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
MeshBaseVersion *mesh_version_select_dialog_finish (GAsyncResult *result, GError **error);

typedef struct
{
  MeshMinecraftAccount *account;
  gboolean as_global_default;
  gboolean as_instance_default;
} MeshProfileSelection;
void mesh_profile_selection_free (MeshProfileSelection *selection);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshProfileSelection, mesh_profile_selection_free)
void mesh_profile_select_dialog_choose (GtkWidget *parent, MeshAccountList *accounts, const gchar *message, gboolean global_option, gboolean instance_option, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
MeshProfileSelection *mesh_profile_select_dialog_finish (GAsyncResult *result, GError **error);

void mesh_about_dialog_show (GtkWidget *parent);
GtkWindow *mesh_news_viewer_dialog_new (GtkWindow *parent, MeshNewsChecker *checker, gboolean show_articles);

GtkListItemFactory *mesh_icon_picker_model_factory (MeshIconList *icons);
void mesh_icon_picker_model_edit (GtkListItemFactory *factory, const gchar *key);
void mesh_icon_picker_dialog_choose (GtkWidget *parent, MeshIconList *icons, MeshSettings *settings, const gchar *initial, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_icon_picker_dialog_finish (GAsyncResult *result, GError **error);

typedef struct
{
  gchar *name;
  gchar *group;
  gchar *icon_key;
  gboolean copy_saves;
  gboolean keep_playtime;
} MeshInstanceIdentity;
void mesh_instance_identity_free (MeshInstanceIdentity *identity);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshInstanceIdentity, mesh_instance_identity_free)
GtkWidget *mesh_instance_identity_form_new (MeshInstanceList *instances, MeshIconList *icons, MeshSettings *settings, const gchar *name, const gchar *group, const gchar *key);
void mesh_instance_identity_set_icon (GtkWidget *widget, const gchar *key);
void mesh_instance_identity_set_icon_preview (GtkWidget *widget, GdkPaintable *icon);
void mesh_instance_identity_before_icon_picker (GtkWidget *widget, void (*callback) (GtkWidget *, gpointer), gpointer data);
GtkEditable *mesh_instance_identity_name_entry (GtkWidget *widget);
MeshInstanceIdentity *mesh_instance_identity_read (GtkWidget *widget);

void mesh_copy_instance_dialog_choose (GtkWidget *parent, MeshInstanceList *instances, MeshInstance *original, MeshIconList *icons, MeshSettings *settings, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
MeshInstanceIdentity *mesh_copy_instance_dialog_finish (GAsyncResult *result, GError **error);

GtkWindow *mesh_new_instance_dialog_new (GtkWindow *parent, MeshInstanceList *instances, MeshIconList *icons, MeshSettings *settings, const gchar *initial_group);
typedef void (*MeshInstancePrepare) (GtkWindow *parent, MeshInstanceTask *task, gpointer prepare_data, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
void mesh_new_instance_dialog_set_prepare (MeshInstanceTask *task, MeshInstancePrepare prepare, gpointer data, GDestroyNotify destroy);
void mesh_new_instance_dialog_add_page (GtkWindow *window, const MeshPageSpec *page);
void mesh_new_instance_dialog_suggest (GtkWindow *window, const gchar *name, MeshInstanceTask *task);
void mesh_new_instance_dialog_suggest_icon (GtkWindow *window, const gchar *key);
void mesh_new_instance_dialog_suggest_icon_file (GtkWindow *window, const gchar *path, const gchar *key);
void mesh_new_instance_dialog_choose (GtkWindow *window, const gchar *page, GAsyncReadyCallback callback, gpointer data);
MeshInstanceTask *mesh_new_instance_dialog_finish (GAsyncResult *result, GError **error);

void mesh_blocked_mods_dialog_choose (GtkWidget *parent, const gchar *title, const gchar *description, const MeshBlockedMod *mods, gsize count, const gchar *directory, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
/* The array owns GFiles in the order supplied to the dialog. */
GPtrArray *mesh_blocked_mods_dialog_finish (GAsyncResult *result, GError **error);
void mesh_mod_update_dialog_choose (GtkWidget *parent, const GPtrArray *updates, MeshModMetadataIndex *installed, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
/* The array owns MeshDownloadItems. */
GPtrArray *mesh_mod_update_dialog_finish (GAsyncResult *result, GError **error);

void mesh_download_summary_dialog_choose (GtkWidget *parent, const GPtrArray *selected, const GPtrArray *dependencies, MeshContentType type, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_download_summary_dialog_finish (GAsyncResult *result, GError **error);

GtkWindow *mesh_export_list_dialog_new (GtkWindow *parent, const gchar *name, const GPtrArray *items);

void mesh_modrinth_export_dialog_choose (GtkWidget *parent, MeshMinecraftInstance *instance, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_modrinth_export_dialog_finish (GAsyncResult *result, GError **error);

void mesh_java_download_dialog_choose (GtkWindow *parent, SoupSession *session, MeshSettings *settings, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_java_download_dialog_finish (GAsyncResult *result, GError **error);

GtkWindow *mesh_export_instance_dialog_new (GtkWindow *parent, MeshInstance *instance, MeshIconList *icons);

GtkWindow *mesh_create_shortcut_dialog_new (GtkWindow *parent, MeshInstance *instance, MeshAccountList *accounts, MeshIconList *icons, MeshSettings *settings, const gchar *program, const gchar *data_directory);

GtkColumnView *mesh_export_file_tree_new (MeshFileIgnore *filter, const gchar *relative);

GtkWindow *mesh_export_pack_dialog_new (GtkWindow *parent, MeshMinecraftInstance *instance, gboolean modrinth);

GtkWindow *mesh_accounts_dialog_new (GtkWindow *parent, MeshAccountList *accounts, MeshSkinsModel *skins, MeshCapeCache *cape_cache, MeshSettings *settings, SoupSession *session, const gchar *initial_id);

typedef struct
{
  const gchar *(*search_term) (GtkWidget *page);
  void (*set_search_term) (GtkWidget *page, const gchar *term);
  void (*set_selected) (GtkWidget *page, const gchar *const *names);
  void (*set_installed) (GtkWidget *page, MeshModMetadataIndex *installed);
  void (*open_project) (GtkWidget *page, const gchar *id, gboolean reinstall);
} MeshDownloadProviderActions;
GtkWindow *mesh_download_content_dialog_new (GtkWindow *parent, MeshMinecraftInstance *instance, MeshSettings *settings, MeshContentType type);
void mesh_download_content_dialog_add_provider (GtkWindow *window, MeshContentProvider provider, const MeshPageSpec *page, const MeshDownloadProviderActions *actions);
void mesh_download_content_dialog_set_installed (GtkWindow *window, MeshModMetadataIndex *installed);
gchar *mesh_download_content_dialog_installed_version (GtkWindow *window, const gchar *provider, const gchar *project);
gboolean mesh_download_content_dialog_change_version (GtkWindow *window, MeshContentProvider provider, const gchar *id, const gchar *name);
gboolean mesh_download_content_dialog_open_link (GtkWindow *window, const gchar *url);
gboolean mesh_download_content_dialog_queued (GtkWindow *window, const gchar *name);
void mesh_download_content_dialog_queue (GtkWindow *window, const MeshDownloadItem *item);
void mesh_download_content_dialog_unqueue (GtkWindow *window, const gchar *name);
void mesh_download_content_dialog_accept (GtkWindow *window);
void mesh_download_content_dialog_choose (GtkWindow *window, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_download_content_dialog_finish (GAsyncResult *result, GError **error);

G_END_DECLS

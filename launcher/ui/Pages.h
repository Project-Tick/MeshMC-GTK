#pragma once

#include "FileSystem.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/auth/AccountList.h"
#include "minecraft/legacy/LegacyInstance.h"
#include "ui/Ui.h"

G_BEGIN_DECLS

MeshPageSpec mesh_appearance_page_new (MeshSettings *settings, MeshThemeManager *manager);
MeshPageSpec mesh_launcher_page_new (MeshSettings *settings, const gchar *binary_root, void (*restart) (gpointer), gpointer data);
MeshPageSpec mesh_external_tools_page_new (MeshSettings *settings);
MeshPageSpec mesh_java_page_new (MeshSettings *settings, MeshJavaInstallList *runtimes, SoupSession *session, const gchar *checker_jar, const gchar *binary_directory, gint ram);
MeshPageSpec mesh_minecraft_page_new (MeshSettings *settings);
MeshPageSpec mesh_language_page_new (MeshSettings *settings, MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache);
MeshPageSpec mesh_custom_commands_page_new (MeshSettings *settings);
MeshPageSpec mesh_paste_ee_page_new (MeshSettings *settings);
MeshPageSpec mesh_proxy_page_new (MeshSettings *settings, void (*update) (MeshSettings *, gpointer), gpointer data);

MeshPageSpec mesh_notes_page_new (MeshInstance *instance);
MeshPageSpec mesh_game_options_page_new (MeshMinecraftInstance *instance);
MeshPageSpec mesh_legacy_upgrade_page_new (MeshLegacyInstance *instance, MeshInstanceList *list, void (*close_page) (GtkWidget *, gpointer), gpointer data);

MeshPageSpec mesh_vanilla_page_new (GtkWindow *dialog, MeshMetaIndex *metadata);
MeshPageSpec mesh_import_page_new (GtkWindow *dialog);
void mesh_import_page_set_url (GtkWidget *page, const gchar *url);

MeshPageSpec mesh_log_page_new (MeshInstance *instance, MeshSettings *settings, SoupSession *session, GHashTable *colors,
                                 void (*refresh) (GtkWidget *, gpointer), gpointer data);
void mesh_log_page_set_colors (GtkWidget *page, GHashTable *colors);

MeshPageSpec mesh_other_logs_page_new (const gchar *directory, MeshPathFilter filter, gpointer data, GDestroyNotify destroy,
                                        MeshSettings *settings, SoupSession *session);

MeshPageSpec mesh_instance_settings_page_new (MeshInstance *instance, MeshSettings *settings, MeshJavaInstallList *runtimes,
                                              const gchar *checker_jar, const gchar *binary_dir, gint ram,
                                              void (*show_global) (GtkWindow *, const gchar *, gpointer), gpointer data);
void mesh_instance_settings_page_reload (GtkWidget *page);

MeshPageSpec mesh_screenshots_page_new (const gchar *folder, SoupSession *session);

void mesh_content_provider_pages_add (GtkWindow *dialog, MeshMinecraftInstance *instance, MeshContentType type,
                                      MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache);

MeshPageSpec mesh_mod_folder_page_new (MeshInstance *instance, MeshModFolder *folder, MeshSettings *settings,
                                       const gchar *id, const gchar *title, const gchar *help, MeshContentType type,
                                       MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache);

MeshPageSpec mesh_data_pack_page_new (MeshMinecraftInstance *instance, MeshModFolder *folder, MeshSettings *settings,
                                      MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache);
MeshPageSpec mesh_global_data_pack_page_new (MeshMinecraftInstance *instance, MeshSettings *settings, MeshMetaIndex *metadata,
                                             SoupSession *session, MeshHttpCache *cache, void (*refresh) (GtkWidget *, gpointer), gpointer data);

MeshPageSpec mesh_world_list_page_new (MeshInstance *instance, MeshWorldList *worlds, MeshSettings *settings,
                                       MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache,
                                       void (*launch) (MeshInstance *, gboolean, MeshQuickPlayTarget *, gpointer), gpointer data);

MeshPageSpec mesh_servers_page_new (MeshInstance *instance,
                                     void (*launch) (MeshInstance *, gboolean, MeshQuickPlayTarget *, gpointer), gpointer data);

MeshPageSpec mesh_version_page_new (MeshMinecraftInstance *instance, MeshSettings *settings, MeshMetaIndex *metadata,
                                    MeshAccountList *accounts, MeshThemeManager *themes,
                                    void (*navigate) (GtkWidget *, const gchar *, gpointer), gpointer data);

MeshPageSpec mesh_managed_pack_page_new (MeshInstance *instance, MeshInstanceList *instances, SoupSession *session, MeshHttpCache *cache,
                                         void (*updated) (GtkWidget *, gpointer), gpointer data);

MeshPageSpec mesh_flame_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache);
MeshPageSpec mesh_modrinth_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache);

void mesh_atl_optional_mod_dialog_choose (GtkWidget *parent, JsonObject *manifest, GCancellable *cancel,
                                         GAsyncReadyCallback callback, gpointer data);
GStrv mesh_atl_optional_mod_dialog_finish (GAsyncResult *result, GError **error);
MeshPageSpec mesh_atl_page_new (GtkWindow *dialog, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache);

MeshPageSpec mesh_technic_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache);

MeshPageSpec mesh_ftba_page_new (GtkWindow *dialog);

MeshPageSpec mesh_ftb_legacy_page_new (GtkWindow *dialog, const gchar *data_directory, SoupSession *session, MeshHttpCache *cache);

G_END_DECLS

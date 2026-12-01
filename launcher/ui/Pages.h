#pragma once

#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/legacy/LegacyInstance.h"
#include "ui/Ui.h"

G_BEGIN_DECLS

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

G_END_DECLS

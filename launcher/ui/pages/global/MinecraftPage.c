#include "ui/pages/SettingsPage.h"

static const gchar *const bool_keys[] = {
  "LaunchMaximized",
  "UseNativeGLFW",
  "UseNativeOpenAL",
  "ShowGameTime",
  "ShowGlobalGameTime",
  "RecordGameTime",
  "ShowGameTimeHours",
};
static const gchar *const int_keys[] = { "MinecraftWinWidth", "MinecraftWinHeight" };
static const gchar *const bool_labels[] = {
  "Start Minecraft maximized?",
  "Use system installation of GLFW",
  "Use system installation of OpenAL",
  "Show time spent playing instances",
  "Show time spent playing across all instances",
  "Record time spent playing instances",
  "Show time spent playing in hours only",
};

typedef struct
{
  GtkWidget *switches[G_N_ELEMENTS (bool_keys)];
  GtkWidget *sizes[G_N_ELEMENTS (int_keys)];
} MinecraftPage;

static const gchar *
tr (const gchar *text)
{
  return mesh_tr_context ("MinecraftPage|", text);
}

static gboolean
apply (GtkWidget *page, GError **error)
{
  MinecraftPage *view = g_object_get_data (G_OBJECT (page), "mesh-minecraft-page");
  MeshSettings *settings = page_settings (page);
  for (guint i = 0; i < G_N_ELEMENTS (bool_keys); ++i)
    if (!write_setting (settings, bool_keys[i],
                        g_variant_new_boolean (adw_switch_row_get_active (ADW_SWITCH_ROW (view->switches[i]))), error))
      return FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (int_keys); ++i)
    if (!write_setting (settings, int_keys[i],
                        g_variant_new_int32 ((gint) adw_spin_row_get_value (ADW_SPIN_ROW (view->sizes[i]))), error))
      return FALSE;
  return TRUE;
}

MeshPageSpec
mesh_minecraft_page_new (MeshSettings *settings)
{
  GtkWidget *page = adw_preferences_page_new ();
  page_set_settings (page, settings);
  MinecraftPage *view = g_new0 (MinecraftPage, 1);
  g_object_set_data_full (G_OBJECT (page), "mesh-minecraft-page", view, g_free);
  AdwPreferencesGroup *window = page_group (page, tr ("Window Size"));
  AdwPreferencesGroup *native = page_group (page, tr ("Native library workarounds"));
  AdwPreferencesGroup *time = page_group (page, tr ("Game time"));
  for (guint i = 0; i < G_N_ELEMENTS (bool_keys); ++i)
    view->switches[i] = page_switch (i == 0 ? window : i < 3 ? native
                                                             : time,
                                     tr (bool_labels[i]), setting_boolean (settings, bool_keys[i]));
  view->sizes[0] = page_spin (window, tr ("Window width"), 1, 65536, setting_integer (settings, int_keys[0]));
  view->sizes[1] = page_spin (window, tr ("Window height"), 1, 65536, setting_integer (settings, int_keys[1]));
  for (guint i = 0; i < G_N_ELEMENTS (view->sizes); ++i)
    g_object_bind_property (view->switches[0], "active", view->sizes[i], "sensitive",
                            G_BINDING_SYNC_CREATE | G_BINDING_INVERT_BOOLEAN);
  return (MeshPageSpec){
    .id = "minecraft-settings",
    .title = tr ("Minecraft"),
    .help = "Minecraft-settings",
    .content = page,
    .apply = apply,
  };
}

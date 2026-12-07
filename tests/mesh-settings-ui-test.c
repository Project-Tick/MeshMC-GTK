#include "mesh-direct-java-launch.h"
#include "mesh-file-system.h"
#include "mesh-ini-file.h"
#include "mesh-minecraft-instance.h"
#include "mesh-pages.h"
#include "mesh-settings-page.h"
#include "mesh-theme.h"
#include "mesh-wizard.h"

static gboolean display_available;
static const gchar *test_executable;

static void
put (const gchar *root, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_assert_true (mesh_fs_write (path, bytes, NULL));
}

static MeshInstanceList *
instances_new (const gchar *root)
{
  g_autofree gchar *instances = g_build_filename (root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (root, "groups.json", NULL);
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (root, NULL);
  g_autoptr (GError) error = NULL;
  MeshInstanceList *list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  return list;
}

static GtkWidget *
find_widget (GtkWidget *root, GType type)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (root, type))
    return root;
  for (GtkWidget *child = gtk_widget_get_first_child (root); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find_widget (child, type);
      if (found)
        return found;
    }
  return NULL;
}

static GtkWidget *
find_preferences_row (GtkWidget *root, const gchar *title)
{
  if (ADW_IS_PREFERENCES_ROW (root) &&
      g_strcmp0 (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (root)), title) == 0)
    return root;
  for (GtkWidget *child = gtk_widget_get_first_child (root); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *row = find_preferences_row (child, title);
      if (row)
        return row;
    }
  return NULL;
}

static gboolean
requires_display (void)
{
  if (display_available)
    return TRUE;
  g_test_skip ("GTK display unavailable");
  return FALSE;
}

static void
java_memory_limits (void)
{
  if (!requires_display ())
    return;
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "MinMemAlloc", g_variant_new_int32 (512));
  mesh_settings_register_key (settings, "MaxMemAlloc", g_variant_new_int32 (1024));
  mesh_settings_register_key (settings, "PermGen", g_variant_new_int32 (128));
  mesh_settings_register_key (settings, "JavaPath", g_variant_new_string (""));
  mesh_settings_register_key (settings, "JvmArgs", g_variant_new_string (""));
  g_autoptr (MeshJavaInstallList) runtimes = mesh_java_install_list_new (settings, NULL, NULL);
  MeshPageSpec spec = mesh_java_page_new (settings, runtimes, NULL, NULL, NULL, 2048);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  GtkWidget *minimum = find_preferences_row (page, "Minimum memory allocation:");
  GtkWidget *maximum = find_preferences_row (page, "Maximum memory allocation:");
  g_assert_true (ADW_IS_SPIN_ROW (minimum));
  g_assert_true (ADW_IS_SPIN_ROW (maximum));
  g_assert_cmpfloat (adw_spin_row_get_value (ADW_SPIN_ROW (minimum)), ==, 512);
  g_assert_cmpfloat (adw_spin_row_get_value (ADW_SPIN_ROW (maximum)), ==, 1024);
  adw_spin_row_set_value (ADW_SPIN_ROW (minimum), 4096);
  adw_spin_row_set_value (ADW_SPIN_ROW (maximum), 4096);
  g_autoptr (GError) error = NULL;
  g_assert_true (spec.apply (page, &error));
  g_assert_no_error (error);
  g_assert_cmpint (setting_integer (settings, "MinMemAlloc"), ==, 2048);
  g_assert_cmpint (setting_integer (settings, "MaxMemAlloc"), ==, 2048);

  g_autofree gchar *root = g_dir_make_tmp ("meshmc-instance-memory-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/test/instance.cfg", "InstanceType=OneSix\nOverrideMemory=true\nMinMemAlloc=512\nMaxMemAlloc=1024\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "test");
  g_assert_nonnull (instance);
  MeshPageSpec instance_spec = mesh_instance_settings_page_new (instance, settings, runtimes, NULL, NULL, 2048, NULL, NULL);
  g_autoptr (GtkWidget) instance_page = g_object_ref_sink (instance_spec.content);
  minimum = find_preferences_row (instance_page, "Minimum memory allocation:");
  maximum = find_preferences_row (instance_page, "Maximum memory allocation:");
  g_assert_true (ADW_IS_SPIN_ROW (minimum));
  g_assert_true (ADW_IS_SPIN_ROW (maximum));
  adw_spin_row_set_value (ADW_SPIN_ROW (minimum), 4096);
  adw_spin_row_set_value (ADW_SPIN_ROW (maximum), 4096);
  g_assert_true (instance_spec.apply (instance_page, &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_instance_setting_integer (instance, "MinMemAlloc"), ==, 2048);
  g_assert_cmpint (mesh_instance_setting_integer (instance, "MaxMemAlloc"), ==, 2048);
  g_clear_object (&instance_page);
  g_clear_object (&instance);
  g_clear_object (&instances);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);

  g_autoptr (GtkWidget) wizard = g_object_ref_sink (mesh_java_settings_widget_new (runtimes, NULL, NULL, 0, 512, 4096, 128));
  gint min, max, permgen;
  mesh_java_settings_widget_memory (wizard, &min, &max, &permgen);
  g_assert_cmpint (min, ==, 512);
  g_assert_cmpint (max, ==, 4096);
  g_assert_cmpint (permgen, ==, 0);
  GtkWidget *max_row = find_preferences_row (wizard, "Maximum memory allocation:");
  g_assert_nonnull (max_row);
  GtkWidget *max_spin = find_widget (max_row, GTK_TYPE_SPIN_BUTTON);
  g_assert_nonnull (max_spin);
  gtk_spin_button_set_value (GTK_SPIN_BUTTON (max_spin), 256);
  mesh_java_settings_widget_memory (wizard, &min, &max, &permgen);
  g_assert_cmpint (min, ==, 256);
  g_assert_cmpint (max, ==, 256);
}

static void
window_dimensions (void)
{
  if (!requires_display ())
    return;
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  const gchar *const toggles[] = {
    "LaunchMaximized",
    "UseNativeGLFW",
    "UseNativeOpenAL",
    "ShowGameTime",
    "ShowGlobalGameTime",
    "RecordGameTime",
    "ShowGameTimeHours",
  };
  for (guint i = 0; i < G_N_ELEMENTS (toggles); ++i)
    mesh_settings_register_key (settings, toggles[i], g_variant_new_boolean (FALSE));
  mesh_settings_register (settings, (const gchar *[]){ "MinecraftWinWidth", "MCWindowWidth", NULL }, g_variant_new_int32 (854));
  mesh_settings_register (settings, (const gchar *[]){ "MinecraftWinHeight", "MCWindowHeight", NULL }, g_variant_new_int32 (480));
  mesh_settings_register_key (settings, "MCLaunchMethod", g_variant_new_string (mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_LAUNCHER_PART)));
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-window-settings-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "meshmc.cfg", "MCWindowWidth=1280\nMCWindowHeight=720\nLaunchMaximized=true\n");
  g_autofree gchar *config = g_build_filename (root, "meshmc.cfg", NULL);
  g_autoptr (GHashTable) values = mesh_ini_read (config, &error);
  g_assert_no_error (error);
  mesh_settings_attach_ini (settings, config, values);
  MeshPageSpec spec = mesh_minecraft_page_new (settings);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  GtkWidget *width = find_preferences_row (page, "Window width");
  GtkWidget *height = find_preferences_row (page, "Window height");
  GtkWidget *maximized = find_preferences_row (page, "Start Minecraft maximized?");
  g_assert_true (ADW_IS_SPIN_ROW (width));
  g_assert_true (ADW_IS_SPIN_ROW (height));
  g_assert_true (ADW_IS_SWITCH_ROW (maximized));
  g_assert_cmpfloat (adw_spin_row_get_value (ADW_SPIN_ROW (width)), ==, 1280);
  g_assert_cmpfloat (adw_spin_row_get_value (ADW_SPIN_ROW (height)), ==, 720);
  g_assert_false (gtk_widget_get_sensitive (width));
  g_assert_false (gtk_widget_get_sensitive (height));
  adw_switch_row_set_active (ADW_SWITCH_ROW (maximized), FALSE);
  g_assert_true (gtk_widget_get_sensitive (width));
  g_assert_true (gtk_widget_get_sensitive (height));
  adw_spin_row_set_value (ADW_SPIN_ROW (width), 1600);
  adw_spin_row_set_value (ADW_SPIN_ROW (height), 900);
  g_assert_true (spec.apply (page, &error));
  g_assert_true (mesh_settings_reload (settings, &error));
  g_assert_no_error (error);
  g_assert_cmpint (setting_integer (settings, "MinecraftWinWidth"), ==, 1600);
  g_assert_cmpint (setting_integer (settings, "MinecraftWinHeight"), ==, 900);
  g_assert_false (setting_boolean (settings, "LaunchMaximized"));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
system_appearance_and_setup (void)
{
  if (!requires_display ())
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-legacy-style-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "meshmc.cfg", "Theme=dark\nThemeStyle=dark\nAccentSource=custom\nAccentColor=#ff0066\nIconTheme=OSX\n");
  g_autofree gchar *config = g_build_filename (root, "meshmc.cfg", NULL);
  g_autoptr (GHashTable) values = mesh_ini_read (config, &error);
  g_assert_no_error (error);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "LastHostname", g_variant_new_string (g_get_host_name ()));
  mesh_settings_register_key (settings, "JavaPath", g_variant_new_string (test_executable));
  mesh_settings_attach_ini (settings, config, values);
  GdkDisplay *display = gdk_display_get_default ();
  AdwStyleManager *style = adw_style_manager_get_for_display (display);
  const gboolean dark = adw_style_manager_get_dark (style);
  const gboolean high_contrast = adw_style_manager_get_high_contrast (style);
  g_autoptr (MeshThemeManager) themes = mesh_theme_manager_new (display);
  g_assert_cmpint (adw_style_manager_get_color_scheme (style), ==, ADW_COLOR_SCHEME_DEFAULT);
  g_assert_cmpint (adw_style_manager_get_dark (style), ==, dark);
  g_assert_cmpint (adw_style_manager_get_high_contrast (style), ==, high_contrast);
  g_assert_false (mesh_settings_contains (settings, "Theme"));
  g_assert_null (mesh_setup_wizard_new (NULL, settings, NULL, NULL, root, 8192, NULL, NULL));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
console_font_updates (void)
{
  if (!requires_display ())
    return;
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "ConsoleFont", g_variant_new_string ("Monospace"));
  mesh_settings_register_key (settings, "ConsoleFontSize", g_variant_new_int32 (11));
  g_autoptr (GtkWidget) log = g_object_ref_sink (mesh_log_view_new ());
  mesh_log_view_bind_font (log, settings);
  GtkTextView *text = GTK_TEXT_VIEW (gtk_scrolled_window_get_child (GTK_SCROLLED_WINDOW (log)));
  GtkTextTagTable *tags = gtk_text_buffer_get_tag_table (gtk_text_view_get_buffer (text));
  GtkTextTag *warning = gtk_text_tag_table_lookup (tags, "Warning");
  g_assert_nonnull (warning);
  gboolean custom_foreground = FALSE, emphasized = FALSE;
  g_object_get (warning, "foreground-set", &custom_foreground, "weight-set", &emphasized, NULL);
  gboolean high_contrast = adw_style_manager_get_high_contrast (adw_style_manager_get_default ());
  g_assert_cmpint (custom_foreground, ==, !high_contrast);
  g_assert_cmpint (emphasized, ==, high_contrast);
  g_autoptr (GError) error = NULL;
  g_assert_true (write_setting (settings, "ConsoleFont", g_variant_new_string ("Sans"), &error));
  g_assert_true (write_setting (settings, "ConsoleFontSize", g_variant_new_int32 (15), &error));
  g_assert_no_error (error);
  const gchar *const names[] = { "Message", "Fatal" };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      GtkTextTag *tag = gtk_text_tag_table_lookup (tags, names[i]);
      g_assert_nonnull (tag);
      g_autofree gchar *font = NULL;
      gdouble size = 0;
      g_object_get (tag, "family", &font, "size-points", &size, NULL);
      g_assert_cmpstr (font, ==, "Sans");
      g_assert_cmpfloat (size, ==, 15);
    }
  g_assert_true (mesh_settings_reset (settings, "ConsoleFontSize", &error));
  g_assert_no_error (error);
  gdouble size = 0;
  g_object_get (gtk_text_tag_table_lookup (tags, "Message"), "size-points", &size, NULL);
  g_assert_cmpfloat (size, ==, 11);
}

static void
launch_method_settings (void)
{
  if (!requires_display ())
    return;
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  const gchar *const toggles[] = {
    "LaunchMaximized",
    "UseNativeGLFW",
    "UseNativeOpenAL",
    "ShowGameTime",
    "ShowGlobalGameTime",
    "RecordGameTime",
    "ShowGameTimeHours",
  };
  for (guint i = 0; i < G_N_ELEMENTS (toggles); ++i)
    mesh_settings_register_key (settings, toggles[i], g_variant_new_boolean (FALSE));
  mesh_settings_register (settings, (const gchar *[]){ "MinecraftWinWidth", "MCWindowWidth", NULL }, g_variant_new_int32 (854));
  mesh_settings_register (settings, (const gchar *[]){ "MinecraftWinHeight", "MCWindowHeight", NULL }, g_variant_new_int32 (480));
  mesh_settings_register_key (settings, "MCLaunchMethod", g_variant_new_string (mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_AUTO)));
  MeshPageSpec spec = mesh_minecraft_page_new (settings);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  GtkWidget *method = find_preferences_row (page, "Launch method");
  g_assert_true (ADW_IS_COMBO_ROW (method));
  g_assert_cmpuint (adw_combo_row_get_selected (ADW_COMBO_ROW (method)), ==, MESH_MINECRAFT_LAUNCH_AUTO);
  adw_combo_row_set_selected (ADW_COMBO_ROW (method), MESH_MINECRAFT_LAUNCH_DIRECT);
  g_autoptr (GError) error = NULL;
  g_assert_true (spec.apply (page, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (setting_string (settings, "MCLaunchMethod"), ==, mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_DIRECT));
  g_clear_object (&page);

  g_autofree gchar *root = g_dir_make_tmp ("meshmc-launch-method-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/test/instance.cfg", "InstanceType=OneSix\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "test");
  g_assert_nonnull (instance);
  g_autoptr (MeshJavaInstallList) runtimes = mesh_java_install_list_new (settings, NULL, NULL);
  MeshPageSpec instance_spec = mesh_instance_settings_page_new (instance, settings, runtimes, NULL, NULL, 2048, NULL, NULL);
  g_autoptr (GtkWidget) instance_page = g_object_ref_sink (instance_spec.content);
  GtkWidget *override = find_preferences_row (instance_page, "Override the global launch method");
  g_assert_true (ADW_IS_SWITCH_ROW (override));
  adw_switch_row_set_active (ADW_SWITCH_ROW (override), TRUE);
  method = find_preferences_row (instance_page, "Launch method");
  g_assert_true (ADW_IS_COMBO_ROW (method));
  adw_combo_row_set_selected (ADW_COMBO_ROW (method), MESH_MINECRAFT_LAUNCH_LAUNCHER_PART);
  g_assert_true (instance_spec.apply (instance_page, &error));
  g_assert_no_error (error);
  g_autofree gchar *configured = mesh_instance_setting_string (instance, "MCLaunchMethod", "");
  g_assert_cmpstr (configured, ==, mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_LAUNCHER_PART));
  adw_switch_row_set_active (ADW_SWITCH_ROW (override), FALSE);
  g_assert_true (instance_spec.apply (instance_page, &error));
  g_assert_no_error (error);
  configured = mesh_instance_setting_string (instance, "MCLaunchMethod", "");
  g_assert_cmpstr (configured, ==, mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_LAUNCHER_PART));
  g_clear_object (&instance_page);
  g_clear_object (&instance);
  g_clear_object (&instances);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

int
main (int argc, char **argv)
{
  g_autofree gchar *executable = g_canonicalize_filename (argv[0], NULL);
  test_executable = executable;
  g_test_init (&argc, &argv, NULL);
  display_available = gtk_init_check ();
  if (g_getenv ("MESHMC_TEST_REQUIRE_DISPLAY") != NULL)
    g_assert_true (display_available);
  if (display_available)
    adw_init ();
  g_test_add_func ("/settings-ui/java-memory-limits", java_memory_limits);
  g_test_add_func ("/settings-ui/window-dimensions", window_dimensions);
  g_test_add_func ("/settings-ui/system-appearance-and-setup", system_appearance_and_setup);
  g_test_add_func ("/settings-ui/console-font-updates", console_font_updates);
  g_test_add_func ("/settings-ui/launch-method", launch_method_settings);
  return g_test_run ();
}

#include <epoxy/gl.h>

#include "FileSystem.h"
#include "MMCZip.h"
#include "minecraft/MinecraftInstance.h"
#include "skins/SkinWidget.h"
#include "ui/Dialogs.h"
#include "ui/Pages.h"
#include "ui/pages/modplatform/PackBrowserPage.h"

static gboolean display_available;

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
find_widget (GtkWidget *root, GType type, const gchar *name)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (root, type) && (!name || g_strcmp0 (gtk_widget_get_name (root), name) == 0))
    return root;
  for (GtkWidget *child = gtk_widget_get_first_child (root); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find_widget (child, type, name);
      if (found)
        return found;
    }
  return NULL;
}

static void
iterate (void)
{
  while (g_main_context_iteration (NULL, FALSE)) {}
}

static gboolean
requires_display (gboolean mapped)
{
  if (!display_available)
    {
      g_test_skip ("GTK display unavailable");
      return FALSE;
    }
#ifdef __APPLE__
  if (mapped && !g_getenv ("MESHMC_TEST_PRESENT_WINDOWS"))
    {
      g_test_skip ("Set MESHMC_TEST_PRESENT_WINDOWS=1 in a macOS desktop session to present native test windows");
      return FALSE;
    }
#else
  (void) mapped;
#endif
  return TRUE;
}

static void
assert_side_toolbar (GtkWidget *page, const gchar *name)
{
  GtkWidget *bar = find_widget (page, GTK_TYPE_BOX, name);
  g_assert_nonnull (bar);
  g_assert_cmpint (gtk_orientable_get_orientation (GTK_ORIENTABLE (bar)), ==, GTK_ORIENTATION_VERTICAL);
  GtkWidget *scroll = gtk_widget_get_ancestor (bar, GTK_TYPE_SCROLLED_WINDOW);
  g_assert_true (scroll == gtk_widget_get_last_child (page));
}

static void
version_and_log (void)
{
  if (!requires_display (FALSE))
    return;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-instance-ui-XXXXXX", NULL);
  g_assert_nonnull (root);
  put (root, "instances/test/instance.cfg", "InstanceType=OneSix\nname=Fixture\nlastLaunchTime=1780000000000\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":["
    "{\"uid\":\"net.minecraft\",\"important\":true},"
    "{\"uid\":\"net.fabricmc.fabric-loader\",\"version\":\"0.16.0\"}]}");
  put (root, "instances/test/patches/net.minecraft.json",
    "{\"uid\":\"net.minecraft\",\"name\":\"Minecraft\",\"version\":\"1.20.1\",\"type\":\"release\"}");
  put (root, "instances/test/.minecraft/logs/latest.log", "[main/INFO]: previous launch\n");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "test");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  g_autoptr (MeshMetaSource) meta_source = mesh_meta_source_new (NULL, NULL, NULL, NULL, NULL);
  g_autoptr (MeshMetaIndex) metadata = mesh_meta_index_new (meta_source);
  MeshMinecraftInstance *game = MESH_MINECRAFT_INSTANCE (instance);
  MeshPageSpec version = mesh_version_page_new (game, settings, metadata, NULL, NULL, NULL);
  g_autoptr (GtkWidget) page = g_object_ref_sink (version.content);
  assert_side_toolbar (page, "versionToolBar");
  GtkWidget *toolbar = find_widget (page, GTK_TYPE_BOX, "versionToolBar");

  GtkListView *list = GTK_LIST_VIEW (find_widget (page, GTK_TYPE_LIST_VIEW, NULL));
  GtkSingleSelection *selection = GTK_SINGLE_SELECTION (gtk_list_view_get_model (list));
  gtk_single_selection_set_selected (selection, 1);
  GtkWidget *neo = NULL;
  for (GtkWidget *button = gtk_widget_get_first_child (toolbar); button; button = gtk_widget_get_next_sibling (button))
    if (GTK_IS_ACTIONABLE (button) && g_strcmp0 (gtk_actionable_get_action_name (GTK_ACTIONABLE (button)),
                                               "version-page.neoforge") == 0)
      neo = button;
  g_assert_nonnull (neo);
  g_assert_false (gtk_widget_is_sensitive (neo));
  g_assert_true (gtk_widget_activate_action (page, "version-page.up", NULL));
  g_assert_cmpuint (gtk_single_selection_get_selected (selection), ==, 0);
  g_assert_true (gtk_widget_activate_action (page, "version-page.down", NULL));
  g_assert_cmpuint (gtk_single_selection_get_selected (selection), ==, 1);
  MeshPackProfile *profile = mesh_minecraft_instance_profile (game);
  g_autoptr (MeshComponent) component = g_list_model_get_item (mesh_pack_profile_model (profile), 1);
  g_assert_cmpstr (mesh_component_uid (component), ==, "net.fabricmc.fabric-loader");

  MeshPageSpec log = mesh_log_page_new (instance, settings, NULL, NULL, NULL, NULL);
  g_autoptr (GtkWidget) log_page = g_object_ref_sink (log.content);
  g_assert_true (log.should_display (log_page));
  MeshLogModel *model = mesh_log_view_model (gtk_widget_get_first_child (log_page));
  g_assert_nonnull (model);
  g_autofree gchar *history = mesh_log_model_to_text (model);
  g_assert_nonnull (strstr (history, "previous launch"));
  mesh_log_model_clear (model);
  g_assert_true (log.should_display (log_page));

  MeshModFolder *mods = mesh_minecraft_instance_mods (game, MESH_MINECRAFT_MODS);
  g_assert_nonnull (mods);
  MeshPageSpec mods_page = mesh_mod_folder_page_new (instance, mods, settings, "mods", "Loader mods", "Loader-mods",
    MESH_CONTENT_MOD, metadata, NULL, NULL);
  MeshPageSpec worlds_page = mesh_world_list_page_new (instance, mesh_minecraft_instance_worlds (game, NULL),
    settings, metadata, NULL, NULL, NULL, NULL);
  MeshPageSpec servers = mesh_servers_page_new (instance, NULL, NULL);
  g_autofree gchar *shots = g_build_filename (root, "screenshots", NULL);
  MeshPageSpec screenshots = mesh_screenshots_page_new (shots, NULL);
  GtkWidget *tool_pages[] = { mods_page.content, worlds_page.content, servers.content, screenshots.content };
  const gchar *toolbar_names[] = { "actionsToolbar", "worldToolBar", "serversToolBar", "screenshotsToolBar" };
  for (guint i = 0; i < G_N_ELEMENTS (tool_pages); ++i)
    {
      g_autoptr (GtkWidget) widget = g_object_ref_sink (tool_pages[i]);
      assert_side_toolbar (widget, toolbar_names[i]);
    }
  g_assert_true (mesh_fs_remove (root, NULL));
}

typedef struct
{
  gboolean finished;
  gchar *icon;
} Chosen;

static void
icon_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  Chosen *chosen = data;
  g_autoptr (GError) error = NULL;
  chosen->icon = mesh_icon_picker_dialog_finish (result, &error);
  g_assert_no_error (error);
  chosen->finished = TRUE;
}

static void
instance_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  MeshInstanceTask **task = data;
  g_autoptr (GError) error = NULL;
  *task = mesh_new_instance_dialog_finish (result, &error);
  g_assert_no_error (error);
}

static void
new_instance_and_icons (void)
{
  if (!requires_display (TRUE))
    return;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-new-instance-ui-XXXXXX", NULL);
  g_assert_nonnull (root);
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autofree gchar *icons_path = g_build_filename (root, "icons", NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icons_path, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr (GdkPixbuf) image = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 16, 16);
  gdk_pixbuf_fill (image, 0xee2211ff);
  g_autofree gchar *source = g_build_filename (root, "fixture.png", NULL);
  g_assert_true (gdk_pixbuf_save (image, source, "png", &error, NULL));
  g_assert_true (mesh_icon_list_install (icons, source, "fixture", &error));
  g_assert_no_error (error);

  GtkWindow *window = mesh_new_instance_dialog_new (NULL, instances, icons, NULL, NULL);
  MeshPageSpec import = mesh_import_page_new (window);
  mesh_new_instance_dialog_add_page (window, &import);
  g_autoptr (GListStore) projects = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
  MeshPackCatalogControls catalog =
    mesh_pack_catalog_controls_new (G_LIST_MODEL (projects), NULL, NULL, "InstanceUiTest|", "test", TRUE, TRUE);
  MeshPageSpec pack = { .id = "pack", .title = "Packs", .content = catalog.widget };
  mesh_new_instance_dialog_add_page (window, &pack);
  GtkWidget *wide = gtk_label_new ("");
  gtk_widget_set_size_request (wide, 1000, 640);
  MeshPageSpec other = { .id = "wide", .title = "Wide", .content = wide };
  mesh_new_instance_dialog_add_page (window, &other);
  g_autoptr (MeshInstanceTask) import_task = NULL;
  mesh_new_instance_dialog_choose (window, "import", instance_chosen, &import_task);
  iterate ();
  g_assert_true (gtk_widget_get_mapped (import.content));
  g_assert_false (gtk_widget_get_mapped (wide));
  g_assert_cmpint (gtk_widget_get_width (GTK_WIDGET (window)), <, 1000);
  g_assert_cmpint (gtk_widget_get_height (GTK_WIDGET (window)), <, 640);

  GtkListBox *sidebar = GTK_LIST_BOX (find_widget (GTK_WIDGET (window), GTK_TYPE_LIST_BOX, "pageList"));
  g_assert_nonnull (sidebar);
  gtk_list_box_select_row (sidebar, gtk_list_box_get_row_at_index (sidebar, 1));
  GtkPaned *panes = GTK_PANED (find_widget (pack.content, GTK_TYPE_PANED, NULL));
  g_assert_nonnull (panes);
  gint width = 0;
  for (guint i = 0; i < 60; ++i)
    {
      iterate ();
      width = gtk_widget_get_width (GTK_WIDGET (panes));
      if (width > 0 && ABS (width / 2 - gtk_paned_get_position (panes)) <= 2)
        break;
      g_usleep (10000);
    }
  g_assert_cmpint (width, >, 0);
  g_assert_cmpint (ABS (width / 2 - gtk_paned_get_position (panes)), <=, 2);
  gtk_list_box_select_row (sidebar, gtk_list_box_get_row_at_index (sidebar, 0));
  iterate ();

  Chosen chosen = { 0 };
  mesh_icon_picker_dialog_choose (import.content, icons, NULL, "fixture", NULL, icon_chosen, &chosen);
  iterate ();
  AdwDialog *dialog = adw_window_get_visible_dialog (ADW_WINDOW (window));
  g_assert_true (ADW_IS_ALERT_DIALOG (dialog));
  GtkWidget *grid = find_widget (GTK_WIDGET (dialog), GTK_TYPE_GRID_VIEW, NULL);
  g_assert_nonnull (grid);
  GtkSingleSelection *selection = GTK_SINGLE_SELECTION (gtk_grid_view_get_model (GTK_GRID_VIEW (grid)));
  MeshIcon *selected = gtk_single_selection_get_selected_item (selection);
  g_assert_nonnull (selected);
  g_assert_cmpstr (mesh_icon_key (selected), ==, "fixture");
  g_signal_emit_by_name (grid, "activate", gtk_single_selection_get_selected (selection));
  for (guint i = 0; i < 60 && !chosen.finished; ++i)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_true (chosen.finished);
  g_assert_cmpstr (chosen.icon, ==, "fixture");
  g_free (chosen.icon);
  g_autofree gchar *archive = g_build_filename (root, "Local fixture.zip", NULL);
  g_autoptr (GBytes) config = g_bytes_new_static ("InstanceType=OneSix\n", sizeof ("InstanceType=OneSix\n") - 1);
  const MeshZipEntry entry = { .name = "instance.cfg", .contents = config };
  g_assert_true (mesh_zip_write (archive, &entry, 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  mesh_import_page_set_url (import.content, archive);
  iterate ();
  GtkWidget *accept = gtk_window_get_default_widget (window);
  g_assert_true (gtk_widget_is_sensitive (accept));
  g_signal_emit_by_name (accept, "clicked");
  iterate ();
  g_assert_nonnull (import_task);
  g_assert_cmpstr (mesh_instance_task_options (import_task)->name, ==, "Local fixture");
  g_assert_true (mesh_fs_remove (root, NULL));
}

static void
skin_render (void)
{
  if (!requires_display (TRUE))
    return;
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 350, 350);
  GtkWidget *widget = mesh_skin_widget_new ();
  adw_window_set_content (ADW_WINDOW (window), widget);
  g_autoptr (GdkPixbuf) skin = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 64, 64);
  g_autoptr (GdkPixbuf) face = gdk_pixbuf_new_subpixbuf (skin, 8, 8, 8, 8);
  g_autoptr (GdkPixbuf) cover = gdk_pixbuf_new_subpixbuf (skin, 40, 8, 8, 8);
  gdk_pixbuf_fill (skin, 0);
  gdk_pixbuf_fill (face, 0x0000ffff);
  gdk_pixbuf_fill (cover, 0xff000080);
  mesh_skin_widget_set_all (MESH_SKIN_WIDGET (widget), MESH_SKIN_CLASSIC, skin, NULL);
  gtk_window_present (window);
  iterate ();
  GtkGLArea *area = GTK_GL_AREA (widget);
  gtk_gl_area_make_current (area);
  const GError *error = gtk_gl_area_get_error (area);
  if (error)
    {
      g_test_skip (error->message);
      gtk_window_destroy (window);
      return;
    }
  gtk_gl_area_attach_buffers (area);
  gboolean drawn = FALSE;
  g_signal_emit_by_name (area, "render", gtk_gl_area_get_context (area), &drawn);
  g_assert_true (drawn);
  GLint viewport[4];
  glGetIntegerv (GL_VIEWPORT, viewport);
  guint8 pixel[4];
  glReadPixels (viewport[2] / 2, viewport[3] * 5 / 6, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_cmpuint (pixel[0], >=, 127);
  g_assert_cmpuint (pixel[0], <=, 129);
  g_assert_cmpuint (pixel[2], >=, 126);
  g_assert_cmpuint (pixel[2], <=, 128);
  g_assert_cmpuint (pixel[3], ==, 255);
  gtk_window_destroy (window);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#ifdef __APPLE__
  if (g_getenv ("MESHMC_TEST_PRESENT_WINDOWS"))
    g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);
#endif
  display_available = gtk_init_check ();
  if (display_available)
    adw_init ();
  g_test_add_func ("/instance-ui/version-and-log", version_and_log);
  g_test_add_func ("/instance-ui/new-instance-and-icons", new_instance_and_icons);
  g_test_add_func ("/instance-ui/skin-render", skin_render);
  return g_test_run ();
}

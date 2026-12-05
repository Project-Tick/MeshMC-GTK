#include "mesh-pages.h"

static void
setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_label_set_selectable (GTK_LABEL (label), TRUE);
  gtk_list_item_set_child (item, label);
}

static void
bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer value_column)
{
  (void) factory;
  MeshGameOption *option = gtk_list_item_get_item (item);
  const gchar *text = value_column ? mesh_game_option_value (option) : mesh_game_option_key (option);
  gtk_label_set_text (GTK_LABEL (gtk_list_item_get_child (item)), text);
}

static void
append_column (GtkColumnView *table, const gchar *title, gboolean value_column)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (setup), NULL);
  g_signal_connect (factory, "bind", G_CALLBACK (bind), GINT_TO_POINTER (value_column));
  g_autoptr (GtkColumnViewColumn) column = gtk_column_view_column_new (title, factory);
  gtk_column_view_column_set_resizable (column, TRUE);
  gtk_column_view_column_set_expand (column, value_column);
  gtk_column_view_append_column (table, column);
}

static void
opened (GtkWidget *page)
{
  MeshGameOptions *options = g_object_get_data (G_OBJECT (page), "mesh-game-options");
  mesh_game_options_reload (options, NULL);
}

MeshPageSpec
mesh_game_options_page_new (MeshMinecraftInstance *instance)
{
  MeshGameOptions *options = mesh_minecraft_instance_options (instance);
  GtkWidget *page = gtk_scrolled_window_new ();
  GtkNoSelection *selection = gtk_no_selection_new (g_object_ref (mesh_game_options_model (options)));
  GtkColumnView *table = GTK_COLUMN_VIEW (gtk_column_view_new (GTK_SELECTION_MODEL (selection)));
  append_column (table, mesh_tr_context ("GameOptionsModel|", "Key"), FALSE);
  append_column (table, mesh_tr_context ("GameOptionsModel|", "Value"), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (page), GTK_WIDGET (table));
  g_object_set_data_full (G_OBJECT (page), "mesh-game-options", g_object_ref (options), g_object_unref);
  return (MeshPageSpec){ .id = "gameoptions", .title = mesh_tr_context ("GameOptionsPage|", "Game Options"), .help = "Game-Options-management", .opened = opened, .content = page };
}

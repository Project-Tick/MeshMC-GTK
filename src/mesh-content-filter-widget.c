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

#include "mesh-widgets.h"

typedef struct
{
  GtkBox *body;
  GtkBox *categories;
  GtkBox *loaders;
  GtkBox *extra_loaders;
  GtkBox *channels;
  GtkCheckButton *all_versions;
  GtkCheckButton *hide_installed;
  GtkCheckButton *client;
  GtkCheckButton *server;
  GtkCheckButton *open_source;
  GtkWidget *multi_version;
  GtkDropDown *single_version;
  MeshVersionList *versions;
  GCancellable *load;
  gchar *instance_version;
  GStrv selected_versions;
  GStrv selected_loaders;
  GStrv selected_categories;
  gboolean rebuilding_versions;
  gboolean filled;
  MeshContentFilterChanged changed;
  gpointer changed_data;
} ContentFilter;

static ContentFilter *
filter_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-content-filter");
}

static void
free_filter (gpointer data)
{
  ContentFilter *filter = data;
  if (filter->load)
    g_cancellable_cancel (filter->load);
  g_clear_object (&filter->load);
  g_clear_object (&filter->versions);
  g_free (filter->instance_version);
  g_strfreev (filter->selected_versions);
  g_strfreev (filter->selected_loaders);
  g_strfreev (filter->selected_categories);
  g_free (filter);
}

static GtkBox *
group_new (GtkBox *parent, const gchar *title)
{
  GtkWidget *group = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *label = gtk_label_new (g_dpgettext2 (GETTEXT_PACKAGE, "ContentFilterWidget|", title));
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_widget_add_css_class (label, "heading");
  gtk_box_append (GTK_BOX (group), label);
  gtk_box_append (parent, group);
  return GTK_BOX (group);
}

static gboolean
checked (GtkCheckButton *button)
{
  return button && gtk_check_button_get_active (button);
}

static void
emit_changed (GtkWidget *widget, gboolean search)
{
  ContentFilter *filter = filter_widgets (widget);
  if (filter->changed)
    filter->changed (widget, search, filter->changed_data);
}

static void
search_changed (GtkCheckButton *button, GtkWidget *widget)
{
  (void) button;
  emit_changed (widget, TRUE);
}

static void
view_changed (GtkCheckButton *button, GtkWidget *widget)
{
  (void) button;
  emit_changed (widget, FALSE);
}

static GtkCheckButton *
add_check (GtkBox *group, const gchar *label, const gchar *id, gboolean active, GtkWidget *widget, GCallback callback)
{
  GtkWidget *button = gtk_check_button_new_with_label (label);
  gtk_check_button_set_active (GTK_CHECK_BUTTON (button), active);
  g_object_set_data_full (G_OBJECT (button), "mesh-filter-id", g_strdup (id), g_free);
  gtk_box_append (group, button);
  if (callback)
    g_signal_connect_object (button, "toggled", callback, widget, 0);
  return GTK_CHECK_BUTTON (button);
}

static GStrv
active_ids (GtkBox *first, GtkBox *second)
{
  GPtrArray *ids = g_ptr_array_new_with_free_func (g_free);
  GtkBox *groups[] = { first, second };
  for (guint i = 0; i < G_N_ELEMENTS (groups); ++i)
    {
      if (!groups[i])
        continue;
      for (GtkWidget *child = gtk_widget_get_first_child (GTK_WIDGET (groups[i])); child;
           child = gtk_widget_get_next_sibling (child))
        if (GTK_IS_CHECK_BUTTON (child) && checked (GTK_CHECK_BUTTON (child)))
          {
            const gchar *id = g_object_get_data (G_OBJECT (child), "mesh-filter-id");
            if (id)
              g_ptr_array_add (ids, g_strdup (id));
          }
    }
  g_ptr_array_add (ids, NULL);
  return (GStrv) g_ptr_array_free (ids, FALSE);
}

static GStrv
selected_versions (ContentFilter *filter)
{
  if (filter->multi_version)
    return mesh_check_combo_box_checked (filter->multi_version);
  GStrv selected = g_new0 (gchar *, 2);
  guint position = gtk_drop_down_get_selected (filter->single_version);
  GtkStringObject *item = gtk_drop_down_get_selected_item (filter->single_version);
  if (position != 0 && item)
    selected[0] = g_strdup (gtk_string_object_get_string (item));
  return selected;
}

static void
multi_version_changed (GtkWidget *combo, const gchar *const *versions, gpointer data)
{
  (void) combo;
  (void) versions;
  GtkWidget *widget = data;
  if (!filter_widgets (widget)->rebuilding_versions)
    emit_changed (widget, TRUE);
}

static void
single_version_changed (GtkDropDown *drop, GParamSpec *property, GtkWidget *widget)
{
  (void) drop;
  (void) property;
  if (!filter_widgets (widget)->rebuilding_versions)
    emit_changed (widget, TRUE);
}

static gint
by_release (gconstpointer a, gconstpointer b)
{
  gint64 left = mesh_meta_version_released (*(MeshMetaVersion *const *) a);
  gint64 right = mesh_meta_version_released (*(MeshMetaVersion *const *) b);
  return (right > left) - (right < left);
}

static void
refresh_versions (GtkWidget *widget)
{
  ContentFilter *filter = filter_widgets (widget);
  g_auto (GStrv) before = selected_versions (filter);
  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GPtrArray) names = g_ptr_array_new ();
  GListModel *items = filter->versions ? mesh_version_list_model (filter->versions) : NULL;
  for (guint i = 0; items && i < g_list_model_get_n_items (items); ++i)
    {
      MeshBaseVersion *item = g_list_model_get_item (items, i);
      if (checked (filter->all_versions) || g_strcmp0 (mesh_base_version_type_name (item), "release") == 0)
        g_ptr_array_add (entries, item);
      else
        g_object_unref (item);
    }
  g_ptr_array_sort (entries, by_release);
  for (guint i = 0; i < entries->len; ++i)
    {
      const gchar *name = mesh_base_version_descriptor (g_ptr_array_index (entries, i));
      if (name && *name)
        g_ptr_array_add (names, (gpointer) name);
    }
  if (filter->instance_version && *filter->instance_version &&
      !g_ptr_array_find_with_equal_func (names, filter->instance_version, g_str_equal, NULL))
    g_ptr_array_insert (names, 0, filter->instance_version);

  filter->rebuilding_versions = TRUE;
  const gchar *wanted = !filter->filled ? filter->instance_version : before[0];
  if (filter->multi_version)
    {
      g_ptr_array_add (names, NULL);
      mesh_check_combo_box_set_items (filter->multi_version, (const gchar *const *) names->pdata);
      if (!filter->filled && wanted && *wanted)
        mesh_check_combo_box_set_checked (filter->multi_version, (const gchar *const[]){ wanted, NULL });
    }
  else
    {
      guint row = 0;
      if (wanted && g_ptr_array_find_with_equal_func (names, wanted, g_str_equal, &row))
        ++row;
      else
        row = 0;
      g_ptr_array_insert (names, 0, (gpointer) C_ ("ContentFilterWidget|", "All Versions"));
      g_ptr_array_add (names, NULL);
      g_autoptr (GtkStringList) model = gtk_string_list_new ((const gchar *const *) names->pdata);
      gtk_drop_down_set_model (filter->single_version, G_LIST_MODEL (model));
      gtk_drop_down_set_selected (filter->single_version, row);
    }
  filter->filled = TRUE;
  filter->rebuilding_versions = FALSE;
  g_auto (GStrv) after = selected_versions (filter);
  if (!g_strv_equal ((const gchar *const *) before, (const gchar *const *) after))
    emit_changed (widget, TRUE);
}

static void
all_versions_toggled (GtkCheckButton *button, GtkWidget *widget)
{
  (void) button;
  refresh_versions (widget);
}

static void
versions_changed (GListModel *model, guint position, guint removed, guint added, GtkWidget *widget)
{
  (void) model;
  (void) position;
  (void) removed;
  (void) added;
  refresh_versions (widget);
}

static void
loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  if (!mesh_version_list_load_finish (MESH_VERSION_LIST (source), result, &error) &&
      !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    g_debug ("Minecraft version filter: %s", error->message);
}

static void
reveal_loaders (GtkButton *button, GtkWidget *widget)
{
  gtk_widget_set_visible (GTK_WIDGET (filter_widgets (widget)->extra_loaders), TRUE);
  gtk_widget_set_visible (GTK_WIDGET (button), FALSE);
}

static void
build_loaders (GtkWidget *widget, const gchar *instance_loader)
{
  ContentFilter *filter = filter_widgets (widget);
  filter->loaders = group_new (filter->body, NC_ ("ContentFilterWidget|", "Loaders"));
  filter->extra_loaders = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 6));
  const gchar *const ids[] = { "neoforge", "forge", "fabric", "quilt", "liteloader", "babric",
                               "bta-babric", "legacy-fabric", "ornithe", "rift" };
  const gchar *const labels[] = { NC_ ("ContentFilterWidget|", "NeoForge"), NC_ ("ContentFilterWidget|", "Forge"), NC_ ("ContentFilterWidget|", "Fabric"), NC_ ("ContentFilterWidget|", "Quilt"), NC_ ("ContentFilterWidget|", "LiteLoader"), NC_ ("ContentFilterWidget|", "Babric"),
                                  NC_ ("ContentFilterWidget|", "BTA (Babric)"), NC_ ("ContentFilterWidget|", "Legacy Fabric"), NC_ ("ContentFilterWidget|", "Ornithe"), NC_ ("ContentFilterWidget|", "Rift") };
  for (guint i = 0; i < G_N_ELEMENTS (ids); ++i)
    add_check (i < 4 ? filter->loaders : filter->extra_loaders, g_dpgettext2 (GETTEXT_PACKAGE, "ContentFilterWidget|", labels[i]), ids[i],
               g_strcmp0 (ids[i], instance_loader) == 0, widget, G_CALLBACK (search_changed));
  GtkWidget *more = gtk_button_new_with_label (C_ ("ContentFilterWidget|", "Show More"));
  gtk_widget_set_halign (more, GTK_ALIGN_START);
  gtk_box_append (filter->loaders, more);
  g_signal_connect_object (more, "clicked", G_CALLBACK (reveal_loaders), widget, 0);
  gtk_widget_set_visible (GTK_WIDGET (filter->extra_loaders), FALSE);
  gtk_box_append (filter->loaders, GTK_WIDGET (filter->extra_loaders));
}

GtkWidget *
mesh_content_filter_widget_new (MeshContentType type, const gchar *version, const gchar *loader, gboolean extended, MeshMetaIndex *metadata)
{
  GtkWidget *widget = gtk_scrolled_window_new ();
  ContentFilter *filter = g_new0 (ContentFilter, 1);
  filter->instance_version = g_strdup (version);
  filter->body = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 12));
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (widget), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (widget), GTK_WIDGET (filter->body));
  g_object_set_data_full (G_OBJECT (widget), "mesh-content-filter", filter, free_filter);
  filter->categories = group_new (filter->body, NC_ ("ContentFilterWidget|", "Categories"));
  gtk_widget_set_visible (GTK_WIDGET (filter->categories), FALSE);

  const gboolean uses_loader = mesh_content_type_uses_loader (type);
  if (uses_loader)
    build_loaders (widget, loader);

  GtkBox *versions = group_new (filter->body, NC_ ("ContentFilterWidget|", "Versions"));
  filter->all_versions = add_check (versions, C_ ("ContentFilterWidget|", "Show all versions"), NULL, FALSE,
                                    widget, G_CALLBACK (all_versions_toggled));
  gtk_widget_set_tooltip_text (GTK_WIDGET (filter->all_versions), C_ ("ContentFilterWidget|", "Also offer snapshots and other pre-release versions."));
  if (extended)
    {
      filter->multi_version = mesh_check_combo_box_new (C_ ("ContentFilterWidget|", "All Versions"));
      gtk_widget_set_tooltip_text (filter->multi_version, C_ ("ContentFilterWidget|", "Tick every Minecraft version the search should cover. With none ticked, every version is searched."));
      mesh_check_combo_box_set_changed (filter->multi_version, multi_version_changed, widget);
      gtk_box_append (versions, filter->multi_version);
    }
  else
    {
      filter->single_version = GTK_DROP_DOWN (gtk_drop_down_new (NULL, NULL));
      gtk_widget_set_tooltip_text (GTK_WIDGET (filter->single_version), C_ ("ContentFilterWidget|", "Which Minecraft version to search for. \"All Versions\" is how a project that has not been updated yet is found."));
      g_signal_connect_object (filter->single_version, "notify::selected", G_CALLBACK (single_version_changed), widget, 0);
      gtk_box_append (versions, GTK_WIDGET (filter->single_version));
    }

  if (extended && uses_loader)
    {
      GtkBox *environments = group_new (filter->body, NC_ ("ContentFilterWidget|", "Environments"));
      filter->client = add_check (environments, C_ ("ContentFilterWidget|", "Client"), NULL, FALSE, widget, G_CALLBACK (search_changed));
      filter->server = add_check (environments, C_ ("ContentFilterWidget|", "Server"), NULL, FALSE, widget, G_CALLBACK (search_changed));
    }
  filter->hide_installed = add_check (filter->body, C_ ("ContentFilterWidget|", "Hide installed items"), NULL, FALSE, widget, G_CALLBACK (view_changed));
  gtk_widget_set_tooltip_text (GTK_WIDGET (filter->hide_installed), C_ ("ContentFilterWidget|", "Leave out results that are already in this instance."));
  if (extended)
    {
      filter->open_source = add_check (filter->body, C_ ("ContentFilterWidget|", "Open source only"), NULL, FALSE, widget, G_CALLBACK (search_changed));
      gtk_widget_set_tooltip_text (GTK_WIDGET (filter->open_source), C_ ("ContentFilterWidget|", "Only show projects published under a licence the provider recognises as open source."));
    }
  filter->channels = group_new (filter->body, NC_ ("ContentFilterWidget|", "Release type"));
  add_check (filter->channels, C_ ("ContentFilterWidget|", "Release"), "release", TRUE, widget, G_CALLBACK (view_changed));
  add_check (filter->channels, C_ ("ContentFilterWidget|", "Beta"), "beta", TRUE, widget, G_CALLBACK (view_changed));
  add_check (filter->channels, C_ ("ContentFilterWidget|", "Alpha"), "alpha", TRUE, widget, G_CALLBACK (view_changed));
  add_check (filter->channels, C_ ("ContentFilterWidget|", "Unknown"), "", TRUE, widget, G_CALLBACK (view_changed));

  if (metadata)
    {
      filter->versions = MESH_VERSION_LIST (mesh_meta_index_get (metadata, "net.minecraft"));
      if (filter->versions)
        {
          GListModel *items = mesh_version_list_model (filter->versions);
          g_signal_connect_object (items, "items-changed", G_CALLBACK (versions_changed), widget, 0);
          filter->load = g_cancellable_new ();
          mesh_version_list_load_async (filter->versions, filter->load, loaded, NULL);
        }
    }
  refresh_versions (widget);
  return widget;
}

void
mesh_content_filter_widget_set_changed (GtkWidget *widget, MeshContentFilterChanged changed, gpointer data)
{
  ContentFilter *filter = filter_widgets (widget);
  filter->changed = changed;
  filter->changed_data = data;
}

static gchar *
category_label (const gchar *name)
{
  GString *label = g_string_new (NULL);
  gboolean start = TRUE;
  for (const gchar *p = name; *p; p = g_utf8_next_char (p))
    {
      gunichar ch = g_utf8_get_char (p);
      if (ch == '-')
        ch = ' ';
      g_string_append_unichar (label, start ? g_unichar_toupper (ch) : ch);
      start = g_unichar_isspace (ch);
    }
  return g_string_free_and_steal (label);
}

void
mesh_content_filter_widget_set_categories (GtkWidget *widget, GPtrArray *categories)
{
  ContentFilter *filter = filter_widgets (widget);
  g_auto (GStrv) before = active_ids (filter->categories, NULL);
  GtkWidget *last;
  while (GTK_IS_CHECK_BUTTON ((last = gtk_widget_get_last_child (GTK_WIDGET (filter->categories)))))
    gtk_box_remove (filter->categories, last);
  for (guint i = 0; categories && i < categories->len; ++i)
    {
      const MeshContentCategory *category = g_ptr_array_index (categories, i);
      g_autofree gchar *label = category_label (category->name);
      add_check (filter->categories, label, category->id, g_strv_contains ((const gchar *const *) before, category->id),
                 widget, G_CALLBACK (search_changed));
    }
  gtk_widget_set_visible (GTK_WIDGET (filter->categories), categories && categories->len);
  g_auto (GStrv) after = active_ids (filter->categories, NULL);
  if (!g_strv_equal ((const gchar *const *) before, (const gchar *const *) after))
    emit_changed (widget, TRUE);
}

MeshContentFilters
mesh_content_filter_widget_search (GtkWidget *widget)
{
  ContentFilter *filter = filter_widgets (widget);
  g_strfreev (filter->selected_versions);
  filter->selected_versions = selected_versions (filter);
  g_strfreev (filter->selected_loaders);
  filter->selected_loaders = active_ids (filter->loaders, filter->extra_loaders);
  g_strfreev (filter->selected_categories);
  filter->selected_categories = active_ids (filter->categories, NULL);
  gboolean client = checked (filter->client);
  gboolean server = checked (filter->server);
  return (MeshContentFilters){
    .game_versions = (const gchar *const *) filter->selected_versions,
    .loaders = (const gchar *const *) filter->selected_loaders,
    .category_ids = (const gchar *const *) filter->selected_categories,
    .side = client ? (server ? MESH_CONTENT_SIDE_UNIVERSAL : MESH_CONTENT_SIDE_CLIENT)
                   : (server ? MESH_CONTENT_SIDE_SERVER : MESH_CONTENT_SIDE_ANY),
    .open_source_only = checked (filter->open_source),
  };
}

gboolean
mesh_content_filter_widget_allows_channel (GtkWidget *widget, const gchar *channel)
{
  g_auto (GStrv) channels = active_ids (filter_widgets (widget)->channels, NULL);
  return g_strv_contains ((const gchar *const *) channels, channel ? channel : "");
}

gboolean
mesh_content_filter_widget_hides_installed (GtkWidget *widget)
{
  return checked (filter_widgets (widget)->hide_installed);
}

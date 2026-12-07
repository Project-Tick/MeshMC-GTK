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

#include "mesh-desktop-services.h"
#include "mesh-theme.h"
#include "mesh-widgets.h"

typedef struct
{
  gchar *id;
  gchar *title;
  gchar *help, *icon_name;
  GtkImage *icon_image;
  GIcon *icon;
  GtkWidget *content;
  GtkListBoxRow *row;
  gboolean (*should_display) (GtkWidget *);
  gboolean (*apply) (GtkWidget *, GError **);
  void (*opened) (GtkWidget *);
  void (*closed) (GtkWidget *);
} Page;

typedef struct
{
  GPtrArray *pages;
  GtkWidget *sidebar, *body;
  GtkListBox *list;
  GtkStack *stack;
  GtkWidget *empty;
  GtkLabel *header;
  GtkImage *icon;
  AdwNavigationSplitView *navigation;
  AdwNavigationPage *detail;
  Page *current;
  gulong selection_handler, theme_handler;
  MeshThemeManager *themes;
  void (*changed) (GtkWidget *, GtkWidget *, GtkWidget *, gpointer);
  gboolean (*request_close) (GtkWidget *, gpointer);
  gpointer callback_data;
} PageWidgets;

static PageWidgets *
page_widgets (GtkWidget *container)
{
  return g_object_get_data (G_OBJECT (container), "mesh-page-container");
}

static void
page_free (gpointer data)
{
  Page *page = data;
  g_free (page->id);
  g_free (page->title);
  g_free (page->help);
  g_free (page->icon_name);
  g_clear_object (&page->icon);
  g_free (page);
}

static void
page_widgets_free (gpointer data)
{
  PageWidgets *view = data;
  g_clear_weak_pointer (&view->stack);
  g_ptr_array_unref (view->pages);
  g_clear_object (&view->themes);
  g_free (view);
}

static void
show_icon (PageWidgets *view, Page *page, GtkImage *image)
{
  if (page && view->themes && page->icon_name)
    {
      gint size = gtk_image_get_pixel_size (image);
      g_autoptr (GdkPaintable) found = mesh_theme_manager_lookup_icon (view->themes, page->icon_name, size,
                                                                       gtk_widget_get_scale_factor (GTK_WIDGET (image)));
      if (found)
        gtk_image_set_from_paintable (image, found);
      else if (page->icon)
        gtk_image_set_from_gicon (image, page->icon);
      else
        gtk_image_clear (image);
    }
  else if (page && page->icon)
    gtk_image_set_from_gicon (image, page->icon);
  else
    gtk_image_clear (image);
}

static void
theme_applied (MeshThemeManager *themes, GtkWidget *container)
{
  (void) themes;
  PageWidgets *view = page_widgets (container);
  for (guint i = 0; i < view->pages->len; ++i)
    {
      Page *page = view->pages->pdata[i];
      show_icon (view, page, page->icon_image);
    }
  if (view->icon)
    show_icon (view, view->current, view->icon);
}

void
mesh_page_container_set_theme (GtkWidget *container, MeshThemeManager *themes)
{
  PageWidgets *view = page_widgets (container);
  if (view->themes == themes)
    return;
  if (view->themes)
    g_clear_signal_handler (&view->theme_handler, view->themes);
  g_set_object (&view->themes, themes);
  if (themes)
    view->theme_handler = g_signal_connect_object (themes, "applied", G_CALLBACK (theme_applied), container, 0);
  theme_applied (themes, container);
}

static void
row_selected (GtkListBox *list, GtkListBoxRow *row, GtkWidget *container)
{
  (void) list;
  PageWidgets *view = page_widgets (container);
  if (!view->stack)
    return;
  Page *previous = view->current;
  Page *page = row ? g_object_get_data (G_OBJECT (row), "mesh-page") : NULL;
  if (page == previous)
    return;
  view->current = page;
  if (previous && previous->closed)
    previous->closed (previous->content);

  gtk_stack_set_visible_child (view->stack, page ? page->content : view->empty);
  if (view->detail)
    adw_navigation_page_set_title (view->detail, page ? page->title : "");
  else
    {
      gtk_label_set_text (view->header, page ? page->title : "");
      show_icon (view, page, view->icon);
    }
  if (page && page->opened)
    page->opened (page->content);
  if (view->changed)
    view->changed (container, previous ? previous->content : NULL, page ? page->content : NULL, view->callback_data);
}

static void
row_activated (GtkListBox *list, GtkListBoxRow *row, GtkWidget *container)
{
  gtk_list_box_select_row (list, row);
  adw_navigation_split_view_set_show_content (page_widgets (container)->navigation, TRUE);
}

static GtkWidget *
page_container_new (GtkWindow *window, const gchar *title, AdwHeaderBar **header)
{
  GtkWidget *container = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  PageWidgets *view = g_new0 (PageWidgets, 1);
  view->pages = g_ptr_array_new_with_free_func (page_free);
  view->body = body;
  view->sidebar = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (view->sidebar), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_width (GTK_SCROLLED_WINDOW (view->sidebar), TRUE);
  view->list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_set_name (GTK_WIDGET (view->list), "pageList");
  gtk_widget_add_css_class (GTK_WIDGET (view->list), "navigation-sidebar");
  gtk_list_box_set_selection_mode (view->list, GTK_SELECTION_SINGLE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (view->sidebar), GTK_WIDGET (view->list));

  g_set_weak_pointer (&view->stack, GTK_STACK (gtk_stack_new ()));
  view->empty = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  gtk_stack_add_child (view->stack, view->empty);
  gtk_widget_set_hexpand (body, TRUE);
  gtk_widget_set_vexpand (GTK_WIDGET (view->stack), TRUE);
  if (window)
    {
      GtkWidget *sidebar_layout = adw_toolbar_view_new ();
      adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (sidebar_layout), adw_header_bar_new ());
      adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (sidebar_layout), view->sidebar);
      GtkWidget *content_layout = adw_toolbar_view_new ();
      *header = ADW_HEADER_BAR (adw_header_bar_new ());
      adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (content_layout), GTK_WIDGET (*header));
      adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (content_layout), body);
      gtk_widget_set_margin_start (body, 12);
      gtk_widget_set_margin_end (body, 12);
      gtk_widget_set_margin_top (body, 12);
      gtk_widget_set_margin_bottom (body, 12);

      view->navigation = ADW_NAVIGATION_SPLIT_VIEW (adw_navigation_split_view_new ());
      adw_navigation_split_view_set_sidebar (view->navigation, adw_navigation_page_new (sidebar_layout, title));
      view->detail = adw_navigation_page_new (content_layout, title);
      adw_navigation_split_view_set_content (view->navigation, view->detail);
      AdwBreakpoint *narrow = adw_breakpoint_new (adw_breakpoint_condition_parse ("max-width: 650sp or max-width: 650px"));
      adw_breakpoint_add_setters (narrow,
                                  G_OBJECT (view->navigation), "collapsed", TRUE,
                                  G_OBJECT (view->stack), "hhomogeneous", FALSE,
                                  G_OBJECT (body), "margin-start", 6,
                                  G_OBJECT (body), "margin-end", 6,
                                  NULL);
      if (ADW_IS_APPLICATION_WINDOW (window))
        adw_application_window_add_breakpoint (ADW_APPLICATION_WINDOW (window), narrow);
      else
        adw_window_add_breakpoint (ADW_WINDOW (window), narrow);
      gtk_widget_set_size_request (GTK_WIDGET (window), 400, 360);
      gtk_widget_set_vexpand (GTK_WIDGET (view->navigation), TRUE);
      gtk_box_append (GTK_BOX (container), GTK_WIDGET (view->navigation));
    }
  else
    {
      GtkWidget *main = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
      GtkWidget *heading = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
      view->header = GTK_LABEL (gtk_label_new (NULL));
      gtk_widget_add_css_class (GTK_WIDGET (view->header), "title-3");
      gtk_label_set_xalign (view->header, 0);
      gtk_widget_set_hexpand (GTK_WIDGET (view->header), TRUE);
      view->icon = GTK_IMAGE (gtk_image_new ());
      gtk_image_set_pixel_size (view->icon, 24);
      gtk_box_append (GTK_BOX (heading), GTK_WIDGET (view->header));
      gtk_box_append (GTK_BOX (heading), GTK_WIDGET (view->icon));
      gtk_box_append (GTK_BOX (body), heading);
      gtk_widget_set_vexpand (main, TRUE);
      gtk_box_append (GTK_BOX (main), view->sidebar);
      gtk_box_append (GTK_BOX (main), body);
      gtk_box_append (GTK_BOX (container), main);
    }
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (view->stack));

  g_object_set_data_full (G_OBJECT (container), "mesh-page-container", view, page_widgets_free);
  view->selection_handler = g_signal_connect_object (view->list, "row-selected", G_CALLBACK (row_selected), container, 0);
  if (view->navigation)
    g_signal_connect_object (view->list, "row-activated", G_CALLBACK (row_activated), container, 0);
  return container;
}

GtkWidget *
mesh_page_container_new (void)
{
  return page_container_new (NULL, NULL, NULL);
}

GtkWidget *
mesh_page_container_new_navigation (GtkWindow *window, const gchar *title, AdwHeaderBar **header)
{
  return page_container_new (window, title, header);
}

void
mesh_page_container_set_adaptive_size (GtkWidget *container)
{
  GtkStack *stack = page_widgets (container)->stack;
  gtk_stack_set_hhomogeneous (stack, FALSE);
  gtk_stack_set_vhomogeneous (stack, FALSE);
}

void
mesh_page_container_add (GtkWidget *container, const MeshPageSpec *spec)
{
  PageWidgets *view = page_widgets (container);
  Page *page = g_new0 (Page, 1);
  *page = (Page){
    .id = g_strdup (spec->id),
    .title = g_strdup (spec->title),
    .help = g_strdup (spec->help),
    .icon_name = g_strdup (spec->icon_name),
    .icon = spec->icon ? g_object_ref (spec->icon) : NULL,
    .content = spec->content,
    .should_display = spec->should_display,
    .apply = spec->apply,
    .opened = spec->opened,
    .closed = spec->closed,
  };
  GtkWidget *item = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *icon = page->icon ? gtk_image_new_from_gicon (page->icon) : gtk_image_new ();
  gtk_image_set_pixel_size (GTK_IMAGE (icon), 16);
  gtk_widget_set_size_request (icon, 16, -1);
  page->icon_image = GTK_IMAGE (icon);
  show_icon (view, page, page->icon_image);
  gtk_box_append (GTK_BOX (item), icon);
  GtkWidget *label = gtk_label_new (page->title);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_box_append (GTK_BOX (item), label);

  page->row = GTK_LIST_BOX_ROW (gtk_list_box_row_new ());
  gtk_list_box_row_set_child (page->row, item);
  g_object_set_data (G_OBJECT (page->row), "mesh-page", page);
  gtk_widget_set_visible (GTK_WIDGET (page->row), !page->should_display || page->should_display (page->content));
  gtk_list_box_append (view->list, GTK_WIDGET (page->row));
  gtk_stack_add_named (view->stack, page->content, page->id);
  g_ptr_array_add (view->pages, page);
}

gboolean
mesh_page_container_select (GtkWidget *container, const gchar *id)
{
  PageWidgets *view = page_widgets (container);
  GtkListBoxRow *first = NULL;
  for (guint i = 0; i < view->pages->len; ++i)
    {
      Page *page = g_ptr_array_index (view->pages, i);
      if (!gtk_widget_get_visible (GTK_WIDGET (page->row)))
        continue;
      if (!first)
        first = page->row;
      if (g_strcmp0 (id, page->id) == 0)
        {
          gtk_list_box_select_row (view->list, page->row);
          if (view->navigation)
            adw_navigation_split_view_set_show_content (view->navigation, TRUE);
          return TRUE;
        }
    }
  gtk_list_box_select_row (view->list, first);
  return first != NULL;
}

void
mesh_page_container_refresh (GtkWidget *container)
{
  PageWidgets *view = page_widgets (container);
  g_autofree gchar *current_id = view->current ? g_strdup (view->current->id) : NULL;
  g_signal_handler_block (view->list, view->selection_handler);
  for (guint i = 0; i < view->pages->len; ++i)
    {
      Page *page = g_ptr_array_index (view->pages, i);
      gtk_widget_set_visible (GTK_WIDGET (page->row), !page->should_display || page->should_display (page->content));
    }
  g_signal_handler_unblock (view->list, view->selection_handler);
  gboolean showing_detail = view->navigation && adw_navigation_split_view_get_show_content (view->navigation);
  mesh_page_container_select (container, current_id);
  if (view->navigation && !showing_detail)
    adw_navigation_split_view_set_show_content (view->navigation, FALSE);
  row_selected (view->list, gtk_list_box_get_selected_row (view->list), container);
}

void
mesh_page_container_set_sidebar_visible (GtkWidget *container, gboolean visible)
{
  gtk_widget_set_visible (page_widgets (container)->sidebar, visible);
}

void
mesh_page_container_prepend_content (GtkWidget *container, GtkWidget *content)
{
  gtk_box_prepend (GTK_BOX (page_widgets (container)->body), content);
}

void
mesh_page_container_add_buttons (GtkWidget *container, GtkWidget *buttons)
{
  gtk_box_append (GTK_BOX (container), buttons);
}

void
mesh_page_container_set_callbacks (GtkWidget *container,
                                   void (*changed) (GtkWidget *, GtkWidget *, GtkWidget *, gpointer),
                                   gboolean (*request_close) (GtkWidget *, gpointer),
                                   gpointer data)
{
  PageWidgets *view = page_widgets (container);
  view->changed = changed;
  view->request_close = request_close;
  view->callback_data = data;
}

gboolean
mesh_page_container_request_close (GtkWidget *container)
{
  PageWidgets *view = page_widgets (container);
  return view->request_close && view->request_close (container, view->callback_data);
}

gboolean
mesh_page_container_save (GtkWidget *container, GError **error)
{
  PageWidgets *view = page_widgets (container);
  for (guint i = 0; i < view->pages->len; ++i)
    {
      Page *page = g_ptr_array_index (view->pages, i);
      if (page->apply && !page->apply (page->content, error))
        return FALSE;
    }
  return TRUE;
}

gboolean
mesh_page_container_prepare_close (GtkWidget *container, GError **error)
{
  if (!mesh_page_container_save (container, error))
    return FALSE;
  gtk_list_box_unselect_all (page_widgets (container)->list);
  return TRUE;
}

gboolean
mesh_page_container_help (GtkWidget *container, GError **error)
{
  Page *page = page_widgets (container)->current;
  if (!page || !page->help || !*page->help)
    return FALSE;
  g_autofree gchar *path = g_uri_escape_string (page->help, "/#-._~", FALSE);
  g_autofree gchar *uri = g_strconcat ("https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/wikis/", path, NULL);
  return mesh_desktop_open_uri (uri, error);
}

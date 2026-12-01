#include "BuildConfig.h"
#include "ui/Widgets.h"

typedef struct
{
  GtkRange *lever;
  GtkListBox *rows;
  GtkLabel *title[3];
  GtkLabel *summary[3];
  GtkLabel *build[3];
  GtkLabel *description;
  gint64 builds[3];
  guint position;
  gboolean has_builds;
  gboolean updating;
  void (*changed) (GtkWidget *, guint, gpointer);
  gpointer changed_data;
} UpdateTierWidgets;

static const gchar *const titles[] = { "Latest", "Testing", "Stable" };
static const gchar *const summaries[] = {
  "Every build, as soon as it is made.",
  "Builds being tested to become Stable.",
  "Builds that were tested for a long time.",
};
static const gchar *const descriptions[] = {
  "<b>Latest</b> gets every change first, including ones that haven't been tested much yet. "
  "Updates come often, sometimes several in a day.<br/><br/>"
  "Pick this if you want the newest things and don't mind running into a problem now and then.",
  "<b>Testing</b> gets the builds that are picked to become the next Stable, while they are tested. "
  "Updates come every now and then.<br/><br/>"
  "Problems are rare, and what happens on Testing decides what reaches Stable.",
  "<b>Stable</b> gets builds only after they were on Testing long enough to be trusted. "
  "Updates come rarely.<br/><br/>"
  "Recommended for most people.",
};

static UpdateTierWidgets *
tier_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-update-tier");
}

static void
update_description (UpdateTierWidgets *view)
{
  const gchar *text = mesh_tr_context ("UpdateTierWidget|", descriptions[view->position]);
  g_auto (GStrv) lines = g_strsplit (text, "<br/>", -1);
  g_autofree gchar *markup = g_strjoinv ("\n", lines);
  gtk_label_set_markup (view->description, markup);
}

static void
update_builds (UpdateTierWidgets *view)
{
  for (guint i = 0; i < G_N_ELEMENTS (titles); ++i)
    {
      g_autofree gchar *value = g_strdup_printf ("%" G_GINT64_FORMAT, view->builds[i]);
      g_autofree gchar *text = view->has_builds
                                   ? mesh_tr_format ("UpdateTierWidget|", view->builds[i] == mesh_build_config.version_build ? "build %1 (installed)" : "build %1", (const gchar *const[]){ value, NULL })
                                   : NULL;
      gtk_label_set_text (view->build[i], text ? text : "");
    }
}

void
mesh_update_tier_widget_set_tier (GtkWidget *widget, guint position)
{
  g_return_if_fail (position < G_N_ELEMENTS (titles));
  UpdateTierWidgets *view = tier_widgets (widget);
  view->updating = TRUE;
  view->position = position;
  gtk_range_set_value (view->lever, position);
  gtk_list_box_select_row (view->rows, gtk_list_box_get_row_at_index (view->rows, (gint) position));
  update_description (view);
  view->updating = FALSE;
}

static void
user_selected (GtkWidget *widget, guint position)
{
  UpdateTierWidgets *view = tier_widgets (widget);
  if (view->updating || view->position == position)
    return;
  mesh_update_tier_widget_set_tier (widget, position);
  if (view->changed)
    view->changed (widget, position, view->changed_data);
}

static void
lever_changed (GtkRange *lever, GtkWidget *widget)
{
  user_selected (widget, (guint) gtk_range_get_value (lever));
}

static void
row_selected (GtkListBox *rows, GtkListBoxRow *row, GtkWidget *widget)
{
  (void) rows;
  if (row)
    user_selected (widget, (guint) gtk_list_box_row_get_index (row));
}

static GtkLabel *
tier_label (gboolean wrap, const gchar *style)
{
  GtkLabel *label = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (label, 0.0f);
  gtk_label_set_wrap (label, wrap);
  if (style)
    gtk_widget_add_css_class (GTK_WIDGET (label), style);
  return label;
}

GtkWidget *
mesh_update_tier_widget_new (void)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  GtkWidget *top = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  UpdateTierWidgets *view = g_new0 (UpdateTierWidgets, 1);
  view->lever = GTK_RANGE (gtk_scale_new_with_range (GTK_ORIENTATION_VERTICAL, 0, 2, 1));
  gtk_range_set_round_digits (view->lever, 0);
  gtk_range_set_inverted (view->lever, TRUE);
  gtk_scale_set_draw_value (GTK_SCALE (view->lever), FALSE);
  for (guint i = 0; i < G_N_ELEMENTS (titles); ++i)
    gtk_scale_add_mark (GTK_SCALE (view->lever), i, GTK_POS_LEFT, NULL);
  gtk_box_append (GTK_BOX (top), GTK_WIDGET (view->lever));

  view->rows = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_set_hexpand (GTK_WIDGET (view->rows), TRUE);
  gtk_widget_add_css_class (GTK_WIDGET (view->rows), "boxed-list");
  gtk_list_box_set_selection_mode (view->rows, GTK_SELECTION_BROWSE);
  for (guint i = 0; i < G_N_ELEMENTS (titles); ++i)
    {
      GtkWidget *row = gtk_box_new (GTK_ORIENTATION_VERTICAL, 3);
      GtkWidget *heading = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
      view->title[i] = tier_label (FALSE, "heading");
      view->build[i] = tier_label (FALSE, "dim-label");
      view->summary[i] = tier_label (TRUE, NULL);
      gtk_widget_set_hexpand (GTK_WIDGET (view->title[i]), TRUE);
      gtk_box_append (GTK_BOX (heading), GTK_WIDGET (view->title[i]));
      gtk_box_append (GTK_BOX (heading), GTK_WIDGET (view->build[i]));
      gtk_box_append (GTK_BOX (row), heading);
      gtk_box_append (GTK_BOX (row), GTK_WIDGET (view->summary[i]));
      gtk_widget_set_margin_start (row, 8);
      gtk_widget_set_margin_end (row, 8);
      gtk_widget_set_margin_top (row, 4);
      gtk_widget_set_margin_bottom (row, 4);
      gtk_list_box_append (view->rows, row);
    }
  gtk_box_append (GTK_BOX (top), GTK_WIDGET (view->rows));
  gtk_box_append (GTK_BOX (widget), top);
  view->description = tier_label (TRUE, NULL);
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (view->description));

  g_object_set_data_full (G_OBJECT (widget), "mesh-update-tier", view, g_free);
  mesh_update_tier_widget_set_tier (widget, 2);
  mesh_update_tier_widget_retranslate (widget);
  g_signal_connect_object (view->rows, "row-selected", G_CALLBACK (row_selected), widget, 0);
  g_signal_connect_object (view->lever, "value-changed", G_CALLBACK (lever_changed), widget, 0);
  return widget;
}

guint
mesh_update_tier_widget_tier (GtkWidget *widget)
{
  return tier_widgets (widget)->position;
}

void
mesh_update_tier_widget_set_builds (GtkWidget *widget, gint64 latest, gint64 testing, gint64 stable)
{
  UpdateTierWidgets *view = tier_widgets (widget);
  view->builds[0] = latest;
  view->builds[1] = testing;
  view->builds[2] = stable;
  view->has_builds = TRUE;
  update_builds (view);
}

void
mesh_update_tier_widget_set_changed (GtkWidget *widget, void (*changed) (GtkWidget *, guint, gpointer), gpointer data)
{
  UpdateTierWidgets *view = tier_widgets (widget);
  view->changed = changed;
  view->changed_data = data;
}

void
mesh_update_tier_widget_retranslate (GtkWidget *widget)
{
  UpdateTierWidgets *view = tier_widgets (widget);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->lever), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                  mesh_tr_context ("UpdateTierWidget|", "Update tier"), -1);
  for (guint i = 0; i < G_N_ELEMENTS (titles); ++i)
    {
      gtk_label_set_text (view->title[i], mesh_tr_context ("UpdateTierWidget|", titles[i]));
      gtk_label_set_text (view->summary[i], mesh_tr_context ("UpdateTierWidget|", summaries[i]));
    }
  update_builds (view);
  update_description (view);
}

#include "mesh-widgets.h"

typedef struct
{
  MeshTranslationsModel *translations;
  SoupSession *session;
  MeshHttpCache *cache;
  GtkColumnView *table;
  GtkColumnViewColumn *language_column;
  GtkColumnViewColumn *completeness_column;
  GtkSingleSelection *selection;
  GtkLabel *help;
  GCancellable *cancellable;
  gchar *pending;
  gboolean updating;
  gboolean syncing;
} LanguageWidgets;

static void start_pending (GtkWidget *widget);

static LanguageWidgets *
language_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-language-selection");
}

static void
language_widgets_free (gpointer data)
{
  LanguageWidgets *view = data;
  g_cancellable_cancel (view->cancellable);
  g_object_unref (view->cancellable);
  g_object_unref (view->translations);
  g_clear_object (&view->session);
  g_clear_object (&view->cache);
  g_free (view->pending);
  g_free (view);
}

static void
updated (GObject *source, GAsyncResult *result, gpointer data)
{
  GWeakRef *weak = data;
  g_autoptr (GtkWidget) widget = g_weak_ref_get (weak);
  g_weak_ref_clear (weak);
  g_free (weak);
  g_autoptr (GError) error = NULL;
  if (!mesh_translations_update_finish (MESH_TRANSLATIONS_MODEL (source), result, &error) &&
      !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    g_debug ("Translation update: %s", error->message);
  if (widget)
    {
      language_widgets (widget)->updating = FALSE;
      start_pending (widget);
    }
}

static void
start_pending (GtkWidget *widget)
{
  LanguageWidgets *view = language_widgets (widget);
  if (view->updating || !view->pending)
    return;
  view->updating = TRUE;
  g_autofree gchar *key = g_steal_pointer (&view->pending);
  GWeakRef *weak = g_new0 (GWeakRef, 1);
  g_weak_ref_init (weak, widget);
  mesh_translations_update_async (view->translations, view->session, view->cache, NULL, key,
                                  view->cancellable, updated, weak);
}

static void
sync_selection (LanguageWidgets *view)
{
  gint index = mesh_translations_selected_index (view->translations);
  view->syncing = TRUE;
  gtk_single_selection_set_selected (view->selection, index < 0 ? GTK_INVALID_LIST_POSITION : (guint) index);
  view->syncing = FALSE;
}

static void
language_changed (MeshTranslationsModel *translations, const gchar *key, GtkWidget *widget)
{
  (void) translations;
  (void) key;
  sync_selection (language_widgets (widget));
  mesh_language_selection_widget_retranslate (widget);
}

static void
languages_changed (GListModel *items, guint position, guint removed, guint added, GtkWidget *widget)
{
  (void) items;
  (void) position;
  (void) removed;
  (void) added;
  sync_selection (language_widgets (widget));
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *widget)
{
  (void) property;
  LanguageWidgets *view = language_widgets (widget);
  MeshLanguage *language = gtk_single_selection_get_selected_item (selection);
  if (view->syncing || !language)
    return;
  g_autofree gchar *key = g_strdup (mesh_language_key (language));
  if (g_str_equal (key, mesh_translations_selected (view->translations)))
    return;
  g_autoptr (GError) error = NULL;
  if (!mesh_translations_select (view->translations, key, &error) &&
      g_strcmp0 (key, mesh_translations_selected (view->translations)) != 0)
    {
      g_warning ("Could not select translation: %s", error->message);
      sync_selection (view);
      return;
    }
  if (view->session)
    {
      g_free (view->pending);
      view->pending = g_steal_pointer (&key);
      start_pending (widget);
    }
}

static void
cell_setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer percentage)
{
  (void) factory;
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (label), percentage ? 1.0f : 0.0f);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_list_item_set_child (item, label);
}

static void
cell_bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer percentage)
{
  (void) factory;
  MeshLanguage *language = gtk_list_item_get_item (item);
  GtkWidget *label = gtk_list_item_get_child (item);
  g_autofree gchar *value = percentage ? g_strdup_printf ("%.1f %%", mesh_language_completeness (language)) : NULL;
  gtk_label_set_text (GTK_LABEL (label), value ? value : mesh_language_name (language));
  g_autofree gchar *tooltip = mesh_language_tooltip (language);
  gtk_widget_set_tooltip_text (label, tooltip);
}

static GtkColumnViewColumn *
add_column (GtkColumnView *table, gboolean percentage)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (cell_setup), GINT_TO_POINTER (percentage));
  g_signal_connect (factory, "bind", G_CALLBACK (cell_bind), GINT_TO_POINTER (percentage));
  g_autoptr (GtkColumnViewColumn) column = gtk_column_view_column_new (NULL, factory);
  gtk_column_view_column_set_expand (column, !percentage);
  gtk_column_view_append_column (table, column);
  return column;
}

GtkWidget *
mesh_language_selection_widget_new (MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  LanguageWidgets *view = g_new0 (LanguageWidgets, 1);
  view->translations = g_object_ref (translations);
  view->session = session ? g_object_ref (session) : NULL;
  view->cache = cache ? g_object_ref (cache) : NULL;
  view->cancellable = g_cancellable_new ();
  GListModel *items = mesh_translations_items (translations);
  view->selection = gtk_single_selection_new (NULL);
  gtk_single_selection_set_autoselect (view->selection, FALSE);
  gtk_single_selection_set_model (view->selection, items);
  sync_selection (view);
  view->table = GTK_COLUMN_VIEW (gtk_column_view_new (GTK_SELECTION_MODEL (view->selection)));
  gtk_widget_add_css_class (GTK_WIDGET (view->table), "data-table");
  view->language_column = add_column (view->table, FALSE);
  view->completeness_column = add_column (view->table, TRUE);

  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), GTK_WIDGET (view->table));
  gtk_widget_set_vexpand (scroller, TRUE);
  gtk_box_append (GTK_BOX (widget), scroller);

  view->help = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (view->help, 0.0f);
  gtk_label_set_wrap (view->help, TRUE);
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (view->help));

  g_object_set_data_full (G_OBJECT (widget), "mesh-language-selection", view, language_widgets_free);
  g_signal_connect_object (view->selection, "notify::selected-item", G_CALLBACK (selection_changed), widget, 0);
  g_signal_connect_object (translations, "language-changed", G_CALLBACK (language_changed), widget, 0);
  g_signal_connect_object (items, "items-changed", G_CALLBACK (languages_changed), widget, G_CONNECT_AFTER);
  mesh_language_selection_widget_retranslate (widget);
  return widget;
}

const gchar *
mesh_language_selection_widget_selected (GtkWidget *widget)
{
  return mesh_translations_selected (language_widgets (widget)->translations);
}

void
mesh_language_selection_widget_refresh (GtkWidget *widget)
{
  LanguageWidgets *view = language_widgets (widget);
  if (!view->session)
    return;
  g_set_str (&view->pending, mesh_translations_selected (view->translations));
  start_pending (widget);
}

void
mesh_language_selection_widget_retranslate (GtkWidget *widget)
{
  LanguageWidgets *view = language_widgets (widget);
  gtk_column_view_column_set_title (view->language_column, mesh_tr_context ("TranslationsModel|", "Language"));
  gtk_column_view_column_set_title (view->completeness_column, mesh_tr_context ("TranslationsModel|", "Completeness"));
  const gchar *args[] = { "https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/blob/develop/po/README.md", NULL };
  g_autofree gchar *help = mesh_tr_format ("LanguageSelectionWidget|",
                                           "Don't see your language or the quality is poor?<br/><a href=\"%1\">Help us with translations!</a>", args);
  g_auto (GStrv) lines = g_strsplit (help, "<br/>", -1);
  g_autofree gchar *markup = g_strjoinv ("\n", lines);
  gtk_label_set_markup (view->help, markup);
}

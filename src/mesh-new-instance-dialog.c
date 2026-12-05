#include "mesh-icon-utils.h"
#include "mesh-dialogs.h"

typedef struct
{
  GtkWidget *form;
  GtkWidget *pages;
  GtkDropDown *directory;
  GtkWidget *create;
  MeshIconList *icons;
  MeshSettings *settings;
  MeshInstanceTask *task;
  GTask *completion;
  GCancellable *preparing;
  gchar *suggested_name;
  gchar *suggested_icon_file;
  gchar *suggested_icon_name;
  gboolean updating;
  gboolean name_edited;
} NewInstanceDialog;

static NewInstanceDialog *
dialog_widgets (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-new-instance");
}

static void
free_dialog (gpointer data)
{
  NewInstanceDialog *view = data;
  if (view->completion)
    {
      g_task_return_pointer (view->completion, NULL, NULL);
      g_object_unref (view->completion);
    }
  g_object_unref (view->icons);
  g_clear_object (&view->preparing);
  g_clear_object (&view->settings);
  g_clear_object (&view->task);
  g_free (view->suggested_name);
  g_free (view->suggested_icon_file);
  g_free (view->suggested_icon_name);
  g_free (view);
}

static gchar *
name_for (NewInstanceDialog *view)
{
  GtkEditable *entry = mesh_instance_identity_name_entry (view->form);
  gchar *name = g_strstrip (g_strdup (gtk_editable_get_text (entry)));
  if (!*name && view->suggested_name && *view->suggested_name)
    {
      g_free (name);
      name = g_strstrip (g_strdup (view->suggested_name));
    }
  return name;
}

static void
update_create (NewInstanceDialog *view)
{
  g_autofree gchar *name = name_for (view);
  gtk_widget_set_sensitive (view->create, view->task && *name && !view->preparing);
}

static void
name_changed (GtkEditable *entry, GtkWindow *window)
{
  (void) entry;
  NewInstanceDialog *view = dialog_widgets (window);
  if (!view->updating)
    view->name_edited = TRUE;
  update_create (view);
}

static void
name_focused (GtkEventControllerFocus *focus, GtkWindow *window)
{
  (void) focus;
  NewInstanceDialog *view = dialog_widgets (window);
  if (!view->name_edited)
    gtk_editable_select_region (mesh_instance_identity_name_entry (view->form), 0, -1);
}

static void
reset_name (GtkButton *button, GtkWindow *window)
{
  (void) button;
  NewInstanceDialog *view = dialog_widgets (window);
  view->updating = TRUE;
  view->name_edited = FALSE;
  gtk_editable_set_text (mesh_instance_identity_name_entry (view->form), view->suggested_name ? view->suggested_name : "");
  view->updating = FALSE;
}

static gboolean
import_icon (GtkWindow *window)
{
  NewInstanceDialog *view = dialog_widgets (window);
  if (!view->suggested_icon_file)
    return TRUE;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *key = mesh_icon_list_install_unique (view->icons, view->suggested_icon_file, view->suggested_icon_name, &error);
  if (!key)
    {
      mesh_custom_message_box_show (GTK_WIDGET (window), mesh_tr_context ("IconPickerDialog|", "Add Icon"), error->message);
      return FALSE;
    }
  mesh_instance_identity_set_icon (view->form, key);
  g_clear_pointer (&view->suggested_icon_file, g_free);
  g_clear_pointer (&view->suggested_icon_name, g_free);
  return TRUE;
}

static void
before_picker (GtkWidget *form, gpointer data)
{
  (void) form;
  import_icon (GTK_WINDOW (data));
}

typedef struct
{
  MeshInstancePrepare prepare;
  gpointer data;
  GDestroyNotify destroy;
} PrepareInstance;

static void
free_prepare (gpointer data)
{
  PrepareInstance *hook = data;
  if (hook->destroy)
    hook->destroy (hook->data);
  g_free (hook);
}

void
mesh_new_instance_dialog_set_prepare (MeshInstanceTask *task, MeshInstancePrepare prepare, gpointer data, GDestroyNotify destroy)
{
  PrepareInstance *hook = g_new0 (PrepareInstance, 1);
  *hook = (PrepareInstance) { prepare, data, destroy };
  g_object_set_data_full (G_OBJECT (task), "mesh-new-instance-prepare", hook, free_prepare);
}

static void
finish_accept (GtkWindow *window, MeshInstanceTask *task)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    {
      g_task_return_pointer (completion, g_object_ref (task), g_object_unref);
      gtk_window_close (window);
    }
}

static void
prepared (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  NewInstanceDialog *view = dialog_widgets (window);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshInstanceTask) task = g_task_propagate_pointer (G_TASK (result), &error);
  g_clear_object (&view->preparing);
  update_create (view);
  if (!view->completion)
    return;
  if (task)
    finish_accept (window, task);
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (GTK_WIDGET (window), mesh_tr ("Error"), error->message);
}

static void
accept (GtkButton *button, GtkWindow *window)
{
  (void) button;
  NewInstanceDialog *view = dialog_widgets (window);
  g_autofree gchar *name = name_for (view);
  if (!view->task || !*name || !view->completion || view->preparing)
    return;
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_save (view->pages, &error))
    {
      if (error)
        mesh_custom_message_box_show (GTK_WIDGET (window), mesh_tr ("Error"), error->message);
      return;
    }
  if (!import_icon (window))
    return;
  g_autoptr (MeshInstanceIdentity) identity = mesh_instance_identity_read (view->form);
  GtkStringObject *selected = gtk_drop_down_get_selected_item (view->directory);
  const gchar *path = selected ? gtk_string_object_get_string (selected) : NULL;
  const MeshInstanceTaskOptions *previous = mesh_instance_task_options (view->task);
  const MeshInstanceTaskOptions options = {
    .staging_path = previous->staging_path,
    .override_instance = previous->override_instance,
    .name = name,
    .group = identity->group,
    .icon = identity->icon_key,
    .target_directory = path,
  };
  mesh_instance_task_configure (view->task, &options);
  if (path && view->settings && mesh_settings_contains (view->settings, "LastUsedInstDirForNewInstance"))
    mesh_settings_set (view->settings, "LastUsedInstDirForNewInstance", g_variant_new_string (path), NULL);
  PrepareInstance *hook = g_object_get_data (G_OBJECT (view->task), "mesh-new-instance-prepare");
  if (hook)
    {
      view->preparing = g_cancellable_new ();
      update_create (view);
      hook->prepare (window, view->task, hook->data, view->preparing, prepared, g_object_ref (window));
    }
  else
    finish_accept (window, view->task);
}

static void
help (GtkButton *button, GtkWindow *window)
{
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_help (dialog_widgets (window)->pages, &error) && error)
    mesh_custom_message_box_show (GTK_WIDGET (button), mesh_tr ("Error"), error->message);
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  NewInstanceDialog *view = dialog_widgets (window);
  if (view->preparing)
    g_cancellable_cancel (view->preparing);
  mesh_gui_save_window_geometry (window, view->settings, "NewInstanceGeometry", NULL);
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    g_task_return_pointer (completion, NULL, NULL);
  return FALSE;
}

GtkWindow *
mesh_new_instance_dialog_new (GtkWindow *parent, MeshInstanceList *instances, MeshIconList *icons, MeshSettings *settings, const gchar *initial_group)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_title (window, mesh_tr_context ("NewInstanceDialog|", "New Instance"));
  gtk_window_set_default_size (window, 730, 520);

  NewInstanceDialog *view = g_new0 (NewInstanceDialog, 1);
  view->icons = g_object_ref (icons);
  view->settings = settings ? g_object_ref (settings) : NULL;
  g_object_set_data_full (G_OBJECT (window), "mesh-new-instance", view, free_dialog);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);
  gtk_widget_set_margin_top (box, 12);
  gtk_widget_set_margin_bottom (box, 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), box);
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  GPtrArray *roots = mesh_instance_list_roots (instances);
  GtkStringList *folders = gtk_string_list_new (NULL);
  for (guint i = 0; i < roots->len; ++i)
    gtk_string_list_append (folders, roots->pdata[i]);
  view->directory = GTK_DROP_DOWN (gtk_drop_down_new (G_LIST_MODEL (folders), NULL));
  if (settings && mesh_settings_contains (settings, "LastUsedInstDirForNewInstance"))
    {
      g_autoptr (GVariant) previous = mesh_settings_get (settings, "LastUsedInstDirForNewInstance");
      guint index = 0;
      if (previous && g_variant_is_of_type (previous, G_VARIANT_TYPE_STRING) &&
          g_ptr_array_find_with_equal_func (roots, g_variant_get_string (previous, NULL), g_str_equal, &index))
        gtk_drop_down_set_selected (view->directory, index);
    }
  view->form = mesh_instance_identity_form_new (instances, icons, settings, "", initial_group, "default");
  mesh_instance_identity_before_icon_picker (view->form, before_picker, window);
  if (roots->len > 1)
    {
      GtkWidget *label = gtk_label_new (mesh_tr_context ("NewInstanceDialog|", "Folder:"));
      gtk_label_set_xalign (GTK_LABEL (label), 0);
      gtk_label_set_mnemonic_widget (GTK_LABEL (label), GTK_WIDGET (view->directory));
      gtk_grid_attach (GTK_GRID (view->form), label, 1, 2, 1, 1);
    }
  gtk_widget_set_visible (GTK_WIDGET (view->directory), roots->len > 1);
  gtk_widget_set_hexpand (GTK_WIDGET (view->directory), TRUE);
  gtk_grid_attach (GTK_GRID (view->form), GTK_WIDGET (view->directory), 2, 2, 2, 1);
  GtkWidget *reset = gtk_button_new_with_label (mesh_tr_context ("NewInstanceDialog|", "Reset"));
  gtk_grid_attach (GTK_GRID (view->form), reset, 3, 0, 1, 1);
  g_signal_connect_object (reset, "clicked", G_CALLBACK (reset_name), window, 0);
  gtk_box_append (GTK_BOX (box), view->form);
  gtk_box_append (GTK_BOX (box), gtk_separator_new (GTK_ORIENTATION_HORIZONTAL));
  GtkEditable *name = mesh_instance_identity_name_entry (view->form);
  g_signal_connect_object (name, "changed", G_CALLBACK (name_changed), window, 0);
  GtkEventController *focus = gtk_event_controller_focus_new ();
  g_signal_connect_object (focus, "enter", G_CALLBACK (name_focused), window, 0);
  gtk_widget_add_controller (GTK_WIDGET (name), focus);

  view->pages = mesh_page_container_new ();
  mesh_page_container_set_adaptive_size (view->pages);
  MeshThemeManager *themes = mesh_gui_window_theme (parent);
  mesh_gui_set_window_theme (window, themes);
  mesh_page_container_set_theme (view->pages, themes);
  gtk_widget_set_vexpand (view->pages, TRUE);
  gtk_box_append (GTK_BOX (box), view->pages);

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *help_button = gtk_button_new_with_label (mesh_tr ("Help"));
  GtkWidget *spacer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_hexpand (spacer, TRUE);
  GtkWidget *cancel = gtk_button_new_with_label (mesh_tr ("Cancel"));
  view->create = gtk_button_new_with_label (mesh_tr ("OK"));
  gtk_widget_add_css_class (view->create, "suggested-action");
  gtk_widget_set_sensitive (view->create, FALSE);
  gtk_box_append (GTK_BOX (buttons), help_button);
  gtk_box_append (GTK_BOX (buttons), spacer);
  gtk_box_append (GTK_BOX (buttons), cancel);
  gtk_box_append (GTK_BOX (buttons), view->create);
  gtk_box_append (GTK_BOX (box), buttons);
  gtk_window_set_default_widget (window, view->create);
  g_signal_connect_object (help_button, "clicked", G_CALLBACK (help), window, 0);
  g_signal_connect_object (cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (view->create, "clicked", G_CALLBACK (accept), window, 0);

  mesh_gui_restore_window_geometry (window, settings, "NewInstanceGeometry");
  return window;
}

void
mesh_new_instance_dialog_add_page (GtkWindow *window, const MeshPageSpec *page)
{
  mesh_page_container_add (dialog_widgets (window)->pages, page);
}

void
mesh_new_instance_dialog_suggest (GtkWindow *window, const gchar *name, MeshInstanceTask *task)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_set_object (&view->task, task);
  g_set_str (&view->suggested_name, name);
  GtkEditable *entry = mesh_instance_identity_name_entry (view->form);
  gtk_entry_set_placeholder_text (GTK_ENTRY (entry), name);
  if (!view->name_edited)
    reset_name (NULL, window);
  if (!task)
    mesh_new_instance_dialog_suggest_icon (window, "default");
  update_create (view);
}

void
mesh_new_instance_dialog_suggest_icon (GtkWindow *window, const gchar *key)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_clear_pointer (&view->suggested_icon_file, g_free);
  g_clear_pointer (&view->suggested_icon_name, g_free);
  mesh_instance_identity_set_icon (view->form, key);
}

void
mesh_new_instance_dialog_suggest_icon_file (GtkWindow *window, const gchar *path, const gchar *key)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_autoptr (GdkPaintable) icon = mesh_icon_from_file (path);
  if (icon)
    {
      g_set_str (&view->suggested_icon_file, path);
      g_set_str (&view->suggested_icon_name, key);
      mesh_instance_identity_set_icon_preview (view->form, icon);
    }
}

void
mesh_new_instance_dialog_choose (GtkWindow *window, const gchar *page, GAsyncReadyCallback callback, gpointer data)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_return_if_fail (view->completion == NULL);
  view->completion = g_task_new (NULL, NULL, callback, data);
  mesh_page_container_select (view->pages, page);
  gtk_window_present (window);
}

MeshInstanceTask *
mesh_new_instance_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

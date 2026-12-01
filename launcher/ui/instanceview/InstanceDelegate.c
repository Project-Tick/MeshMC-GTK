#include "launch/LaunchTask.h"
#include "translations/POTranslator.h"
#include "ui/InstanceViewApi.h"
#include "ui/Widgets.h"

typedef struct
{
  MeshInstance *instance;
  MeshIconList *icons;
  GtkPicture *picture;
  GtkWidget *running;
  GtkWidget *broken;
  GtkWidget *update;
  GtkStack *name_stack;
  GtkLabel *name;
  GtkEntry *editor;
  GtkProgressBar *progress;
  MeshTask *task;
  gulong task_progress;
  gulong task_finished;
  gint size;
} InstanceCard;

static InstanceCard *
instance_card (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-instance-card");
}

static void
disconnect_task (InstanceCard *card)
{
  if (!card->task)
    return;
  g_signal_handler_disconnect (card->task, card->task_progress);
  g_signal_handler_disconnect (card->task, card->task_finished);
  g_clear_object (&card->task);
}

static void
card_free (gpointer data)
{
  InstanceCard *card = data;
  disconnect_task (card);
  g_clear_object (&card->icons);
  g_object_unref (card->instance);
  g_free (card);
}

static void
refresh_card (MeshInstance *instance, GtkWidget *widget)
{
  InstanceCard *card = instance_card (widget);
  g_autofree gchar *name = mesh_instance_name (instance);
  gtk_label_set_text (card->name, name ? name : "");
  gtk_widget_set_tooltip_text (widget, name);
  gboolean running = mesh_instance_is_running (instance);
  gboolean broken = !running && (mesh_instance_has_crashed (instance) || mesh_instance_has_broken_version (instance));
  gboolean update = mesh_instance_has_update_available (instance);
  gtk_widget_set_visible (card->running, running);
  gtk_widget_set_visible (card->broken, broken);
  gtk_widget_set_visible (card->update, update);
  gtk_accessible_update_property (GTK_ACCESSIBLE (widget), GTK_ACCESSIBLE_PROPERTY_LABEL, name,
                                  GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                  running ? mesh_tr ("Running") : broken ? mesh_tr ("Broken")
                                                              : update   ? mesh_tr ("Update available")
                                                                         : "",
                                  -1);

  if (card->icons)
    {
      g_autofree gchar *key = mesh_instance_icon (instance);
      g_autoptr (GdkPaintable) icon = mesh_icon_list_lookup (card->icons, key, card->size, gtk_widget_get_scale_factor (widget));
      gtk_picture_set_paintable (card->picture, icon);
    }
}

static void
scale_changed (GtkWidget *widget, GParamSpec *property, gpointer data)
{
  (void) property;
  (void) data;
  refresh_card (instance_card (widget)->instance, widget);
}

void
mesh_instance_delegate_set_progress (GtkWidget *widget, gint64 current, gint64 total)
{
  InstanceCard *card = instance_card (widget);
  gboolean visible = total > 0 && current < total;
  gtk_widget_set_visible (GTK_WIDGET (card->progress), visible);
  if (visible)
    gtk_progress_bar_set_fraction (card->progress, CLAMP ((gdouble) current / (gdouble) total, 0.0, 1.0));
}

static void
task_progress (MeshTask *task, gint64 current, gint64 total, GtkWidget *widget)
{
  (void) task;
  mesh_instance_delegate_set_progress (widget, current, total);
}

static void
task_finished (MeshTask *task, GtkWidget *widget)
{
  (void) task;
  mesh_instance_delegate_set_progress (widget, 0, 0);
}

static void
launch_changed (MeshInstance *instance, MeshLaunchTask *launch, GtkWidget *widget)
{
  (void) instance;
  InstanceCard *card = instance_card (widget);
  if ((MeshTask *) launch == card->task)
    return;
  disconnect_task (card);
  mesh_instance_delegate_set_progress (widget, 0, 0);
  if (launch)
    {
      card->task = g_object_ref (MESH_TASK (launch));
      card->task_progress = g_signal_connect (launch, "progress", G_CALLBACK (task_progress), widget);
      card->task_finished = g_signal_connect (launch, "finished", G_CALLBACK (task_finished), widget);
      gint64 current = 0, total = 0;
      mesh_task_progress (card->task, &current, &total);
      if (mesh_task_state (card->task) == MESH_TASK_RUNNING)
        mesh_instance_delegate_set_progress (widget, current, total);
    }
}

static void
running_changed (MeshInstance *instance, gboolean running, GtkWidget *widget)
{
  (void) running;
  refresh_card (instance, widget);
}

static GtkWidget *
badge (GtkOverlay *overlay, const gchar *icon, gint size, GtkAlign horizontal)
{
  GtkWidget *image = gtk_image_new_from_icon_name (icon);
  gtk_image_set_pixel_size (GTK_IMAGE (image), MAX (10, size / 3));
  gtk_widget_set_halign (image, horizontal);
  gtk_widget_set_valign (image, GTK_ALIGN_END);
  gtk_widget_set_can_target (image, FALSE);
  gtk_overlay_add_overlay (overlay, image);
  return image;
}

static void
finish_rename (GtkWidget *widget, gboolean commit)
{
  InstanceCard *card = instance_card (widget);
  if (gtk_stack_get_visible_child (card->name_stack) != GTK_WIDGET (card->editor))
    return;
  g_autofree gchar *name = g_strstrip (g_strdup (gtk_editable_get_text (GTK_EDITABLE (card->editor))));
  gtk_stack_set_visible_child (card->name_stack, GTK_WIDGET (card->name));
  if (commit && *name && g_strcmp0 (name, gtk_label_get_text (card->name)) != 0)
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_instance_set_setting (card->instance, "name", g_variant_new_string (name), &error))
        g_warning ("Could not rename instance: %s", error->message);
    }
}

static void
entry_activated (GtkEntry *entry, GtkWidget *widget)
{
  (void) entry;
  finish_rename (widget, TRUE);
}

static void
entry_left (GtkEventControllerFocus *controller, GtkWidget *widget)
{
  (void) controller;
  finish_rename (widget, TRUE);
}

static gboolean
entry_key (GtkEventControllerKey *controller, guint key, guint code, GdkModifierType modifiers, GtkWidget *widget)
{
  (void) controller;
  (void) code;
  (void) modifiers;
  if (key != GDK_KEY_Escape)
    return FALSE;
  finish_rename (widget, FALSE);
  return TRUE;
}

GtkWidget *
mesh_instance_delegate_new (MeshInstance *instance, MeshIconList *icons, gint size)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_add_css_class (widget, "card");
  gtk_widget_set_size_request (widget, MAX (90, size + 32), -1);
  InstanceCard *card = g_new0 (InstanceCard, 1);
  card->instance = g_object_ref (instance);
  card->icons = icons ? g_object_ref (icons) : NULL;
  card->size = size;
  g_object_set_data_full (G_OBJECT (widget), "mesh-instance-card", card, card_free);

  GtkWidget *overlay = gtk_overlay_new ();
  gtk_widget_set_halign (overlay, GTK_ALIGN_CENTER);
  gtk_widget_set_size_request (overlay, size, size);
  card->picture = GTK_PICTURE (gtk_picture_new ());
  gtk_picture_set_content_fit (card->picture, GTK_CONTENT_FIT_CONTAIN);
  gtk_overlay_set_child (GTK_OVERLAY (overlay), GTK_WIDGET (card->picture));
  card->running = badge (GTK_OVERLAY (overlay), "media-playback-start-symbolic", size, GTK_ALIGN_START);
  card->broken = badge (GTK_OVERLAY (overlay), "dialog-error-symbolic", size, GTK_ALIGN_START);
  card->update = badge (GTK_OVERLAY (overlay), "software-update-available-symbolic", size, GTK_ALIGN_END);
  gtk_widget_set_margin_top (overlay, 6);
  gtk_box_append (GTK_BOX (widget), overlay);

  card->name_stack = GTK_STACK (gtk_stack_new ());
  card->name = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_wrap (card->name, TRUE);
  gtk_label_set_wrap_mode (card->name, PANGO_WRAP_WORD_CHAR);
  gtk_label_set_ellipsize (card->name, PANGO_ELLIPSIZE_END);
  gtk_label_set_lines (card->name, 2);
  gtk_label_set_justify (card->name, GTK_JUSTIFY_CENTER);
  gtk_widget_set_margin_start (GTK_WIDGET (card->name), 6);
  gtk_widget_set_margin_end (GTK_WIDGET (card->name), 6);
  gtk_widget_set_margin_bottom (GTK_WIDGET (card->name), 6);
  gtk_stack_add_child (card->name_stack, GTK_WIDGET (card->name));

  card->editor = GTK_ENTRY (gtk_entry_new ());
  gtk_entry_set_alignment (card->editor, 0.5f);
  gtk_editable_set_width_chars (GTK_EDITABLE (card->editor), 6);
  gtk_stack_add_child (card->name_stack, GTK_WIDGET (card->editor));
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (card->name_stack));

  card->progress = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_widget_set_visible (GTK_WIDGET (card->progress), FALSE);
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (card->progress));

  GtkEventController *focus = gtk_event_controller_focus_new ();
  g_signal_connect_object (focus, "leave", G_CALLBACK (entry_left), widget, 0);
  gtk_widget_add_controller (GTK_WIDGET (card->editor), focus);
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (entry_key), widget, 0);
  gtk_widget_add_controller (GTK_WIDGET (card->editor), keys);
  g_signal_connect_object (card->editor, "activate", G_CALLBACK (entry_activated), widget, 0);
  g_signal_connect_object (instance, "properties-changed", G_CALLBACK (refresh_card), widget, 0);
  g_signal_connect_object (instance, "running-status-changed", G_CALLBACK (running_changed), widget, 0);
  g_signal_connect_object (instance, "launch-task-changed", G_CALLBACK (launch_changed), widget, 0);
  g_signal_connect (widget, "notify::scale-factor", G_CALLBACK (scale_changed), NULL);
  refresh_card (instance, widget);
  launch_changed (instance, mesh_instance_launch_task (instance), widget);
  return widget;
}

MeshInstance *
mesh_instance_delegate_instance (GtkWidget *widget)
{
  return instance_card (widget)->instance;
}

void
mesh_instance_delegate_rename (GtkWidget *widget)
{
  InstanceCard *card = instance_card (widget);
  g_autofree gchar *name = mesh_instance_display_title (card->instance);
  gtk_editable_set_text (GTK_EDITABLE (card->editor), name ? name : "");
  gtk_stack_set_visible_child (card->name_stack, GTK_WIDGET (card->editor));
  gtk_widget_grab_focus (GTK_WIDGET (card->editor));
  gtk_editable_select_region (GTK_EDITABLE (card->editor), 0, -1);
}

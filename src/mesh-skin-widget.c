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

#include "mesh-skin-widget.h"
#include "mesh-skin-renderer.h"
#include "mesh-skin-utils.h"

struct _MeshSkinWidget
{
  GtkGLArea parent;
  MeshSkinRenderer *renderer;
  GdkPixbuf *skin;
  GdkPixbuf *cape;
  MeshSkinModel model;
  GdkRGBA background;
  gfloat spin, lift, distance;
  gfloat drag_spin, drag_lift;
  gboolean dirty;
};

G_DEFINE_TYPE (MeshSkinWidget, mesh_skin_widget, GTK_TYPE_GL_AREA)

static void
realize (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (mesh_skin_widget_parent_class)->realize (widget);
  MeshSkinWidget *self = MESH_SKIN_WIDGET (widget);
  gtk_gl_area_make_current (GTK_GL_AREA (widget));
  if (gtk_gl_area_get_error (GTK_GL_AREA (widget)))
    return;
  g_autoptr (GError) error = NULL;
  self->renderer = mesh_skin_renderer_new (&error);
  if (!self->renderer)
    gtk_gl_area_set_error (GTK_GL_AREA (widget), error);
  self->dirty = TRUE;
}

static void
unrealize (GtkWidget *widget)
{
  MeshSkinWidget *self = MESH_SKIN_WIDGET (widget);
  if (self->renderer)
    {
      gtk_gl_area_make_current (GTK_GL_AREA (widget));
      g_clear_pointer (&self->renderer, mesh_skin_renderer_free);
    }
  GTK_WIDGET_CLASS (mesh_skin_widget_parent_class)->unrealize (widget);
}

static gboolean
render (GtkGLArea *area, GdkGLContext *context)
{
  (void) context;
  MeshSkinWidget *self = MESH_SKIN_WIDGET (area);
  if (!self->renderer)
    return FALSE;
  if (self->dirty)
    {
      mesh_skin_renderer_set_textures (self->renderer, self->skin, self->cape, self->model);
      self->dirty = FALSE;
    }
  GtkWidget *widget = GTK_WIDGET (area);
  mesh_skin_renderer_draw (self->renderer, gtk_widget_get_width (widget), gtk_widget_get_height (widget),
                           gtk_widget_get_scale_factor (widget), self->spin, self->lift, self->distance, &self->background);
  return TRUE;
}

static void
dispose (GObject *object)
{
  MeshSkinWidget *self = MESH_SKIN_WIDGET (object);
  g_clear_object (&self->skin);
  g_clear_object (&self->cape);
  G_OBJECT_CLASS (mesh_skin_widget_parent_class)->dispose (object);
}

static void
mesh_skin_widget_class_init (MeshSkinWidgetClass *klass)
{
  GTK_WIDGET_CLASS (klass)->realize = realize;
  GTK_WIDGET_CLASS (klass)->unrealize = unrealize;
  G_OBJECT_CLASS (klass)->dispose = dispose;
  GTK_GL_AREA_CLASS (klass)->render = render;
}

static void
drag_start (GtkGestureDrag *gesture, gdouble x, gdouble y, MeshSkinWidget *self)
{
  (void) gesture;
  (void) x;
  (void) y;
  self->drag_spin = self->spin;
  self->drag_lift = self->lift;
}
static void
drag (GtkGestureDrag *gesture, gdouble dx, gdouble dy, MeshSkinWidget *self)
{
  (void) gesture;
  self->spin = self->drag_spin - (float) dx * .005f;
  self->lift = CLAMP (self->drag_lift + (float) dy * .005f, -1.55f, 1.55f);
  gtk_gl_area_queue_render (GTK_GL_AREA (self));
}
static gboolean
scroll (GtkEventControllerScroll *controller, gdouble dx, gdouble dy, MeshSkinWidget *self)
{
  (void) controller;
  (void) dx;
  self->distance = CLAMP (self->distance + (float) dy, 19.f, 82.f);
  gtk_gl_area_queue_render (GTK_GL_AREA (self));
  return TRUE;
}

static void
mesh_skin_widget_init (MeshSkinWidget *self)
{
  GtkGLArea *area = GTK_GL_AREA (self);
#if GTK_CHECK_VERSION(4, 12, 0)
  gtk_gl_area_set_allowed_apis (area, GDK_GL_API_GL);
#else
  gtk_gl_area_set_use_es (area, FALSE);
#endif
  gtk_gl_area_set_required_version (area, 3, 2);
  gtk_gl_area_set_has_depth_buffer (area, TRUE);
  gtk_gl_area_set_auto_render (area, FALSE);
  self->skin = mesh_skin_placeholder ("placeholder_skin.png");
  self->cape = mesh_skin_placeholder ("placeholder_cape.png");
  self->distance = 48.f;
  self->background = (GdkRGBA){ .22f, .22f, .22f, 1.f };
  GtkGesture *gesture = gtk_gesture_drag_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (gesture), GDK_BUTTON_PRIMARY);
  g_signal_connect (gesture, "drag-begin", G_CALLBACK (drag_start), self);
  g_signal_connect (gesture, "drag-update", G_CALLBACK (drag), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (gesture));
  GtkEventController *wheel = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
  g_signal_connect (wheel, "scroll", G_CALLBACK (scroll), self);
  gtk_widget_add_controller (GTK_WIDGET (self), wheel);
}

GtkWidget *
mesh_skin_widget_new (void)
{
  return g_object_new (MESH_TYPE_SKIN_WIDGET, NULL);
}

static void
invalidate (MeshSkinWidget *widget)
{
  widget->dirty = TRUE;
  gtk_gl_area_queue_render (GTK_GL_AREA (widget));
}
void
mesh_skin_widget_set_all (MeshSkinWidget *widget, MeshSkinModel model, GdkPixbuf *skin, GdkPixbuf *cape)
{
  widget->model = model;
  g_set_object (&widget->skin, skin);
  g_set_object (&widget->cape, cape);
  invalidate (widget);
}
void
mesh_skin_widget_set_skin (MeshSkinWidget *widget, GdkPixbuf *skin)
{
  g_set_object (&widget->skin, skin);
  invalidate (widget);
}
void
mesh_skin_widget_set_cape (MeshSkinWidget *widget, GdkPixbuf *cape)
{
  g_set_object (&widget->cape, cape);
  invalidate (widget);
}
void
mesh_skin_widget_set_model (MeshSkinWidget *widget, MeshSkinModel model)
{
  widget->model = model;
  invalidate (widget);
}
void
mesh_skin_widget_set_background (MeshSkinWidget *widget, const GdkRGBA *background)
{
  widget->background = *background;
  gtk_gl_area_queue_render (GTK_GL_AREA (widget));
}

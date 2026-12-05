#include "mesh-widgets.h"

typedef struct
{
  gdouble x, y, width, height;
} MeshThemePreviewRect;

typedef enum
{
  MESH_PREVIEW_RECTANGLE,
  MESH_PREVIEW_ELLIPSE
} MeshThemePreviewShape;

enum
{
  PREVIEW_WIDTH = 132,
  PREVIEW_HEIGHT = 84
};

static void
set_color (cairo_t *cairo, MeshColor color)
{
  cairo_set_source_rgba (cairo, color.red, color.green, color.blue, color.alpha);
}

static void
draw_shape (cairo_t *cairo, MeshThemePreviewShape shape, MeshThemePreviewRect bounds, gdouble radius, MeshColor fill, const MeshColor *stroke)
{
  const gdouble right = bounds.x + bounds.width;
  const gdouble bottom = bounds.y + bounds.height;

  cairo_new_path (cairo);
  if (shape == MESH_PREVIEW_ELLIPSE)
    {
      cairo_save (cairo);
      cairo_translate (cairo, bounds.x + bounds.width / 2, bounds.y + bounds.height / 2);
      cairo_scale (cairo, bounds.width / 2, bounds.height / 2);
      cairo_arc (cairo, 0, 0, 1, 0, 2 * G_PI);
      cairo_restore (cairo);
    }
  else if (radius > 0)
    {
      cairo_arc (cairo, right - radius, bounds.y + radius, radius, -G_PI_2, 0);
      cairo_arc (cairo, right - radius, bottom - radius, radius, 0, G_PI_2);
      cairo_arc (cairo, bounds.x + radius, bottom - radius, radius, G_PI_2, G_PI);
      cairo_arc (cairo, bounds.x + radius, bounds.y + radius, radius, G_PI, 3 * G_PI_2);
      cairo_close_path (cairo);
    }
  else
    {
      cairo_rectangle (cairo, bounds.x, bounds.y, bounds.width, bounds.height);
    }

  set_color (cairo, fill);
  if (stroke)
    {
      cairo_fill_preserve (cairo);
      set_color (cairo, *stroke);
      cairo_set_line_width (cairo, 1.0);
      cairo_stroke (cairo);
    }
  else
    {
      cairo_fill (cairo);
    }
}

static MeshThemePreviewRect
inset (MeshThemePreviewRect rect)
{
  return (MeshThemePreviewRect){ rect.x + 0.5, rect.y + 0.5, rect.width - 1.0, rect.height - 1.0 };
}

static void
draw_layout (cairo_t *cairo, MeshThemePreviewRect rect, const MeshThemePreviewPalette *palette)
{
  const gdouble title_height = 14.0;
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE, inset (rect), 4.0, palette->window, &palette->outline);
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE,
              (MeshThemePreviewRect){ rect.x + 1, rect.y + 1, rect.width - 2, title_height },
              3.0, palette->title, NULL);
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE, (MeshThemePreviewRect){ rect.x + 8, rect.y + 6, 36, 3 },
              1.5, palette->window_text, NULL);
  for (gint i = 0; i < 3; ++i)
    {
      draw_shape (cairo, MESH_PREVIEW_ELLIPSE,
                  (MeshThemePreviewRect){ rect.x + rect.width - 12.5 - i * 9, rect.y + 5, 5, 5 },
                  0.0, palette->outline, NULL);
    }

  const MeshThemePreviewRect list = { rect.x + 8, rect.y + title_height + 8,
                                      rect.width * 0.55, rect.height - title_height - 16 };
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE, inset (list), 0.0, palette->base, &palette->outline);
  const gdouble row_height = 11.0;
  for (gint i = 0; i < 4 && 3 + (i + 1) * row_height <= list.height; ++i)
    {
      const MeshThemePreviewRect row = { list.x + 2, list.y + 2 + i * row_height, list.width - 4, row_height - 1 };
      if (i == 1)
        draw_shape (cairo, MESH_PREVIEW_RECTANGLE, row, 1.5, palette->highlight, NULL);
      draw_shape (cairo, MESH_PREVIEW_RECTANGLE,
                  (MeshThemePreviewRect){ row.x + 4, row.y + (row.height - 3) / 2, row.width * (i % 2 ? 0.6 : 0.75), 3 },
                  1.5, i == 1 ? palette->highlighted_text : palette->text, NULL);
    }

  const gdouble right = list.x + list.width + 8;
  const gdouble width = rect.x + rect.width - 8 - right;
  const MeshThemePreviewRect field = { right, list.y, width, 13 };
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE, inset (field), 2.0, palette->base, &palette->outline);
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE, (MeshThemePreviewRect){ field.x + 4, field.y + 5, width * 0.5, 3 },
              1.5, palette->text, NULL);

  const MeshThemePreviewRect button = { right, field.y + field.height + 6, width, 15 };
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE, inset (button), 3.0, palette->button, &palette->outline);
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE, (MeshThemePreviewRect){ button.x + width * 0.25, button.y + 6, width * 0.5, 3 },
              1.5, palette->button_text, NULL);
  draw_shape (cairo, MESH_PREVIEW_RECTANGLE,
              (MeshThemePreviewRect){ right, button.y + button.height + 8, width * 0.7, 3 },
              1.5, palette->link, NULL);
}

static void
draw_preview (GtkDrawingArea *area, cairo_t *cairo, gint width, gint height, gpointer palette)
{
  (void) area;
  const gdouble scale = MIN ((double) width / PREVIEW_WIDTH, (double) height / PREVIEW_HEIGHT);
  if (scale <= 0)
    return;

  cairo_save (cairo);
  cairo_translate (cairo, (width - PREVIEW_WIDTH * scale) / 2, (height - PREVIEW_HEIGHT * scale) / 2);
  cairo_scale (cairo, scale, scale);
  draw_layout (cairo, (MeshThemePreviewRect){ 0, 0, PREVIEW_WIDTH, PREVIEW_HEIGHT }, palette);
  cairo_restore (cairo);
}

GtkWidget *
mesh_theme_preview_new (const MeshThemePreviewPalette *palette)
{
  GtkWidget *preview = gtk_drawing_area_new ();
  gtk_drawing_area_set_content_width (GTK_DRAWING_AREA (preview), PREVIEW_WIDTH);
  gtk_drawing_area_set_content_height (GTK_DRAWING_AREA (preview), PREVIEW_HEIGHT);
  MeshThemePreviewPalette *colors = g_new (MeshThemePreviewPalette, 1);
  *colors = *palette;
  g_object_set_data (G_OBJECT (preview), "mesh-preview-palette", colors);
  gtk_drawing_area_set_draw_func (GTK_DRAWING_AREA (preview), draw_preview, colors, g_free);
  return preview;
}

void
mesh_theme_preview_set_palette (GtkWidget *widget, const MeshThemePreviewPalette *palette)
{
  MeshThemePreviewPalette *colors = g_object_get_data (G_OBJECT (widget), "mesh-preview-palette");
  *colors = *palette;
  gtk_widget_queue_draw (widget);
}

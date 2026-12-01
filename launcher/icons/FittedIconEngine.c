#include "FittedIconEngine.h"

#include <math.h>

#include "CappedIconEngine.h"

GdkPixbuf *
mesh_icon_texture_pixels (GdkTexture *texture)
{
#if GTK_CHECK_VERSION(4, 10, 0)
  g_autoptr (GdkTextureDownloader) downloader = gdk_texture_downloader_new (texture);
  gdk_texture_downloader_set_format (downloader, GDK_MEMORY_R8G8B8A8);
  gsize stride;
  g_autoptr (GBytes) bytes = gdk_texture_downloader_download_bytes (downloader, &stride);
  return gdk_pixbuf_new_from_bytes (bytes, GDK_COLORSPACE_RGB, TRUE, 8,
                                    gdk_texture_get_width (texture), gdk_texture_get_height (texture), stride);
#else
  return gdk_pixbuf_get_from_texture (texture);
#endif
}

GdkPixbuf *
mesh_icon_fit_pixels (GdkPixbuf *image, gint width, gint height)
{
  if (width <= 0 || height <= 0)
    return NULL;
  g_autoptr (GdkPixbuf) cropped = NULL;
  gint iw = gdk_pixbuf_get_width (image), ih = gdk_pixbuf_get_height (image);
  if (gdk_pixbuf_get_has_alpha (image))
    {
      gint left = iw, top = ih, right = -1, bottom = -1;
      const guchar *pixels = gdk_pixbuf_read_pixels (image);
      const gint stride = gdk_pixbuf_get_rowstride (image);
      for (gint y = 0; y < ih; ++y)
        for (gint x = 0; x < iw; ++x)
          if (pixels[(gsize) y * stride + x * 4 + 3] > 25)
            {
              left = MIN (left, x);
              right = MAX (right, x);
              top = MIN (top, y);
              bottom = MAX (bottom, y);
            }
      if (right >= left && bottom >= top)
        {
          iw = right - left + 1;
          ih = bottom - top + 1;
          cropped = gdk_pixbuf_new_subpixbuf (image, left, top, iw, ih);
          image = cropped;
        }
    }
  const gdouble scale = MIN ((double) width / iw, (double) height / ih);
  const gint tw = MAX (1, (gint) round (iw * scale)), th = MAX (1, (gint) round (ih * scale));
  const gint factor = MIN (tw / iw, th / ih);
  g_autoptr (GdkPixbuf) sharp = NULL;
  if (MAX (iw, ih) <= 32 && factor >= 2)
    {
      sharp = gdk_pixbuf_scale_simple (image, iw * factor, ih * factor, GDK_INTERP_NEAREST);
      image = sharp;
    }
  if (gdk_pixbuf_get_width (image) == tw && gdk_pixbuf_get_height (image) == th)
    return g_object_ref (image);
  return gdk_pixbuf_scale_simple (image, tw, th, GDK_INTERP_BILINEAR);
}

typedef struct
{
  GObject parent;
  GdkPaintable *source;
  GdkTexture *last;
  gint scale;
  gint logical_width, logical_height;
  gint width;
  gint height;
} MeshFittedIcon;

typedef GObjectClass MeshFittedIconClass;

static void fitted_init (GdkPaintableInterface *iface);
G_DEFINE_TYPE_WITH_CODE (MeshFittedIcon, mesh_fitted_icon, G_TYPE_OBJECT, G_IMPLEMENT_INTERFACE (GDK_TYPE_PAINTABLE, fitted_init))

static void
draw_centered (GdkPaintable *image, GtkSnapshot *snapshot, gdouble width, gdouble height)
{
  const gdouble aspect = gdk_paintable_get_intrinsic_aspect_ratio (image);
  const gdouble w = aspect > 0 ? MIN (width, height * aspect) : width;
  const gdouble h = aspect > 0 ? MIN (height, width / aspect) : height;
  const graphene_point_t offset = GRAPHENE_POINT_INIT ((width - w) / 2, (height - h) / 2);
  gtk_snapshot_save (snapshot);
  gtk_snapshot_translate (snapshot, &offset);
  gdk_paintable_snapshot (image, GDK_SNAPSHOT (snapshot), w, h);
  gtk_snapshot_restore (snapshot);
}

static void
snapshot (GdkPaintable *paintable, GdkSnapshot *snapshot, gdouble width, gdouble height)
{
  MeshFittedIcon *icon = (MeshFittedIcon *) paintable;
  if (MESH_IS_FILE_ICON (icon->source) || GDK_IS_TEXTURE (icon->source))
    {
      const gint w = MAX (1, (gint) ceil (width * icon->scale));
      const gint h = MAX (1, (gint) ceil (height * icon->scale));
      if (icon->width != w || icon->height != h)
        {
          g_clear_object (&icon->last);
          g_autoptr (GdkPixbuf) pixels = MESH_IS_FILE_ICON (icon->source) ? mesh_file_icon_pixels (MESH_FILE_ICON (icon->source), w, h) : mesh_icon_texture_pixels (GDK_TEXTURE (icon->source));
          g_autoptr (GdkPixbuf) fitted = pixels ? mesh_icon_fit_pixels (pixels, w, h) : NULL;
          if (fitted)
            icon->last = gdk_texture_new_for_pixbuf (fitted);
          icon->width = w;
          icon->height = h;
        }
      if (icon->last)
        draw_centered (GDK_PAINTABLE (icon->last), GTK_SNAPSHOT (snapshot), width, height);
      return;
    }
  draw_centered (icon->source, GTK_SNAPSHOT (snapshot), width, height);
}

static gint
fitted_width (GdkPaintable *paintable)
{
  return ((MeshFittedIcon *) paintable)->logical_width;
}

static gint
fitted_height (GdkPaintable *paintable)
{
  return ((MeshFittedIcon *) paintable)->logical_height;
}

static void
fitted_init (GdkPaintableInterface *iface)
{
  iface->snapshot = snapshot;
  iface->get_intrinsic_width = fitted_width;
  iface->get_intrinsic_height = fitted_height;
}

static void
mesh_fitted_icon_finalize (GObject *object)
{
  MeshFittedIcon *icon = (MeshFittedIcon *) object;
  g_clear_object (&icon->last);
  g_object_unref (icon->source);
  G_OBJECT_CLASS (mesh_fitted_icon_parent_class)->finalize (object);
}

static void
mesh_fitted_icon_class_init (MeshFittedIconClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_fitted_icon_finalize;
}

static void
mesh_fitted_icon_init (MeshFittedIcon *icon)
{
  (void) icon;
}

GdkPaintable *
mesh_icon_fitted (GdkPaintable *source, gint scale, gint width, gint height)
{
  if (!source)
    return NULL;
  MeshFittedIcon *icon = g_object_new (mesh_fitted_icon_get_type (), NULL);
  icon->source = g_object_ref (source);
  icon->scale = MAX (1, scale);
  icon->logical_width = width;
  icon->logical_height = height;
  g_signal_connect_object (source, "invalidate-contents", G_CALLBACK (gdk_paintable_invalidate_contents), icon, G_CONNECT_SWAPPED);
  g_signal_connect_object (source, "invalidate-size", G_CALLBACK (gdk_paintable_invalidate_contents), icon, G_CONNECT_SWAPPED);
  return GDK_PAINTABLE (icon);
}

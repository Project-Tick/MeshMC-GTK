#include "CappedIconEngine.h"
#include <math.h>

struct _MeshFileIcon
{
    GObject parent;
    gchar *path;
    gint width;
    gint height;
    gboolean scalable;
    gboolean resource;
};

typedef struct
{
    GWeakRef icon;
    GdkPixbuf *pixels;
    gint width;
    gint height;
} DecodedIcon;

static GQueue decoded_icons = G_QUEUE_INIT;
G_LOCK_DEFINE_STATIC(decoded_icons);

static void decoded_free(DecodedIcon *entry)
{
    g_weak_ref_clear(&entry->icon);
    g_object_unref(entry->pixels);
    g_free(entry);
}

static void paintable_init(GdkPaintableInterface *iface);
G_DEFINE_TYPE_WITH_CODE(MeshFileIcon, mesh_file_icon, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(GDK_TYPE_PAINTABLE, paintable_init))

GdkPixbuf *mesh_file_icon_pixels(MeshFileIcon *icon, gint width, gint height)
{
    if (width <= 0 || height <= 0)
        return NULL;
    if (!icon->scalable)
        width = height = MIN(512, MAX(icon->width, icon->height));
    G_LOCK(decoded_icons);
    for (GList *link = decoded_icons.head; link; link = link->next)
    {
        DecodedIcon *entry = link->data;
        g_autoptr(GObject) candidate = g_weak_ref_get(&entry->icon);
        if (candidate == G_OBJECT(icon) && entry->width == width && entry->height == height)
        {
            GdkPixbuf *pixels = g_object_ref(entry->pixels);
            g_queue_unlink(&decoded_icons, link);
            g_queue_push_head_link(&decoded_icons, link);
            G_UNLOCK(decoded_icons);
            return pixels;
        }
    }
    G_UNLOCK(decoded_icons);

    GdkPixbuf *pixels = icon->resource ? gdk_pixbuf_new_from_resource_at_scale(icon->path, width, height, TRUE, NULL) :
                                        gdk_pixbuf_new_from_file_at_scale(icon->path, width, height, TRUE, NULL);
    if (pixels && (guint64)gdk_pixbuf_get_width(pixels) * gdk_pixbuf_get_height(pixels) <= 512 * 512)
    {
        DecodedIcon *entry = g_new0(DecodedIcon, 1);
        g_weak_ref_init(&entry->icon, icon);
        entry->pixels = g_object_ref(pixels);
        entry->width = width;
        entry->height = height;
        G_LOCK(decoded_icons);
        g_queue_push_head(&decoded_icons, entry);
        if (decoded_icons.length > 32)
            decoded_free(g_queue_pop_tail(&decoded_icons));
        G_UNLOCK(decoded_icons);
    }
    return pixels;
}

static void snapshot(GdkPaintable *paintable, GdkSnapshot *snapshot, double width, double height)
{
    g_autoptr(GdkPixbuf) pixels = mesh_file_icon_pixels(MESH_FILE_ICON(paintable), ceil(width), ceil(height));
    if (!pixels)
        return;
    g_autoptr(GdkTexture) texture = gdk_texture_new_for_pixbuf(pixels);
    gdk_paintable_snapshot(GDK_PAINTABLE(texture), snapshot, width, height);
}

static gint intrinsic_width(GdkPaintable *paintable)
{
    return MESH_FILE_ICON(paintable)->width;
}

static gint intrinsic_height(GdkPaintable *paintable)
{
    return MESH_FILE_ICON(paintable)->height;
}

static GdkPaintableFlags flags(GdkPaintable *paintable)
{
    (void)paintable;
    return GDK_PAINTABLE_STATIC_SIZE | GDK_PAINTABLE_STATIC_CONTENTS;
}

static void paintable_init(GdkPaintableInterface *iface)
{
    iface->snapshot = snapshot;
    iface->get_intrinsic_width = intrinsic_width;
    iface->get_intrinsic_height = intrinsic_height;
    iface->get_flags = flags;
}

static void mesh_file_icon_finalize(GObject *object)
{
    MeshFileIcon *icon = MESH_FILE_ICON(object);
    g_free(icon->path);
    G_OBJECT_CLASS(mesh_file_icon_parent_class)->finalize(object);
}

static void mesh_file_icon_class_init(MeshFileIconClass *klass)
{
    G_OBJECT_CLASS(klass)->finalize = mesh_file_icon_finalize;
}

static void mesh_file_icon_init(MeshFileIcon *icon)
{
    (void)icon;
}

MeshFileIcon *mesh_file_icon_new(const gchar *path)
{
    gint width = 0;
    gint height = 0;
    GdkPixbufFormat *format = gdk_pixbuf_get_file_info(path, &width, &height);
    if (!format || width <= 0 || height <= 0)
        return NULL;
    MeshFileIcon *icon = g_object_new(MESH_TYPE_FILE_ICON, NULL);
    icon->path = g_canonicalize_filename(path, NULL);
    icon->width = width;
    icon->height = height;
    icon->scalable = gdk_pixbuf_format_is_scalable(format);
    return icon;
}

MeshFileIcon *mesh_file_icon_new_resource(const gchar *path)
{
    const gboolean scalable = g_str_has_suffix(path, ".svg");
    g_autoptr(GdkPixbuf) preview = scalable ? gdk_pixbuf_new_from_resource_at_scale(path, 128, 128, TRUE, NULL) :
                                           gdk_pixbuf_new_from_resource(path, NULL);
    if (!preview)
        return NULL;
    MeshFileIcon *icon = g_object_new(MESH_TYPE_FILE_ICON, NULL);
    icon->path = g_strdup(path);
    icon->width = gdk_pixbuf_get_width(preview);
    icon->height = gdk_pixbuf_get_height(preview);
    icon->scalable = scalable;
    icon->resource = TRUE;
    return icon;
}

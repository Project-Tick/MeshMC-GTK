#include <stdio.h>

#include "ui/Ui.h"

static guint32
read_be32 (const guchar *data)
{
  guint32 value;
  memcpy (&value, data, sizeof value);
  return GUINT32_FROM_BE (value);
}

static gboolean
read_qt_geometry (const gchar *encoded, gint *width, gint *height)
{
  gsize length = 0;
  g_autofree guchar *bytes = g_base64_decode (encoded, &length);
  if (length < 46 || read_be32 (bytes) != 0x01D9D0CB)
    return FALSE;
  guint version = (bytes[4] << 8) | bytes[5];
  if (version < 1 || version > 3 || (version == 3 && length < 66))
    return FALSE;
  const guchar *rect = bytes + ((version == 3 && !bytes[44] && !bytes[45]) ? 50 : 24);
  gint64 w = (gint64) (gint32) read_be32 (rect + 8) - (gint32) read_be32 (rect) + 1;
  gint64 h = (gint64) (gint32) read_be32 (rect + 12) - (gint32) read_be32 (rect + 4) + 1;
  if (w <= 0 || h <= 0 || w > G_MAXINT || h > G_MAXINT)
    return FALSE;
  *width = (gint) w;
  *height = (gint) h;
  return TRUE;
}

void
mesh_gui_restore_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key)
{
  if (!settings || !mesh_settings_contains (settings, key))
    return;
  g_autoptr (GVariant) setting = mesh_settings_get (settings, key);
  if (!setting || !g_variant_is_of_type (setting, G_VARIANT_TYPE_STRING))
    return;
  const gchar *encoded = g_variant_get_string (setting, NULL);
  gint width = 0, height = 0;
  gint used = 0;
  gboolean native = sscanf (encoded, "%7dx%7d%n", &width, &height, &used) == 2 && encoded[used] == '\0';
  if ((!native && !read_qt_geometry (encoded, &width, &height)) || width <= 0 || height <= 0)
    return;

  GdkDisplay *display = gtk_widget_get_display (GTK_WIDGET (window));
  GListModel *monitors = gdk_display_get_monitors (display);
  gint max_width = 0, max_height = 0;
  for (guint i = 0; i < g_list_model_get_n_items (monitors); ++i)
    {
      g_autoptr (GdkMonitor) monitor = g_list_model_get_item (monitors, i);
      GdkRectangle geometry;
      gdk_monitor_get_geometry (monitor, &geometry);
      max_width = MAX (max_width, geometry.width);
      max_height = MAX (max_height, geometry.height);
    }
  gtk_window_set_default_size (window, max_width > 0 ? MIN (width, max_width) : width,
                               max_height > 0 ? MIN (height, max_height) : height);
}

gboolean
mesh_gui_save_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key, GError **error)
{
  if (!settings || !mesh_settings_contains (settings, key))
    return TRUE;
  gint width = gtk_widget_get_width (GTK_WIDGET (window));
  gint height = gtk_widget_get_height (GTK_WIDGET (window));
  if (width <= 0 || height <= 0)
    gtk_window_get_default_size (window, &width, &height);
  if (width <= 0 || height <= 0)
    return TRUE;
  g_autofree gchar *encoded = g_strdup_printf ("%dx%d", width, height);
  return mesh_settings_set (settings, key, g_variant_new_string (encoded), error);
}

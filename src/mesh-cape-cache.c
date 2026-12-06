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

#include "mesh-cape-cache.h"

#include <string.h>

#include "mesh-file-system.h"
#include "mesh-skin-utils.h"
#ifdef MESH_SKIN_HTTP
#include "mesh-download.h"
#include "mesh-net-job.h"
#endif

enum
{
  MAX_CAPES = 2048,
  MAX_CACHE_SIZE = 32 * 1024 * 1024
};
typedef struct
{
  GBytes *png;
  GdkPixbuf *pixels;
} Cape;
typedef struct
{
  gchar *id;
  gchar *uri;
} Request;

struct _MeshCapeCache
{
  GObject parent;
  gchar *path;
  GHashTable *items;
  GdkPixbuf *placeholder;
  GSource *save_timer;
  gboolean dirty;
  GMainContext *context;
  SoupSession *session;
  GQueue requests;
  gboolean downloading;
};

static guint ready_signal;
G_DEFINE_TYPE (MeshCapeCache, mesh_cape_cache, G_TYPE_OBJECT)

static void
free_cape (gpointer data)
{
  Cape *cape = data;
  g_bytes_unref (cape->png);
  g_object_unref (cape->pixels);
  g_free (cape);
}
static void
free_request (gpointer data)
{
  Request *request = data;
  g_free (request->id);
  g_free (request->uri);
  g_free (request);
}
static void
finalize (GObject *object)
{
  MeshCapeCache *cache = MESH_CAPE_CACHE (object);
  if (cache->save_timer)
    {
      g_source_destroy (cache->save_timer);
      g_source_unref (cache->save_timer);
    }
  if (cache->dirty)
    mesh_cape_cache_save (cache, NULL);
  g_clear_object (&cache->session);
  g_queue_clear_full (&cache->requests, free_request);
  g_hash_table_unref (cache->items);
  g_clear_object (&cache->placeholder);
  g_main_context_unref (cache->context);
  g_free (cache->path);
  G_OBJECT_CLASS (mesh_cape_cache_parent_class)->finalize (object);
}
static void
mesh_cape_cache_class_init (MeshCapeCacheClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  ready_signal = g_signal_new ("cape-ready", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                               0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}
static void
mesh_cape_cache_init (MeshCapeCache *cache)
{
  cache->items = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, free_cape);
  cache->placeholder = mesh_skin_placeholder ("placeholder_cape.png");
  cache->context = g_main_context_ref_thread_default ();
  g_queue_init (&cache->requests);
}

static gboolean
valid_id (const gchar *id)
{
  return id && *id && strlen (id) <= 128 && g_utf8_validate (id, -1, NULL);
}

static gboolean
add (MeshCapeCache *cache, const gchar *id, GBytes *png, GError **error)
{
  if (!valid_id (id))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid cape ID");
      return FALSE;
    }
  if (g_hash_table_size (cache->items) >= MAX_CAPES && !g_hash_table_contains (cache->items, id))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "Cape cache is full");
      return FALSE;
    }
  g_autoptr (GdkPixbuf) pixels = mesh_cape_decode (png, error);
  if (!pixels)
    return FALSE;
  Cape *cape = g_new (Cape, 1);
  *cape = (Cape){ g_bytes_ref (png), g_steal_pointer (&pixels) };
  g_hash_table_replace (cache->items, g_strdup (id), cape);
  return TRUE;
}

static guint32
pop_uint (const guint8 **cursor, gsize *remain)
{
  if (*remain < 4)
    return G_MAXUINT32;
  guint32 number;
  memcpy (&number, *cursor, 4);
  *cursor += 4;
  *remain -= 4;
  return GUINT32_FROM_BE (number);
}

static void
load (MeshCapeCache *cache)
{
  if (!g_file_test (cache->path, G_FILE_TEST_IS_REGULAR))
    return;
  g_autoptr (GFile) path = g_file_new_for_path (cache->path);
  g_autoptr (GBytes) file = mesh_fs_read_limited (path, MAX_CACHE_SIZE, NULL, NULL);
  if (!file)
    return;
  gsize size;
  const guint8 *bytes = g_bytes_get_data (file, &size);
  guint32 count = pop_uint (&bytes, &size);
  if (count > MAX_CAPES)
    return;
  for (guint i = 0; i < count; ++i)
    {
      guint32 name_size = pop_uint (&bytes, &size);
      if (!name_size || name_size > 256 || name_size % 2 || name_size > size)
        break;
      gunichar2 name[129] = { 0 };
      for (guint j = 0; j < name_size / 2; ++j)
        name[j] = ((guint16) bytes[j * 2] << 8) | bytes[j * 2 + 1];
      g_autofree gchar *id = g_utf16_to_utf8 (name, name_size / 2, NULL, NULL, NULL);
      bytes += name_size;
      size -= name_size;
      guint32 png_size = pop_uint (&bytes, &size);
      if (png_size > size)
        break;
      g_autoptr (GBytes) png = g_bytes_new (bytes, png_size);
      add (cache, id, png, NULL);
      bytes += png_size;
      size -= png_size;
    }
}

static void
append_uint (GByteArray *output, guint32 value)
{
  guint32 be = GUINT32_TO_BE (value);
  g_byte_array_append (output, (guint8 *) &be, sizeof (be));
}

gboolean
mesh_cape_cache_save (MeshCapeCache *cache, GError **error)
{
  g_autoptr (GByteArray) data = g_byte_array_new ();
  append_uint (data, g_hash_table_size (cache->items));
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, cache->items);
  while (g_hash_table_iter_next (&iter, &key, &value))
    {
      glong size;
      g_autofree gunichar2 *text = g_utf8_to_utf16 (key, -1, NULL, &size, NULL);
      append_uint (data, size * 2);
      for (glong i = 0; i < size; ++i)
        {
          guint16 be = GUINT16_TO_BE (text[i]);
          g_byte_array_append (data, (guint8 *) &be, sizeof (be));
        }
      const Cape *cape = value;
      gsize length;
      const guint8 *png = g_bytes_get_data (cape->png, &length);
      if (data->len + length + 4 > MAX_CACHE_SIZE)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "Cape cache exceeds its storage limit");
          return FALSE;
        }
      append_uint (data, length);
      g_byte_array_append (data, png, length);
    }
  g_autoptr (GBytes) bytes = g_byte_array_free_to_bytes (g_steal_pointer (&data));
  if (!mesh_fs_ensure_parent (cache->path, error) || !mesh_fs_write (cache->path, bytes, error))
    return FALSE;
  cache->dirty = FALSE;
  return TRUE;
}

static gboolean
delayed_save (gpointer data)
{
  MeshCapeCache *cache = data;
  g_clear_pointer (&cache->save_timer, g_source_unref);
  if (cache->dirty)
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_cape_cache_save (cache, &error))
        g_debug ("Cannot save cape cache: %s", error->message);
    }
  return G_SOURCE_REMOVE;
}

gboolean
mesh_cape_cache_put (MeshCapeCache *cache, const gchar *id, GBytes *png, GError **error)
{
  if (!add (cache, id, png, error))
    return FALSE;
  cache->dirty = TRUE;
  if (!cache->save_timer)
    {
      cache->save_timer = g_timeout_source_new_seconds (5);
      g_source_set_callback (cache->save_timer, delayed_save, cache, NULL);
      g_source_attach (cache->save_timer, cache->context);
    }
  g_signal_emit (cache, ready_signal, 0, id);
  return TRUE;
}

MeshCapeCache *
mesh_cape_cache_new (const gchar *path, SoupSession *session)
{
  MeshCapeCache *cache = g_object_new (MESH_TYPE_CAPE_CACHE, NULL);
  cache->path = g_canonicalize_filename (path ? path : "cache/capes.dat", NULL);
  cache->session = session ? g_object_ref (session) : NULL;
  load (cache);
  return cache;
}

GdkPixbuf *
mesh_cape_cache_get (MeshCapeCache *cache, const gchar *id)
{
  Cape *cape = id ? g_hash_table_lookup (cache->items, id) : NULL;
  return cape ? cape->pixels : cache->placeholder;
}

#ifdef MESH_SKIN_HTTP
static void next (MeshCapeCache *cache);
static void
downloaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshCapeCache) cache = data;
  Request *request = g_queue_pop_head (&cache->requests);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) responses = mesh_net_job_run_finish (result, NULL, &error);
  if (responses)
    {
      MeshNetResponse *response = responses->pdata[0];
      if (response->body)
        mesh_cape_cache_put (cache, request->id, response->body, &error);
    }
  if (error)
    g_debug ("Could not cache cape %s: %s", request->id, error->message);
  free_request (request);
  cache->downloading = FALSE;
  next (cache);
}

static void
next (MeshCapeCache *cache)
{
  if (cache->downloading || g_queue_is_empty (&cache->requests))
    return;
  Request *request = g_queue_peek_head (&cache->requests);
  const MeshDownloadOptions options = { .uri = request->uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = MESH_CAPE_MAX_BYTES } };
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (actions, mesh_download_new (cache->session, &options));
  cache->downloading = TRUE;
  mesh_net_job_run_async ("Cape image", actions, NULL, NULL, NULL, downloaded, g_object_ref (cache));
}
#endif

void
mesh_cape_cache_request (MeshCapeCache *cache, const gchar *id, const gchar *url)
{
#ifdef MESH_SKIN_HTTP
  if (!cache->session || !valid_id (id) || !url || g_hash_table_contains (cache->items, id))
    return;
  g_autoptr (GUri) uri = g_uri_parse (url, G_URI_FLAGS_NONE, NULL);
  if (!uri || !g_uri_get_host (uri) || g_uri_get_userinfo (uri) ||
      (!g_str_equal (g_uri_get_scheme (uri), "https") && !g_str_equal (g_uri_get_scheme (uri), "http")))
    return;
  for (GList *request = cache->requests.head; request; request = request->next)
    if (g_str_equal (((Request *) request->data)->id, id))
      return;
  if (cache->requests.length >= MAX_CAPES)
    return;
  Request *request = g_new (Request, 1);
  *request = (Request){ g_strdup (id), g_strdup (url) };
  g_queue_push_tail (&cache->requests, request);
  next (cache);
#else
  (void) cache;
  (void) id;
  (void) url;
#endif
}

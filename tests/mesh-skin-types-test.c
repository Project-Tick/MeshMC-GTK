#include <string.h>

#include "mesh-capes-model.h"
#include "mesh-file-system.h"
#include "mesh-json.h"
#include "mesh-minecraft-account.h"
#include "mesh-skin-utils.h"
#include "mesh-skins-model.h"

static void
skins (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-skins-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *folder = g_build_filename (root, "skins", NULL);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "SkinsDir", g_variant_new_string (folder));
  g_autoptr (MeshSkinsModel) model = mesh_skins_model_new (NULL, settings, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_skins_model_items (model)), ==, 9);
  g_autoptr (MeshSkinEntry) steve = mesh_skins_model_find (model, "Steve");
  g_assert_true (mesh_skin_entry_is_builtin (steve));
  GdkTexture *preview = mesh_skin_entry_preview (steve, MESH_SKIN_SLIM);
  g_assert_cmpint (gdk_texture_get_width (preview), ==, 72);
  g_assert_cmpint (gdk_texture_get_height (preview), ==, 72);
  g_autoptr (GBytes) source = mesh_skin_resource ("textures", "placeholder_skin.png", &error);
  g_assert_no_error (error);
  g_autoptr (MeshSkinEntry) skin = mesh_skins_model_install (model, source, "Steve", &error);
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_skin_entry_name (skin), ==, "Steve_1");
  const gchar *id = mesh_skin_entry_id (skin, MESH_SKIN_CLASSIC);
  g_assert_cmpuint (strlen (id), ==, 64);
  g_autoptr (MeshSkinEntry) found = mesh_skins_model_find_texture (model, id);
  g_assert_nonnull (found);
  g_assert_cmpstr (mesh_skin_entry_id (found, MESH_SKIN_CLASSIC), ==, id);
  g_assert_true (mesh_skins_model_delete (model, "Steve_1", &error));
  g_assert_no_error (error);
  g_assert_null (mesh_skins_model_find (model, "Steve_1"));
  g_autofree gchar *other = g_build_filename (root, "other", NULL);
  g_assert_true (mesh_settings_set (settings, "SkinsDir", g_variant_new_string (other), &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_skins_model_directory (model), ==, other);
  g_clear_object (&model);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
skin_face_layers (void)
{
  const guint32 base = 0x1166ccff, outer = 0xdd442280;
  g_autoptr (GdkPixbuf) texture = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 64, 64);
  gdk_pixbuf_fill (texture, 0);
  g_autoptr (GdkPixbuf) head = gdk_pixbuf_new_subpixbuf (texture, 8, 8, 8, 8);
  g_autoptr (GdkPixbuf) cover = gdk_pixbuf_new_subpixbuf (texture, 40, 8, 8, 1);
  gdk_pixbuf_fill (head, base);
  gdk_pixbuf_fill (cover, outer);
  guint8 *pixels = gdk_pixbuf_get_pixels (texture);
  const guint8 corner[] = { 0x11, 0x66, 0xcc, 0xff };
  memcpy (pixels, corner, sizeof (corner));

  g_autoptr (GError) error = NULL;
  g_autofree gchar *png = NULL;
  gsize length;
  g_assert_true (gdk_pixbuf_save_to_buffer (texture, &png, &length, "png", &error, NULL));
  g_assert_no_error (error);
  g_autofree gchar *encoded = g_base64_encode ((const guint8 *) png, length);
  g_autoptr (JsonObject) record = json_object_new ();
  JsonObject *profile = json_object_new ();
  JsonObject *skin = json_object_new ();
  json_object_set_string_member (record, "type", "MSA");
  json_object_set_string_member (skin, "data", encoded);
  json_object_set_object_member (profile, "skin", skin);
  json_object_set_object_member (record, "profile", profile);
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_read (record, &error);
  g_assert_no_error (error);

  g_autoptr (GdkPixbuf) face = mesh_minecraft_account_face (account);
  g_assert_cmpint (gdk_pixbuf_get_width (face), ==, 72);
  g_assert_cmpint (gdk_pixbuf_get_height (face), ==, 72);
  const guint8 *rgba = gdk_pixbuf_read_pixels (face);
  gint stride = gdk_pixbuf_get_rowstride (face);
  g_assert_cmpint (rgba[3], ==, 128);
  g_assert_cmpint (rgba[71 * stride + 3], ==, 0);
  g_assert_cmpmem (rgba + 36 * stride + 36 * 4, 4, corner, sizeof (corner));
  g_assert_cmpint (rgba[5 * stride + 36 * 4 + 3], ==, 255);
  g_assert_cmpint (rgba[5 * stride + 36 * 4], >, 0x11);
}

static void
append_size (GByteArray *bytes, guint n)
{
  guint32 word = GUINT32_TO_BE (n);
  g_byte_array_append (bytes, (guint8 *) &word, sizeof (word));
}

static void
capes (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-capes-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *path = g_build_filename (root, "capes.dat", NULL);
  g_autoptr (GBytes) png = mesh_skin_resource ("textures", "placeholder_cape.png", &error);
  g_assert_no_error (error);
  gsize size;
  const guint8 *pixels = g_bytes_get_data (png, &size);
  g_autoptr (GByteArray) old = g_byte_array_new ();
  append_size (old, 1);
  append_size (old, 2);
  const guint8 legacy_name[] = { 0, 'x' };
  g_byte_array_append (old, legacy_name, sizeof (legacy_name));
  append_size (old, size);
  g_byte_array_append (old, pixels, size);
  g_autoptr (GBytes) old_cache = g_byte_array_free_to_bytes (g_steal_pointer (&old));
  g_assert_true (mesh_fs_write (path, old_cache, &error));
  g_assert_no_error (error);
  g_autoptr (MeshCapeCache) cache = mesh_cape_cache_new (path, NULL);
  g_assert_true (mesh_cape_cache_get (cache, "x") != mesh_cape_cache_get (cache, NULL));

  g_autoptr (MeshCapesModel) model = mesh_capes_model_new (cache);
  g_autoptr (JsonArray) profile = json_array_new ();
  JsonObject *record = json_object_new ();
  json_object_set_string_member (record, "id", "x");
  json_object_set_string_member (record, "alias", "Founder");
  json_array_add_object_element (profile, record);
  mesh_capes_model_set_profile (model, profile);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_capes_model_items (model)), ==, 2);
  g_autoptr (MeshCapeEntry) entry = g_list_model_get_item (mesh_capes_model_items (model), 1);
  g_assert_cmpstr (mesh_cape_entry_name (entry), ==, "Founder");
  g_assert_cmpint (gdk_texture_get_height (mesh_cape_entry_preview (entry)), ==, 64);
  g_assert_true (mesh_cape_cache_put (cache, "second", png, &error));
  g_assert_no_error (error);
  g_autoptr (MeshCapeEntry) first = g_list_model_get_item (mesh_capes_model_items (model), 1);
  g_assert_true (first == entry);
  g_assert_true (mesh_cape_cache_save (cache, &error));
  g_assert_no_error (error);
  g_autoptr (MeshCapeCache) reloaded = mesh_cape_cache_new (path, NULL);
  g_assert_true (mesh_cape_cache_get (reloaded, "second") != mesh_cape_cache_get (reloaded, NULL));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/skins/catalog", skins);
  g_test_add_func ("/skins/face-layers", skin_face_layers);
  g_test_add_func ("/skins/legacy-cape-cache", capes);
  return g_test_run ();
}

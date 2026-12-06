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

#include "mesh-minecraft-account.h"
#include "mesh-skin-utils.h"

struct _MeshMinecraftAccount
{
  GObject parent_instance;
  JsonObject *record;
  gchar *id;
  MeshAccountState state;
  guint uses;
};

G_DEFINE_FINAL_TYPE (MeshMinecraftAccount, mesh_minecraft_account, G_TYPE_OBJECT)

static guint changed_signal;

static void
finalize (GObject *object)
{
  MeshMinecraftAccount *self = MESH_MINECRAFT_ACCOUNT (object);
  g_clear_pointer (&self->record, json_object_unref);
  g_free (self->id);
  G_OBJECT_CLASS (mesh_minecraft_account_parent_class)->finalize (object);
}

static void
mesh_minecraft_account_class_init (MeshMinecraftAccountClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  changed_signal = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_minecraft_account_init (MeshMinecraftAccount *self)
{
  self->id = g_uuid_string_random ();
  self->record = json_object_new ();
  json_object_set_string_member (self->record, "type", "MSA");
}

MeshMinecraftAccount *
mesh_minecraft_account_new (void)
{
  return g_object_new (MESH_TYPE_MINECRAFT_ACCOUNT, NULL);
}

MeshMinecraftAccount *
mesh_minecraft_account_read (JsonObject *record, GError **error)
{
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_new ();
  return mesh_minecraft_account_set_data (account, record, error) ? g_steal_pointer (&account) : NULL;
}

JsonObject *
mesh_minecraft_account_write (MeshMinecraftAccount *account)
{
  return mesh_account_data_copy (account->record);
}

gboolean
mesh_minecraft_account_set_data (MeshMinecraftAccount *account, JsonObject *record, GError **error)
{
  JsonObject *value = mesh_account_data_read (record, error);
  if (!value)
    return FALSE;
  json_object_unref (account->record);
  account->record = value;
  g_signal_emit (account, changed_signal, 0);
  return TRUE;
}

const gchar *
mesh_minecraft_account_id (MeshMinecraftAccount *account)
{
  return account->id;
}

const gchar *
mesh_minecraft_account_profile_name (MeshMinecraftAccount *account)
{
  return mesh_account_json_string (mesh_account_json_object (account->record, "profile"), "name");
}

const gchar *
mesh_minecraft_account_xid (MeshMinecraftAccount *account)
{
  return mesh_account_json_string (mesh_account_data_token_extra (account->record, "xrp-main"), "xid");
}

const gchar *
mesh_minecraft_account_gamertag (MeshMinecraftAccount *account)
{
  return mesh_account_json_string (mesh_account_data_token_extra (account->record, "xrp-main"), "gtg");
}

static JsonObject *
current_skin (MeshMinecraftAccount *account)
{
  return mesh_account_json_object (mesh_account_json_object (account->record, "profile"), "skin");
}

GBytes *
mesh_minecraft_account_skin (MeshMinecraftAccount *account)
{
  const gchar *text = mesh_account_json_string (current_skin (account), "data");
  if (!*text || strlen (text) > (MESH_SKIN_MAX_BYTES * 4 / 3 + 4))
    return NULL;
  gsize size;
  guchar *bytes = g_base64_decode (text, &size);
  return g_bytes_new_take (bytes, size);
}

MeshSkinModel
mesh_minecraft_account_skin_model (MeshMinecraftAccount *account)
{
  return g_ascii_strcasecmp (mesh_account_json_string (current_skin (account), "variant"), "SLIM") == 0 ? MESH_SKIN_SLIM : MESH_SKIN_CLASSIC;
}

const gchar *
mesh_minecraft_account_cape (MeshMinecraftAccount *account)
{
  return mesh_account_json_string (mesh_account_json_object (account->record, "profile"), "cape");
}

void
mesh_minecraft_account_cache_capes (MeshMinecraftAccount *account, MeshCapeCache *cache)
{
  JsonObject *profile = mesh_account_json_object (account->record, "profile");
  JsonArray *capes = profile ? mesh_json_require_array (json_object_get_member (profile, "capes"), "capes", NULL) : NULL;
  for (guint i = 0; capes && i < json_array_get_length (capes); ++i)
    {
      JsonObject *cape = mesh_json_require_object (json_array_get_element (capes, i), "cape", NULL);
      const gchar *id = mesh_account_json_string (cape, "id");
      const gchar *url = mesh_account_json_string (cape, "url");
      if (*id && *url)
        mesh_cape_cache_request (cache, id, url);
    }
}

GdkPixbuf *
mesh_minecraft_account_face (MeshMinecraftAccount *account)
{
  g_autoptr (GBytes) bytes = mesh_minecraft_account_skin (account);
  g_autoptr (GdkPixbuf) skin = bytes ? mesh_skin_decode (bytes, NULL) : NULL;
  if (!skin)
    {
      g_autoptr (MeshSkinEntry) builtin = mesh_skin_entry_builtin ("Steve", NULL);
      if (builtin)
        skin = g_object_ref (mesh_skin_entry_texture (builtin, MESH_SKIN_CLASSIC));
    }
  if (!skin)
    return NULL;
  g_autoptr (GdkPixbuf) head = gdk_pixbuf_new_subpixbuf (skin, 8, 8, 8, 8);
  g_autoptr (GdkPixbuf) cover = gdk_pixbuf_new_subpixbuf (skin, 40, 8, 8, 8);
  GdkPixbuf *face = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 72, 72);
  gdk_pixbuf_fill (face, 0);
  g_autoptr (GdkPixbuf) background = gdk_pixbuf_new_subpixbuf (face, 4, 4, 64, 64);
  gdk_pixbuf_fill (background, 0x000000ff);
  gdk_pixbuf_composite (head, face, 4, 4, 64, 64, 4, 4, 8, 8, GDK_INTERP_NEAREST, 255);
  gdk_pixbuf_composite (cover, face, 0, 0, 72, 72, 0, 0, 9, 9, GDK_INTERP_NEAREST, 255);
  return face;
}

MeshAccountState
mesh_minecraft_account_state (MeshMinecraftAccount *account)
{
  return account->state;
}

void
mesh_minecraft_account_set_state (MeshMinecraftAccount *account, MeshAccountState state)
{
  if (account->state != state)
    {
      account->state = state;
      g_signal_emit (account, changed_signal, 0);
    }
}

gboolean
mesh_minecraft_account_should_refresh (MeshMinecraftAccount *account)
{
  if (account->uses || account->state == MESH_ACCOUNT_WORKING || account->state == MESH_ACCOUNT_GONE ||
      !*mesh_account_json_string (mesh_account_json_object (account->record, "msa"), "refresh_token"))
    return FALSE;
  if (account->state != MESH_ACCOUNT_ONLINE)
    return account->state != MESH_ACCOUNT_EXPIRED;
  gint64 expires = 0;
  JsonObject *token = mesh_account_json_object (account->record, "ygg");
  if (token)
    mesh_json_require_integer (json_object_get_member (token, "exp"), "exp", 0, G_MAXINT64, &expires, NULL);
  return expires - g_get_real_time () / G_USEC_PER_SEC < 12 * 3600;
}

gboolean
mesh_minecraft_account_is_in_use (MeshMinecraftAccount *account)
{
  return account->uses != 0;
}

void
mesh_minecraft_account_change_use (MeshMinecraftAccount *account, gboolean in_use)
{
  if (in_use)
    ++account->uses;
  else if (account->uses)
    --account->uses;
  g_signal_emit (account, changed_signal, 0);
}

MeshAuthSession *
mesh_minecraft_account_session (MeshMinecraftAccount *account, gboolean online)
{
  JsonObject *profile = mesh_account_json_object (account->record, "profile");
  const gchar *id = mesh_account_json_string (profile, "id");
  const gchar *token = mesh_account_data_token (account->record, "ygg");
  g_autofree gchar *session_id = online && *token && *id ? g_strdup_printf ("token:%s:%s", token, id) : g_strdup ("-");
  MeshAuthSessionStatus status = MESH_AUTH_REQUIRES_OAUTH;
  if (mesh_account_data_can_play (account->record))
    {
      if (!*id)
        status = MESH_AUTH_REQUIRES_PROFILE;
      else if (!online)
        status = MESH_AUTH_PLAYABLE_OFFLINE;
      else if (account->state == MESH_ACCOUNT_ONLINE && *token)
        status = MESH_AUTH_PLAYABLE_ONLINE;
    }
  MeshAuthSessionData data = {
    .status = status,
    .session = session_id,
    .access_token = online ? token : "0",
    .player_name = mesh_account_json_string (profile, "name"),
    .uuid = id,
    .user_type = "msa",
    .server_online = account->state == MESH_ACCOUNT_ONLINE,
    .wants_online = online,
  };
  MeshAuthSession *session = mesh_auth_session_new (&data);
  g_object_set_data_full (G_OBJECT (session), "minecraft-account", g_object_ref (account), g_object_unref);
  return session;
}

MeshMinecraftAccount *
mesh_minecraft_account_from_session (MeshAuthSession *session)
{
  return g_object_get_data (G_OBJECT (session), "minecraft-account");
}

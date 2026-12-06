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

#include "mesh-auth-session.h"

struct _MeshAuthSession
{
  GObject parent_instance;
  MeshAuthSessionData data;
};

G_DEFINE_FINAL_TYPE (MeshAuthSession, mesh_auth_session, G_TYPE_OBJECT)

static void
finalize (GObject *object)
{
  MeshAuthSession *self = MESH_AUTH_SESSION (object);
  g_free ((gchar *) self->data.client_token);
  g_free ((gchar *) self->data.username);
  g_free ((gchar *) self->data.session);
  g_free ((gchar *) self->data.access_token);
  g_free ((gchar *) self->data.player_name);
  g_free ((gchar *) self->data.uuid);
  g_free ((gchar *) self->data.user_type);
  G_OBJECT_CLASS (mesh_auth_session_parent_class)->finalize (object);
}

static void
mesh_auth_session_class_init (MeshAuthSessionClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_auth_session_init (MeshAuthSession *self)
{
  (void) self;
}

MeshAuthSession *
mesh_auth_session_new (const MeshAuthSessionData *data)
{
  MeshAuthSession *session = g_object_new (MESH_TYPE_AUTH_SESSION, NULL);
  session->data = *data;
  session->data.client_token = g_strdup (data->client_token);
  session->data.username = g_strdup (data->username);
  session->data.session = g_strdup (data->session);
  session->data.access_token = g_strdup (data->access_token);
  session->data.player_name = g_strdup (data->player_name);
  session->data.uuid = g_strdup (data->uuid);
  session->data.user_type = g_strdup (data->user_type);
  return session;
}

MeshAuthSession *
mesh_auth_session_new_demo (const gchar *name)
{
  g_autofree gchar *identity = g_strconcat ("OfflinePlayer:", name, NULL);
  g_autofree gchar *uuid = g_compute_checksum_for_string (G_CHECKSUM_MD5, identity, -1);
  uuid[12] = '3';
  uuid[16] = "89ab"[g_ascii_xdigit_value (uuid[16]) & 3];
  const MeshAuthSessionData data = {
    .status = MESH_AUTH_PLAYABLE_ONLINE,
    .session = "-",
    .access_token = "0",
    .player_name = name,
    .uuid = uuid,
    .user_type = "legacy",
    .demo = TRUE,
  };
  return mesh_auth_session_new (&data);
}

gboolean
mesh_auth_session_make_offline (MeshAuthSession *session, const gchar *name)
{
  MeshAuthSessionData *data = &session->data;
  if (data->status != MESH_AUTH_PLAYABLE_OFFLINE && data->status != MESH_AUTH_PLAYABLE_ONLINE)
    return FALSE;
  g_set_str ((gchar **) &data->session, "-");
  g_set_str ((gchar **) &data->player_name, name);
  data->status = MESH_AUTH_PLAYABLE_OFFLINE;
  return TRUE;
}

const MeshAuthSessionData *
mesh_auth_session_data (MeshAuthSession *session)
{
  return &session->data;
}

GHashTable *
mesh_auth_session_censor (MeshAuthSession *session)
{
  const MeshAuthSessionData *data = &session->data;
  GHashTable *filter = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  const gchar *const secrets[] = { data->access_token, data->client_token, data->session, data->uuid, data->username };
  for (guint i = 0; i < G_N_ELEMENTS (secrets); ++i)
    if (secrets[i] && strlen (secrets[i]) > 1)
      g_hash_table_replace (filter, g_strdup (secrets[i]), g_strdup ("<REDACTED>"));
  return filter;
}

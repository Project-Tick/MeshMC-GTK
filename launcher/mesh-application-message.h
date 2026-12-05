#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
  gchar *command;
  GHashTable *args;
} MeshApplicationMessage;

MeshApplicationMessage *mesh_application_message_new (const gchar *command);
void mesh_application_message_set_arg (MeshApplicationMessage *message, const gchar *key, const gchar *value);
const gchar *mesh_application_message_get_arg (const MeshApplicationMessage *message, const gchar *key);
GBytes *mesh_application_message_serialize (const MeshApplicationMessage *message, GError **error);
MeshApplicationMessage *mesh_application_message_parse (GBytes *bytes, GError **error);
void mesh_application_message_free (MeshApplicationMessage *message);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshApplicationMessage, mesh_application_message_free)

G_END_DECLS

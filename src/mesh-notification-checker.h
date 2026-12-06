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

#pragma once

#include "mesh-http-meta-cache.h"

G_BEGIN_DECLS

typedef struct _SoupSession SoupSession;

typedef enum
{
  MESH_NOTIFICATION_CRITICAL,
  MESH_NOTIFICATION_WARNING,
  MESH_NOTIFICATION_INFORMATION
} MeshNotificationSeverity;

#define MESH_TYPE_NOTIFICATION_ENTRY (mesh_notification_entry_get_type ())
G_DECLARE_FINAL_TYPE (MeshNotificationEntry, mesh_notification_entry, MESH, NOTIFICATION_ENTRY, GObject)

gint mesh_notification_entry_id (MeshNotificationEntry *entry);
const gchar *mesh_notification_entry_message (MeshNotificationEntry *entry);
MeshNotificationSeverity mesh_notification_entry_severity (MeshNotificationEntry *entry);

typedef struct
{
  const gchar *uri;
  const gchar *channel;
  const gchar *platform;
  const gchar *version;
} MeshNotificationOptions;

/* Returns an owned array of the entries applicable to the target. */
GPtrArray *mesh_notification_parse (GBytes *bytes, const MeshNotificationOptions *target, GError **error);

#define MESH_TYPE_NOTIFICATION_CHECKER (mesh_notification_checker_get_type ())
G_DECLARE_FINAL_TYPE (MeshNotificationChecker, mesh_notification_checker, MESH, NOTIFICATION_CHECKER, GObject)

/* Signals: notification-check-finished (), notification-check-failed (message). */
MeshNotificationChecker *mesh_notification_checker_new (SoupSession *session, MeshHttpCache *cache, const MeshNotificationOptions *options);
GListModel *mesh_notification_checker_entries (MeshNotificationChecker *checker);
gboolean mesh_notification_checker_loading (MeshNotificationChecker *checker);
void mesh_notification_checker_check_async (MeshNotificationChecker *checker, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_notification_checker_check_finish (MeshNotificationChecker *checker, GAsyncResult *result, GError **error);

G_END_DECLS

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

#include <glib-object.h>

G_BEGIN_DECLS

typedef void (*MeshUsesChanged) (GObject *owner, gint count);

typedef struct
{
  GObject *owner;
  gint *counter;
  MeshUsesChanged changed;
} MeshUseLock;

static inline MeshUseLock *
mesh_use_lock_new (GObject *owner, gint *counter, MeshUsesChanged changed)
{
  MeshUseLock *lock = g_new (MeshUseLock, 1);
  *lock = (MeshUseLock) { g_object_ref (owner), counter, changed };
  const gint count = g_atomic_int_add (counter, 1) + 1;
  if (changed)
    changed (owner, count);
  return lock;
}

static inline void
mesh_use_lock_free (MeshUseLock *lock)
{
  const gint count = g_atomic_int_add (lock->counter, -1) - 1;
  if (lock->changed)
    lock->changed (lock->owner, count);
  g_object_unref (lock->owner);
  g_free (lock);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshUseLock, mesh_use_lock_free)

G_END_DECLS

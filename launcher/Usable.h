#pragma once

#include <glib-object.h>

G_BEGIN_DECLS

typedef void (*MeshUsesChanged)(GObject *owner, gint count);

typedef struct
{
    GObject *owner;
    gint *counter;
    MeshUsesChanged changed;
} MeshUseLock;

static inline MeshUseLock *mesh_use_lock_new(GObject *owner, gint *counter, MeshUsesChanged changed)
{
    MeshUseLock *lock = g_new(MeshUseLock, 1);
    *lock = (MeshUseLock){g_object_ref(owner), counter, changed};
    const gint count = g_atomic_int_add(counter, 1) + 1;
    if (changed)
        changed(owner, count);
    return lock;
}

static inline void mesh_use_lock_free(MeshUseLock *lock)
{
    const gint count = g_atomic_int_add(lock->counter, -1) - 1;
    if (lock->changed)
        lock->changed(lock->owner, count);
    g_object_unref(lock->owner);
    g_free(lock);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshUseLock, mesh_use_lock_free)

G_END_DECLS

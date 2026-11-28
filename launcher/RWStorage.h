#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
    GRWLock lock;
    GHashTable *values;
    GHashTable *stale;
    GCopyFunc copy_value;
} MeshRWStorage;

static inline void mesh_rw_storage_init(MeshRWStorage *storage, GCopyFunc copy_value, GDestroyNotify destroy_value)
{
    g_rw_lock_init(&storage->lock);
    storage->values = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, destroy_value);
    storage->stale = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    storage->copy_value = copy_value;
}

static inline void mesh_rw_storage_add(MeshRWStorage *storage, const gchar *key, gpointer value)
{
    g_rw_lock_writer_lock(&storage->lock);
    g_hash_table_replace(storage->values, g_strdup(key), storage->copy_value(value, NULL));
    g_hash_table_remove(storage->stale, key);
    g_rw_lock_writer_unlock(&storage->lock);
}

static inline gpointer mesh_rw_storage_get(MeshRWStorage *storage, const gchar *key)
{
    g_rw_lock_reader_lock(&storage->lock);
    gpointer value = g_hash_table_lookup(storage->values, key);
    gpointer result = value ? storage->copy_value(value, NULL) : NULL;
    g_rw_lock_reader_unlock(&storage->lock);
    return result;
}

static inline gboolean mesh_rw_storage_has(MeshRWStorage *storage, const gchar *key)
{
    g_rw_lock_reader_lock(&storage->lock);
    const gboolean found = g_hash_table_contains(storage->values, key);
    g_rw_lock_reader_unlock(&storage->lock);
    return found;
}

static inline gboolean mesh_rw_storage_is_stale(MeshRWStorage *storage, const gchar *key)
{
    g_rw_lock_reader_lock(&storage->lock);
    const gboolean stale = !g_hash_table_contains(storage->values, key) || g_hash_table_contains(storage->stale, key);
    g_rw_lock_reader_unlock(&storage->lock);
    return stale;
}

static inline void mesh_rw_storage_set_stale(MeshRWStorage *storage, const gchar *key)
{
    g_rw_lock_writer_lock(&storage->lock);
    if (g_hash_table_contains(storage->values, key))
        g_hash_table_add(storage->stale, g_strdup(key));
    g_rw_lock_writer_unlock(&storage->lock);
}

static inline void mesh_rw_storage_clear(MeshRWStorage *storage)
{
    g_rw_lock_writer_lock(&storage->lock);
    g_hash_table_remove_all(storage->values);
    g_hash_table_remove_all(storage->stale);
    g_rw_lock_writer_unlock(&storage->lock);
}

static inline void mesh_rw_storage_destroy(MeshRWStorage *storage)
{
    g_hash_table_unref(storage->values);
    g_hash_table_unref(storage->stale);
    g_rw_lock_clear(&storage->lock);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(MeshRWStorage, mesh_rw_storage_destroy)

G_END_DECLS

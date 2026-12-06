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

#include "mesh-mirrors.h"
#include "mesh-config.h"

#define UNREACHABLE_INTERVAL (5 * 60 * G_USEC_PER_SEC)

struct _MeshMirrors
{
  gatomicrefcount refs;
  GMutex mutex;
  GPtrArray *sites;
  GHashTable *groups;
  GHashTable *unreachable;
  MeshMirrorsShuffle shuffle;
};

static void
shuffle_group (GPtrArray *group)
{
  for (guint i = group->len; i > 1; --i)
    {
      const guint j = g_random_int_range (0, i);
      gpointer first = group->pdata[i - 1];
      group->pdata[i - 1] = group->pdata[j];
      group->pdata[j] = first;
    }
}

static GPtrArray *
copy_groups (const gchar *const *const *groups)
{
  GPtrArray *copy = g_ptr_array_new_with_free_func ((GDestroyNotify) g_strfreev);
  for (; groups && *groups; ++groups)
    if (**groups)
      g_ptr_array_add (copy, g_strdupv ((gchar **) *groups));
  return copy;
}

MeshMirrors *
mesh_mirrors_new (void)
{
  MeshMirrors *mirrors = g_new0 (MeshMirrors, 1);
  g_atomic_ref_count_init (&mirrors->refs);
  g_mutex_init (&mirrors->mutex);
  const gchar *const *defaults[] = { mesh_build_config.files_mirrors, mesh_build_config.meta_mirrors, NULL };
  mirrors->sites = copy_groups (defaults);
  mirrors->groups = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_ptr_array_unref);
  mirrors->unreachable = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  mirrors->shuffle = shuffle_group;
  return mirrors;
}

MeshMirrors *
mesh_mirrors_ref (MeshMirrors *mirrors)
{
  g_atomic_ref_count_inc (&mirrors->refs);
  return mirrors;
}

void
mesh_mirrors_unref (MeshMirrors *mirrors)
{
  if (!mirrors || !g_atomic_ref_count_dec (&mirrors->refs))
    return;
  g_ptr_array_unref (mirrors->sites);
  g_hash_table_unref (mirrors->groups);
  g_hash_table_unref (mirrors->unreachable);
  g_mutex_clear (&mirrors->mutex);
  g_free (mirrors);
}

void
mesh_mirrors_set_sites (MeshMirrors *mirrors, const gchar *const *const *sites)
{
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&mirrors->mutex);
  g_ptr_array_unref (mirrors->sites);
  mirrors->sites = copy_groups (sites);
  g_hash_table_remove_all (mirrors->groups);
  g_hash_table_remove_all (mirrors->unreachable);
}

void
mesh_mirrors_set_list (MeshMirrors *mirrors, const gchar *site, const gchar *const *const *groups)
{
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&mirrors->mutex);
  for (guint i = 0; i < mirrors->sites->len; ++i)
    {
      const gchar *const *bases = mirrors->sites->pdata[i];
      if (g_str_equal (site, bases[0]))
        {
          if (groups && *groups)
            g_hash_table_replace (mirrors->groups, g_strdup (site), copy_groups (groups));
          else
            g_hash_table_remove (mirrors->groups, site);
          return;
        }
    }
}

void
mesh_mirrors_set_shuffle (MeshMirrors *mirrors, MeshMirrorsShuffle shuffle)
{
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&mirrors->mutex);
  mirrors->shuffle = shuffle ? shuffle : shuffle_group;
}

static const gchar *
matching_base (const gchar *url, const gchar *const *bases)
{
  for (; *bases; ++bases)
    {
      const gsize length = strlen (*bases);
      if (!length || !g_str_has_prefix (url, *bases))
        continue;
      if ((*bases)[length - 1] == '/' || !url[length] || strchr ("/?#", url[length]))
        return *bases;
    }
  return NULL;
}

static const gchar *const *
find_site (MeshMirrors *mirrors, const gchar *url, const gchar **base)
{
  for (guint i = 0; i < mirrors->sites->len; ++i)
    {
      const gchar *const *site = mirrors->sites->pdata[i];
      *base = matching_base (url, site);
      if (*base)
        return site;
      const GPtrArray *groups = g_hash_table_lookup (mirrors->groups, site[0]);
      for (guint j = 0; groups && j < groups->len; ++j)
        {
          *base = matching_base (url, groups->pdata[j]);
          if (*base)
            return site;
        }
    }
  return NULL;
}

static GPtrArray *
ordered_bases (MeshMirrors *mirrors, const gchar *const *site)
{
  const GPtrArray *groups = g_hash_table_lookup (mirrors->groups, site[0]);
  GPtrArray *ordered = g_ptr_array_new ();
  for (guint i = 0; groups && i < groups->len; ++i)
    {
      g_autoptr (GPtrArray) group = g_ptr_array_new ();
      for (const gchar *const *base = groups->pdata[i]; *base; ++base)
        g_ptr_array_add (group, (gpointer) *base);
      mirrors->shuffle (group);
      for (guint j = 0; j < group->len; ++j)
        g_ptr_array_add (ordered, group->pdata[j]);
    }
  for (const gchar *const *base = site; *base; ++base)
    if (!g_ptr_array_find_with_equal_func (ordered, *base, g_str_equal, NULL))
      g_ptr_array_add (ordered, (gpointer) *base);
  return ordered;
}

gchar **
mesh_mirrors_candidates (MeshMirrors *mirrors, const gchar *url)
{
  g_autoptr (GPtrArray) candidates = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GMutexLocker) lock = mirrors ? g_mutex_locker_new (&mirrors->mutex) : NULL;
  const gchar *base = NULL;
  const gchar *const *site = mirrors ? find_site (mirrors, url, &base) : NULL;
  if (!site)
    g_ptr_array_add (candidates, g_strdup (url));
  else
    {
      const gint64 now = g_get_monotonic_time ();
      const gchar *suffix = url + strlen (base);
      g_autoptr (GPtrArray) ordered = ordered_bases (mirrors, site);
      for (guint pass = 0; pass < 2; ++pass)
        {
          for (guint i = 0; i < ordered->len; ++i)
            {
              const gchar *candidate = ordered->pdata[i];
              const gint64 *wait_until = g_hash_table_lookup (mirrors->unreachable, candidate);
              const gboolean unavailable = wait_until && *wait_until > now;
              if ((pass == 1) == unavailable)
                g_ptr_array_add (candidates, g_strconcat (candidate, suffix, NULL));
            }
        }
    }
  g_ptr_array_add (candidates, NULL);
  return (gchar **) g_ptr_array_free (g_steal_pointer (&candidates), FALSE);
}

void
mesh_mirrors_mark_unreachable (MeshMirrors *mirrors, const gchar *url)
{
  if (!mirrors)
    return;
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&mirrors->mutex);
  const gchar *base;
  if (find_site (mirrors, url, &base))
    {
      gint64 *until = g_new (gint64, 1);
      *until = g_get_monotonic_time () + UNREACHABLE_INTERVAL;
      g_hash_table_replace (mirrors->unreachable, g_strdup (base), until);
    }
}

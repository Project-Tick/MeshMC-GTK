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

#include "mesh-log-model.h"
#include "mesh-strings.h"

struct _MeshLogLine
{
  GObject parent;
  gchar *text;
  MeshLogLevel level;
};
G_DEFINE_TYPE (MeshLogLine, mesh_log_line, G_TYPE_OBJECT)

static void
mesh_log_line_finalize (GObject *object)
{
  g_free (MESH_LOG_LINE (object)->text);
  G_OBJECT_CLASS (mesh_log_line_parent_class)->finalize (object);
}
static void
mesh_log_line_class_init (MeshLogLineClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_log_line_finalize;
}
static void
mesh_log_line_init (MeshLogLine *line)
{
  (void) line;
}

const gchar *
mesh_log_line_text (MeshLogLine *line)
{
  return line->text;
}
MeshLogLevel
mesh_log_line_level (MeshLogLine *line)
{
  return line->level;
}

struct _MeshLogModel
{
  GObject parent;
  GListStore *items;
  guint limit;
  gchar *overflow;
  gboolean stop;
  gboolean suspended;
  gboolean wrap;
};
G_DEFINE_TYPE (MeshLogModel, mesh_log_model, G_TYPE_OBJECT)

static void
mesh_log_model_finalize (GObject *object)
{
  MeshLogModel *log = MESH_LOG_MODEL (object);
  g_object_unref (log->items);
  g_free (log->overflow);
  G_OBJECT_CLASS (mesh_log_model_parent_class)->finalize (object);
}
static void
mesh_log_model_class_init (MeshLogModelClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_log_model_finalize;
}
static void
mesh_log_model_init (MeshLogModel *log)
{
  log->items = g_list_store_new (MESH_TYPE_LOG_LINE);
  log->limit = 1000;
  log->wrap = TRUE;
  log->overflow = g_strdup ("OVERFLOW");
}

MeshLogModel *
mesh_log_model_new (void)
{
  return g_object_new (MESH_TYPE_LOG_MODEL, NULL);
}
GListModel *
mesh_log_model_items (MeshLogModel *log)
{
  return G_LIST_MODEL (log->items);
}
guint
mesh_log_model_limit (MeshLogModel *log)
{
  return log->limit;
}
void
mesh_log_model_clear (MeshLogModel *log)
{
  g_list_store_remove_all (log->items);
}
void
mesh_log_model_suspend (MeshLogModel *log, gboolean suspend)
{
  log->suspended = suspend;
}
gboolean
mesh_log_model_suspended (MeshLogModel *log)
{
  return log->suspended;
}
void
mesh_log_model_set_wrap (MeshLogModel *log, gboolean wrap)
{
  log->wrap = wrap;
}
gboolean
mesh_log_model_wrap (MeshLogModel *log)
{
  return log->wrap;
}

void
mesh_log_model_set_limit (MeshLogModel *log, guint limit, gboolean stop_on_overflow, const gchar *overflow)
{
  log->limit = MAX (1, limit);
  log->stop = stop_on_overflow;
  if (overflow)
    mesh_strings_set (&log->overflow, overflow);
  const guint count = g_list_model_get_n_items (mesh_log_model_items (log));
  if (count > log->limit)
    g_list_store_splice (log->items, 0, count - log->limit, NULL, 0);
}

void
mesh_log_model_append (MeshLogModel *log, MeshLogLevel level, const gchar *text)
{
  if (log->suspended)
    return;
  const guint count = g_list_model_get_n_items (mesh_log_model_items (log));
  if (count >= log->limit)
    {
      if (log->stop)
        return;
      g_list_store_remove (log->items, 0);
    }
  else if (log->stop && count == log->limit - 1)
    {
      level = MESH_LOG_FATAL;
      text = log->overflow;
    }
  g_autoptr (MeshLogLine) line = g_object_new (MESH_TYPE_LOG_LINE, NULL);
  line->text = g_strdup (text);
  line->level = level;
  g_list_store_append (log->items, line);
}

gchar *
mesh_log_model_to_text (MeshLogModel *log)
{
  GString *text = g_string_new (NULL);
  const guint count = g_list_model_get_n_items (mesh_log_model_items (log));
  for (guint i = 0; i < count; ++i)
    {
      g_autoptr (MeshLogLine) line = g_list_model_get_item (mesh_log_model_items (log), i);
      g_string_append (text, line->text);
      g_string_append_c (text, '\n');
    }
  return g_string_free_and_steal (text);
}

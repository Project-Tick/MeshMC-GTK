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

#include "mesh-text-print.h"

typedef struct
{
  gchar **lines;
  MeshLogLevel level;
} Text;

static void
free_text (gpointer data)
{
  Text *text = data;
  g_strfreev (text->lines);
  g_free (text);
}
static void
run (MeshLaunchStep *step, gpointer data)
{
  const Text *text = data;
  mesh_launch_step_log_lines (step, text->level, (const gchar *const *) text->lines);
  mesh_task_succeed (MESH_TASK (step));
}

MeshLaunchStep *
mesh_launch_text_step_new (const gchar *const *lines, MeshLogLevel level)
{
  Text *text = g_new0 (Text, 1);
  text->lines = g_strdupv ((gchar **) lines);
  text->level = level;
  const MeshLaunchStepOps ops = { .execute = run };
  return mesh_launch_step_new (&ops, text, free_text);
}

MeshLaunchStep *
mesh_launch_text_line_step_new (const gchar *line, MeshLogLevel level)
{
  const gchar *lines[] = { line, NULL };
  return mesh_launch_text_step_new (lines, level);
}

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

#include "mesh-rule.h"
#include "mesh-json.h"

typedef struct
{
  gboolean allow;
  gboolean global;
  MeshOpSys system;
} LibraryRule;

GArray *
mesh_library_rules_read (JsonObject *library, GError **error)
{
  g_autoptr (GArray) rules = g_array_new (FALSE, FALSE, sizeof (LibraryRule));
  JsonNode *node = json_object_get_member (library, "rules");
  if (!node)
    return g_steal_pointer (&rules);
  JsonArray *array = mesh_json_require_array (node, "rules", error);
  if (!array)
    return NULL;
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (array, i), "rule", NULL);
      if (!item)
        continue;
      const gchar *action = mesh_json_require_string (json_object_get_member (item, "action"), "action", NULL);
      const gboolean allow = g_strcmp0 (action, "allow") == 0;
      if (!allow && g_strcmp0 (action, "disallow") != 0)
        continue;
      JsonObject *os = mesh_json_require_object (json_object_get_member (item, "os"), "os", NULL);
      const gchar *name = os ? mesh_json_require_string (json_object_get_member (os, "name"), "OS name", NULL) : NULL;
      if (os && !name)
        continue;
      LibraryRule rule = { .allow = allow, .global = !os, .system = mesh_os_from_string (name) };
      g_array_append_val (rules, rule);
    }
  return g_steal_pointer (&rules);
}

gboolean
mesh_library_rules_allow (const GArray *rules, const MeshGradleSpecifier *coordinate, MeshOpSys system)
{
  const gchar *artifact = mesh_gradle_specifier_artifact (coordinate);
  const gchar *classifier = mesh_gradle_specifier_classifier (coordinate);
  const gboolean intel_native = (artifact && g_str_has_suffix (artifact, "-natives-macos")) ||
                                g_strcmp0 (classifier, "natives-macos") == 0;
  gboolean allowed = rules->len == 0;
  for (guint i = 0; i < rules->len; ++i)
    {
      LibraryRule rule = g_array_index (rules, LibraryRule, i);
      if (rule.global || rule.system == system ||
          (rule.system == MESH_OS_MACOS && system == MESH_OS_MACOS_ARM64 && !intel_native))
        allowed = rule.allow;
    }
  return allowed;
}

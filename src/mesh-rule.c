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
  gboolean has_system;
  gboolean match_family;
  MeshOpSys system;
  gboolean has_architecture;
  MeshArchitecture architecture;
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
      const gchar *arch = os ? mesh_json_require_string (json_object_get_member (os, "arch"), "OS architecture", NULL) : NULL;
      MeshOpSys system = mesh_os_from_string (name);
      LibraryRule rule = {
        .allow = allow,
        .has_system = os && json_object_has_member (os, "name"),
        .match_family = g_strcmp0 (name, mesh_os_to_string (mesh_os_family (system))) == 0 ||
                        g_strcmp0 (name, "macos") == 0,
        .system = system,
        .has_architecture = os && json_object_has_member (os, "arch"),
        .architecture = mesh_architecture_from_string (arch),
      };
      g_array_append_val (rules, rule);
    }
  return g_steal_pointer (&rules);
}

static MeshOpSys
coordinate_platform (const MeshGradleSpecifier *coordinate)
{
  const gchar *artifact = mesh_gradle_specifier_artifact (coordinate);
  const gchar *classifier = mesh_gradle_specifier_classifier (coordinate);
  if (classifier && g_str_has_prefix (classifier, "natives-"))
    return mesh_os_from_string (classifier + strlen ("natives-"));
  const gchar *native = artifact ? g_strrstr (artifact, "-natives-") : NULL;
  if (native)
    return mesh_os_from_string (native + strlen ("-natives-"));
  if (classifier && artifact && g_str_has_prefix (artifact, "netty-transport-native-"))
    return mesh_os_from_string (classifier);
  return MESH_OS_OTHER;
}

gboolean
mesh_library_rules_allow (const GArray *rules, const MeshGradleSpecifier *coordinate, MeshOpSys system)
{
  MeshOpSys native = coordinate_platform (coordinate);
  if (native != MESH_OS_OTHER && native != system)
    return FALSE;
  gboolean allowed = rules->len == 0;
  for (guint i = 0; i < rules->len; ++i)
    {
      LibraryRule rule = g_array_index (rules, LibraryRule, i);
      if (rule.has_system &&
          (rule.system == MESH_OS_OTHER || rule.system != (rule.match_family ? mesh_os_family (system) : system)))
        continue;
      if (rule.has_architecture &&
          (rule.architecture == MESH_ARCH_UNKNOWN || rule.architecture != mesh_os_architecture (system)))
        continue;
      allowed = rule.allow;
    }
  return allowed;
}

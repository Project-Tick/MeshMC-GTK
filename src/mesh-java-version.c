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

#include "mesh-java-version.h"
#include "mesh-strings.h"

static gint
captured_integer (GMatchInfo *match, const gchar *key)
{
  g_autofree gchar *value = g_match_info_fetch_named (match, key);
  gint64 number = 0;
  if (value && *value)
    g_ascii_string_to_signed (value, 10, 0, G_MAXINT, &number, NULL);
  return number;
}

MeshJavaVersion
mesh_java_version_parse (const gchar *text)
{
  const gchar *pattern = g_str_has_prefix (text, "1.") ? "1[.](?<major>[0-9]+)([.](?<minor>[0-9]+))?(_(?<security>[0-9]+)?)?(-(?<prerelease>[a-zA-Z0-9]+))?" : "(?<major>[0-9]+)([.](?<minor>[0-9]+))?([.](?<security>[0-9]+))?(-(?<prerelease>[a-zA-Z0-9]+))?";
  g_autoptr (GRegex) expression = g_regex_new (pattern, 0, 0, NULL);
  g_autoptr (GMatchInfo) match = NULL;
  MeshJavaVersion version = { .text = g_strdup (text) };
  version.parseable = g_regex_match (expression, text, 0, &match);
  if (version.parseable)
    {
      version.major = captured_integer (match, "major");
      version.minor = captured_integer (match, "minor");
      version.security = captured_integer (match, "security");
      version.prerelease = g_match_info_fetch_named (match, "prerelease");
    }
  return version;
}

void
mesh_java_version_clear (MeshJavaVersion *version)
{
  g_free (version->text);
  g_free (version->prerelease);
  *version = (MeshJavaVersion){ 0 };
}

gboolean
mesh_java_version_requires_permgen (const MeshJavaVersion *version)
{
  return !version->parseable || version->major < 8;
}

static gint
compare_integer (gint a, gint b)
{
  return (a > b) - (a < b);
}

gint
mesh_java_version_compare (const MeshJavaVersion *left, const MeshJavaVersion *right)
{
  if (!left->parseable || !right->parseable)
    return mesh_strings_natural_compare (left->text ? left->text : "", right->text ? right->text : "", TRUE);
  /* Keep the original Java 8 preference when auto-selecting an installation. */
  const gint a = left->major > 8 ? -left->major : left->major;
  const gint b = right->major > 8 ? -right->major : right->major;
  gint result = compare_integer (a, b);
  if (!result)
    result = compare_integer (left->minor, right->minor);
  if (!result)
    result = compare_integer (left->security, right->security);
  if (result)
    return result;
  const gchar *l = left->prerelease ? left->prerelease : "";
  const gchar *r = right->prerelease ? right->prerelease : "";
  if (!*l || !*r)
    return compare_integer (!*l, !*r);
  return mesh_strings_natural_compare (l, r, TRUE);
}

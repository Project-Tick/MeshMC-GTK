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

#include "mesh-commandline.h"

gchar **
mesh_command_split (const gchar *text)
{
  g_autoptr (GPtrArray) argv = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GString) word = g_string_new (NULL);
  gchar quote = 0;
  gboolean escape = FALSE;
  for (const gchar *p = text; *p; ++p)
    {
      if (escape)
        {
          g_string_append_c (word, *p);
          escape = FALSE;
        }
      else if (quote)
        {
          if (*p == '\\')
            escape = TRUE;
          else if (*p == quote)
            quote = 0;
          else
            g_string_append_c (word, *p);
        }
      else if (*p == ' ')
        {
          if (word->len)
            {
              g_ptr_array_add (argv, g_strdup (word->str));
              g_string_truncate (word, 0);
            }
        }
      else if (*p == '\'' || *p == '"')
        quote = *p;
      else
        g_string_append_c (word, *p);
    }
  if (word->len)
    g_ptr_array_add (argv, g_strdup (word->str));
  g_ptr_array_add (argv, NULL);
  return (gchar **) g_ptr_array_free (g_steal_pointer (&argv), FALSE);
}

static const gchar *
short_prefix (const MeshCommand *command)
{
  return command->flag_style == MESH_FLAGS_WINDOWS ? "/" : "-";
}

static const gchar *
long_prefix (const MeshCommand *command)
{
  return command->flag_style == MESH_FLAGS_GNU ? "--" : short_prefix (command);
}

static gchar *
option_label (const MeshCommand *command, const MeshCommandOption *option, gboolean short_label, gboolean both)
{
  g_autoptr (GString) label = g_string_new (NULL);
  if (option->kind == MESH_OPTION_POSITIONAL)
    return g_strdup (option->metavar ? option->metavar : option->name);
  if (option->flag && (short_label || both))
    {
      g_string_append (label, short_prefix (command));
      g_string_append_unichar (label, option->flag);
      if (both)
        g_string_append (label, ", ");
    }
  if (both || !short_label || !option->flag)
    g_string_append_printf (label, "%s%s", long_prefix (command), option->name);
  if (option->kind == MESH_OPTION_VALUE)
    {
      const gchar separator = command->argument_style == MESH_ARGUMENT_EQUALS ? '=' : ' ';
      if (option->metavar)
        g_string_append_printf (label, "%c%s", separator, option->metavar);
      else
        g_string_append_printf (label, "%c<%s>", separator, option->name);
    }
  return g_string_free_and_steal (g_steal_pointer (&label));
}

gchar *
mesh_command_usage (const MeshCommand *command, const gchar *program, gboolean use_flags)
{
  g_autoptr (GString) usage = g_string_new ("Usage: ");
  g_string_append (usage, program);
  for (guint pass = 0; pass < 2; ++pass)
    {
      for (guint i = 0; i < command->length; ++i)
        {
          const MeshCommandOption *option = &command->options[i];
          const gboolean positional = option->kind == MESH_OPTION_POSITIONAL;
          if ((pass == 1) != positional)
            continue;
          g_autofree gchar *label = option_label (command, option, use_flags, FALSE);
          g_string_append_printf (usage, positional && option->required ? " <%s>" : " [%s]", label);
        }
    }
  return g_string_free_and_steal (g_steal_pointer (&usage));
}

gchar *
mesh_command_help (const MeshCommand *command, const gchar *program, gint indent, gboolean use_flags)
{
  g_autofree gchar *usage = mesh_command_usage (command, program, use_flags);
  g_autoptr (GString) help = g_string_new (usage);
  g_string_append (help, "\r\n");
  for (guint pass = 0; pass < 2; ++pass)
    {
      gboolean heading = FALSE;
      for (guint i = 0; i < command->length; ++i)
        {
          const MeshCommandOption *option = &command->options[i];
          const gboolean positional = option->kind == MESH_OPTION_POSITIONAL;
          if ((pass == 0) != positional)
            continue;
          if (!heading)
            {
              g_string_append (help, positional ? "\r\nPositional arguments:\r\n" : "\r\nOptions & Switches:\r\n");
              heading = TRUE;
            }
          g_autofree gchar *label = option_label (command, option, FALSE, TRUE);
          const gint padding = MAX (1, indent - g_utf8_strlen (label, -1));
          g_string_append_printf (help, "  %s%*s%s\r\n", label, padding, "",
                                  option->documentation ? option->documentation : "");
        }
    }
  return g_string_free_and_steal (g_steal_pointer (&help));
}

static const MeshCommandOption *
find_option (const MeshCommand *command, const gchar *name, gunichar flag)
{
  for (guint i = 0; i < command->length; ++i)
    {
      const MeshCommandOption *option = &command->options[i];
      if (option->kind != MESH_OPTION_POSITIONAL &&
          (name ? g_str_equal (option->name, name) : option->flag == flag))
        return option;
    }
  return NULL;
}

static void
unref_value (gpointer value)
{
  if (value)
    g_variant_unref (value);
}

static void
record (GHashTable *result, const MeshCommandOption *option, GVariant *value)
{
  g_hash_table_replace (result, g_strdup (option->name), value ? g_variant_take_ref (value) : NULL);
}

static gboolean
apply_option (const MeshCommand *command, const MeshCommandOption *option, const gchar *value, gboolean last, GHashTable *result, GQueue *expected, GError **error)
{
  if (option->kind == MESH_OPTION_SWITCH)
    record (result, option, g_variant_new_boolean (TRUE));
  else if (value && last)
    record (result, option, g_variant_new_string (value));
  else if (!value && command->argument_style != MESH_ARGUMENT_EQUALS)
    g_queue_push_tail (expected, (gpointer) option);
  else
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Option %s%s requires an argument",
                   long_prefix (command), option->name);
      return FALSE;
    }
  return TRUE;
}

GHashTable *
mesh_command_parse (const MeshCommand *command, const gchar *const *argv, GError **error)
{
  g_autoptr (GHashTable) result = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, unref_value);
  g_autoptr (GQueue) expected = g_queue_new ();
  guint positional = 0;
  const gchar *option_prefix = long_prefix (command);
  const gchar *flag_prefix = short_prefix (command);
  for (const gchar *const *p = argv && *argv ? argv + 1 : NULL; p && *p; ++p)
    {
      const gchar *arg = *p;
      if (!g_queue_is_empty (expected))
        {
          record (result, g_queue_pop_head (expected), g_variant_new_string (arg));
          continue;
        }

      const gchar *prefix = g_str_has_prefix (arg, option_prefix) ? option_prefix : g_str_has_prefix (arg, flag_prefix) ? flag_prefix
                                                                                                                        : NULL;
      if (prefix)
        {
          const gchar *name = arg + strlen (prefix);
          const gchar *equals = command->argument_style == MESH_ARGUMENT_SPACE ? NULL : strchr (name, '=');
          g_autofree gchar *label = equals ? g_strndup (name, equals - name) : g_strdup (name);
          const gchar *value = equals ? equals + 1 : NULL;
          if (prefix == option_prefix)
            {
              const MeshCommandOption *option = find_option (command, label, 0);
              if (!option)
                {
                  g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unknown Option %s%s", prefix, label);
                  return NULL;
                }
              if (!apply_option (command, option, value, TRUE, result, expected, error))
                return NULL;
            }
          else
            {
              for (const gchar *flag = label; *flag; flag = g_utf8_next_char (flag))
                {
                  const gunichar c = g_utf8_get_char (flag);
                  const MeshCommandOption *option = find_option (command, NULL, c);
                  if (!option)
                    {
                      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unknown flag %s%.*s",
                                   prefix, (gint) (g_utf8_next_char (flag) - flag), flag);
                      return NULL;
                    }
                  if (!apply_option (command, option, value, !*g_utf8_next_char (flag), result, expected, error))
                    return NULL;
                }
            }
          continue;
        }

      while (positional < command->length && command->options[positional].kind != MESH_OPTION_POSITIONAL)
        ++positional;
      if (positional == command->length)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Don't know what to do with '%s'", arg);
          return NULL;
        }
      record (result, &command->options[positional++], g_variant_new_string (arg));
    }

  if (!g_queue_is_empty (expected))
    {
      const MeshCommandOption *option = g_queue_peek_head (expected);
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Was still expecting arguments for %s%s",
                   option_prefix, option->name);
      return NULL;
    }
  for (guint i = 0; i < command->length; ++i)
    {
      const MeshCommandOption *option = &command->options[i];
      if (g_hash_table_contains (result, option->name))
        continue;
      if (option->kind == MESH_OPTION_POSITIONAL && option->required)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                       "Missing required positional argument '%s'", option->name);
          return NULL;
        }
      GVariant *value = option->default_value ? g_variant_ref (option->default_value) : NULL;
      if (!value && option->kind == MESH_OPTION_SWITCH)
        value = g_variant_new_boolean (FALSE);
      record (result, option, value);
    }
  return g_steal_pointer (&result);
}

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

#include <adwaita.h>

#include "mesh-i18n.h"
#include "mesh-widgets.h"

typedef struct
{
  GtkSwitch *enabled;
  AdwPreferencesGroup *group;
  GtkEditable *prelaunch;
  GtkEditable *wrapper;
  GtkEditable *postexit;
} CommandWidgets;

static GtkEditable *
append_entry (AdwPreferencesGroup *group, const gchar *label, const gchar *value)
{
  GtkWidget *row = adw_entry_row_new ();
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), g_dpgettext2 (GETTEXT_PACKAGE, "CustomCommands|", label));
  gtk_editable_set_text (GTK_EDITABLE (row), value ? value : "");
  adw_preferences_group_add (group, row);
  return GTK_EDITABLE (row);
}

static gchar *
command_description (void)
{
  /* Keep the catalog key and convert the Qt rich-text paragraph into selectable GTK text. */
  const gchar *source = C_ ("CustomCommands|", "<html><head/><body><p>Pre-launch command runs before the instance launches and post-exit command runs after it exits.</p><p>Both will be run in the launcher's working folder with extra environment variables:</p><ul><li>$INST_NAME - Name of the instance</li><li>$INST_ID - ID of the instance (its folder name)</li><li>$INST_DIR - absolute path of the instance</li><li>$INST_MC_DIR - absolute path of minecraft</li><li>$INST_JAVA - java binary used for launch</li><li>$INST_JAVA_ARGS - command-line parameters used for launch</li></ul><p>Wrapper command allows launching using an extra wrapper program (like 'optirun' on Linux)</p></body></html>");
  GString *text = g_string_new (NULL);
  while (*source)
    {
      if (g_str_has_prefix (source, "<li>"))
        g_string_append (text, "• ");
      else if (g_str_has_prefix (source, "</li>") || g_str_has_prefix (source, "</p>"))
        g_string_append_c (text, '\n');
      if (*source == '<')
        {
          const gchar *end = strchr (source, '>');
          if (end)
            {
              source = end + 1;
              continue;
            }
        }
      g_string_append_c (text, *source++);
    }
  gchar *description = g_string_free_and_steal (text);
  return g_strchomp (description);
}

GtkWidget *
mesh_custom_commands_new (gboolean checkable, gboolean checked, const gchar *prelaunch, const gchar *wrapper, const gchar *postexit)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  CommandWidgets *commands = g_new0 (CommandWidgets, 1);
  commands->group = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  const gchar *title = C_ ("CustomCommands|", "Cus&tom Commands");
  g_auto (GStrv) title_parts = g_strsplit (title, "&", -1);
  g_autofree gchar *plain_title = g_strjoinv ("", title_parts);
  adw_preferences_group_set_title (commands->group, plain_title);

  commands->prelaunch = append_entry (commands->group, "Pre-launch command:", prelaunch);
  commands->wrapper = append_entry (commands->group, "Wrapper command:", wrapper);
  commands->postexit = append_entry (commands->group, "Post-exit command:", postexit);

  if (checkable)
    {
      GtkWidget *toggle = gtk_switch_new ();
      commands->enabled = GTK_SWITCH (toggle);
      gtk_switch_set_active (commands->enabled, checked);
      gtk_widget_set_valign (toggle, GTK_ALIGN_CENTER);
      gtk_accessible_update_property (GTK_ACCESSIBLE (toggle), GTK_ACCESSIBLE_PROPERTY_LABEL, plain_title, -1);
      adw_preferences_group_set_header_suffix (commands->group, toggle);
      g_object_bind_property (toggle, "active", commands->prelaunch, "sensitive", G_BINDING_SYNC_CREATE);
      g_object_bind_property (toggle, "active", commands->wrapper, "sensitive", G_BINDING_SYNC_CREATE);
      g_object_bind_property (toggle, "active", commands->postexit, "sensitive", G_BINDING_SYNC_CREATE);
    }
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (commands->group));

  g_autofree gchar *description = command_description ();
  GtkWidget *label = gtk_label_new (description);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_selectable (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_box_append (GTK_BOX (box), label);

  g_object_set_data_full (G_OBJECT (box), "mesh-custom-commands", commands, g_free);
  return box;
}

gboolean
mesh_custom_commands_checked (GtkWidget *widget)
{
  CommandWidgets *commands = g_object_get_data (G_OBJECT (widget), "mesh-custom-commands");
  return !commands->enabled || gtk_switch_get_active (commands->enabled);
}

const gchar *
mesh_custom_commands_prelaunch (GtkWidget *widget)
{
  CommandWidgets *commands = g_object_get_data (G_OBJECT (widget), "mesh-custom-commands");
  return gtk_editable_get_text (commands->prelaunch);
}

const gchar *
mesh_custom_commands_wrapper (GtkWidget *widget)
{
  CommandWidgets *commands = g_object_get_data (G_OBJECT (widget), "mesh-custom-commands");
  return gtk_editable_get_text (commands->wrapper);
}

const gchar *
mesh_custom_commands_postexit (GtkWidget *widget)
{
  CommandWidgets *commands = g_object_get_data (G_OBJECT (widget), "mesh-custom-commands");
  return gtk_editable_get_text (commands->postexit);
}

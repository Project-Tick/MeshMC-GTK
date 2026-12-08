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

#include "mesh-dialogs.h"
#include "mesh-pages.h"

typedef struct
{
  GtkCheckButton *check;
  gchar *name, *group, *warning;
  GStrv dependencies;
  gboolean selected, recommended, hidden;
} OptionalMod;

typedef struct
{
  GPtrArray *mods;
  GHashTable *by_name;
  gboolean updating;
} OptionalMods;

static void
free_mod (gpointer data)
{
  OptionalMod *mod = data;
  g_free (mod->name);
  g_free (mod->group);
  g_free (mod->warning);
  g_strfreev (mod->dependencies);
  g_free (mod);
}

static void
free_view (gpointer data)
{
  OptionalMods *view = data;
  g_hash_table_unref (view->by_name);
  g_ptr_array_unref (view->mods);
  g_free (view);
}

static gboolean
depends_on (OptionalMod *mod, const gchar *name)
{
  return mod->dependencies && g_strv_contains ((const gchar *const *) mod->dependencies, name);
}

static void
set_mod (OptionalMods *view, OptionalMod *mod, gboolean selected, GHashTable *visited)
{
  if (!mod || mod->selected == selected || !g_hash_table_add (visited, mod))
    return;
  mod->selected = selected;
  if (selected)
    {
      if (mod->group && *mod->group)
        for (guint i = 0; i < view->mods->len; ++i)
          {
            OptionalMod *other = view->mods->pdata[i];
            if (other != mod && g_strcmp0 (mod->group, other->group) == 0)
              set_mod (view, other, FALSE, visited);
          }
      for (guint i = 0; mod->dependencies && mod->dependencies[i]; ++i)
        set_mod (view, g_hash_table_lookup (view->by_name, mod->dependencies[i]), TRUE, visited);
    }
  else
    {
      for (guint i = 0; i < view->mods->len; ++i)
        {
          OptionalMod *other = view->mods->pdata[i];
          if (other->selected && depends_on (other, mod->name))
            set_mod (view, other, FALSE, visited);
        }
      for (guint i = 0; mod->dependencies && mod->dependencies[i]; ++i)
        {
          OptionalMod *dependency = g_hash_table_lookup (view->by_name, mod->dependencies[i]);
          if (!dependency || !dependency->hidden)
            continue;
          gboolean used = FALSE;
          for (guint j = 0; j < view->mods->len; ++j)
            {
              OptionalMod *other = view->mods->pdata[j];
              used |= other->selected && depends_on (other, dependency->name);
            }
          if (!used)
            set_mod (view, dependency, FALSE, visited);
        }
    }
}

static void
refresh_rows (OptionalMods *view)
{
  view->updating = TRUE;
  for (guint i = 0; i < view->mods->len; ++i)
    {
      OptionalMod *mod = view->mods->pdata[i];
      if (mod->check)
        gtk_check_button_set_active (mod->check, mod->selected);
    }
  view->updating = FALSE;
}

static void
choose (OptionalMods *view, OptionalMod *mod, gboolean enabled)
{
  g_autoptr (GHashTable) visited = g_hash_table_new (g_direct_hash, g_direct_equal);
  set_mod (view, mod, enabled, visited);
  refresh_rows (view);
}

typedef struct
{
  AdwAlertDialog *parent;
  OptionalMod *mod;
} Warning;

static void
warning_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  Warning *request = data;
  OptionalMods *view = g_object_get_data (G_OBJECT (request->parent), "mesh-atl-options");
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "yes") == 0)
    choose (view, request->mod, TRUE);
  g_object_unref (request->parent);
  g_free (request);
}

static void
toggled (GtkCheckButton *check, AdwAlertDialog *dialog)
{
  OptionalMods *view = g_object_get_data (G_OBJECT (dialog), "mesh-atl-options");
  if (view->updating)
    return;
  OptionalMod *mod = g_object_get_data (G_OBJECT (check), "mesh-atl-option");
  gboolean enabled = gtk_check_button_get_active (check);
  if (!enabled || !mod->warning || !*mod->warning)
    {
      choose (view, mod, enabled);
      return;
    }
  refresh_rows (view);
  g_autofree gchar *warning = g_strconcat (mod->warning, "\n\n",
                                           C_ ("AtlOptionalModListModel|", "Are you sure that you want to enable this mod?"), NULL);
  AdwAlertDialog *question = ADW_ALERT_DIALOG (adw_alert_dialog_new (_ ("Warning"), warning));
  adw_alert_dialog_add_responses (question, "no", _ ("No"), "yes", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (question, "no");
  adw_alert_dialog_set_default_response (question, "no");
  Warning *request = g_new0 (Warning, 1);
  request->parent = g_object_ref (dialog);
  request->mod = mod;
  adw_alert_dialog_choose (question, GTK_WIDGET (dialog), NULL, warning_answered, request);
}

static void
bulk (GtkButton *button, AdwAlertDialog *dialog)
{
  OptionalMods *view = g_object_get_data (G_OBJECT (dialog), "mesh-atl-options");
  gboolean recommended = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "mesh-atl-recommended"));
  for (guint i = 0; i < view->mods->len; ++i)
    ((OptionalMod *) view->mods->pdata[i])->selected = FALSE;
  if (recommended)
    for (guint i = 0; i < view->mods->len; ++i)
      {
        OptionalMod *mod = view->mods->pdata[i];
        if (mod->recommended)
          {
            g_autoptr (GHashTable) visited = g_hash_table_new (g_direct_hash, g_direct_equal);
            set_mod (view, mod, TRUE, visited);
          }
      }
  refresh_rows (view);
}

static void
answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (g_strcmp0 (response, "install"))
    {
      g_task_return_pointer (task, NULL, NULL);
      return;
    }
  OptionalMods *view = g_object_get_data (source, "mesh-atl-options");
  GPtrArray *picked = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < view->mods->len; ++i)
    {
      OptionalMod *mod = view->mods->pdata[i];
      if (mod->selected)
        g_ptr_array_add (picked, g_strdup (mod->name));
    }
  g_ptr_array_add (picked, NULL);
  g_task_return_pointer (task, g_ptr_array_free (picked, FALSE), (GDestroyNotify) g_strfreev);
}

void
mesh_atl_optional_mod_dialog_choose (GtkWidget *parent, JsonObject *manifest, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  JsonObject *warnings = mesh_json_require_object (json_object_get_member (manifest, "warnings"), "warnings", NULL);
  JsonArray *mods = mesh_json_require_array (json_object_get_member (manifest, "mods"), "mods", NULL);
  OptionalMods *view = g_new0 (OptionalMods, 1);
  view->mods = g_ptr_array_new_with_free_func (free_mod);
  view->by_name = g_hash_table_new (g_str_hash, g_str_equal);
  g_autoptr (GPtrArray) defaults = g_ptr_array_new ();
  g_autoptr (GPtrArray) descriptions = g_ptr_array_new ();
  for (guint i = 0; mods && i < json_array_get_length (mods); ++i)
    {
      JsonObject *object = mesh_json_require_object (json_array_get_element (mods, i), "mod", NULL);
      if (!object || !json_object_get_boolean_member_with_default (object, "client", FALSE) ||
          !json_object_get_boolean_member_with_default (object, "optional", FALSE))
        continue;
      const gchar *name = json_object_get_string_member_with_default (object, "name", "");
      if (!*name || g_hash_table_contains (view->by_name, name))
        continue;
      OptionalMod *mod = g_new0 (OptionalMod, 1);
      mod->name = g_strdup (name);
      mod->group = g_strdup (json_object_get_string_member_with_default (object, "group", ""));
      const gchar *key = json_object_get_string_member_with_default (object, "warning", "");
      mod->warning = warnings && *key ? g_strdup (json_object_get_string_member_with_default (warnings, key, "")) : NULL;
      mod->recommended = json_object_get_boolean_member_with_default (object, "recommended", FALSE);
      mod->hidden = json_object_get_boolean_member_with_default (object, "hidden", FALSE) ||
                    json_object_get_boolean_member_with_default (object, "library", FALSE);
      JsonArray *dependencies = mesh_json_require_array (json_object_get_member (object, "depends"), "dependencies", NULL);
      g_autoptr (GPtrArray) names = g_ptr_array_new_with_free_func (g_free);
      for (guint j = 0; dependencies && j < json_array_get_length (dependencies); ++j)
        {
          const gchar *dependency = mesh_json_require_string (json_array_get_element (dependencies, j), "dependency", NULL);
          if (dependency)
            g_ptr_array_add (names, g_strdup (dependency));
        }
      g_ptr_array_add (names, NULL);
      mod->dependencies = (GStrv) g_ptr_array_free (g_steal_pointer (&names), FALSE);
      g_ptr_array_add (descriptions, (gpointer) json_object_get_string_member_with_default (object, "description", ""));
      g_ptr_array_add (view->mods, mod);
      g_hash_table_insert (view->by_name, mod->name, mod);
      if (json_object_get_boolean_member_with_default (object, "selected", FALSE))
        g_ptr_array_add (defaults, mod);
    }
  if (!view->mods->len)
    {
      free_view (view);
      g_task_return_pointer (task, g_new0 (gchar *, 1), (GDestroyNotify) g_strfreev);
      return;
    }
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("AtlOptionalModDialog|", "Optional Mods"), NULL));
  g_object_set_data_full (G_OBJECT (dialog), "mesh-atl-options", view, free_view);
  adw_dialog_set_content_width (ADW_DIALOG (dialog), 570);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroll), 280);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroll), TRUE);
  GtkWidget *rows = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (rows), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (rows, "boxed-list");
  for (guint i = 0; i < view->mods->len; ++i)
    {
      OptionalMod *mod = view->mods->pdata[i];
      if (mod->hidden)
        continue;
      GtkWidget *row = adw_action_row_new ();
      adw_preferences_row_set_use_markup (ADW_PREFERENCES_ROW (row), FALSE);
      adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), mod->name);
      adw_action_row_set_subtitle (ADW_ACTION_ROW (row), descriptions->pdata[i]);
      mod->check = GTK_CHECK_BUTTON (gtk_check_button_new ());
      gtk_widget_set_valign (GTK_WIDGET (mod->check), GTK_ALIGN_CENTER);
      gtk_accessible_update_property (GTK_ACCESSIBLE (mod->check), GTK_ACCESSIBLE_PROPERTY_LABEL, mod->name, -1);
      adw_action_row_add_suffix (ADW_ACTION_ROW (row), GTK_WIDGET (mod->check));
      adw_action_row_set_activatable_widget (ADW_ACTION_ROW (row), GTK_WIDGET (mod->check));
      g_object_set_data (G_OBJECT (mod->check), "mesh-atl-option", mod);
      g_signal_connect_object (mod->check, "toggled", G_CALLBACK (toggled), dialog, 0);
      gtk_list_box_append (GTK_LIST_BOX (rows), row);
    }
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), rows);
  gtk_box_append (GTK_BOX (box), scroll);
  GtkWidget *actions = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *select = gtk_button_new_with_label (C_ ("AtlOptionalModDialog|", "Select Recommended"));
  g_object_set_data (G_OBJECT (select), "mesh-atl-recommended", GINT_TO_POINTER (1));
  GtkWidget *clear = gtk_button_new_with_label (C_ ("AtlOptionalModDialog|", "Clear All"));
  g_signal_connect_object (select, "clicked", G_CALLBACK (bulk), dialog, 0);
  g_signal_connect_object (clear, "clicked", G_CALLBACK (bulk), dialog, 0);
  gtk_box_append (GTK_BOX (actions), select);
  gtk_box_append (GTK_BOX (actions), clear);
  gtk_box_append (GTK_BOX (box), actions);
  for (guint i = 0; i < defaults->len; ++i)
    {
      g_autoptr (GHashTable) visited = g_hash_table_new (g_direct_hash, g_direct_equal);
      set_mod (view, defaults->pdata[i], TRUE, visited);
    }
  refresh_rows (view);
  adw_alert_dialog_set_extra_child (dialog, box);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "install", C_ ("AtlOptionalModDialog|", "Install"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "install");
  adw_alert_dialog_set_response_appearance (dialog, "install", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_choose (dialog, parent, cancel, answered, g_steal_pointer (&task));
}

GStrv
mesh_atl_optional_mod_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

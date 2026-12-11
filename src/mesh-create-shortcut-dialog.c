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

#include <glib/gstdio.h>

#include "mesh-config.h"
#include "mesh-dialogs.h"
#include "mesh-icon-utils.h"
#include "mesh-instance-shortcuts.h"
#include "mesh-version-filter-data.h"

#ifdef G_OS_WIN32
#define COBJMACROS
#include <shobjidl.h>
#include <windows.h>
#endif

typedef struct
{
  MeshInstance *instance;
  MeshIconList *icons;
  MeshSettings *settings;
  gchar *program;
  gchar *data_directory;
  gchar *icon_key;
  GtkEntry *path;
  GtkEntry *server;
  GtkEntry *offline_name;
  GtkDropDown *profile;
  GtkDropDown *world;
  GtkCheckButton *script;
  GtkCheckButton *join;
  GtkCheckButton *server_choice;
  GtkCheckButton *world_choice;
  GtkCheckButton *offline;
  GtkCheckButton *custom_name;
  GtkCheckButton *use_profile;
  GtkButton *icon;
  GtkWidget *ok;
  GPtrArray *world_folders;
} ShortcutDialog;

static ShortcutDialog *
view_of (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-shortcut-dialog");
}

static void
view_free (gpointer data)
{
  ShortcutDialog *view = data;
  g_object_unref (view->instance);
  g_object_unref (view->icons);
  g_clear_object (&view->settings);
  g_ptr_array_unref (view->world_folders);
  g_free (view->program);
  g_free (view->data_directory);
  g_free (view->icon_key);
  g_free (view);
}

static const gchar *
extension (ShortcutDialog *view)
{
  gboolean script = gtk_check_button_get_active (view->script);
#if defined(__APPLE__)
  return script ? ".command" : ".app";
#elif defined(G_OS_WIN32)
  return script ? ".bat" : ".lnk";
#else
  return script ? ".sh" : ".desktop";
#endif
}

static gboolean
suffix_is (const gchar *path, const gchar *suffix)
{
  gsize length = strlen (path), end = strlen (suffix);
  return length >= end && g_ascii_strcasecmp (path + length - end, suffix) == 0;
}

static gboolean
checked (GtkCheckButton *check)
{
  return gtk_check_button_get_active (check);
}

static const gchar *
entry (GtkEntry *field)
{
  return gtk_editable_get_text (GTK_EDITABLE (field));
}

static const gchar *
picked_string (GtkDropDown *field)
{
  GtkStringObject *item = gtk_drop_down_get_selected_item (field);
  return item ? gtk_string_object_get_string (item) : NULL;
}

static void
validate (GtkWindow *window)
{
  ShortcutDialog *view = view_of (window);
  if (!checked (view->offline))
    gtk_check_button_set_active (view->custom_name, FALSE);
  gboolean join = checked (view->join);
  gboolean server = checked (view->server_choice);
  gboolean custom = checked (view->custom_name);
  gboolean profile = checked (view->use_profile);
  g_autofree gchar *path = g_strstrip (g_strdup (entry (view->path)));
  g_autofree gchar *address = g_strstrip (g_strdup (entry (view->server)));
  g_autofree gchar *offline_name = g_strstrip (g_strdup (entry (view->offline_name)));
  const gchar *account = picked_string (view->profile);
  gtk_widget_set_sensitive (GTK_WIDGET (view->server_choice), join);
  gtk_widget_set_sensitive (GTK_WIDGET (view->world_choice), join);
  gtk_widget_set_sensitive (GTK_WIDGET (view->server), join && server);
  gtk_widget_set_sensitive (GTK_WIDGET (view->world), join && !server);
  gtk_widget_set_sensitive (GTK_WIDGET (view->custom_name), checked (view->offline));
  gtk_widget_set_sensitive (GTK_WIDGET (view->offline_name), custom);
  gtk_widget_set_sensitive (GTK_WIDGET (view->profile), profile);
  gtk_widget_set_sensitive (view->ok, *path &&
                                          (!join || (server ? *address : gtk_drop_down_get_selected (view->world) != GTK_INVALID_LIST_POSITION)) &&
                                          (!custom || *offline_name) && (!profile || (account && *account)));
}

static void
field_changed (GtkWidget *field, GtkWindow *window)
{
  (void) field;
  validate (window);
}

static void
selection_changed (GtkDropDown *drop, GParamSpec *spec, GtkWindow *window)
{
  (void) spec;
  field_changed (GTK_WIDGET (drop), window);
}

static void
script_toggled (GtkCheckButton *check, GtkWindow *window)
{
  ShortcutDialog *view = view_of (window);
  gtk_widget_set_sensitive (GTK_WIDGET (view->icon), !checked (check));
  const gchar *path = entry (view->path);
  const gchar *const suffixes[] = { ".app", ".command", ".desktop", ".sh", ".lnk", ".bat" };
  for (guint i = 0; i < G_N_ELEMENTS (suffixes); ++i)
    if (suffix_is (path, suffixes[i]))
      {
        g_autofree gchar *base = g_strndup (path, strlen (path) - strlen (suffixes[i]));
        g_autofree gchar *next = g_strconcat (base, extension (view), NULL);
        gtk_editable_set_text (GTK_EDITABLE (view->path), next);
        break;
      }
  validate (window);
}

static void
refresh_icon (GtkWindow *window)
{
  ShortcutDialog *view = view_of (window);
  g_autoptr (GdkPaintable) icon = mesh_icon_list_lookup_local (view->icons, view->icon_key,
                                                               mesh_instance_root (view->instance), 48, gtk_widget_get_scale_factor (GTK_WIDGET (window)));
  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_box_append (GTK_BOX (content), gtk_image_new_from_paintable (icon));
  gtk_box_append (GTK_BOX (content), gtk_label_new (C_ ("CreateShortcutDialog|", "Choose Shortcut Icon…")));
  gtk_button_set_child (view->icon, content);
}

static void
icon_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  g_autofree gchar *key = mesh_icon_picker_dialog_finish (result, NULL);
  if (key)
    {
      g_set_str (&view_of (window)->icon_key, key);
      refresh_icon (window);
    }
}

static void
choose_icon (GtkButton *button, GtkWindow *window)
{
  ShortcutDialog *view = view_of (window);
  mesh_icon_picker_dialog_choose (GTK_WIDGET (button), view->icons, view->settings, view->icon_key, NULL, icon_chosen, g_object_ref (window));
}

static GPtrArray *
launch_arguments (ShortcutDialog *view)
{
  GPtrArray *args = g_ptr_array_new_with_free_func (g_free);
  g_ptr_array_add (args, g_strdup ("--dir"));
  g_ptr_array_add (args, g_strdup (view->data_directory));
  g_ptr_array_add (args, g_strdup ("--launch"));
  g_ptr_array_add (args, g_strdup (mesh_instance_id (view->instance)));
  if (checked (view->join))
    {
      gboolean server = checked (view->server_choice);
      guint row = gtk_drop_down_get_selected (view->world);
      const gchar *target = server ? entry (view->server) : row < view->world_folders->len ? view->world_folders->pdata[row]
                                                                                           : "";
      g_ptr_array_add (args, g_strdup (server ? "--server" : "--world"));
      g_ptr_array_add (args, server ? g_strstrip (g_strdup (target)) : g_strdup (target));
    }
  if (checked (view->use_profile))
    {
      g_ptr_array_add (args, g_strdup ("--profile"));
      g_ptr_array_add (args, g_strdup (picked_string (view->profile)));
    }
  if (checked (view->offline))
    {
      g_ptr_array_add (args, g_strdup ("--offline"));
      if (checked (view->custom_name))
        {
          g_ptr_array_add (args, g_strdup ("--name"));
          g_ptr_array_add (args, g_strdup (entry (view->offline_name)));
        }
    }
  return args;
}

static gboolean
write_file (const gchar *path, const void *data, gsize size, gint mode, GError **error)
{
  if (!g_file_set_contents_full (path, data, size, G_FILE_SET_CONTENTS_CONSISTENT, mode, error))
    return FALSE;
#ifndef G_OS_WIN32
  if (mode == 0700 && g_chmod (path, mode) != 0)
    {
      gint code = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", path, g_strerror (code));
      return FALSE;
    }
#endif
  return TRUE;
}

#ifdef G_OS_UNIX
static gboolean
write_script (const gchar *path, GPtrArray *command, GError **error)
{
  g_autoptr (GString) text = g_string_new ("#!/bin/sh\nexec");
  for (guint i = 0; i < command->len; ++i)
    {
      g_autofree gchar *quoted = g_shell_quote (command->pdata[i]);
      g_string_append_printf (text, " %s", quoted);
    }
  g_string_append_c (text, '\n');
  return write_file (path, text->str, text->len, 0700, error);
}
#endif

#if defined(__APPLE__)
static gboolean
write_app (const gchar *path, const gchar *name, GPtrArray *command, GdkPaintable *icon, GError **error)
{
  g_autofree gchar *parent = g_path_get_dirname (path);
  g_autofree gchar *stage = g_build_filename (parent, ".meshmc-shortcut-XXXXXX", NULL);
  if (!g_mkdtemp (stage))
    {
      gint code = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", stage, g_strerror (code));
      return FALSE;
    }
  g_autofree gchar *png_path = g_build_filename (stage, "Icon.png", NULL);
  g_autofree gchar *bundle = g_build_filename (stage, "Contents", NULL);
  g_autofree gchar *resources = g_build_filename (bundle, "Resources", NULL);
  g_autofree gchar *macos = g_build_filename (bundle, "MacOS", NULL);
  g_autofree gchar *plist_path = g_build_filename (bundle, "Info.plist", NULL);
  g_autofree gchar *icon_path = g_build_filename (resources, "Icon.icns", NULL);
  g_autofree gchar *launch = g_build_filename (macos, "Launch", NULL);
  g_autofree gchar *escaped = g_markup_escape_text (name, -1);
  g_autofree gchar *plist = g_strdup_printf ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                             "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                                             "<plist version=\"1.0\"><dict><key>CFBundleExecutable</key><string>Launch</string>"
                                             "<key>CFBundlePackageType</key><string>APPL</string>"
                                             "<key>CFBundleName</key><string>%s</string><key>CFBundleIconFile</key><string>Icon.icns</string></dict></plist>\n",
                                             escaped);
  g_autoptr (GBytes) png = NULL;
  gboolean ok = FALSE;
  if (mesh_fs_ensure_directory (resources, error) && mesh_fs_ensure_directory (macos, error) &&
      mesh_icon_save_square (icon, png_path, "png", error))
    png = mesh_fs_read (png_path, error);
  if (png)
    {
      gsize length;
      const guint8 *bytes = g_bytes_get_data (png, &length);
      g_autoptr (GByteArray) icns = g_byte_array_new ();
      guint32 total = GUINT32_TO_BE ((guint32) length + 16);
      guint32 block = GUINT32_TO_BE ((guint32) length + 8);
      g_byte_array_append (icns, (const guint8 *) "icns", 4);
      g_byte_array_append (icns, (const guint8 *) &total, 4);
      g_byte_array_append (icns, (const guint8 *) "ic07", 4);
      g_byte_array_append (icns, (const guint8 *) &block, 4);
      g_byte_array_append (icns, bytes, length);
      if (g_unlink (png_path) == 0 &&
          write_file (plist_path, plist, strlen (plist), 0600, error) &&
          write_file (icon_path, icns->data, icns->len, 0600, error) &&
          write_script (launch, command, error))
        {
          g_autoptr (GFile) src = g_file_new_for_path (stage);
          g_autoptr (GFile) dst = g_file_new_for_path (path);
          ok = g_file_move (src, dst, G_FILE_COPY_NONE, NULL, NULL, NULL, error);
        }
    }
  if (!ok)
    {
      if (error && !*error)
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "Could not write application bundle");
      mesh_fs_remove (stage, NULL);
    }
  return ok;
}
#elif defined(G_OS_WIN32)
static void
quote_windows (GString *text, const gchar *word)
{
  g_string_append_c (text, '"');
  guint slashes = 0;
  for (const gchar *p = word; *p; ++p)
    {
      if (*p == '\\')
        {
          ++slashes;
          continue;
        }
      guint count = *p == '"' ? slashes * 2 + 1 : slashes;
      for (guint i = 0; i < count; ++i)
        g_string_append_c (text, '\\');
      slashes = 0;
      g_string_append_c (text, *p);
    }
  for (guint i = 0; i < slashes * 2; ++i)
    g_string_append_c (text, '\\');
  g_string_append_c (text, '"');
}

static gboolean
write_bat (const gchar *path, GPtrArray *command, GError **error)
{
  g_autoptr (GString) code = g_string_new ("@ECHO OFF\r\nSETLOCAL DisableDelayedExpansion\r\n");
  for (guint i = 0; i < command->len; ++i)
    {
      const gchar *argument = command->pdata[i];
      if (strpbrk (argument, "\"\r\n"))
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                               C_ ("CreateShortcutDialog|", "The command contains characters a batch file cannot represent. Use a Windows shortcut instead."));
          return FALSE;
        }
      g_auto (GStrv) pieces = g_strsplit (argument, "%", -1);
      g_autofree gchar *word = g_strjoinv ("%%", pieces);
      if (i)
        g_string_append_c (code, ' ');
      quote_windows (code, word);
    }
  g_string_append (code, "\r\n");
  g_autofree gchar *local = g_locale_from_utf8 (code->str, -1, NULL, NULL, error);
  return local && write_file (path, local, strlen (local), 0600, error);
}

static gboolean
write_link (const gchar *path, const gchar *name, GPtrArray *command, const gchar *directory, const gchar *icon, GError **error)
{
  g_autoptr (GString) args = g_string_new (NULL);
  for (guint i = 1; i < command->len; ++i)
    {
      if (i > 1)
        g_string_append_c (args, ' ');
      quote_windows (args, command->pdata[i]);
    }
  g_autofree gunichar2 *exe = g_utf8_to_utf16 (command->pdata[0], -1, NULL, NULL, error);
  g_autofree gunichar2 *cwd = g_utf8_to_utf16 (directory, -1, NULL, NULL, NULL);
  g_autofree gunichar2 *line = g_utf8_to_utf16 (args->str, -1, NULL, NULL, NULL);
  g_autofree gunichar2 *title = g_utf8_to_utf16 (name, -1, NULL, NULL, NULL);
  g_autofree gunichar2 *icon_file = g_utf8_to_utf16 (icon, -1, NULL, NULL, NULL);
  g_autofree gchar *parent = g_path_get_dirname (path);
  g_autofree gchar *stage = g_build_filename (parent, ".meshmc-shortcut-XXXXXX", NULL);
  if (!exe || !cwd || !line || !title || !icon_file || !g_mkdtemp (stage))
    return FALSE;
  g_autofree gchar *temporary = g_build_filename (stage, "shortcut.lnk", NULL);
  g_autofree gunichar2 *from = g_utf8_to_utf16 (temporary, -1, NULL, NULL, NULL);
  g_autofree gunichar2 *to = g_utf8_to_utf16 (path, -1, NULL, NULL, NULL);
  HRESULT initialized = CoInitialize (NULL);
  IShellLinkW *link = NULL;
  IPersistFile *persist = NULL;
  HRESULT result = CoCreateInstance (&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **) &link);
  if (SUCCEEDED (result))
    result = IShellLinkW_SetPath (link, (LPCWSTR) exe);
  if (SUCCEEDED (result))
    result = IShellLinkW_SetWorkingDirectory (link, (LPCWSTR) cwd);
  if (SUCCEEDED (result))
    result = IShellLinkW_SetArguments (link, (LPCWSTR) line);
  if (SUCCEEDED (result))
    result = IShellLinkW_SetDescription (link, (LPCWSTR) title);
  if (SUCCEEDED (result))
    result = IShellLinkW_SetIconLocation (link, (LPCWSTR) icon_file, 0);
  if (SUCCEEDED (result))
    result = IShellLinkW_QueryInterface (link, &IID_IPersistFile, (void **) &persist);
  if (SUCCEEDED (result))
    result = IPersistFile_Save (persist, (LPCOLESTR) from, TRUE);
  if (SUCCEEDED (result) && (!from || !to || !MoveFileExW ((LPCWSTR) from, (LPCWSTR) to, MOVEFILE_REPLACE_EXISTING)))
    result = HRESULT_FROM_WIN32 (GetLastError ());
  if (persist)
    IPersistFile_Release (persist);
  if (link)
    IShellLinkW_Release (link);
  if (SUCCEEDED (initialized))
    CoUninitialize ();
  mesh_fs_remove (stage, NULL);
  return SUCCEEDED (result);
}
#else
static gboolean
write_desktop (const gchar *path, const gchar *name, GPtrArray *command, const gchar *directory, const gchar *icon, GError **error)
{
  g_autoptr (GString) exec = g_string_new (NULL);
  for (guint i = 0; i < command->len; ++i)
    {
      if (i)
        g_string_append_c (exec, ' ');
      g_string_append_c (exec, '"');
      for (const gchar *p = command->pdata[i]; *p; ++p)
        {
          if (strchr ("\\\"$`", *p))
            g_string_append_c (exec, '\\');
          if (*p == '%')
            g_string_append_c (exec, '%');
          g_string_append_c (exec, *p);
        }
      g_string_append_c (exec, '"');
    }
  g_autoptr (GKeyFile) file = g_key_file_new ();
  g_key_file_set_string (file, "Desktop Entry", "Type", "Application");
  g_key_file_set_string (file, "Desktop Entry", "Categories", "Game;");
  g_key_file_set_string (file, "Desktop Entry", "Name", name);
  g_key_file_set_string (file, "Desktop Entry", "Exec", exec->str);
  g_key_file_set_string (file, "Desktop Entry", "Path", directory);
  g_key_file_set_string (file, "Desktop Entry", "Icon", icon);
  gsize length;
  g_autofree gchar *text = g_key_file_to_data (file, &length, NULL);
  return write_file (path, text, length, 0700, error);
}
#endif

static gboolean
create_shortcut (ShortcutDialog *view, const gchar *path, GError **error)
{
  if (!mesh_fs_ensure_parent (path, error))
    return FALSE;
  g_autoptr (GPtrArray) command = launch_arguments (view);
  g_autofree gchar *program = g_strdup (view->program);
#if defined(__APPLE__)
  if (g_str_has_prefix (program, "/private/var/") || g_str_has_prefix (program, "/Volumes/") ||
      g_str_has_prefix (program, g_get_tmp_dir ()))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED,
                           C_ ("CreateShortcutDialog|", "MeshMC is running from a temporary location or disk image. Move it to Applications first."));
      return FALSE;
    }
#elif !defined(G_OS_WIN32)
  if (g_file_test ("/.flatpak-info", G_FILE_TEST_EXISTS))
    {
      const gchar *app_id = g_getenv ("FLATPAK_ID");
      g_ptr_array_insert (command, 0, g_strdup (app_id && *app_id ? app_id : "org.gnome.gitlab.msduman.MeshMC"));
      g_ptr_array_insert (command, 0, g_strdup ("run"));
      g_set_str (&program, "flatpak");
    }
  else if (g_str_has_prefix (program, "/tmp/.mount_") || g_getenv ("APPIMAGE"))
    {
      g_set_str (&program, g_getenv ("APPIMAGE"));
      if (!program || !g_file_test (program, G_FILE_TEST_IS_EXECUTABLE))
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, C_ ("CreateShortcutDialog|", "Could not locate the original AppImage."));
          return FALSE;
        }
    }
  else
    {
      g_autofree gchar *bin = g_path_get_dirname (program);
      g_autofree gchar *leaf = g_path_get_basename (bin);
      g_autofree gchar *wrapper = g_build_filename (bin, "..", mesh_build_config.launcher_name, NULL);
      if (g_str_equal (leaf, "bin") && g_file_test (wrapper, G_FILE_TEST_IS_EXECUTABLE))
        g_set_str (&program, wrapper);
    }
#endif
  g_ptr_array_insert (command, 0, g_steal_pointer (&program));
  if (checked (view->script))
    {
#ifdef G_OS_WIN32
      return write_bat (path, command, error);
#else
      return write_script (path, command, error);
#endif
    }

  g_autofree gchar *name = g_path_get_basename (path);
  name[strlen (name) - strlen (extension (view))] = '\0';
  g_autoptr (GdkPaintable) icon = mesh_icon_list_lookup_local (view->icons, view->icon_key, mesh_instance_root (view->instance), 128, 1);
#if defined(__APPLE__)
  return write_app (path, name, command, icon, error);
#else
  g_autofree gchar *uuid = g_uuid_string_random ();
#if defined(G_OS_WIN32)
  const gchar *format = "ico";
#else
  const gchar *format = "png";
#endif
  g_autofree gchar *filename = g_strdup_printf ("%s.%s", uuid, format);
  g_autofree gchar *saved = g_build_filename (mesh_instance_root (view->instance), "shortcut-icons", filename, NULL);
  if (!mesh_fs_ensure_parent (saved, error) || !mesh_icon_save_square (icon, saved, format, error))
    return FALSE;
#ifdef G_OS_WIN32
  gboolean ok = write_link (path, name, command, view->data_directory, saved, error);
#else
  gboolean ok = write_desktop (path, name, command, view->data_directory, saved, error);
#endif
  if (!ok)
    g_unlink (saved);
  return ok;
#endif
}

static void
write_shortcut (GtkWindow *window, const gchar *path)
{
  ShortcutDialog *view = view_of (window);
  g_autoptr (GError) error = NULL;
  if (!create_shortcut (view, path, &error))
    {
      g_autofree gchar *message = mesh_format (C_ ("CreateShortcutDialog|", "Could not write the shortcut to %1."), (const gchar *const[]){ path, NULL });
      mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("CreateShortcutDialog|", "Create Shortcut"), error ? error->message : message);
      return;
    }
  if (!mesh_instance_shortcuts_record (mesh_instance_root (view->instance), path, &error))
    {
      GtkWindow *parent = gtk_window_get_transient_for (window);
      mesh_custom_message_box_show (parent ? GTK_WIDGET (parent) : NULL, C_ ("CreateShortcutDialog|", "Create Shortcut"),
                                    C_ ("CreateShortcutDialog|", "The shortcut was created, but it could not be registered for automatic removal."));
    }
  gtk_window_close (window);
}

typedef struct
{
  GtkWindow *window;
  gchar *path;
} Overwrite;

static void
replace_answer (GObject *source, GAsyncResult *result, gpointer data)
{
  Overwrite *request = data;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "yes") == 0)
    write_shortcut (request->window, request->path);
  g_object_unref (request->window);
  g_free (request->path);
  g_free (request);
}

static void
confirm_shortcut (GtkButton *button, GtkWindow *window)
{
  (void) button;
  ShortcutDialog *view = view_of (window);
  g_autofree gchar *typed = g_strstrip (g_strdup (entry (view->path)));
  if (!*typed)
    return;
  g_autofree gchar *with_suffix = suffix_is (typed, extension (view)) ? g_strdup (typed) : g_strconcat (typed, extension (view), NULL);
  g_autofree gchar *path = mesh_fs_absolute (with_suffix);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  GFileType type = g_file_query_file_type (file, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL);
  if (type == G_FILE_TYPE_DIRECTORY || type == G_FILE_TYPE_SYMBOLIC_LINK)
    {
      g_autofree gchar *message = mesh_format (C_ ("CreateShortcutDialog|", "A folder or symbolic link already exists at %1."), (const gchar *const[]){ path, NULL });
      mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("CreateShortcutDialog|", "Create Shortcut"), message);
    }
  else if (type != G_FILE_TYPE_UNKNOWN)
    {
      g_autofree gchar *message = mesh_format (C_ ("CreateShortcutDialog|", "Replace the existing file at %1?"), (const gchar *const[]){ path, NULL });
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("CreateShortcutDialog|", "Replace Shortcut"), message));
      adw_alert_dialog_add_responses (dialog, "no", _ ("No"), "yes", _ ("Yes"), NULL);
      adw_alert_dialog_set_close_response (dialog, "no");
      adw_alert_dialog_set_default_response (dialog, "no");
      Overwrite *request = g_new0 (Overwrite, 1);
      request->window = g_object_ref (window);
      request->path = g_steal_pointer (&path);
      adw_alert_dialog_choose (dialog, GTK_WIDGET (window), NULL, replace_answer, request);
    }
  else
    write_shortcut (window, path);
}

static void
path_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  g_autoptr (GFile) file = gtk_file_dialog_save_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (path)
    gtk_editable_set_text (GTK_EDITABLE (view_of (window)->path), path);
}

static void
choose_path (GtkButton *button, GtkWindow *window)
{
  ShortcutDialog *view = view_of (window);
  gboolean applications = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "mesh-shortcut-applications"));
  g_autofree gchar *folder = applications ? g_build_filename (g_get_user_data_dir (), "applications", NULL) : NULL;
  if (folder && !mesh_fs_ensure_directory (folder, NULL))
    {
      g_autofree gchar *message = mesh_format (C_ ("CreateShortcutDialog|", "Could not open %1."), (const gchar *const[]){ folder, NULL });
      mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("CreateShortcutDialog|", "Create Shortcut"), message);
      return;
    }
  const gchar *directory = folder ? folder : mesh_fs_desktop_directory ();
#ifndef G_OS_WIN32
  if (g_file_test ("/.flatpak-info", G_FILE_TEST_EXISTS))
    directory = NULL;
#endif
  g_autoptr (GtkFileDialog) chooser = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (chooser, C_ ("CreateShortcutDialog|", "Select shortcut path"));
  g_autoptr (GFile) initial = g_file_new_for_path (directory && *directory ? directory : g_get_home_dir ());
  gtk_file_dialog_set_initial_folder (chooser, initial);
  g_autofree gchar *name = mesh_instance_name (view->instance);
  g_autofree gchar *display = g_strdup_printf ("%s - %s", name, mesh_build_config.launcher_display_name);
  g_autofree gchar *stem = mesh_fs_clean_filename (display, '_');
  g_autofree gchar *suggested = g_strconcat (stem, extension (view), NULL);
  gtk_file_dialog_set_initial_name (chooser, suggested);
  gtk_file_dialog_save (chooser, window, NULL, path_chosen, g_object_ref (window));
}

static GtkWidget *
labelled_row (GtkBox *box, GtkWidget *label, GtkWidget *field)
{
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_hexpand (field, TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (field), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_box_append (GTK_BOX (row), label);
  gtk_box_append (GTK_BOX (row), field);
  gtk_box_append (box, row);
  return row;
}

static void
add_worlds (ShortcutDialog *view)
{
  if (!MESH_IS_MINECRAFT_INSTANCE (view->instance))
    return;
  MeshMinecraftInstance *minecraft = MESH_MINECRAFT_INSTANCE (view->instance);
  MeshPackProfile *profile = mesh_minecraft_instance_profile (minecraft);
  mesh_pack_profile_reload (profile, NULL);
  g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (profile, "net.minecraft");
  MeshVersionFile *patch = component ? mesh_component_patch (component) : NULL;
  g_autoptr (GDateTime) release = patch ? mesh_version_file_time (patch, "releaseTime") : NULL;
  g_autoptr (GDateTime) threshold = mesh_minecraft_version_date (MESH_MINECRAFT_QUICK_PLAY);
  if (!release || g_date_time_compare (release, threshold) < 0)
    return;
  MeshWorldList *worlds = mesh_minecraft_instance_worlds (minecraft, NULL);
  if (!worlds)
    return;
  GListModel *items = mesh_world_list_model (worlds);
  GtkStringList *names = GTK_STRING_LIST (gtk_drop_down_get_model (view->world));
  for (guint i = 0; i < g_list_model_get_n_items (items); ++i)
    {
      g_autoptr (MeshWorld) world = g_list_model_get_item (items, i);
      const gchar *name = mesh_world_name (world);
      const gchar *folder = mesh_world_folder (world);
      gtk_string_list_append (names, name && *name ? name : folder);
      g_ptr_array_add (view->world_folders, g_strdup (folder));
    }
}

GtkWindow *
mesh_create_shortcut_dialog_new (GtkWindow *parent, MeshInstance *instance, MeshAccountList *accounts, MeshIconList *icons, MeshSettings *settings, const gchar *program, const gchar *data_directory)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_title (window, C_ ("CreateShortcutDialog|", "Create Shortcut"));
  gtk_window_set_default_size (window, 540, -1);
  ShortcutDialog *view = g_new0 (ShortcutDialog, 1);
  view->instance = g_object_ref (instance);
  view->icons = g_object_ref (icons);
  view->settings = settings ? g_object_ref (settings) : NULL;
  view->icon_key = mesh_instance_icon (instance);
  view->program = mesh_fs_absolute (program);
  view->data_directory = mesh_fs_absolute (data_directory);
  view->world_folders = g_ptr_array_new_with_free_func (g_free);
  g_object_set_data_full (G_OBJECT (window), "mesh-shortcut-dialog", view, view_free);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_widget_set_margin_start (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_top (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_bottom (GTK_WIDGET (box), 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (box));
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  view->icon = GTK_BUTTON (gtk_button_new ());
  gtk_widget_set_halign (GTK_WIDGET (view->icon), GTK_ALIGN_START);
  refresh_icon (window);
  gtk_box_append (box, GTK_WIDGET (view->icon));

  view->path = GTK_ENTRY (gtk_entry_new ());
  GtkWidget *path_row = labelled_row (box, gtk_label_new (C_ ("CreateShortcutDialog|", "Shortcut path:")), GTK_WIDGET (view->path));
  GtkWidget *browse_button = gtk_button_new_with_label (C_ ("CreateShortcutDialog|", "Browse"));
  gtk_box_append (GTK_BOX (path_row), browse_button);
  g_signal_connect_object (browse_button, "clicked", G_CALLBACK (choose_path), window, 0);
#if defined(G_OS_UNIX) && !defined(__APPLE__)
  if (!g_file_test ("/.flatpak-info", G_FILE_TEST_EXISTS))
    {
      GtkWidget *applications = gtk_button_new_with_label (C_ ("CreateShortcutDialog|", "Applications folder…"));
      g_object_set_data (G_OBJECT (applications), "mesh-shortcut-applications", GINT_TO_POINTER (TRUE));
      gtk_box_append (GTK_BOX (path_row), applications);
      g_signal_connect_object (applications, "clicked", G_CALLBACK (choose_path), window, 0);
    }
#endif
  view->use_profile = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Use specific profile:")));
  GtkStringList *profiles = gtk_string_list_new (NULL);
  GListModel *account_items = accounts ? mesh_account_list_model (accounts) : NULL;
  MeshMinecraftAccount *default_account = accounts ? mesh_account_list_default (accounts) : NULL;
  guint default_index = 0;
  for (guint i = 0; account_items && i < g_list_model_get_n_items (account_items); ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (account_items, i);
      gtk_string_list_append (profiles, mesh_minecraft_account_profile_name (account));
      if (account == default_account)
        default_index = i;
    }
  view->profile = GTK_DROP_DOWN (gtk_drop_down_new (G_LIST_MODEL (profiles), NULL));
  gtk_widget_set_sensitive (GTK_WIDGET (view->use_profile), g_list_model_get_n_items (G_LIST_MODEL (profiles)) > 0);
  gtk_drop_down_set_selected (view->profile, default_index);
  labelled_row (box, GTK_WIDGET (view->use_profile), GTK_WIDGET (view->profile));

  view->offline = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Launch in offline mode")));
  gtk_box_append (box, GTK_WIDGET (view->offline));
  view->custom_name = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Set offline mode username:")));
  view->offline_name = GTK_ENTRY (gtk_entry_new ());
  labelled_row (box, GTK_WIDGET (view->custom_name), GTK_WIDGET (view->offline_name));

  view->join = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Join world on launch:")));
  gtk_box_append (box, GTK_WIDGET (view->join));
  view->server_choice = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Server address:")));
  view->server = GTK_ENTRY (gtk_entry_new ());
  labelled_row (box, GTK_WIDGET (view->server_choice), GTK_WIDGET (view->server));
  view->world_choice = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Singleplayer world:")));
  gtk_check_button_set_group (view->world_choice, view->server_choice);
  gtk_check_button_set_active (view->server_choice, TRUE);
  view->world = GTK_DROP_DOWN (gtk_drop_down_new (G_LIST_MODEL (gtk_string_list_new (NULL)), NULL));
  GtkWidget *world_row = labelled_row (box, GTK_WIDGET (view->world_choice), GTK_WIDGET (view->world));
  add_worlds (view);
  gtk_widget_set_visible (world_row, view->world_folders->len > 0);

#if defined(__APPLE__)
  view->script = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Create a .command script instead of an app")));
#else
  view->script = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CreateShortcutDialog|", "Create script instead of shortcut")));
#endif
  gtk_box_append (box, GTK_WIDGET (view->script));

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (buttons, GTK_ALIGN_END);
  GtkWidget *cancel = gtk_button_new_with_label (_ ("Cancel"));
  view->ok = gtk_button_new_with_label (_ ("OK"));
  gtk_widget_add_css_class (view->ok, "suggested-action");
  gtk_box_append (GTK_BOX (buttons), cancel);
  gtk_box_append (GTK_BOX (buttons), view->ok);
  gtk_box_append (box, buttons);
  gtk_window_set_default_widget (window, view->ok);

  g_signal_connect_object (view->icon, "clicked", G_CALLBACK (choose_icon), window, 0);
  g_signal_connect_object (view->script, "toggled", G_CALLBACK (script_toggled), window, 0);
  GtkCheckButton *checks[] = { view->join, view->server_choice, view->world_choice, view->offline, view->custom_name, view->use_profile };
  for (guint i = 0; i < G_N_ELEMENTS (checks); ++i)
    g_signal_connect_object (checks[i], "toggled", G_CALLBACK (field_changed), window, 0);
  GtkEntry *entries[] = { view->path, view->server, view->offline_name };
  for (guint i = 0; i < G_N_ELEMENTS (entries); ++i)
    g_signal_connect_object (entries[i], "changed", G_CALLBACK (field_changed), window, 0);
  g_signal_connect_object (view->profile, "notify::selected", G_CALLBACK (selection_changed), window, 0);
  g_signal_connect_object (view->world, "notify::selected", G_CALLBACK (selection_changed), window, 0);
  g_signal_connect_object (cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (view->ok, "clicked", G_CALLBACK (confirm_shortcut), window, 0);
  validate (window);
  return window;
}

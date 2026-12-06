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

#include "mesh-java-common.h"

#include "mesh-i18n.h"

static void
show_text (GtkWindow *parent, const gchar *title, const gchar *message, const gchar *log)
{
  if (!parent)
    return;
  GtkWidget *dialog = gtk_window_new ();
  gtk_window_set_title (GTK_WINDOW (dialog), title);
  gtk_window_set_transient_for (GTK_WINDOW (dialog), parent);
  gtk_window_set_destroy_with_parent (GTK_WINDOW (dialog), TRUE);
  gtk_window_set_modal (GTK_WINDOW (dialog), TRUE);
  gtk_window_set_default_size (GTK_WINDOW (dialog), 520, -1);

  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_start (body, 18);
  gtk_widget_set_margin_end (body, 18);
  gtk_widget_set_margin_top (body, 18);
  gtk_widget_set_margin_bottom (body, 18);
  gtk_window_set_child (GTK_WINDOW (dialog), body);

  GtkWidget *label = gtk_label_new (message);
  gtk_label_set_selectable (GTK_LABEL (label), TRUE);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_box_append (GTK_BOX (body), label);

  if (log && *log)
    {
      GtkWidget *scroll = gtk_scrolled_window_new ();
      gtk_scrolled_window_set_min_content_height (GTK_SCROLLED_WINDOW (scroll), 120);
      GtkWidget *view = gtk_text_view_new ();
      gtk_text_view_set_editable (GTK_TEXT_VIEW (view), FALSE);
      gtk_text_view_set_monospace (GTK_TEXT_VIEW (view), TRUE);
      gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (view), GTK_WRAP_WORD_CHAR);
      gtk_text_buffer_set_text (gtk_text_view_get_buffer (GTK_TEXT_VIEW (view)), log, -1);
      gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), view);
      gtk_box_append (GTK_BOX (body), scroll);
    }

  GtkWidget *close = gtk_button_new_with_label (_ ("Close"));
  gtk_widget_set_halign (close, GTK_ALIGN_END);
  gtk_box_append (GTK_BOX (body), close);
  g_signal_connect_swapped (close, "clicked", G_CALLBACK (gtk_window_destroy), dialog);
  gtk_window_set_focus (GTK_WINDOW (dialog), close);
  gtk_window_present (GTK_WINDOW (dialog));
}

static const gchar *
args_warning (const gchar *args)
{
  if (!args)
    return NULL;
  if (strstr (args, "-XX:PermSize=") || strstr (args, "-Xms") || strstr (args, "-Xmx") ||
      strstr (args, "-XX-MaxHeapSize") || strstr (args, "-XX:InitialHeapSize"))
    return _ ("You tried to manually set a JVM memory option (using \"-XX:PermSize\", \"-XX-MaxHeapSize\", "
                    "\"-XX:InitialHeapSize\", \"-Xmx\" or \"-Xms\").\n"
                    "There are dedicated boxes for these in the settings (Java tab, in the Memory group at the top).\n"
                    "This message will be displayed until you remove them from the JVM arguments.");
  if (strstr (args, "-version:") || strstr (args, "-version="))
    return _ ("You tried to pass a required Java version argument to the JVM. "
                    "This is not safe and will not be allowed.\n"
                    "Remove the argument to run the Java test.");
  return NULL;
}

gboolean
mesh_java_check_jvm_args (const gchar *args, GtkWindow *parent)
{
  const gchar *warning = args_warning (args);
  if (warning)
    show_text (parent, _ ("JVM arguments warning"), warning, NULL);
  return warning == NULL;
}

void
mesh_java_show_check_result (GtkWindow *parent, const MeshJavaCheckResult *result, gboolean with_arguments)
{
  if (result->validity == MESH_JAVA_CHECK_VALID)
    {
      g_autofree gchar *message = mesh_format (C_ ("JavaCommon", "Java test succeeded!\nPlatform reported: %1\nJava version reported: %2\nJava vendor reported: %3"), (const gchar *const[]){ result->architecture, result->version.text, result->vendor, NULL });
      show_text (parent, _ ("Java test success"), message, result->stderr_log);
    }
  else if (with_arguments)
    show_text (parent, _ ("Java test failure"),
               _ ("The specified Java binary didn't work with the arguments you provided:"), result->stderr_log);
  else
    show_text (parent, _ ("Java test failure"),
               _ ("The specified Java binary didn't work. Use auto-detect or set the path to the Java executable."), NULL);
}

typedef struct
{
  MeshJavaCheckOptions options;
  GWeakRef parent;
} JavaTest;

static void
test_free (gpointer data)
{
  JavaTest *test = data;
  g_weak_ref_clear (&test->parent);
  g_free ((gchar *) test->options.path);
  g_free ((gchar *) test->options.checker_jar);
  g_free ((gchar *) test->options.launcher_binary_directory);
  g_free ((gchar *) test->options.args);
  g_free (test);
}

static void
return_check (GTask *task, GAsyncResult *result, gboolean with_arguments)
{
  JavaTest *test = g_task_get_task_data (task);
  g_autoptr (GtkWindow) parent = g_weak_ref_get (&test->parent);
  g_autoptr (GError) error = NULL;
  MeshJavaCheckResult *checked = mesh_java_check_finish (result, &error);
  if (!checked)
    {
      if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        show_text (parent, _ ("Java test failure"), error->message, NULL);
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  mesh_java_show_check_result (parent, checked, with_arguments);
  g_task_return_pointer (task, checked, (GDestroyNotify) mesh_java_check_result_free);
}

static void
checked_arguments (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  return_check (task, result, TRUE);
}

static void
checked_binary (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshJavaCheckResult) checked = mesh_java_check_finish (result, &error);
  JavaTest *test = g_task_get_task_data (task);
  g_autoptr (GtkWindow) parent = g_weak_ref_get (&test->parent);
  if (!checked)
    {
      if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        show_text (parent, _ ("Java test failure"), error->message, NULL);
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  if (checked->validity != MESH_JAVA_CHECK_VALID)
    {
      mesh_java_show_check_result (parent, checked, FALSE);
      g_task_return_pointer (task, g_steal_pointer (&checked), (GDestroyNotify) mesh_java_check_result_free);
      return;
    }
  MeshJavaCheckOptions options = test->options;
  if (!mesh_java_version_requires_permgen (&checked->version))
    options.permgen = 0;
  if (options.minimum_memory > options.maximum_memory && options.maximum_memory > 0)
    {
      gint old_minimum = options.minimum_memory;
      options.minimum_memory = options.maximum_memory;
      options.maximum_memory = old_minimum;
    }
  mesh_java_check_async (&options, g_task_get_cancellable (task), checked_arguments, g_object_ref (task));
}

void
mesh_java_test_async (GtkWindow *parent, const MeshJavaCheckOptions *options, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_java_test_async);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (!options || !options->path || !options->checker_jar)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Java executable or checker JAR is missing");
      return;
    }
  if (!mesh_java_check_jvm_args (options->args, parent))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unsupported JVM arguments");
      return;
    }
  JavaTest *test = g_new0 (JavaTest, 1);
  test->options = *options;
  test->options.path = g_strdup (options->path);
  test->options.checker_jar = g_strdup (options->checker_jar);
  test->options.launcher_binary_directory = g_strdup (options->launcher_binary_directory);
  test->options.args = g_strdup (options->args);
  g_weak_ref_init (&test->parent, parent);
  g_task_set_task_data (task, test, test_free);

  const MeshJavaCheckOptions initial = {
    .path = test->options.path,
    .checker_jar = test->options.checker_jar,
    .launcher_binary_directory = test->options.launcher_binary_directory,
    .id = test->options.id,
  };
  mesh_java_check_async (&initial, cancellable, checked_binary, g_object_ref (task));
}

MeshJavaCheckResult *
mesh_java_test_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

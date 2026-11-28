#pragma once

#include <gtk/gtk.h>
#include "java/JavaChecker.h"

G_BEGIN_DECLS

gboolean mesh_java_check_jvm_args(const gchar *args, GtkWindow *parent);
void mesh_java_show_check_result(GtkWindow *parent, const MeshJavaCheckResult *result, gboolean with_arguments);
void mesh_java_test_async(GtkWindow *parent, const MeshJavaCheckOptions *options, GCancellable *cancellable,
                           GAsyncReadyCallback callback, gpointer data);
MeshJavaCheckResult *mesh_java_test_finish(GAsyncResult *result, GError **error);

G_END_DECLS

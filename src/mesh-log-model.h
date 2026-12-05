#pragma once
#include <gio/gio.h>

#include "mesh-message-level.h"

#define MESH_TYPE_LOG_LINE (mesh_log_line_get_type ())
G_DECLARE_FINAL_TYPE (MeshLogLine, mesh_log_line, MESH, LOG_LINE, GObject)

#define MESH_TYPE_LOG_MODEL (mesh_log_model_get_type ())
G_DECLARE_FINAL_TYPE (MeshLogModel, mesh_log_model, MESH, LOG_MODEL, GObject)

MeshLogModel *mesh_log_model_new (void);
GListModel *mesh_log_model_items (MeshLogModel *log);
const gchar *mesh_log_line_text (MeshLogLine *line);
MeshLogLevel mesh_log_line_level (MeshLogLine *line);
void mesh_log_model_append (MeshLogModel *log, MeshLogLevel level, const gchar *line);
void mesh_log_model_clear (MeshLogModel *log);
void mesh_log_model_suspend (MeshLogModel *log, gboolean suspend);
gboolean mesh_log_model_suspended (MeshLogModel *log);
gchar *mesh_log_model_to_text (MeshLogModel *log);
void mesh_log_model_set_limit (MeshLogModel *log, guint limit, gboolean stop_on_overflow, const gchar *overflow);
guint mesh_log_model_limit (MeshLogModel *log);
void mesh_log_model_set_wrap (MeshLogModel *log, gboolean wrap);
gboolean mesh_log_model_wrap (MeshLogModel *log);

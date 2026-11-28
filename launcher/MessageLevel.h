#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef enum
{
    MESH_LOG_UNKNOWN,
    MESH_LOG_STDOUT,
    MESH_LOG_STDERR,
    MESH_LOG_LAUNCHER,
    MESH_LOG_DEBUG,
    MESH_LOG_INFO,
    MESH_LOG_MESSAGE,
    MESH_LOG_WARNING,
    MESH_LOG_ERROR,
    MESH_LOG_FATAL
} MeshLogLevel;

MeshLogLevel mesh_log_level(const char *name, gsize length);

/* Report the byte length of a complete marker, including unknown levels. */
MeshLogLevel mesh_log_level_from_line(const char *line, gsize length, gsize *prefix_length);

G_END_DECLS

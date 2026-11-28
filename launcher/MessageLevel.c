#include "MessageLevel.h"

#include <string.h>

MeshLogLevel mesh_log_level(const char *name, gsize length)
{
    static const struct
    {
        const char *name;
        MeshLogLevel level;
    } levels[] = {
        {"Launcher", MESH_LOG_LAUNCHER},
        {"Debug", MESH_LOG_DEBUG},
        {"Info", MESH_LOG_INFO},
        {"Message", MESH_LOG_MESSAGE},
        {"Warning", MESH_LOG_WARNING},
        {"Error", MESH_LOG_ERROR},
        {"Fatal", MESH_LOG_FATAL},
    };

    for (gsize i = 0; i < G_N_ELEMENTS(levels); ++i)
    {
        if (strlen(levels[i].name) == length && memcmp(name, levels[i].name, length) == 0)
            return levels[i].level;
    }
    return MESH_LOG_UNKNOWN;
}

MeshLogLevel mesh_log_level_from_line(const char *line, gsize length, gsize *prefix_length)
{
    *prefix_length = 0;
    if (length < 5 || memcmp(line, "!![", 3) != 0)
        return MESH_LOG_UNKNOWN;

    for (gsize i = 3; i < length - 1; ++i)
    {
        if (line[i] == ']' && line[i + 1] == '!')
        {
            *prefix_length = i + 2;
            return mesh_log_level(line + 3, i - 3);
        }
    }
    return MESH_LOG_UNKNOWN;
}

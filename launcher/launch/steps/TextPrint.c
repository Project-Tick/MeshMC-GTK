#include "TextPrint.h"

typedef struct
{
    gchar **lines;
    MeshLogLevel level;
} Text;

static void free_text(gpointer data)
{
    Text *text = data;
    g_strfreev(text->lines);
    g_free(text);
}
static void run(MeshLaunchStep *step, gpointer data)
{
    const Text *text = data;
    mesh_launch_step_log_lines(step, text->level, (const gchar *const *)text->lines);
    mesh_task_succeed(MESH_TASK(step));
}

MeshLaunchStep *mesh_launch_text_step_new(const gchar *const *lines, MeshLogLevel level)
{
    Text *text = g_new0(Text, 1);
    text->lines = g_strdupv((gchar **)lines);
    text->level = level;
    const MeshLaunchStepOps ops = {.execute = run};
    return mesh_launch_step_new(&ops, text, free_text);
}

MeshLaunchStep *mesh_launch_text_line_step_new(const gchar *line, MeshLogLevel level)
{
    const gchar *lines[] = {line, NULL};
    return mesh_launch_text_step_new(lines, level);
}

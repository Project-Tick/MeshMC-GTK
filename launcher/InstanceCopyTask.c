#include "InstanceCopyTask.h"
#include "FileSystem.h"

typedef struct
{
    MeshInstanceTask parent;
    gchar *source;
    GRegex *saves;
    gboolean keep_playtime;
} MeshInstanceCopyTask;

typedef MeshInstanceTaskClass MeshInstanceCopyTaskClass;
G_DEFINE_TYPE(MeshInstanceCopyTask, mesh_instance_copy_task, MESH_TYPE_INSTANCE_TASK)

static gboolean is_save(const gchar *path, gpointer data)
{
    return g_regex_match(data, path, 0, NULL);
}

static gboolean copy_instance(MeshInstanceTask *task, GCancellable *cancellable, GError **error)
{
    const MeshInstanceCopyTask *copy = (MeshInstanceCopyTask *)task;
    const MeshInstanceTaskOptions *options = mesh_instance_task_options(task);
    return mesh_fs_copy(copy->source, options->staging_path, FALSE, copy->saves ? is_save : NULL, copy->saves, error) &&
           !g_cancellable_set_error_if_cancelled(cancellable, error) &&
           mesh_instance_task_write_config(task, NULL, !copy->keep_playtime, error);
}

static void mesh_instance_copy_task_finalize(GObject *object)
{
    MeshInstanceCopyTask *task = (MeshInstanceCopyTask *)object;
    g_free(task->source);
    g_clear_pointer(&task->saves, g_regex_unref);
    G_OBJECT_CLASS(mesh_instance_copy_task_parent_class)->finalize(object);
}

static void mesh_instance_copy_task_class_init(MeshInstanceCopyTaskClass *klass)
{
    G_OBJECT_CLASS(klass)->finalize = mesh_instance_copy_task_finalize;
    klass->execute = copy_instance;
}

static void mesh_instance_copy_task_init(MeshInstanceCopyTask *task)
{
    (void)task;
}

MeshInstanceTask *mesh_instance_copy_task_new(const gchar *source, gboolean copy_saves, gboolean keep_playtime)
{
    MeshInstanceCopyTask *task = g_object_new(mesh_instance_copy_task_get_type(), NULL);
    task->source = mesh_fs_absolute(source);
    task->keep_playtime = keep_playtime;
    if (!copy_saves)
        task->saves = g_regex_new("[.]?minecraft/saves", G_REGEX_OPTIMIZE, 0, NULL);
    return MESH_INSTANCE_TASK(task);
}

#include "mesh-instance-creation-task.h"
#include "mesh-json.h"

typedef struct
{
  MeshInstanceTask parent;
  gchar *version;
} MeshInstanceCreationTask;

typedef MeshInstanceTaskClass MeshInstanceCreationTaskClass;
G_DEFINE_TYPE (MeshInstanceCreationTask, mesh_instance_creation_task, MESH_TYPE_INSTANCE_TASK)

static gboolean
create_instance (MeshInstanceTask *task, GCancellable *cancellable, GError **error)
{
  const MeshInstanceCreationTask *creation = (MeshInstanceCreationTask *) task;
  const MeshInstanceTaskOptions *options = mesh_instance_task_options (task);
  if (g_cancellable_set_error_if_cancelled (cancellable, error))
    return FALSE;

  JsonObject *component = json_object_new ();
  json_object_set_string_member (component, "uid", "net.minecraft");
  mesh_json_write_string (component, "version", creation->version);
  json_object_set_boolean_member (component, "important", TRUE);

  JsonArray *components = json_array_new ();
  json_array_add_object_element (components, component);
  JsonObject *profile = json_object_new ();
  json_object_set_int_member (profile, "formatVersion", 1);
  json_object_set_array_member (profile, "components", components);

  g_autoptr (JsonNode) document = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (document, profile);
  g_autofree gchar *path = g_build_filename (options->staging_path, "mmc-pack.json", NULL);
  return mesh_json_write (document, path, error) && mesh_instance_task_write_config (task, "OneSix", MESH_INSTANCE_CONFIG_NONE, error);
}

static void
mesh_instance_creation_task_finalize (GObject *object)
{
  MeshInstanceCreationTask *task = (MeshInstanceCreationTask *) object;
  g_free (task->version);
  G_OBJECT_CLASS (mesh_instance_creation_task_parent_class)->finalize (object);
}

static void
mesh_instance_creation_task_class_init (MeshInstanceCreationTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_instance_creation_task_finalize;
  klass->execute = create_instance;
}

static void
mesh_instance_creation_task_init (MeshInstanceCreationTask *task)
{
  (void) task;
}

MeshInstanceTask *
mesh_instance_creation_task_new (MeshBaseVersion *version)
{
  MeshInstanceCreationTask *task = g_object_new (mesh_instance_creation_task_get_type (), NULL);
  task->version = g_strdup (mesh_base_version_descriptor (version));
  return MESH_INSTANCE_TASK (task);
}

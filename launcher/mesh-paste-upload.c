#include "mesh-paste-upload.h"
#include "BuildConfig.h"
#include "mesh-json.h"

gsize
mesh_paste_upload_limit (const gchar *token)
{
  const gchar *key = token ? token : mesh_build_config.paste_ee_key;
  return (!*key || g_str_equal (key, "public") ? 2 : 12) * 1024u * 1024u;
}

void
mesh_paste_result_free (MeshPasteResult *result)
{
  if (!result)
    return;
  g_free (result->id);
  g_free (result->link);
  g_free (result);
}

static void
on_response (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) response = mesh_json_post_finish (SOUP_SESSION (source), result, &error);
  if (!response)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  g_autoptr (JsonNode) node = mesh_json_parse (response, TRUE, &error);
  JsonObject *object = node ? mesh_json_require_object (node, "Paste response", &error) : NULL;
  if (!object)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  if (!json_object_get_boolean_member_with_default (object, "success", FALSE))
    {
      const gchar *message = json_object_get_string_member_with_default (object, "error", "unknown error");
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_FAILED, "paste.ee returned an error: %s", message);
      return;
    }
  MeshPasteResult *paste = g_new0 (MeshPasteResult, 1);
  paste->id = g_strdup (json_object_get_string_member_with_default (object, "id", ""));
  paste->link = g_strdup (json_object_get_string_member_with_default (object, "link", ""));
  g_task_return_pointer (task, paste, (GDestroyNotify) mesh_paste_result_free);
}

void
mesh_paste_upload_async (SoupSession *session, const gchar *text, const gchar *token, const gchar *user_agent, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (session, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_paste_upload_async);
  if (g_task_return_error_if_cancelled (task))
    return;
  JsonObject *section = json_object_new ();
  json_object_set_string_member (section, "contents", text);
  JsonArray *sections = json_array_new ();
  json_array_add_object_element (sections, section);

  JsonObject *request = json_object_new ();
  json_object_set_string_member (request, "description", "Log Upload");
  json_object_set_array_member (request, "sections", sections);
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, request);
  g_autoptr (GBytes) body = mesh_json_to_text (node, TRUE);
  if (g_bytes_get_size (body) > mesh_paste_upload_limit (token))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "Paste exceeds the upload size limit");
      return;
    }
  const MeshJsonPostOptions options = {
    .uri = "https://api.paste.ee/v1/pastes",
    .user_agent = user_agent,
    .paste_token = token ? token : mesh_build_config.paste_ee_key,
  };
  mesh_json_post_async (session, &options, body, cancellable, progress, progress_data, on_response, g_object_ref (task));
}

MeshPasteResult *
mesh_paste_upload_finish (SoupSession *session, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, session), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}

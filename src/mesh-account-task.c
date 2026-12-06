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

#include "mesh-account-task.h"
#include "mesh-config.h"

#include "mesh-msa.h"

struct _MeshAccountTask
{
  MeshTask parent_instance;
  MeshMinecraftAccount *account;
  SoupSession *session;
  MeshAccountOptions options;
  MeshAuthFlow flow;
  GPtrArray *steps;
  guint current;
  GSource *poll;
  MeshAccountState previous_state;
  gboolean code_visible;
  gboolean owns_refresh;
};

G_DEFINE_FINAL_TYPE (MeshAccountTask, mesh_account_task, MESH_TYPE_TASK)

enum
{
  CODE,
  CLEAR_CODE,
  NUM_SIGNALS
};

static guint signals[NUM_SIGNALS];

static void advance (MeshAccountTask *self);

static void
stop_poll (MeshAccountTask *self)
{
  if (self->poll)
    {
      g_source_destroy (self->poll);
      g_clear_pointer (&self->poll, g_source_unref);
    }
}

static void
finalize (GObject *object)
{
  MeshAccountTask *self = MESH_ACCOUNT_TASK (object);
  stop_poll (self);
  mesh_auth_flow_clear (&self->flow);
  g_clear_object (&self->account);
  g_clear_object (&self->session);
  g_clear_pointer (&self->steps, g_ptr_array_unref);
  g_clear_pointer (&self->options.skin, g_bytes_unref);
  g_free ((gchar *) self->options.client_id);
  g_free ((gchar *) self->options.profile_name);
  g_free ((gchar *) self->options.cape_id);
  G_OBJECT_CLASS (mesh_account_task_parent_class)->finalize (object);
}

static void
clear_code (MeshAccountTask *self)
{
  if (self->code_visible)
    {
      self->code_visible = FALSE;
      g_clear_pointer (&self->flow.user_code, g_free);
      g_clear_pointer (&self->flow.verification_uri, g_free);
      g_signal_emit (self, signals[CLEAR_CODE], 0);
    }
}

static void
failed (MeshAccountTask *self, const GError *error)
{
  stop_poll (self);
  clear_code (self);
  MeshAccountState state = MESH_ACCOUNT_ERRORED;
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    state = self->previous_state;
  else if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED) && self->current == 0)
    state = MESH_ACCOUNT_EXPIRED;
  else if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_HOST_UNREACHABLE) ||
           g_error_matches (error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT) ||
           g_error_matches (error, G_IO_ERROR, G_IO_ERROR_NETWORK_UNREACHABLE))
    state = MESH_ACCOUNT_OFFLINE;
  if (self->current > 0 && !self->flow.interactive)
    {
      JsonNode *msa = json_object_get_member (self->flow.record, "msa");
      if (msa)
        {
          g_autoptr (JsonObject) previous = mesh_minecraft_account_write (self->account);
          json_object_set_member (previous, "msa", json_node_copy (msa));
          mesh_minecraft_account_set_data (self->account, previous, NULL);
        }
    }
  self->owns_refresh = FALSE;
  mesh_minecraft_account_set_state (self->account, state);
  mesh_task_fail (MESH_TASK (self), error);
}

static gboolean
poll_ready (gpointer data)
{
  MeshAccountTask *self = data;
  g_clear_pointer (&self->poll, g_source_unref);
  advance (self);
  return G_SOURCE_REMOVE;
}

static void
response (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshAccountTask) self = data;
  if (mesh_task_state (MESH_TASK (self)) != MESH_TASK_RUNNING ||
      g_task_get_cancellable (G_TASK (result)) != mesh_task_cancellable (MESH_TASK (self)))
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshAuthReply) reply = mesh_auth_request_finish (SOUP_SESSION (source), result, &error);
  const MeshAuthStep *step = self->steps->pdata[self->current];
  if (!reply)
    {
      if (step == self->steps->pdata[self->steps->len - 1] && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        {
          ++self->current;
          advance (self);
          return;
        }
      g_prefix_error (&error, "%s: ", step->description);
      failed (self, error);
      return;
    }
  MeshAuthStepResult action = step->accept (&self->flow, reply, &error);
  if (action == MESH_AUTH_STEP_ERROR)
    {
      g_prefix_error (&error, "%s: ", step->description);
      failed (self, error);
      return;
    }
  if (action == MESH_AUTH_STEP_RETRY)
    {
      advance (self);
      return;
    }
  if (!self->code_visible && self->flow.user_code)
    {
      self->code_visible = TRUE;
      g_signal_emit (self, signals[CODE], 0, self->flow.verification_uri, self->flow.user_code, self->flow.expires_in);
      if (mesh_task_state (MESH_TASK (self)) != MESH_TASK_RUNNING)
        return;
    }
  if (action == MESH_AUTH_STEP_DONE)
    {
      ++self->current;
      if (*mesh_account_data_token (self->flow.record, "msa"))
        clear_code (self);
    }
  if (action == MESH_AUTH_STEP_WAIT || (self->code_visible && self->current == 1))
    {
      self->poll = g_timeout_source_new_seconds (self->flow.poll_interval);
      g_source_set_callback (self->poll, poll_ready, g_object_ref (self), g_object_unref);
      g_source_attach (self->poll, g_main_context_get_thread_default ());
      return;
    }
  advance (self);
}

static void
advance (MeshAccountTask *self)
{
  MeshTask *task = MESH_TASK (self);
  GCancellable *cancellable = mesh_task_cancellable (task);
  g_autoptr (GError) error = NULL;
  while (self->current < self->steps->len)
    {
      if (g_cancellable_set_error_if_cancelled (cancellable, &error))
        {
          failed (self, error);
          return;
        }
      const MeshAuthStep *step = self->steps->pdata[self->current];
      mesh_task_set_status (task, step->description);
      if (g_cancellable_is_cancelled (cancellable))
        return;
      g_autoptr (SoupMessage) message = step->request (&self->flow, &error);
      if (error)
        {
          g_prefix_error (&error, "%s: ", step->description);
          failed (self, error);
          return;
        }
      if (message)
        {
          mesh_auth_request_async (self->session, message, cancellable, response, g_object_ref (self));
          return;
        }
      ++self->current;
    }
  clear_code (self);
  if (!mesh_minecraft_account_set_data (self->account, self->flow.record, &error))
    {
      failed (self, error);
      return;
    }
  self->owns_refresh = FALSE;
  mesh_minecraft_account_set_state (self->account, MESH_ACCOUNT_ONLINE);
  mesh_task_succeed (task);
}

static void
execute (MeshTask *task)
{
  MeshAccountTask *self = MESH_ACCOUNT_TASK (task);
  if (mesh_minecraft_account_is_in_use (self->account) || mesh_minecraft_account_state (self->account) == MESH_ACCOUNT_WORKING)
    {
      mesh_task_fail_message (task, "The Minecraft account is already in use");
      return;
    }
  if (!self->options.client_id || !*self->options.client_id)
    {
      mesh_task_fail_message (task, "A Microsoft OAuth client ID is required");
      return;
    }
  self->previous_state = mesh_minecraft_account_state (self->account);
  mesh_auth_flow_clear (&self->flow);
  g_clear_pointer (&self->steps, g_ptr_array_unref);
  g_autoptr (JsonObject) current = mesh_minecraft_account_write (self->account);
  self->steps = mesh_msa_steps (&self->options, current);
  self->flow.record = mesh_account_data_copy (self->options.operation == MESH_ACCOUNT_LOGIN ? NULL : current);
  json_object_set_string_member (self->flow.record, "type", "MSA");
  self->current = 0;
  self->owns_refresh = TRUE;
  mesh_minecraft_account_set_state (self->account, MESH_ACCOUNT_WORKING);
  if (mesh_task_state (task) == MESH_TASK_RUNNING)
    advance (self);
}

static gboolean
abort_task (MeshTask *task)
{
  MeshAccountTask *self = MESH_ACCOUNT_TASK (task);
  g_cancellable_cancel (mesh_task_cancellable (task));
  stop_poll (self);
  clear_code (self);
  if (self->owns_refresh)
    {
      self->owns_refresh = FALSE;
      mesh_minecraft_account_set_state (self->account, self->previous_state);
    }
  mesh_task_aborted (task);
  return TRUE;
}

static void
mesh_account_task_class_init (MeshAccountTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MESH_TASK_CLASS (klass)->execute = execute;
  MESH_TASK_CLASS (klass)->abort = abort_task;
  GType type = G_TYPE_FROM_CLASS (klass);
  signals[CODE] = g_signal_new ("verification-code", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                G_TYPE_NONE, 3, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_UINT);
  signals[CLEAR_CODE] = g_signal_new ("verification-cleared", type, G_SIGNAL_RUN_LAST,
                                      0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_account_task_init (MeshAccountTask *self)
{
  (void) self;
}

MeshTask *
mesh_account_task_new (MeshMinecraftAccount *account, SoupSession *session, const MeshAccountOptions *options)
{
  MeshAccountTask *task = g_object_new (MESH_TYPE_ACCOUNT_TASK, NULL);
  task->account = g_object_ref (account);
  task->session = g_object_ref (session);
  task->options = *options;
  task->options.client_id = g_strdup (options->client_id ? options->client_id : mesh_build_config.msa_client_id);
  task->options.profile_name = g_strdup (options->profile_name);
  task->options.cape_id = g_strdup (options->cape_id);
  task->options.skin = options->skin ? g_bytes_ref (options->skin) : NULL;
  task->flow.client_id = task->options.client_id;
  task->flow.profile_name = task->options.profile_name;
  task->flow.cape_id = task->options.cape_id;
  task->flow.skin = task->options.skin;
  task->flow.slim_skin = task->options.slim_skin;
  task->flow.interactive = options->operation == MESH_ACCOUNT_LOGIN;
  return MESH_TASK (task);
}

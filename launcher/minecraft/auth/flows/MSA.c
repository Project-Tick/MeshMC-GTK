#include "MSA.h"

#include "minecraft/auth/steps/EntitlementsStep.h"
#include "minecraft/auth/steps/GetSkinStep.h"
#include "minecraft/auth/steps/LauncherLoginStep.h"
#include "minecraft/auth/steps/MSAStep.h"
#include "minecraft/auth/steps/MinecraftProfileCreateStep.h"
#include "minecraft/auth/steps/MinecraftProfileStep.h"
#include "minecraft/auth/steps/SetCapeStep.h"
#include "minecraft/auth/steps/SetSkinStep.h"
#include "minecraft/auth/steps/XboxAuthorizationStep.h"
#include "minecraft/auth/steps/XboxProfileStep.h"
#include "minecraft/auth/steps/XboxUserStep.h"

GPtrArray *
mesh_msa_steps (const MeshAccountOptions *options, JsonObject *previous)
{
  GPtrArray *steps = g_ptr_array_new ();
  if (options->operation == MESH_ACCOUNT_LOGIN)
    g_ptr_array_add (steps, (gpointer) &mesh_msa_device_code_step);
  g_ptr_array_add (steps, (gpointer) &mesh_msa_token_step);
  g_ptr_array_add (steps, (gpointer) &mesh_xbox_user_step);
  g_ptr_array_add (steps, (gpointer) &mesh_xbox_authorization_step);
  g_ptr_array_add (steps, (gpointer) &mesh_mojang_authorization_step);
  g_ptr_array_add (steps, (gpointer) &mesh_launcher_login_step);
  g_ptr_array_add (steps, (gpointer) &mesh_xbox_profile_step);
  g_ptr_array_add (steps, (gpointer) &mesh_entitlements_step);
  if (options->operation == MESH_ACCOUNT_CREATE_PROFILE)
    g_ptr_array_add (steps, (gpointer) &mesh_minecraft_profile_create_step);
  if (options->operation == MESH_ACCOUNT_CHANGE_APPEARANCE)
    {
      if (options->skin)
        g_ptr_array_add (steps, (gpointer) &mesh_set_skin_step);
      const gchar *current = mesh_account_json_string (mesh_account_json_object (previous, "profile"), "cape");
      if (options->cape_id && g_strcmp0 (options->cape_id, current) != 0)
        g_ptr_array_add (steps, (gpointer) &mesh_set_cape_step);
    }
  g_ptr_array_add (steps, (gpointer) &mesh_minecraft_profile_step);
  g_ptr_array_add (steps, (gpointer) &mesh_get_skin_step);
  return steps;
}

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

#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define MESH_CURSEFORGE_API_HOST "api.curseforge.com"

typedef struct
{
  const gchar *launcher_name;
  const gchar *launcher_display_name;
  const gchar *launcher_copyright;
  const gchar *launcher_domain;
  const gchar *launcher_config_file;
  const gchar *launcher_git;
  gint version_major;
  gint version_minor;
  gint version_build;
  const gchar *version_channel;
  const gchar *full_version;
  const gchar *build_platform;
  const gchar *git_commit;
  const gchar *git_refspec;

  const gchar *const *files_mirrors;
  const gchar *const *meta_mirrors;
  const gchar *user_agent;
  const gchar *user_agent_uncached;
  const gchar *notification_url;
  const gchar *news_url;
  const gchar *news_rss_url;
  const gchar *fmllibs_base_url;
  const gchar *meta_url;

  const gchar *paste_ee_key;
  const gchar *msa_client_id;
  const gchar *imgur_client_id;
  const gchar *curseforge_api_key;
  const gchar *bug_tracker_url;
  const gchar *discord_url;
  const gchar *subreddit_url;
  const gchar *patreon_url;
  const gchar *resource_base;
  const gchar *library_base;
  const gchar *minecraft_api_base;
  const gchar *session_base;
  const gchar *texture_base;
  const gchar *imgur_base_url;
  const gchar *website_url;
  const gchar *legacy_ftb_cdn_base_url;
  const gchar *atl_download_server_url;
  const gchar *technic_api_base_url;
  const gchar *technic_api_build;

} MeshBuildConfig;

extern const MeshBuildConfig mesh_build_config;

gchar *mesh_build_config_printable_version (void);
G_END_DECLS

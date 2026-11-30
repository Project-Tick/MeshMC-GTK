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
  const gchar *translations_base_url;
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

  gboolean updater_enabled;
  const gchar *const *updater_root_keys;
  const gchar *updater_site;
  const gchar *updater_variant;
  guint64 updater_serial_floor;
} MeshBuildConfig;

extern const MeshBuildConfig mesh_build_config;

gchar *mesh_build_config_printable_version (void);
const gchar *mesh_build_config_updater_site (void);
/* Returns the exact configured bytes, or NULL when no floor was supplied. */
GBytes *mesh_build_config_updater_keys_floor (void);

G_END_DECLS

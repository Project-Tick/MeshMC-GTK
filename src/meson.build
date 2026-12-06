subdir('java')

cfg = configuration_data()
cfg.set_quoted('PASTE_EE_KEY', 'ay2miY3lWxUHEEzYucj5e4YShIuo1aaY43MfwsUAe')
cfg.set_quoted('MSA_CLIENT_ID', '3035382c-8f73-493a-b579-d182905c2864')
cfg.set_quoted('IMGUR_CLIENT_ID', '5b97b0713fba4a3')
cfg.set_quoted('CURSEFORGE_API_KEY', get_option('curseforge_api_key'))
cfg.set_quoted('NEWS_URL', get_option('news_url'))
cfg.set_quoted('NEWS_RSS_URL', get_option('news_rss_url'))
cfg.set_quoted('BUG_TRACKER_URL', 'https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/issues')
cfg.set_quoted('PATREON_URL', 'https://www.patreon.com/meshmc')

files_mirrors = get_option('files_mirrors')
meta_mirrors = get_option('meta_mirrors')
if files_mirrors.length() == 0 or meta_mirrors.length() == 0
  error('Each MeshMC site needs at least one base URL.')
endif
foreach url : files_mirrors + meta_mirrors
  if not (url.startswith('https://') or url.startswith('http://')) or url.split('/').length() != 4 or url.split('/')[2] == '' or not url.endswith('/') or url.contains('"') or url.contains('\\')
    error('MeshMC mirror URLs must have the form https://example.org/.')
  endif
endforeach
cfg.set('FILES_MIRRORS', '"' + '", "'.join(files_mirrors) + '", ')
cfg.set('META_MIRRORS', '"' + '", "'.join(meta_mirrors) + '", ')
cfg.set_quoted('META_URL', meta_mirrors[0])
cfg.set_quoted('NOTIFICATION_URL', files_mirrors[0] + 'notifications.json')
cfg.set_quoted('FMLLIBS_BASE_URL', files_mirrors[0] + 'fmllibs/')

build_id = get_option('build_id')
version_part = get_option('version_series')
if version_part < 0
  version_part = build_id < 0 ? 0 : build_id
endif
if version_part > 65535
  error('The release version component must fit in 16 bits.')
endif
version_components = meson.project_version().split('.')
cfg.set('VERSION_MAJOR', version_components[0])
cfg.set('VERSION_MINOR', version_components[1])
cfg.set('VERSION_BUILD', build_id)
cfg.set_quoted('FULL_VERSION_STR', version_components[0] + '.' + version_components[1] + '.' + version_part.to_string())
cfg.set_quoted('BUILD_PLATFORM', get_option('build_platform'))

commit = ''
ref = ''
git = find_program('git', native: true, required: false)
if git.found()
  commit = run_command(git, '-C', meson.project_source_root(), 'rev-parse', 'HEAD', check: false).stdout().strip()
  ref = run_command(git, '-C', meson.project_source_root(), 'symbolic-ref', '-q', 'HEAD', check: false).stdout().strip()
endif
cfg.set_quoted('GIT_COMMIT', commit)
cfg.set_quoted('GIT_REFSPEC', ref)

cfg.set_quoted('VERSION_CHANNEL', 'custom')

build_config_source = configure_file(input: 'mesh-config.c.in', output: 'mesh-config.c', configuration: cfg)
build_config_lib = static_library('meshmc-buildconfig', build_config_source, dependencies: glib)
build_config_dep = declare_dependency(link_with: build_config_lib, include_directories: include_directories('.'))

launcher_dependencies = [glib, gio, gtk4, adwaita, epoxy, gdk_pixbuf, webp, json_glib, libarchive, libxml, math, build_config_dep, tomlc99_dep, hoedown_dep]
intl = dependency('intl', required: false)
if intl.found()
  launcher_dependencies += intl
elif not cc.links('''
  #include <libintl.h>
  int main(void) { return bindtextdomain("meshmc", ".") == 0; }
''', dependencies: glib, name: 'Gettext through GLib')
  error('MeshMC requires GNU Gettext')
endif
if host_machine.system() == 'windows'
  launcher_dependencies += [cc.find_library('advapi32'), cc.find_library('ole32'), cc.find_library('uuid')]
endif
http_sources = []
http_defines = []
if libsoup.found()
  launcher_dependencies += [libsoup, dependency('libqrencode')]
  http_defines = ['-DMESH_SKIN_HTTP', '-DMESH_META_HTTP', '-DMESH_MINECRAFT_HTTP', '-DMESH_NOTIFICATION_HTTP', '-DMESH_MODPLATFORM_HTTP']
  http_sources = files('mesh-accounts-dialog.c', 'mesh-java-download-dialog.c', 'mesh-news-viewer-dialog.c', 'mesh-download.c', 'mesh-json-post.c', 'mesh-paste-upload.c', 'mesh-java-download-task.c',
    'mesh-content-download-task.c',
    'mesh-account-task.c',
    'mesh-auth-request.c',
    'mesh-auth-step.c',
    'mesh-auth-flow.c',
    'mesh-msa.c',
    'mesh-entitlements-step.c',
    'mesh-get-skin-step.c',
    'mesh-launcher-login-step.c',
    'mesh-msa-step.c',
    'mesh-minecraft-profile-create-step.c',
    'mesh-minecraft-profile-step.c',
    'mesh-set-cape-step.c',
    'mesh-set-skin-step.c',
    'mesh-xbox-authorization-step.c',
    'mesh-xbox-profile-step.c',
    'mesh-xbox-user-step.c',
    'mesh-asset-update-task.c', 'mesh-libraries-task.c', 'mesh-fml-libraries-task.c', 'mesh-news-checker.c', 'mesh-imgur-upload.c', 'mesh-imgur-album-creation.c')
endif
summary('HTTP transport (libsoup 3)', libsoup.found(), bool_yn: true)


desktop_integration = desktop_menu_supported ? 'mesh-desktop-integration-linux.c' : 'mesh-desktop-integration-other.c'

instance_icons = gnome.compile_resources('mesh-instance-icons', 'mesh-instance-icons.gresource.xml',
  source_dir: meson.project_source_root(),
  c_name: 'mesh_instance_icons',
  extra_args: ['--manual-register'],
)
instance_icon_data = static_library('meshmc-instance-icons', instance_icons,
  dependencies: gio,
  override_options: ['warning_level=2'],
)
skin_assets = gnome.compile_resources('mesh-skin-assets', 'mesh-skin-assets.gresource.xml',
  source_dir: meson.project_source_root(), c_name: 'mesh_skin_assets', extra_args: ['--manual-register'])
skin_asset_data = static_library('meshmc-skin-assets', skin_assets, dependencies: gio,
  override_options: ['warning_level=2'])

about_assets = gnome.compile_resources('mesh-about-assets', 'mesh-about-assets.gresource.xml',
  source_dir: meson.project_source_root(), c_name: 'mesh_about_assets', extra_args: ['--manual-register'])
launcher_support = static_library(
  'meshmc-launcher-support',
  'mesh-application-message.c',
  'mesh-base-installer.c',
  'mesh-base-instance.c',
  'mesh-base-version-list.c',
  'mesh-colors.c',
  'mesh-commandline.c',
  desktop_integration,
  'mesh-desktop-services.c',
  'mesh-file-ignore-proxy.c',
  'mesh-file-system.c',
  'mesh-filter.c',
  'mesh-gzip.c',
  'mesh-instance-copy-task.c',
  'mesh-instance-creation-task.c',
  'mesh-instance-import-task.c',
  'mesh-instance-list.c',
  'mesh-instance-shortcuts.c',
  'mesh-instance-task.c',
  'mesh-java-common.c',
  'mesh-json.c',
  'mesh-logged-process.c',
  'mesh-strings.c',
  'mesh-time.c',
  'mesh-zip.c',
  'mesh-message-level.c',
  'mesh-recursive-file-system-watcher.c',
  'mesh-version-compare.c',
  'mesh-version-proxy-model.c',
  'mesh-export-to-zip-task.c',
  'mesh-icon-engine.c',
  'mesh-icon-list.c',
  'mesh-icon-utils.c',
  'mesh-icon.c',
  'mesh-java-checker.c',
  'mesh-java-checker-job.c',
  'mesh-java-install.c',
  'mesh-java-install-list.c',
  'mesh-java-utils.c',
  'mesh-java-version.c',
  'mesh-launch-step.c',
  'mesh-launch-task.c',
  'mesh-log-model.c',
  'mesh-check-java.c',
  'mesh-lookup-server-address.c',
  'mesh-post-launch-command.c',
  'mesh-pre-launch-command.c',
  'mesh-text-print.c',
  'mesh-update.c',
  'mesh-account-data.c',
  'mesh-account-list.c',
  'mesh-auth-session.c',
  'mesh-minecraft-account.c',
  'mesh-parsers.c',
  'mesh-claim-account.c',
  'mesh-create-game-folders.c',
  'mesh-direct-java-launch.c',
  'mesh-extract-natives.c',
  'mesh-launcher-part-launch.c',
  'mesh-mod-minecraft-jar.c',
  'mesh-print-instance-info.c',
  'mesh-quick-play-target.c',
  'mesh-reconstruct-assets.c',
  'mesh-scan-mod-folders.c',
  'mesh-verify-java-install.c',
  'mesh-folders-task.c',
  'mesh-sequential-task.c',
  'mesh-task.c',
  'mesh-i18n.c',
  'mesh-java-runtime.c',
  'mesh-base-entity.c',
  'mesh-index.c',
  'mesh-json-format.c',
  'mesh-update-step.c',
  'mesh-version.c',
  'mesh-version-list.c',
  'mesh-assets-utils.c',
  'mesh-component.c',
  'mesh-component-update-task.c',
  'mesh-gradle-specifier.c',
  'mesh-library.c',
  'mesh-launch-profile.c',
  'mesh-minecraft-instance.c',
  'mesh-nbt.c',
  'mesh-minecraft-load-and-check.c',
  'mesh-minecraft-update.c',
  'mesh-mojang-download-info.c',
  'mesh-mojang-version-format.c',
  'mesh-onesix-version-format.c',
  'mesh-opsys.c',
  'mesh-pack-profile.c',
  'mesh-parse-utils.c',
  'mesh-profile-utils.c',
  'mesh-rule.c',
  'mesh-version-file.c',
  'mesh-version-filter-data.c',
  'mesh-world.c',
  'mesh-world-list.c',
  'mesh-legacy-instance.c',
  'mesh-legacy-mod-list.c',
  'mesh-legacy-upgrade-task.c',
  'mesh-game-options.c',
  'mesh-datapack-folder-model.c',
  'mesh-local-mod-parse-task.c',
  'mesh-mod.c',
  'mesh-mod-folder-load-task.c',
  'mesh-mod-folder-model.c',
  'mesh-mod-metadata-index.c',
  'mesh-pack-layout.c',
  'mesh-packwiz-sidecar.c',
  'mesh-resourcepack-folder-model.c',
  'mesh-texturepack-folder-model.c',
  'mesh-content-list-export.c',
  'mesh-managed-pack-versions.c',
  'mesh-atl-pack-index.c',
  'mesh-atl-pack-install-task.c',
  'mesh-atl-pack-manifest.c',
  'mesh-file-resolving-task.c',
  'mesh-flame-fingerprint.c',
  'mesh-flame-pack-export-task.c',
  'mesh-flame-pack-index.c',
  'mesh-flame-pack-manifest.c',
  'mesh-ftb-pack-fetch-task.c',
  'mesh-ftb-pack-install-task.c',
  'mesh-private-pack-manager.c',
  'mesh-modrinth-instance-export-task.c',
  'mesh-modrinth-pack-export-task.c',
  'mesh-single-zip-pack-install-task.c',
  'mesh-solder-pack-install-task.c',
  'mesh-solder-pack-manifest.c',
  'mesh-technic-pack-processor.c',
  'mesh-content-provider-model.c',
  'mesh-dependency-resolver.c',
  'mesh-mod-update-check-task.c',
  'mesh-flame-content-model.c',
  'mesh-modrinth-content-model.c',
  'mesh-modrinth-pack-manifest.c',
  'mesh-mod-install-conflict-analyzer.c',
  'mesh-pack-contents.c',
  'mesh-version-picker.c',
  'mesh-flame-api.c',
  'mesh-modrinth-api.c',
  'mesh-modrinth-hash-lookup-request.c',
  'mesh-mojang-package-manifest.c',
  'mesh-notification-checker.c',
  'mesh-i-path-matcher.c',
  'mesh-file-sink.c',
  'mesh-http-meta-cache.c',
  'mesh-meta-cache-sink.c',
  'mesh-mirrors.c',
  'mesh-net-job.c',
  'mesh-ini-file.c',
  'mesh-ini-settings-object.c',
  'mesh-override-setting.c',
  'mesh-passthrough-setting.c',
  'mesh-setting.c',
  'mesh-settings-object.c',
  'mesh-news-entry.c',
  'mesh-screenshot.c',
  'mesh-cape-cache.c',
  'mesh-capes-model.c',
  'mesh-skins-model.c',
  'mesh-skin-renderer.c',
  'mesh-skin-widget.c',
  'mesh-skin-types.c',
  'mesh-skin-utils.c',
  'mesh-texture-mappings.c',
  'mesh-base-external-tool.c',
  'mesh-base-profiler.c',
  'mesh-jprofiler.c',
  'mesh-jvisualvm.c',
  'mesh-mcedit-tool.c',
  'mesh-gui-util.c',
  'mesh-about-dialog.c',
  'mesh-blocked-mods-dialog.c',
  'mesh-copy-instance-dialog.c',
  'mesh-create-shortcut-dialog.c',
  'mesh-custom-message-box.c',
  'mesh-download-content-dialog.c',
  'mesh-download-summary-dialog.c',
  'mesh-export-instance-dialog.c',
  'mesh-export-list-dialog.c',
  'mesh-export-pack-dialog.c',
  'mesh-icon-picker-dialog.c',
  'mesh-icon-picker-model.c',
  'mesh-mod-update-dialog.c',
  'mesh-modrinth-export-dialog.c',
  'mesh-new-component-dialog.c',
  'mesh-new-instance-dialog.c',
  'mesh-notification-dialog.c',
  'mesh-offline-name-dialog.c',
  'mesh-profile-select-dialog.c',
  'mesh-progress-dialog.c',
  'mesh-untrusted-mods-dialog.c',
  'mesh-version-select-dialog.c',
  'mesh-instance-delegate.c',
  'mesh-instance-proxy-model.c',
  'mesh-instance-view.c',
  'mesh-visual-group.c',
  'mesh-page-dialog.c',
  'mesh-main-window.c',
  'mesh-instance-window.c',
  'mesh-mac-menu-bar.c',
  'mesh-setup-wizard.c',
  'mesh-custom-commands-page.c',
  'mesh-external-tools-page.c',
  'mesh-java-page.c',
  'mesh-launcher-page.c',
  'mesh-minecraft-page.c',
  'mesh-paste-ee-page.c',
  'mesh-proxy-page.c',
  'mesh-data-pack-page.c',
  'mesh-game-options-page.c',
  'mesh-instance-settings-page.c',
  'mesh-legacy-upgrade-page.c',
  'mesh-log-page.c',
  'mesh-managed-pack-page.c',
  'mesh-mod-folder-page.c',
  'mesh-notes-page.c',
  'mesh-other-logs-page.c',
  'mesh-screenshots-page.c',
  'mesh-servers-page.c',
  'mesh-version-page.c',
  'mesh-world-list-page.c',
  'mesh-content-provider-page.c',
  'mesh-import-page.c',
  'mesh-pack-browser-page.c',
  'mesh-vanilla-page.c',
  'mesh-atl-filter-model.c',
  'mesh-atl-list-model.c',
  'mesh-atl-optional-mod-dialog.c',
  'mesh-atl-page.c',
  'mesh-flame-page.c',
  'mesh-ftba-page.c',
  'mesh-ftba-model.c',
  'mesh-ftba-pack-install-task.c',
  'mesh-ftb-list-model.c',
  'mesh-ftb-legacy-page.c',
  'mesh-modrinth-page.c',
  'mesh-technic-model.c',
  'mesh-technic-page.c',
  'mesh-theme-manager.c',
  'mesh-check-combo-box.c',
  'mesh-content-filter-widget.c',
  'mesh-custom-commands.c',
  'mesh-detail-row-delegate.c',
  'mesh-error-frame.c',
  'mesh-java-settings-widget.c',
  'mesh-log-view.c',
  'mesh-mc-mod-info-frame.c',
  'mesh-page-container.c',
  'mesh-progress-widget.c',
  'mesh-project-description-page.c',
  'mesh-project-item-delegate.c',
  'mesh-task-step-progress-bar.c',
  'mesh-version-list-view.c',
  'mesh-version-select-widget.c',
  'mesh-action-bar.c',
  about_assets,
  instance_icons[1],
  skin_assets[1],
  http_sources,
  c_args: http_defines + [
    '-DMESH_JAVA_INSTALL_JARS="' + (get_option('prefix') / java_install_dir).replace('\\', '/') + '"',
  ],
  link_with: [instance_icon_data, skin_asset_data],
  dependencies: launcher_dependencies,
)

launcher_support_dep = declare_dependency(
  link_with: launcher_support,
  include_directories: include_directories('.'),
  dependencies: launcher_dependencies,
)

launcher_runtime = static_library('meshmc-launcher-runtime', 'mesh-application.c', 'mesh-launch-controller.c',
  dependencies: launcher_support_dep,
  c_args: http_defines + [
    '-DMESH_BUILD_BINARY="' + meson.current_build_dir().replace('\\', '/') + '"',
    '-DMESH_BUILD_RESOURCES="' + resource_source_dir.replace('\\', '/') + '"',
    '-DMESH_BUILD_LOCALE="' + po_build_dir.replace('\\', '/') + '"',
    '-DMESH_INSTALLED_LOCALE="' + (get_option('prefix') / get_option('localedir')).replace('\\', '/') + '"',
    '-DMESH_INSTALLED_RESOURCES="' + (get_option('prefix') / resource_dir).replace('\\', '/') + '"',
    '-DMESH_BUILD_CHECKER="' + java_check_jar.full_path().replace('\\', '/') + '"',
    '-DMESH_BUILD_LAUNCHER="' + java_launcher_jar.full_path().replace('\\', '/') + '"',
  ],
)

launcher = executable('meshmc', 'mesh-main.c',
  link_with: launcher_runtime,
  dependencies: launcher_support_dep,
  install: true,
  link_args: host_machine.system() == 'darwin' ? ['-Wl,-headerpad_max_install_names'] : [],
)

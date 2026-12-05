cc = meson.get_compiler('c')
math = cc.find_library('m', required: false)
gtk4 = dependency('gtk4', version: '>=4.12')
adwaita = dependency('libadwaita-1', version: '>=1.5')
epoxy = dependency('epoxy')
gdk_pixbuf = dependency('gdk-pixbuf-2.0')
webp = dependency('libwebp')
glib = dependency('glib-2.0')
gio = dependency('gio-2.0')
libarchive = dependency('libarchive')
libxml = dependency('libxml-2.0')
json_glib = dependency('json-glib-1.0', version: '>=1.10')
libsoup = dependency('libsoup-3.0', version: '>=3.4')
launcher_dependencies = [glib, gio, gtk4, adwaita, epoxy, gdk_pixbuf, webp, json_glib, libarchive, libxml, math, build_config_dep, tomlc99_dep, hoedown_dep]
if host_machine.system() == 'windows'
  launcher_dependencies += [cc.find_library('advapi32'), cc.find_library('ole32'), cc.find_library('uuid')]
endif
http_sources = []
http_defines = []
if libsoup.found()
  launcher_dependencies += [libsoup, dependency('libqrencode')]
  http_defines = ['-DMESH_TRANSLATION_HTTP', '-DMESH_SKIN_HTTP', '-DMESH_META_HTTP', '-DMESH_MINECRAFT_HTTP', '-DMESH_NOTIFICATION_HTTP', '-DMESH_MODPLATFORM_HTTP']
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

desktop_menu_supported = host_machine.system() not in ['windows', 'darwin']
desktop_integration = desktop_menu_supported ? 'mesh-desktop-integration-linux.c' : 'mesh-desktop-integration-other.c'
gnome = import('gnome')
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
  source_dir: meson.current_source_dir(), c_name: 'mesh_skin_assets', extra_args: ['--manual-register'])
skin_asset_data = static_library('meshmc-skin-assets', skin_assets, dependencies: gio,
  override_options: ['warning_level=2'])

about_assets = gnome.compile_resources('mesh-about-assets', 'mesh-about-assets.gresource.xml',
  source_dir: meson.project_source_root(), c_name: 'mesh_about_assets', extra_args: ['--manual-register'])
locale_install_dir = get_option('datadir') / 'meshmc' / 'locale'
install_subdir('locale', install_dir: locale_install_dir, strip_directory: true, exclude_files: ['template.pot'])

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
  'mesh-konami-code.c',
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
  'mesh-po-translator.c',
  'mesh-translations-model.c',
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
  'mesh-accent-color-dialog.c',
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
  'mesh-theme-editor-dialog.c',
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
  'mesh-language-wizard-page.c',
  'mesh-theme-wizard-page.c',
  'mesh-java-wizard-page.c',
  'mesh-appearance-page.c',
  'mesh-custom-commands-page.c',
  'mesh-external-tools-page.c',
  'mesh-java-page.c',
  'mesh-language-page.c',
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
  'mesh-custom-theme.c',
  'mesh-icon-theme-list.c',
  'mesh-qt-stylesheet.c',
  'mesh-reuse-info.c',
  'mesh-theme-archive.c',
  'mesh-theme-list.c',
  'mesh-theme-manager.c',
  'mesh-theme-writer.c',
  'mesh-check-combo-box.c',
  'mesh-color-edit.c',
  'mesh-console-preview.c',
  'mesh-content-filter-widget.c',
  'mesh-custom-commands.c',
  'mesh-detail-row-delegate.c',
  'mesh-error-frame.c',
  'mesh-icon-theme-selection-widget.c',
  'mesh-java-settings-widget.c',
  'mesh-language-selection-widget.c',
  'mesh-log-view.c',
  'mesh-mc-mod-info-frame.c',
  'mesh-page-container.c',
  'mesh-progress-widget.c',
  'mesh-project-description-page.c',
  'mesh-project-item-delegate.c',
  'mesh-task-step-progress-bar.c',
  'mesh-theme-preview.c',
  'mesh-theme-sample-widget.c',
  'mesh-theme-selection-widget.c',
  'mesh-version-list-view.c',
  'mesh-version-select-widget.c',
  'mesh-wide-bar.c',
  about_assets,
  instance_icons[1],
  skin_assets[1],
  http_sources,
  c_args: http_defines + [
    '-DMESH_JAVA_INSTALL_JARS="' + (get_option('prefix') / java_install_dir).replace('\\', '/') + '"',
    '-DMESH_LOCALE_DIR="' + (get_option('prefix') / locale_install_dir).replace('\\', '/') + '"',
  ],
  link_with: [instance_icon_data, skin_asset_data],
  dependencies: launcher_dependencies,
)

launcher_support_dep = declare_dependency(
  link_with: launcher_support,
  include_directories: include_directories('.'),
  dependencies: launcher_dependencies,
)

resource_dir = get_option('datadir') / 'meshmc'
theme_install_dir = resource_dir / 'icons'
foreach icon_theme : ['multimc', 'pe_colored', 'pe_blue', 'pe_dark', 'pe_light', 'flat', 'OSX', 'iOS']
  install_subdir('resources/' + icon_theme, install_dir: theme_install_dir, exclude_files: [icon_theme + '.qrc'])
endforeach
install_subdir('resources/backgrounds', install_dir: resource_dir, exclude_files: ['backgrounds.qrc'])
applications_dir = get_option('datadir') / 'applications'
app_icon_dir = get_option('datadir') / 'icons'
if desktop_menu_supported
  install_data('../branding/org.projecttick.MeshMC.desktop', install_dir: applications_dir)
  install_data('../branding/org.projecttick.MeshMC.metainfo.xml', install_dir: get_option('datadir') / 'metainfo')
  gnome.post_install(gtk_update_icon_cache: true, update_desktop_database: true)
endif
install_data('../branding/logo.svg', rename: 'org.projecttick.MeshMC.svg', install_dir: app_icon_dir / 'hicolor' / 'scalable' / 'apps')
install_data('../COPYING.md', install_dir: resource_dir)

launcher = executable('meshmc', 'mesh-main.c', 'mesh-application.c', 'mesh-launch-controller.c',
  dependencies: launcher_support_dep,
  install: true,
  link_args: host_machine.system() == 'darwin' ? ['-Wl,-headerpad_max_install_names'] : [],
  c_args: http_defines + [
    '-DMESH_BUILD_BINARY="' + meson.current_build_dir().replace('\\', '/') + '"',
    '-DMESH_BUILD_RESOURCES="' + (meson.current_source_dir() / 'resources').replace('\\', '/') + '"',
    '-DMESH_INSTALLED_RESOURCES="' + (get_option('prefix') / resource_dir).replace('\\', '/') + '"',
    '-DMESH_BUILD_CHECKER="' + java_check_jar.full_path().replace('\\', '/') + '"',
    '-DMESH_BUILD_LAUNCHER="' + java_launcher_jar.full_path().replace('\\', '/') + '"',
  ],
)

gzip_test = executable('gzip-test', 'mesh-gzip-test.c', dependencies: launcher_support_dep)
test('gzip', gzip_test)

zip_test = executable('zip-test', 'mesh-zip-test.c', dependencies: launcher_support_dep)
test('zip', zip_test)

json_test = executable('json-test', 'mesh-json-test.c', dependencies: launcher_support_dep)
test('json', json_test)

filesystem_test = executable('filesystem-test', 'mesh-file-system-test.c', dependencies: launcher_support_dep)
test('filesystem', filesystem_test, env: ['MESHMC_TEST_DATA=' + meson.current_source_dir() / 'testdata'])

version_test = executable('version-test', 'mesh-version-compare-test.c', dependencies: launcher_support_dep)
test('version', version_test)

java_version_test = executable('java-version-test', 'mesh-java-version-test.c', dependencies: launcher_support_dep)
test('java-version', java_version_test)

pack_contents_test = executable('pack-contents-test', 'mesh-pack-contents-test.c', dependencies: launcher_support_dep)
test('pack-contents', pack_contents_test)

colors_test = executable('colors-test', 'mesh-colors-test.c', dependencies: launcher_support_dep)
test('colors', colors_test)

icon_list_test = executable('icon-list-test', 'mesh-icon-list-test.c', dependencies: launcher_support_dep)
test('icon-list', icon_list_test)

launch_test = executable('launch-test', 'mesh-launch-task-test.c', dependencies: launcher_support_dep)
test('launch', launch_test, env: java_test_env, depends: java_targets)

translations_test = executable('translations-test', 'mesh-translations-model-test.c', dependencies: launcher_support_dep)
test('translations', translations_test, env: ['MESH_TEST_LOCALE_DIR=' + meson.current_source_dir() / 'locale'])

news_test = executable('news-test', 'mesh-news-entry-test.c', dependencies: launcher_support_dep)
test('news', news_test)

meta_test = executable('meta-test', 'mesh-index-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('meta', meta_test)

meta_update_test = executable('meta-update-test', 'mesh-update-step-test.c', dependencies: launcher_support_dep)
test('meta-update', meta_update_test)

minecraft_test_env = java_test_env
minecraft_test_env.set('MESHMC_MINECRAFT_TEST_DATA', meson.current_source_dir() / 'testdata' / 'minecraft')

gradle_specifier_test = executable('gradlespecifier', 'mesh-gradle-specifier-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('gradlespecifier', gradle_specifier_test, env: minecraft_test_env, depends: java_targets)

library_test = executable('library', 'mesh-library-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('library', library_test, env: minecraft_test_env, depends: java_targets)

instance_test = executable('minecraftinstance', 'mesh-minecraft-instance-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('minecraftinstance', instance_test, env: minecraft_test_env, depends: java_targets)

mojang_version_format_test = executable('mojangversionformat', 'mesh-mojang-version-format-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('mojangversionformat', mojang_version_format_test, env: minecraft_test_env, depends: java_targets)

parse_utils_test = executable('parseutils', 'mesh-parse-utils-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('parseutils', parse_utils_test, env: minecraft_test_env, depends: java_targets)

world_test = executable('world', 'mesh-world-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('world', world_test, env: minecraft_test_env, depends: java_targets)

account_list_test = executable('minecraft-account-list-test', 'mesh-account-list-test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('minecraft-account-list', account_list_test)

mod_folder_test = executable('minecraft-mod-folder-test', 'mesh-mod-folder-model-test.c',
  c_args: libsoup.found() ? ['-DMESH_TEST_HTTP'] : [], dependencies: launcher_support_dep)
test('minecraft-mod-folder', mod_folder_test)

skins_test = executable('skins-test', 'mesh-skin-types-test.c', dependencies: launcher_support_dep)
test('skins', skins_test)

instance_ui_test = executable('instance-ui-test', 'mesh-instance-ui-test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('instance-ui', instance_ui_test, env: ['MESH_TEST_ICON_DIR=' + meson.current_source_dir() / 'resources'])

if libsoup.found()
  imgur_test = executable('imgur-test', 'mesh-imgur-upload-test.c', dependencies: launcher_support_dep)
  test('imgur', imgur_test)
endif

settings_test = executable('settings-test', 'mesh-ini-file-test.c', dependencies: launcher_support_dep)
test('settings', settings_test)

network_test_args = libsoup.found() ? ['-DMESH_TEST_HTTP'] : []
network_test = executable('network-test', 'mesh-download-test.c',
  c_args: network_test_args, dependencies: launcher_support_dep)
test('network', network_test)

if desktop_menu_supported
  desktop_test = executable('desktop-integration-test', 'mesh-desktop-integration-test.c', dependencies: launcher_support_dep)
  test('desktop-integration', desktop_test)
endif

mojang_test = executable('mojang-package-test', 'mesh-mojang-package-manifest-test.c', dependencies: launcher_support_dep)
test('mojang-package', mojang_test, env: ['MESH_MOJANG_TEST_DATA=' + meson.current_source_dir() / 'testdata' / 'mojang'])

pathmatcher_test = executable('pathmatcher-test', 'mesh-i-path-matcher-test.c', dependencies: launcher_support_dep)
test('pathmatcher', pathmatcher_test)

notifications_test = executable('notifications-test', 'mesh-notification-checker-test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('notifications', notifications_test)

theme_archive_test = executable('theme-archive-test', 'mesh-theme-archive-test.c', dependencies: launcher_support_dep)
test('theme-archive', theme_archive_test)
theme_writer_test = executable('theme-writer-test', 'mesh-theme-writer-test.c', dependencies: launcher_support_dep)
test('theme-writer', theme_writer_test)

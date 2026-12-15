gzip_test = executable('gzip-test', 'mesh-gzip-test.c', dependencies: launcher_support_dep)
test('gzip', gzip_test)

zip_test = executable('zip-test', 'mesh-zip-test.c', dependencies: launcher_support_dep)
test('zip', zip_test)

json_test = executable('json-test', 'mesh-json-test.c', dependencies: launcher_support_dep)
test('json', json_test)

filesystem_test = executable('filesystem-test', 'mesh-file-system-test.c', dependencies: launcher_support_dep)
test('filesystem', filesystem_test, env: ['MESHMC_TEST_DATA=' + meson.current_source_dir() / 'fixtures'])

version_test = executable('version-test', 'mesh-version-compare-test.c', dependencies: launcher_support_dep)
test('version', version_test)

java_version_test = executable('java-version-test', 'mesh-java-version-test.c', dependencies: launcher_support_dep)
test('java-version', java_version_test)

pack_contents_test = executable('pack-contents-test', 'mesh-pack-contents-test.c', dependencies: launcher_support_dep)
test('pack-contents', pack_contents_test)

pack_update_test = executable('pack-update-test', 'mesh-pack-update-test.c', dependencies: launcher_support_dep)
test('pack-update', pack_update_test)

colors_test = executable('colors-test', 'mesh-colors-test.c', dependencies: launcher_support_dep)
test('colors', colors_test)

icon_list_test = executable('icon-list-test', 'mesh-icon-list-test.c', dependencies: launcher_support_dep)
test('icon-list', icon_list_test)

launch_test = executable('launch-test', 'mesh-launch-task-test.c', dependencies: launcher_support_dep)
test('launch', launch_test, env: java_test_env, depends: java_targets)

launch_method_test = executable('launch-method-test', 'mesh-launch-method-test.c', dependencies: launcher_support_dep)
test('launch-method', launch_method_test)

launcher_part_test = executable('launcher-part-test', 'mesh-launcher-part-test.c', dependencies: launcher_support_dep)
launcher_part_game = jar('LaunchTestGame', 'fixtures/LaunchTestGame.java', java_args: java_args)
test('launcher-part', launcher_part_test, env: java_test_env, args: [launcher_part_game], depends: java_targets)

translation_fixture = custom_target('i18n-test-catalog',
  input: 'fixtures/i18n-tr.po',
  output: 'i18n-tr.mo',
  command: [msgfmt, '-o', '@OUTPUT@', '@INPUT@'],
)
translations_test = executable('translations-test', 'mesh-i18n-test.c', dependencies: launcher_support_dep)
test('translations', translations_test,
  suite: 'translations',
  args: [translation_fixture],
  env: ['LC_ALL=en_US.UTF-8', 'LANGUAGE=tr'],
)

meta_test = executable('meta-test', 'mesh-index-test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('meta', meta_test)

meta_update_test = executable('meta-update-test', 'mesh-update-step-test.c', dependencies: launcher_support_dep)
test('meta-update', meta_update_test)

minecraft_test_env = java_test_env
minecraft_test_env.set('MESHMC_MINECRAFT_TEST_DATA', meson.current_source_dir() / 'fixtures' / 'minecraft')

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

account_task_test = executable('account-task-test', 'mesh-account-task-test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('account-task', account_task_test)

mod_folder_test = executable('minecraft-mod-folder-test', 'mesh-mod-folder-model-test.c',
  c_args: libsoup.found() ? ['-DMESH_TEST_HTTP'] : [], dependencies: launcher_support_dep)
test('minecraft-mod-folder', mod_folder_test)

skins_test = executable('skins-test', 'mesh-skin-types-test.c', dependencies: launcher_support_dep)
test('skins', skins_test)

instance_ui_deps = [launcher_support_dep]
if host_machine.system() == 'darwin'
  instance_ui_deps += cc.find_library('objc')
endif
instance_ui_test = executable('instance-ui-test', 'mesh-instance-ui-test.c',
  link_with: launcher_runtime, c_args: http_defines, dependencies: instance_ui_deps)
# The context-menu tests take X11 input grabs on the shared display.
# The executable runs all UI scenarios serially, including local HTTP polling.
test('instance-ui', instance_ui_test, suite: 'display', is_parallel: false, timeout: 60,
  env: java_test_env, depends: java_targets)

settings_ui_test = executable('settings-ui-test', 'mesh-settings-ui-test.c', dependencies: launcher_support_dep)
test('settings-ui', settings_ui_test, suite: 'display')

instance_list_test = executable('instance-list-test', 'mesh-instance-list-test.c', dependencies: launcher_support_dep)
test('instance-list', instance_list_test)

launch_input_test = executable('launch-input-test', 'mesh-launch-input-test.c', dependencies: launcher_support_dep)
test('launch-input', launch_input_test, env: ['MESH_TEST_LAUNCHER=' + launcher.full_path()], depends: launcher)

log_model_test = executable('log-model-test', 'mesh-log-model-test.c', dependencies: launcher_support_dep)
test('log-model', log_model_test)

console_ui_test = executable('console-ui-test', 'mesh-console-ui-test.c', dependencies: launcher_support_dep)
test('console-ui', console_ui_test, suite: 'display')

if libsoup.found()
  imgur_test = executable('imgur-test', 'mesh-imgur-upload-test.c', dependencies: launcher_support_dep)
  test('imgur', imgur_test)
  java_download_test = executable('java-download-test', 'mesh-java-download-test.c', dependencies: launcher_support_dep)
  test('java-download', java_download_test)
  dependency_resolver_test = executable('dependency-resolver-test', 'mesh-dependency-resolver-test.c', dependencies: launcher_support_dep)
  test('dependency-resolver', dependency_resolver_test)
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
test('mojang-package', mojang_test, env: ['MESH_MOJANG_TEST_DATA=' + meson.current_source_dir() / 'fixtures' / 'mojang'])

pathmatcher_test = executable('pathmatcher-test', 'mesh-i-path-matcher-test.c', dependencies: launcher_support_dep)
test('pathmatcher', pathmatcher_test)

ftba_model_test = executable('ftba-model-test', 'mesh-ftba-model-test.c', dependencies: launcher_support_dep)
test('ftba-model', ftba_model_test)

mod_parse_test = executable('mod-parse-test', 'mesh-local-mod-parse-test.c', dependencies: launcher_support_dep)
test('mod-parse', mod_parse_test)

atl_test = executable('atl-test', 'mesh-atl-test.c', dependencies: launcher_support_dep)
test('atl', atl_test)

content_workflow_test = executable('content-workflow-test', 'mesh-content-workflow-test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('content-workflow', content_workflow_test)

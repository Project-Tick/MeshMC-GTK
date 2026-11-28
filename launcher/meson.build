cc = meson.get_compiler('c')
math = cc.find_library('m', required: false)
gtk4 = dependency('gtk4')
glib = dependency('glib-2.0')
gio = dependency('gio-2.0')
libarchive = dependency('libarchive')
json_glib = dependency('json-glib-1.0', version: '>=1.10')
libsoup = dependency('libsoup-3.0', version: '>=3.4', required: false)
launcher_dependencies = [glib, gio, gtk4, json_glib, libarchive, math]
http_sources = []
if libsoup.found()
  launcher_dependencies += [libsoup]
  http_sources = files('net/Download.c', 'net/JsonPost.c', 'net/PasteUpload.c')
endif
summary('HTTP transport (libsoup 3)', libsoup.found(), bool_yn: true)

desktop_menu_supported = host_machine.system() not in ['windows', 'darwin']
desktop_integration = desktop_menu_supported ? 'DesktopIntegration_linux.c' : 'DesktopIntegration_other.c'

launcher_support = static_library(
  'meshmc-launcher-support',
  'ApplicationMessage.c',
  'BaseInstaller.c',
  'BaseInstance.c',
  'BaseVersionList.c',
  'Colors.c',
  'Commandline.c',
  desktop_integration,
  'DesktopServices.c',
  'FileIgnoreProxy.c',
  'FileSystem.c',
  'Filter.c',
  'GZip.c',
  'InstanceCopyTask.c',
  'InstanceCreationTask.c',
  'InstanceList.c',
  'InstanceShortcuts.c',
  'InstanceTask.c',
  'JavaCommon.c',
  'Json.c',
  'KonamiCode.c',
  'LoggedProcess.c',
  'MMCStrings.c',
  'MMCTime.c',
  'MMCZip.c',
  'MessageLevel.c',
  'RecursiveFileSystemWatcher.c',
  'Version.c',
  'VersionProxyModel.c',
  'archive/ExportToZipTask.c',
  'java/JavaChecker.c',
  'java/JavaVersion.c',
  'modplatform/PackContents.c',
  'net/FileSink.c',
  'net/HttpMetaCache.c',
  'net/MetaCacheSink.c',
  'net/Mirrors.c',
  'net/NetJob.c',
  'settings/INIFile.c',
  'settings/INISettingsObject.c',
  'settings/OverrideSetting.c',
  'settings/PassthroughSetting.c',
  'settings/Setting.c',
  'settings/SettingsObject.c',
  'ui/widgets/ThemePreview.c',
  http_sources,
  dependencies: launcher_dependencies,
)

launcher_support_dep = declare_dependency(
  link_with: launcher_support,
  include_directories: include_directories('.'),
  dependencies: launcher_dependencies,
)

gzip_test = executable('gzip-test', 'GZip_test.c', dependencies: launcher_support_dep)
test('gzip', gzip_test)

zip_test = executable('zip-test', 'MMCZip_test.c', dependencies: launcher_support_dep)
test('zip', zip_test)

json_test = executable('json-test', 'Json_test.c', dependencies: launcher_support_dep)
test('json', json_test)

filesystem_test = executable('filesystem-test', 'FileSystem_test.c', dependencies: launcher_support_dep)
test('filesystem', filesystem_test, env: ['MESHMC_TEST_DATA=' + meson.current_source_dir() / 'testdata'])

version_test = executable('version-test', 'Version_test.c', dependencies: launcher_support_dep)
test('version', version_test)

java_version_test = executable('java-version-test', 'java/JavaVersion_test.c', dependencies: launcher_support_dep)
test('java-version', java_version_test)

pack_contents_test = executable('pack-contents-test', 'modplatform/PackContents_test.c', dependencies: launcher_support_dep)
test('pack-contents', pack_contents_test)

colors_test = executable('colors-test', 'Colors_test.c', dependencies: launcher_support_dep)
test('colors', colors_test)

settings_test = executable('settings-test', 'settings/INIFile_test.c', dependencies: launcher_support_dep)
test('settings', settings_test)

network_test_args = libsoup.found() ? ['-DMESH_TEST_HTTP'] : []
network_test = executable('network-test', 'net/Download_test.c',
  c_args: network_test_args, dependencies: launcher_support_dep)
test('network', network_test)

if desktop_menu_supported
  desktop_test = executable('desktop-integration-test', 'DesktopIntegration_test.c', dependencies: launcher_support_dep)
  test('desktop-integration', desktop_test)
endif

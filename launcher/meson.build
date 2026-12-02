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
  http_sources = files('ui/dialogs/AccountsDialog.c', 'ui/dialogs/JavaDownloadDialog.c', 'ui/dialogs/NewsViewerDialog.c', 'net/Download.c', 'net/JsonPost.c', 'net/PasteUpload.c', 'java/download/JavaDownloadTask.c',
    'modplatform/ContentDownloadTask.c',
    'minecraft/auth/AccountTask.c',
    'minecraft/auth/AuthRequest.c',
    'minecraft/auth/AuthStep.c',
    'minecraft/auth/flows/AuthFlow.c',
    'minecraft/auth/flows/MSA.c',
    'minecraft/auth/steps/EntitlementsStep.c',
    'minecraft/auth/steps/GetSkinStep.c',
    'minecraft/auth/steps/LauncherLoginStep.c',
    'minecraft/auth/steps/MSAStep.c',
    'minecraft/auth/steps/MinecraftProfileCreateStep.c',
    'minecraft/auth/steps/MinecraftProfileStep.c',
    'minecraft/auth/steps/SetCapeStep.c',
    'minecraft/auth/steps/SetSkinStep.c',
    'minecraft/auth/steps/XboxAuthorizationStep.c',
    'minecraft/auth/steps/XboxProfileStep.c',
    'minecraft/auth/steps/XboxUserStep.c',
    'minecraft/update/AssetUpdateTask.c', 'minecraft/update/LibrariesTask.c', 'minecraft/update/FMLLibrariesTask.c', 'news/NewsChecker.c', 'screenshots/ImgurUpload.c', 'screenshots/ImgurAlbumCreation.c')
endif
summary('HTTP transport (libsoup 3)', libsoup.found(), bool_yn: true)

desktop_menu_supported = host_machine.system() not in ['windows', 'darwin']
desktop_integration = desktop_menu_supported ? 'DesktopIntegration_linux.c' : 'DesktopIntegration_other.c'
gnome = import('gnome')
instance_icons = gnome.compile_resources('mesh-instance-icons', 'icons/InstanceIcons.gresource.xml',
  source_dir: meson.project_source_root(),
  c_name: 'mesh_instance_icons',
  extra_args: ['--manual-register'],
)
instance_icon_data = static_library('meshmc-instance-icons', instance_icons,
  dependencies: gio,
  override_options: ['warning_level=2'],
)
skin_assets = gnome.compile_resources('mesh-skin-assets', 'skins/SkinAssets.gresource.xml',
  source_dir: meson.current_source_dir(), c_name: 'mesh_skin_assets', extra_args: ['--manual-register'])
skin_asset_data = static_library('meshmc-skin-assets', skin_assets, dependencies: gio,
  override_options: ['warning_level=2'])

about_assets = gnome.compile_resources('mesh-about-assets', 'ui/dialogs/AboutAssets.gresource.xml',
  source_dir: meson.project_source_root(), c_name: 'mesh_about_assets', extra_args: ['--manual-register'])
locale_install_dir = get_option('datadir') / 'meshmc' / 'locale'
install_subdir('locale', install_dir: locale_install_dir, strip_directory: true, exclude_files: ['template.pot'])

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
  'InstanceImportTask.c',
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
  'icons/CappedIconEngine.c',
  'icons/FittedIconEngine.c',
  'icons/IconList.c',
  'icons/IconUtils.c',
  'icons/MMCIcon.c',
  'java/JavaChecker.c',
  'java/JavaCheckerJob.c',
  'java/JavaInstall.c',
  'java/JavaInstallList.c',
  'java/JavaUtils.c',
  'java/JavaVersion.c',
  'launch/LaunchStep.c',
  'launch/LaunchTask.c',
  'launch/LogModel.c',
  'launch/steps/CheckJava.c',
  'launch/steps/LookupServerAddress.c',
  'launch/steps/PostLaunchCommand.c',
  'launch/steps/PreLaunchCommand.c',
  'launch/steps/TextPrint.c',
  'launch/steps/Update.c',
  'minecraft/auth/AccountData.c',
  'minecraft/auth/AccountList.c',
  'minecraft/auth/AuthSession.c',
  'minecraft/auth/MinecraftAccount.c',
  'minecraft/auth/Parsers.c',
  'minecraft/launch/ClaimAccount.c',
  'minecraft/launch/CreateGameFolders.c',
  'minecraft/launch/DirectJavaLaunch.c',
  'minecraft/launch/ExtractNatives.c',
  'minecraft/launch/LauncherPartLaunch.c',
  'minecraft/launch/ModMinecraftJar.c',
  'minecraft/launch/PrintInstanceInfo.c',
  'minecraft/launch/QuickPlayTarget.c',
  'minecraft/launch/ReconstructAssets.c',
  'minecraft/launch/ScanModFolders.c',
  'minecraft/launch/VerifyJavaInstall.c',
  'minecraft/update/FoldersTask.c',
  'tasks/SequentialTask.c',
  'tasks/Task.c',
  'translations/POTranslator.c',
  'translations/TranslationsModel.c',
  'java/download/JavaRuntime.c',
  'meta/BaseEntity.c',
  'meta/Index.c',
  'meta/JsonFormat.c',
  'meta/UpdateStep.c',
  'meta/Version.c',
  'meta/VersionList.c',
  'minecraft/AssetsUtils.c',
  'minecraft/Component.c',
  'minecraft/ComponentUpdateTask.c',
  'minecraft/GradleSpecifier.c',
  'minecraft/Library.c',
  'minecraft/LaunchProfile.c',
  'minecraft/MinecraftInstance.c',
  'minecraft/Nbt.c',
  'minecraft/MinecraftLoadAndCheck.c',
  'minecraft/MinecraftUpdate.c',
  'minecraft/MojangDownloadInfo.c',
  'minecraft/MojangVersionFormat.c',
  'minecraft/OneSixVersionFormat.c',
  'minecraft/OpSys.c',
  'minecraft/PackProfile.c',
  'minecraft/ParseUtils.c',
  'minecraft/ProfileUtils.c',
  'minecraft/Rule.c',
  'minecraft/VersionFile.c',
  'minecraft/VersionFilterData.c',
  'minecraft/World.c',
  'minecraft/WorldList.c',
  'minecraft/legacy/LegacyInstance.c',
  'minecraft/legacy/LegacyModList.c',
  'minecraft/legacy/LegacyUpgradeTask.c',
  'minecraft/gameoptions/GameOptions.c',
  'minecraft/mod/DataPackFolderModel.c',
  'minecraft/mod/LocalModParseTask.c',
  'minecraft/mod/Mod.c',
  'minecraft/mod/ModFolderLoadTask.c',
  'minecraft/mod/ModFolderModel.c',
  'minecraft/mod/ModMetadataIndex.c',
  'minecraft/mod/PackLayout.c',
  'minecraft/mod/PackwizSidecar.c',
  'minecraft/mod/ResourcePackFolderModel.c',
  'minecraft/mod/TexturePackFolderModel.c',
  'modplatform/ContentListExport.c',
  'modplatform/ManagedPackVersions.c',
  'modplatform/atlauncher/ATLPackIndex.c',
  'modplatform/atlauncher/ATLPackInstallTask.c',
  'modplatform/atlauncher/ATLPackManifest.c',
  'modplatform/flame/FileResolvingTask.c',
  'modplatform/flame/FlameFingerprint.c',
  'modplatform/flame/FlamePackExportTask.c',
  'modplatform/flame/FlamePackIndex.c',
  'modplatform/flame/PackManifest.c',
  'modplatform/legacy_ftb/PackFetchTask.c',
  'modplatform/legacy_ftb/PackInstallTask.c',
  'modplatform/legacy_ftb/PrivatePackManager.c',
  'modplatform/modrinth/ModrinthInstanceExportTask.c',
  'modplatform/modrinth/ModrinthPackExportTask.c',
  'modplatform/technic/SingleZipPackInstallTask.c',
  'modplatform/technic/SolderPackInstallTask.c',
  'modplatform/technic/SolderPackManifest.c',
  'modplatform/technic/TechnicPackProcessor.c',
  'modplatform/ContentProviderModel.c',
  'modplatform/DependencyResolver.c',
  'modplatform/ModUpdateCheckTask.c',
  'modplatform/flame/FlameContentModel.c',
  'modplatform/modrinth/ModrinthContentModel.c',
  'modplatform/modrinth/ModrinthPackManifest.c',
  'modplatform/ModInstallConflictAnalyzer.c',
  'modplatform/PackContents.c',
  'modplatform/VersionPicker.c',
  'modplatform/flame/FlameApi.c',
  'modplatform/modrinth/ModrinthApi.c',
  'modplatform/modrinth/ModrinthHashLookupRequest.c',
  'mojang/PackageManifest.c',
  'notifications/NotificationChecker.c',
  'pathmatcher/IPathMatcher.c',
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
  'news/NewsEntry.c',
  'screenshots/Screenshot.c',
  'skins/CapeCache.c',
  'skins/CapesModel.c',
  'skins/SkinsModel.c',
  'skins/SkinRenderer.c',
  'skins/SkinWidget.c',
  'skins/SkinTypes.c',
  'skins/SkinUtils.c',
  'skins/TextureMappings.c',
  'tools/BaseExternalTool.c',
  'tools/BaseProfiler.c',
  'tools/JProfiler.c',
  'tools/JVisualVM.c',
  'tools/MCEditTool.c',
  'ui/GuiUtil.c',
  'ui/dialogs/AboutDialog.c',
  'ui/dialogs/AccentColorDialog.c',
  'ui/dialogs/BlockedModsDialog.c',
  'ui/dialogs/CopyInstanceDialog.c',
  'ui/dialogs/CreateShortcutDialog.c',
  'ui/dialogs/CustomMessageBox.c',
  'ui/dialogs/DownloadContentDialog.c',
  'ui/dialogs/DownloadSummaryDialog.c',
  'ui/dialogs/ExportInstanceDialog.c',
  'ui/dialogs/ExportListDialog.c',
  'ui/dialogs/ExportPackDialog.c',
  'ui/dialogs/IconPickerDialog.c',
  'ui/dialogs/IconPickerModel.c',
  'ui/dialogs/ModUpdateDialog.c',
  'ui/dialogs/ModrinthExportDialog.c',
  'ui/dialogs/NewComponentDialog.c',
  'ui/dialogs/NewInstanceDialog.c',
  'ui/dialogs/NotificationDialog.c',
  'ui/dialogs/OfflineNameDialog.c',
  'ui/dialogs/ProfileSelectDialog.c',
  'ui/dialogs/ProgressDialog.c',
  'ui/dialogs/ThemeEditorDialog.c',
  'ui/dialogs/UntrustedModsDialog.c',
  'ui/dialogs/VersionSelectDialog.c',
  'ui/instanceview/InstanceDelegate.c',
  'ui/instanceview/InstanceProxyModel.c',
  'ui/instanceview/InstanceView.c',
  'ui/instanceview/VisualGroup.c',
  'ui/pagedialog/PageDialog.c',
  'ui/MainWindow.c',
  'ui/InstanceWindow.c',
  'ui/MacMenuBar.c',
  'ui/setupwizard/SetupWizard.c',
  'ui/setupwizard/LanguageWizardPage.c',
  'ui/setupwizard/ThemeWizardPage.c',
  'ui/setupwizard/JavaWizardPage.c',
  'ui/pages/global/AppearancePage.c',
  'ui/pages/global/CustomCommandsPage.c',
  'ui/pages/global/ExternalToolsPage.c',
  'ui/pages/global/JavaPage.c',
  'ui/pages/global/LanguagePage.c',
  'ui/pages/global/LauncherPage.c',
  'ui/pages/global/MinecraftPage.c',
  'ui/pages/global/PasteEEPage.c',
  'ui/pages/global/ProxyPage.c',
  'ui/pages/instance/DataPackPage.c',
  'ui/pages/instance/GameOptionsPage.c',
  'ui/pages/instance/InstanceSettingsPage.c',
  'ui/pages/instance/LegacyUpgradePage.c',
  'ui/pages/instance/LogPage.c',
  'ui/pages/instance/ManagedPackPage.c',
  'ui/pages/instance/ModFolderPage.c',
  'ui/pages/instance/NotesPage.c',
  'ui/pages/instance/OtherLogsPage.c',
  'ui/pages/instance/ScreenshotsPage.c',
  'ui/pages/instance/ServersPage.c',
  'ui/pages/instance/VersionPage.c',
  'ui/pages/instance/WorldListPage.c',
  'ui/pages/modplatform/ContentProviderPage.c',
  'ui/pages/modplatform/ImportPage.c',
  'ui/pages/modplatform/PackBrowserPage.c',
  'ui/pages/modplatform/VanillaPage.c',
  'ui/pages/modplatform/atlauncher/AtlFilterModel.c',
  'ui/pages/modplatform/atlauncher/AtlListModel.c',
  'ui/pages/modplatform/atlauncher/AtlOptionalModDialog.c',
  'ui/pages/modplatform/atlauncher/AtlPage.c',
  'ui/pages/modplatform/flame/FlamePage.c',
  'ui/pages/modplatform/import_ftb/FTBAPage.c',
  'ui/pages/modplatform/import_ftb/Model.c',
  'ui/pages/modplatform/import_ftb/PackInstallTask.c',
  'ui/pages/modplatform/legacy_ftb/ListModel.c',
  'ui/pages/modplatform/legacy_ftb/Page.c',
  'ui/pages/modplatform/modrinth/ModrinthPage.c',
  'ui/pages/modplatform/technic/TechnicModel.c',
  'ui/pages/modplatform/technic/TechnicPage.c',
  'ui/themes/CustomTheme.c',
  'ui/themes/IconThemeList.c',
  'ui/themes/QtStylesheet.c',
  'ui/themes/ReuseInfo.c',
  'ui/themes/ThemeArchive.c',
  'ui/themes/ThemeList.c',
  'ui/themes/ThemeManager.c',
  'ui/themes/ThemeWriter.c',
  'ui/widgets/CheckComboBox.c',
  'ui/widgets/ColorEdit.c',
  'ui/widgets/ConsolePreview.c',
  'ui/widgets/ContentFilterWidget.c',
  'ui/widgets/CustomCommands.c',
  'ui/widgets/DetailRowDelegate.c',
  'ui/widgets/ErrorFrame.c',
  'ui/widgets/IconThemeSelectionWidget.c',
  'ui/widgets/JavaSettingsWidget.c',
  'ui/widgets/LanguageSelectionWidget.c',
  'ui/widgets/LogView.c',
  'ui/widgets/MCModInfoFrame.c',
  'ui/widgets/PageContainer.c',
  'ui/widgets/ProgressWidget.c',
  'ui/widgets/ProjectDescriptionPage.c',
  'ui/widgets/ProjectItemDelegate.c',
  'ui/widgets/TaskStepProgressBar.c',
  'ui/widgets/ThemePreview.c',
  'ui/widgets/ThemeSampleWidget.c',
  'ui/widgets/ThemeSelectionWidget.c',
  'ui/widgets/VersionListView.c',
  'ui/widgets/VersionSelectWidget.c',
  'ui/widgets/WideBar.c',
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

launcher = executable('meshmc', 'main.c', 'Application.c', 'LaunchController.c',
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

icon_list_test = executable('icon-list-test', 'icons/IconList_test.c', dependencies: launcher_support_dep)
test('icon-list', icon_list_test)

launch_test = executable('launch-test', 'launch/LaunchTask_test.c', dependencies: launcher_support_dep)
test('launch', launch_test, env: java_test_env, depends: java_targets)

translations_test = executable('translations-test', 'translations/TranslationsModel_test.c', dependencies: launcher_support_dep)
test('translations', translations_test, env: ['MESH_TEST_LOCALE_DIR=' + meson.current_source_dir() / 'locale'])

news_test = executable('news-test', 'news/NewsEntry_test.c', dependencies: launcher_support_dep)
test('news', news_test)

meta_test = executable('meta-test', 'meta/Index_test.c', c_args: http_defines, dependencies: launcher_support_dep)
test('meta', meta_test)

meta_update_test = executable('meta-update-test', 'meta/UpdateStep_test.c', dependencies: launcher_support_dep)
test('meta-update', meta_update_test)

minecraft_test_env = java_test_env
minecraft_test_env.set('MESHMC_MINECRAFT_TEST_DATA', meson.current_source_dir() / 'minecraft' / 'testdata')
foreach minecraft_test : ['GradleSpecifier', 'Library', 'MinecraftInstance', 'MojangVersionFormat', 'ParseUtils', 'World']
  name = 'minecraft-' + minecraft_test
  target = executable(name, 'minecraft/' + minecraft_test + '_test.c',
    c_args: http_defines, dependencies: launcher_support_dep)
  test(name, target, env: minecraft_test_env, depends: java_targets)
endforeach

account_list_test = executable('minecraft-account-list-test', 'minecraft/auth/AccountList_test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('minecraft-account-list', account_list_test)

mod_folder_test = executable('minecraft-mod-folder-test', 'minecraft/mod/ModFolderModel_test.c',
  c_args: libsoup.found() ? ['-DMESH_TEST_HTTP'] : [], dependencies: launcher_support_dep)
test('minecraft-mod-folder', mod_folder_test)

skins_test = executable('skins-test', 'skins/SkinTypes_test.c', dependencies: launcher_support_dep)
test('skins', skins_test)

instance_ui_test = executable('instance-ui-test', 'ui/InstanceUi_test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('instance-ui', instance_ui_test, env: ['MESH_TEST_ICON_DIR=' + meson.current_source_dir() / 'resources'])

if libsoup.found()
  imgur_test = executable('imgur-test', 'screenshots/ImgurUpload_test.c', dependencies: launcher_support_dep)
  test('imgur', imgur_test)
endif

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

mojang_test = executable('mojang-package-test', 'mojang/PackageManifest_test.c', dependencies: launcher_support_dep)
test('mojang-package', mojang_test, env: ['MESH_MOJANG_TEST_DATA=' + meson.current_source_dir() / 'mojang' / 'testdata'])

pathmatcher_test = executable('pathmatcher-test', 'pathmatcher/IPathMatcher_test.c', dependencies: launcher_support_dep)
test('pathmatcher', pathmatcher_test)

notifications_test = executable('notifications-test', 'notifications/NotificationChecker_test.c',
  c_args: http_defines, dependencies: launcher_support_dep)
test('notifications', notifications_test)

theme_archive_test = executable('theme-archive-test', 'ui/themes/ThemeArchive_test.c', dependencies: launcher_support_dep)
test('theme-archive', theme_archive_test)
theme_writer_test = executable('theme-writer-test', 'ui/themes/ThemeWriter_test.c', dependencies: launcher_support_dep)
test('theme-writer', theme_writer_test)

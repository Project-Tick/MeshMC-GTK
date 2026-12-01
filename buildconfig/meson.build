cfg = configuration_data()
cfg.set_quoted('PASTE_EE_KEY', 'ay2miY3lWxUHEEzYucj5e4YShIuo1aaY43MfwsUAe')
cfg.set_quoted('MSA_CLIENT_ID', '3035382c-8f73-493a-b579-d182905c2864')
cfg.set_quoted('IMGUR_CLIENT_ID', '5b97b0713fba4a3')
cfg.set_quoted('CURSEFORGE_API_KEY', get_option('curseforge_api_key'))
cfg.set_quoted('NEWS_URL', get_option('news_url'))
cfg.set_quoted('NEWS_RSS_URL', get_option('news_rss_url'))
cfg.set_quoted('TRANSLATIONS_BASE_URL', 'https://i18n.projecttick.org/')
cfg.set_quoted('BUG_TRACKER_URL', 'https://github.com/Project-Tick/MeshMC/issues')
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

build_config_source = configure_file(input: 'BuildConfig.c.in', output: 'BuildConfig.c', configuration: cfg)
build_config_headers = include_directories('.')
build_config_glib = dependency('glib-2.0')
build_config_lib = static_library('meshmc-buildconfig', build_config_source, dependencies: build_config_glib)
build_config_dep = declare_dependency(link_with: build_config_lib, include_directories: build_config_headers)

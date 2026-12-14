project('meshmc', 'c', version: '13.1', meson_version: '>=1.1', default_options: ['c_std=c11', 'warning_level=3'])

if host_machine.system() == 'windows'
  error('MeshMC GTK does not support Windows. Please use Qt variant of MeshMC. https://github.com/Project-Tick/MeshMC')
endif

app_id = 'org.gnome.gitlab.msduman.MeshMC'
gnome = import('gnome')
i18n = import('i18n')
msgfmt = find_program('msgfmt', native: true)

datadir = get_option('datadir')
resource_dir = datadir / meson.project_name()
java_install_dir = resource_dir / 'jars'
resource_source_dir = meson.project_source_root() / 'data' / 'resources'
po_source_dir = meson.project_source_root() / 'po'
po_build_dir = meson.project_build_root() / 'po'
desktop_menu_supported = host_machine.system() != 'darwin'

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

tomlc99_dep = subproject('tomlc99').get_variable('tomlc99_dep')
hoedown_dep = subproject('hoedown').get_variable('hoedown_dep')

subdir('po')
subdir('data')
subdir('doc')
subdir('help')
subdir('src')
subdir('tests')
subdir('build-aux')

if desktop_menu_supported
  gnome.post_install(gtk_update_icon_cache: true, update_desktop_database: true)
endif

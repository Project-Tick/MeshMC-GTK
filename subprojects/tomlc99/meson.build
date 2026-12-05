project('tomlc99', 'c', meson_version: '>=1.1')

tomlc99_headers = include_directories('include')
tomlc99_glib = dependency('glib-2.0')
tomlc99 = static_library('tomlc99', 'src/toml.c',
  include_directories: tomlc99_headers, dependencies: tomlc99_glib)
tomlc99_dep = declare_dependency(link_with: tomlc99,
  include_directories: tomlc99_headers, dependencies: tomlc99_glib)

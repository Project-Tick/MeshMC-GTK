project('hoedown', 'c', meson_version: '>=1.1')

hoedown_cc = meson.get_compiler('c')
hoedown_glib = dependency('glib-2.0')
hoedown_headers = include_directories('include')
hoedown = static_library('hoedown',
  'src/autolink.c', 'src/buffer.c', 'src/document.c', 'src/escape.c',
  'src/html.c', 'src/html_blocks.c', 'src/html_smartypants.c', 'src/stack.c', 'src/version.c',
  include_directories: hoedown_headers,
  dependencies: hoedown_glib,
  c_args: hoedown_cc.get_argument_syntax() == 'msvc' ? ['/FIglib.h'] : ['-include', 'glib.h'],
)
hoedown_dep = declare_dependency(link_with: hoedown, include_directories: hoedown_headers)

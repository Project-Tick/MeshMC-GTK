sphinx = find_program(get_option('sphinx'), required: get_option('docs'))
if get_option('docs')
  custom_target('meshmc-docs',
    output: 'site',
    command: [sphinx, '-b', 'html', '-d', meson.current_build_dir() / 'doctrees-html',
              meson.current_source_dir(), meson.current_build_dir() / 'site'],
    build_by_default: true,
    install: true,
    install_dir: get_option('datadir') / 'doc' / meson.project_name(),
  )
  custom_target('meshmc.1',
    output: 'meshmc.1',
    command: [sphinx, '-b', 'man', '-d', meson.current_build_dir() / 'doctrees-man',
              meson.current_source_dir(), meson.current_build_dir()],
    build_by_default: true,
    install: true,
    install_dir: get_option('mandir') / 'man1',
  )
endif
summary('Documentation (Sphinx)', get_option('docs'), bool_yn: true)
summary('Sphinx program', sphinx.found() ? sphinx.full_path() : 'not found')

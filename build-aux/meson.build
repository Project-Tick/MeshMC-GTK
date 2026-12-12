if not meson.is_cross_build() and host_machine.system() == 'darwin'
  python = import('python').find_installation()
  run_target('package-macos',
    command: [python, files('packaging/build_package.py'), meson.project_version()],
    depends: [launcher] + java_targets + gettext_targets[0],
  )
endif

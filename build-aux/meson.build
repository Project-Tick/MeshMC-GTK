if not meson.is_cross_build() and host_machine.system() in ['darwin', 'windows']
  python = import('python').find_installation()
  platform = host_machine.system() == 'darwin' ? 'macos' : 'windows'
  run_target('package-' + platform,
    command: [python, files('packaging/build_package.py'), platform, meson.project_version()],
    depends: [launcher] + java_targets + gettext_targets[0],
  )
endif

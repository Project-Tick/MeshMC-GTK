project('meshmc', 'c', default_options: ['c_std=c11', 'warning_level=3'])

javac = find_program('javac', native: true, required: false)
jar_tool = find_program('jar', native: true, required: false)
java_install_dir = get_option('datadir') / 'meshmc' / 'jars'
if javac.found() and jar_tool.found()
  javac_version = run_command(javac, '-version', check: true)
  java_version = (javac_version.stdout() + javac_version.stderr()).strip().split()[-1]
  java_check_args = java_version.version_compare('>=20') ? ['--release', '8'] : ['-source', '7', '-target', '7']
  java_class = custom_target('java-check-class',
    input: 'libraries/javacheck/JavaCheck.java',
    output: 'JavaCheck.class',
    command: [javac, java_check_args, '-Xlint:-options', '-d', meson.current_build_dir(), '@INPUT@'],
  )
  custom_target('java-check-jar',
    input: java_class,
    output: 'JavaCheck.jar',
    command: [jar_tool, 'cfe', '@OUTPUT@', 'JavaCheck', '-C', meson.current_build_dir(), 'JavaCheck.class'],
    install: true,
    install_dir: java_install_dir,
  )
endif

subdir('launcher')

project('meshmc', 'c', version: '12.0.0', meson_version: '>=1.1', default_options: ['c_std=c11', 'warning_level=3'])

java_install_dir = get_option('datadir') / 'meshmc' / 'jars'
java_targets = []
java_test_env = environment()
if add_languages('java', native: false, required: true)
  javac = meson.get_compiler('java')
  java_args = javac.version().version_compare('>=20') ? ['--release', '8'] : ['-source', '7', '-target', '7']
  java_args += ['-Xlint:-options']
  subdir('libraries/javacheck')
  subdir('libraries/launcher')
  java_targets = [java_check_jar, java_launcher_jar]
  java_test_env.set('MESH_JAVA_CHECK_JAR', java_check_jar.full_path())
  java_test_env.set('MESH_JAVA_LAUNCH_JAR', java_launcher_jar.full_path())
  java_test_env.set('MESH_TEST_JAVA_JAR', java_check_jar.full_path())
endif

subdir('buildconfig')
subdir('libraries/tomlc99')
subdir('libraries/hoedown')
subdir('launcher')

if not meson.is_cross_build() and host_machine.system() in ['darwin', 'windows']
  python = import('python').find_installation()
  platform = host_machine.system() == 'darwin' ? 'macos' : 'windows'
  run_target('package-' + platform,
    command: [python, files('tools/packaging/build_package.py'), platform, meson.project_version()],
    depends: [launcher] + java_targets,
  )
endif

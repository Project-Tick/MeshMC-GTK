add_languages('java', native: false, required: true)
javac = meson.get_compiler('java')
java_args = javac.version().version_compare('>=20') ? ['--release', '8'] : ['-source', '7', '-target', '7']
java_args += ['-Xlint:-options']

subdir('javacheck')
subdir('launcher')

java_targets = [java_check_jar, java_launcher_jar]
# Meson rewrites JAR manifests during installation. Normalize the installed files.
meson.add_install_script(import('python').find_installation(), files('normalize-jar.py'),
  get_option('prefix') / java_install_dir, 'JavaCheck.jar', 'MeshLaunch.jar',
  install_tag: 'runtime',
)
java_test_env = environment({
  'MESH_JAVA_CHECK_JAR': java_check_jar.full_path(),
  'MESH_JAVA_LAUNCH_JAR': java_launcher_jar.full_path(),
  'MESH_TEST_JAVA_JAR': java_check_jar.full_path(),
})

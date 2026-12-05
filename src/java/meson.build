add_languages('java', native: false, required: true)
javac = meson.get_compiler('java')
java_args = javac.version().version_compare('>=20') ? ['--release', '8'] : ['-source', '7', '-target', '7']
java_args += ['-Xlint:-options']

subdir('javacheck')
subdir('launcher')

java_targets = [java_check_jar, java_launcher_jar]
java_test_env = environment({
  'MESH_JAVA_CHECK_JAR': java_check_jar.full_path(),
  'MESH_JAVA_LAUNCH_JAR': java_launcher_jar.full_path(),
  'MESH_TEST_JAVA_JAR': java_check_jar.full_path(),
})

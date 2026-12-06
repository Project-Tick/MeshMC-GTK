gettext_targets = i18n.gettext('meshmc',
  preset: 'glib',
  args: [
    '--from-code=UTF-8',
    '--msgid-bugs-address=https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/issues',
    '--keyword=mesh_tr:1',
    '--keyword=mesh_tr_context:1c,2',
    '--keyword=mesh_tr_context_noop:1c,2',
    '--keyword=mesh_tr_plural:1c,2,3',
    '--keyword=mesh_tr_format:1c,2',
  ],
)

# The in-app language picker also reads PO catalogs to report translation coverage.
install_subdir('.', install_dir: locale_install_dir, strip_directory: true,
  exclude_files: ['LINGUAS', 'POTFILES.in', 'README.md', 'meson.build', 'meshmc.pot'])

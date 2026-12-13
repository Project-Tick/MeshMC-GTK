desktop_file = i18n.merge_file(
  input: app_id + '.desktop.in',
  output: app_id + '.desktop',
  type: 'desktop',
  po_dir: po_source_dir,
  build_by_default: true,
  install: desktop_menu_supported,
  install_dir: datadir / 'applications',
)

metainfo_file = i18n.merge_file(
  input: app_id + '.metainfo.xml.in',
  output: app_id + '.metainfo.xml',
  po_dir: po_source_dir,
  build_by_default: true,
  install: desktop_menu_supported,
  install_dir: datadir / 'metainfo',
)

install_data('icons/hicolor/scalable/apps' / (app_id + '.svg'),
  install_dir: datadir / 'icons' / 'hicolor' / 'scalable' / 'apps')

appstreamcli = find_program('appstreamcli', native: true, required: false)
if appstreamcli.found()
  test('appstream-metadata', appstreamcli, args: ['validate', '--no-net', metainfo_file])
endif

if desktop_menu_supported
  desktop_file_validate = find_program('desktop-file-validate', native: true, required: false)
  if desktop_file_validate.found()
    test('desktop-entry', desktop_file_validate, args: [desktop_file])
  endif
endif

elder_terms_launcher_include_dir = include_directories('src', '.')
elder_terms_launcher_gtk_dep = dependency('gtk+-3.0')
elder_terms_launcher_gio_dep = dependency('gio-2.0')
elder_terms_launcher_gdk_pixbuf_dep = dependency('gdk-pixbuf-2.0')
elder_terms_launcher_x11_dep = dependency('x11')
elder_terms_launcher_xml_dep = dependency('libxml-2.0')

elder_terms_launcher_configuration = configuration_data()
elder_terms_launcher_configuration.set_quoted(
  'BUILD_ICON_THEME_PATH',
  meson.project_source_root() / 'data/icons',
)
elder_terms_launcher_configuration.set_quoted(
  'INSTALL_ICON_THEME_PATH',
  get_option('prefix') / get_option('datadir') / 'icons',
)
configure_file(
  input: 'build-config.h.in',
  output: 'build-config.h',
  configuration: elder_terms_launcher_configuration,
)

launcher_host_sources = ['src/main-window.cpp']
launcher_host_args = ['-I' + gestament_include_dir]
launcher_host_deps = [elder_terms_dep, elder_terms_launcher_gtk_dep]
if wxgtk_dep.found()
  launcher_host_sources += ['src/wx-launcher.cpp']
  launcher_host_args += ['-DELDER_TERMS_WXGTK']
  launcher_host_deps += [wxgtk_dep]
endif

elder_terms_launcher = executable(
  'elder-terms',
  [
    'src/connection-catalog.cpp',
    'src/connection-repository.cpp',
    'src/control-server.cpp',
    'src/control-socket.cpp',
    'src/hotkey-backend.cpp',
    'src/hotkey-setup.cpp',
    launcher_host_sources,
    'src/main.cpp',
    'src/tray-backend.cpp',
  ],
  cpp_args: launcher_host_args,
  include_directories: elder_terms_launcher_include_dir,
  dependencies: launcher_host_deps + [
    jemalloc_dep,
    cardio_dep,
    elder_terms_launcher_gdk_pixbuf_dep,
    elder_terms_launcher_gio_dep,
    elder_terms_launcher_x11_dep,
    elder_terms_launcher_xml_dep,
  ],
  install: true,
  install_dir: elder_terms_private_install_dir / 'launcher',
  install_rpath: elder_terms_private_install_rpath,
)

if get_option('build_tests')
if wxgtk_dep.found()
  wx_layout = executable('wx-layout', 'tests/wx-layout.cpp', launcher_host_sources,
    cpp_args: launcher_host_args,
    include_directories: elder_terms_launcher_include_dir,
    dependencies: launcher_host_deps + [cardio_dep])
  foreach backend : ['x11', 'wayland']
    if backend == 'wayland' and not find_program('weston', required: false).found()
      continue
    endif
    foreach scale : ['1', '2']
      test('wx-layout-' + backend + '-' + scale, find_program('xvfb-run'),
        args: ['-a', '-s', '-screen 0 3500x2200x24', files('tests/wx-layout.sh'), wx_layout, backend, scale],
        timeout: 60)
    endforeach
  endforeach
endif
executable('tracked-window-child', 'tests/tracked-window-child.cpp',
  dependencies: elder_terms_dep)
executable(
  'x11-map-recorder',
  'tests/x11-map-recorder.cpp',
  dependencies: [
    elder_terms_launcher_x11_dep,
  ],
)

elder_terms_connection_repository_test = executable(
  'connection-repository-test',
  [
    'src/connection-catalog.cpp',
    'src/connection-repository.cpp',
    'tests/connection-repository-test.cpp',
  ],
  include_directories: elder_terms_launcher_include_dir,
  dependencies: [
    elder_terms_dep,
  ],
)

test(
  'connection-repository-test',
  elder_terms_connection_repository_test,
)

elder_terms_connection_catalog_test = executable(
  'connection-catalog-test',
  ['src/connection-catalog.cpp', 'tests/connection-catalog-test.cpp'],
  include_directories: elder_terms_launcher_include_dir,
  dependencies: [elder_terms_dep],
)

test('connection-catalog-test', elder_terms_connection_catalog_test)

elder_terms_tray_backend_test = executable(
  'tray-backend-test',
  [
    'src/tray-backend.cpp',
    'tests/tray-backend-test.cpp',
  ],
  include_directories: elder_terms_launcher_include_dir,
  dependencies: [
    cardio_dep,
    elder_terms_dep,
    elder_terms_launcher_gdk_pixbuf_dep,
    elder_terms_launcher_gio_dep,
    elder_terms_launcher_gtk_dep,
  ],
)

test(
  'tray-backend-test',
  elder_terms_tray_backend_test,
)

elder_terms_tray_xembed_connections_test = executable(
  'tray-xembed-connections-test',
  ['src/tray-backend.cpp', 'tests/tray-xembed-connections-test.cpp'],
  include_directories: elder_terms_launcher_include_dir,
  dependencies: [
    cardio_dep,
    elder_terms_dep,
    elder_terms_launcher_gdk_pixbuf_dep,
    elder_terms_launcher_gio_dep,
    elder_terms_launcher_gtk_dep,
  ],
)

test('tray-xembed-connections-test', find_program('xvfb-run'),
  args: ['-a', elder_terms_tray_xembed_connections_test], timeout: 120)
test('tray-xembed-connections-hidpi', find_program('xvfb-run'),
  args: ['-a', elder_terms_tray_xembed_connections_test],
  env: ['GDK_SCALE=2', 'NO_AT_BRIDGE=1'], timeout: 120)

elder_terms_tray_watcher_lifecycle_test = executable(
  'tray-watcher-lifecycle-test',
  ['src/tray-backend.cpp', 'tests/tray-watcher-lifecycle-test.cpp'],
  include_directories: elder_terms_launcher_include_dir,
  dependencies: [
    cardio_dep,
    elder_terms_dep,
    elder_terms_launcher_gdk_pixbuf_dep,
    elder_terms_launcher_gio_dep,
    elder_terms_launcher_gtk_dep,
  ],
)

foreach scenario : [
  'late-watcher', 'late-host', 'restart', 'host-signals', 'host-properties',
  'replace-registering', 'destroy-registering', 'destroy-waiting',
  'connections',
]
  test('tray-watcher-' + scenario, elder_terms_tray_watcher_lifecycle_test,
    args: [scenario], timeout: 120)
endforeach

elder_terms_hotkey_backend_test = executable(
  'hotkey-backend-test',
  [
    'src/hotkey-backend.cpp',
    'tests/hotkey-backend-test.cpp',
  ],
  include_directories: elder_terms_launcher_include_dir,
  dependencies: [
    cardio_dep,
    elder_terms_dep,
    elder_terms_launcher_gio_dep,
    elder_terms_launcher_gtk_dep,
    elder_terms_launcher_x11_dep,
  ],
)

test(
  'hotkey-backend-test',
  elder_terms_hotkey_backend_test,
)

elder_terms_hotkey_setup_test = executable(
  'hotkey-setup-test',
  [
    'src/hotkey-setup.cpp',
    'tests/hotkey-setup-test.cpp',
  ],
  include_directories: elder_terms_launcher_include_dir,
  dependencies: [
    elder_terms_dep,
    elder_terms_launcher_gtk_dep,
    elder_terms_launcher_xml_dep,
  ],
)

test('hotkey-setup-test', elder_terms_hotkey_setup_test)
endif

configure_file(
  input: 'src/main-window.ui',
  output: 'main-window.ui',
  copy: true,
)

install_data(
  'src/main-window.ui',
  install_dir: elder_terms_private_install_dir / 'launcher',
)

install_symlink(
  'elder-terms',
  pointing_to: '..' / elder_terms_private_install_dir / 'launcher/elder-terms',
  install_dir: get_option('bindir'),
)

install_data(
  'packaging/autostart/net.kekyo.elder-terms.desktop',
  install_dir: get_option('autostartdir'),
)

install_data(
  'packaging/applications/net.kekyo.elder-terms.desktop',
  install_dir: get_option('datadir') / 'applications',
)

if package_build_tools == ''
  elder_terms_metainfo = configure_file(
    input: 'packaging/metainfo/net.kekyo.elder-terms.metainfo.xml.in',
    output: 'net.kekyo.elder-terms.metainfo.xml',
    command: [
      boxrig_node,
      files('../scripts/prepare-appstream-metainfo.mts'),
      '@INPUT@', '@OUTPUT@', elder_terms_application_version,
    ],
  )
else
  elder_terms_metainfo = package_build_tools / 'net.kekyo.elder-terms.metainfo.xml'
endif
install_data(
  elder_terms_metainfo,
  install_dir: get_option('datadir') / 'metainfo',
)

foreach icon_size : ['16', '22', '24', '32', '48', '64', '128', '256']
  install_data(
    '../data/icons/hicolor/' + icon_size + 'x' + icon_size + '/apps/elder-terms.png',
    install_dir: get_option('datadir') / 'icons/hicolor' / (icon_size + 'x' + icon_size) / 'apps',
  )
endforeach

etctl = executable(
  'etctl',
  ['src/control-client.cpp', 'src/control-socket.cpp'],
  install: true,
  install_dir: get_option('bindir'),
)

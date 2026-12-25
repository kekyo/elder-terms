gtk_dep = dependency('gtk+-3.0')
canberra_dep = dependency('libcanberra')
gio_dep = dependency('gio-2.0')
liburing_dep = dependency('liburing')
libudev_dep = dependency('libudev')

make_program = find_program('make')
libxyzm_root_dir = meson.project_source_root() / 'deps/libxyzm'
libxyzm_include_dir = libxyzm_root_dir / 'include'
libxyzm_build_dir = meson.current_build_dir()
libxyzm_makefile = meson.current_source_dir() / 'libxyzm-cardio.mk'
libxyzm_extra_cxxflags = ''
if get_option('buildtype') == 'release'
  libxyzm_extra_cxxflags = '-g0'
endif
libxyzm_static_libraries = custom_target(
  'libxyzm-static-libraries',
  output: [
    'libxyzm.a',
    'libxyzm_async.a',
  ],
  command: [
    make_program,
    '-C',
    libxyzm_root_dir,
    '-f',
    libxyzm_makefile,
    'CARDIO_DIR=' + cardio_root_dir,
    'BUILD_DIR=' + libxyzm_build_dir,
    'LIBXYZM_EXTRA_CXXFLAGS=' + libxyzm_extra_cxxflags,
    libxyzm_build_dir / 'libxyzm.a',
    libxyzm_build_dir / 'libxyzm_async.a',
  ],
  build_by_default: true,
  build_always_stale: true,
)
libxyzm_static_library = libxyzm_static_libraries[0]
libxyzm_async_static_library = libxyzm_static_libraries[1]

boxrig_runtime_library = static_library('elder-terms-terminal-runtime',
  ['src/terminal-runtime.cpp', 'src/terminal-connection.cpp',
   'src/terminal-links.cpp', 'src/terminal-hyperlink-action.cpp',
   'src/terminal-received-macros.cpp',
   'src/terminal-text-send.cpp', 'src/terminal-text-send-runner.cpp',
   'src/terminal-transfer.cpp', 'src/terminal-transfer-runner.cpp',
   'src/terminal-zmodem-auto-start.cpp',
   'src/terminal-sessions/terminal-text-stream.cpp', 'src/terminal-telnet-transport.cpp', 'src/telnet-channel.cpp', 'src/terminal-ssh-transport.cpp',
   'src/terminal-serial-transport.cpp', 'src/terminal-sessions/serial-session/serial-termios.cpp',
   'src/terminal-sessions/serial-session/serial-line-monitor.cpp',
   'src/terminal-sessions/telnet-session/telnet-protocol.cpp'],
  include_directories: elder_terms_shared_include_dir,
  cpp_args: ['-I' + libxyzm_include_dir],
  link_with: libxyzm_async_static_library,
  dependencies: [boxrig_deps['boxrig-gtk3'], boxrig_deps['boxrig-posix'], cardio_dep, ssh_transport_dep],
)
boxrig_runtime_dep = declare_dependency(
  link_with: boxrig_runtime_library,
  include_directories: elder_terms_shared_include_dir,
  dependencies: [jemalloc_dep, boxrig_deps['boxrig-gtk3'], boxrig_deps['boxrig-posix'], cardio_dep, ssh_transport_dep],
)
executable('boxrig-driver', ['src/boxrig-driver.cpp', 'src/terminal-log.cpp'],
  cpp_args: ['-I' + gestament_include_dir],
  dependencies: [file_transfer_dep, boxrig_runtime_dep],
)

# Keep the upstream headless driver unchanged and link the same shared core as
# the terminal. It does not initialize GTK, a display server, or an IME.
boxrig_regex_flags = run_command(boxrig_pkg_config, '--cflags', '--libs', 'boxrig',
  env: boxrig_pkg_env, check: true).stdout().strip().split()
custom_target('boxrig-regex',
  input: boxrig_source / 'examples/core/regex.c', output: 'boxrig-regex',
  command: [find_program('cc'), '-std=c99', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
    '@INPUT@', '-o', '@OUTPUT@', '-L' + jemalloc_library_dir, '-ljemalloc',
    '-Wl,-rpath,' + jemalloc_library_dir,
    '-Wl,-rpath,' + boxrig_sdk_dir / 'lib'] + boxrig_regex_flags,
  depends: [boxrig_sdk_target, jemalloc_build_target], build_by_default: true)

telnet_protocol_source = 'src/terminal-sessions/telnet-session/telnet-protocol.cpp'
elder_terms_sources = [
  'src/gtk-initialization.cpp',
  'src/main.cpp',
  'src/terminal-tabs.cpp',
  'src/terminal-tab-row.cpp',
  'src/terminal-tab-caption.cpp',
  'src/titlebar-dock.cpp',
  'src/dock-feedback.c',
  'src/terminal-dock-bus.cpp',
  'src/sftp-origin-bus.cpp',
  'src/tab-tearoff.c',
  'src/main-window.cpp',
  'src/terminal-background.cpp',
  'src/terminal-background-image.cpp',
  'src/terminal-bell.cpp',
  'src/terminal-bell-player.cpp',
  'src/terminal-log.cpp',
  'src/terminal-presentation.cpp',
  'src/terminal-renderer-status.cpp',
]

elder_terms_terminal = executable(
  'elder-terms-terminal',
  elder_terms_sources,
  include_directories: include_directories('../shared'),
  cpp_args: [
    '-I' + gestament_include_dir,
    '-I' + libxyzm_include_dir,
  ],
  dependencies: [
    file_transfer_dep,
    jemalloc_dep,
    cardio_dep,
    elder_terms_dep,
    canberra_dep,
    gio_dep,
    gtk_dep,
    liburing_dep,
    ssh_transport_dep,
    libudev_dep,
    boxrig_runtime_dep,
    boxrig_background_dep,
    dependency('x11'),
    dependency('xext'),
    dependency('xtst'),
  ],
  link_with: [
    libxyzm_async_static_library,
  ],
  install: true,
  install_dir: elder_terms_private_install_dir / 'elder-terms-terminal',
  install_rpath: elder_terms_private_install_rpath,
)

if get_option('build_tests')
clipboard_write_helper = executable('clipboard-write-helper', 'tests/cpp/clipboard-write-helper.cpp',
  dependencies: [gtk_dep])
tab_tearoff_cursor_test = executable('tab-tearoff-cursor-test',
  ['tests/cpp/tab-tearoff-cursor-test.c', 'src/tab-tearoff.c', 'src/dock-feedback.c'],
  dependencies: [gtk_dep, dependency('x11'), dependency('xfixes')])
test('tab-tearoff-cursor-test', find_program('xvfb-run'), args: ['-a', tab_tearoff_cursor_test],
  env: ['G_DEBUG=fatal-criticals', 'GDK_BACKEND=x11'])
sftp_origin_bus_test = executable('sftp-origin-bus-test',
  ['tests/cpp/sftp-origin-bus-test.cpp', 'src/sftp-origin-bus.cpp'], dependencies: gio_dep)
test('sftp-origin-bus-test', find_program('dbus-run-session'), args: ['--', sftp_origin_bus_test])
titlebar_effect_state_test = executable('titlebar-effect-state-test',
  ['tests/cpp/titlebar-effect-state-test.cpp', '../shared/src/connection-runtime/titlebar-effect-state.cpp'], dependencies: elder_terms_dep)
test('titlebar-effect-state-test', titlebar_effect_state_test)
titlebar_effects_gtk_test = executable('titlebar-effects-gtk-test',
  ['tests/cpp/titlebar-effects-gtk-test.cpp', '../shared/src/connection-runtime/titlebar-effect-state.cpp', '../shared/src/connection-runtime/titlebar-effects.cpp'],
  dependencies: [elder_terms_dep, gtk_dep], link_args: ['-Wl,--wrap=cairo_image_surface_create'])
test('titlebar-effects-gtk-test', find_program('xvfb-run'),
  args: ['-a', titlebar_effects_gtk_test], timeout: 30,
  env: ['G_DEBUG=fatal-criticals', 'NO_AT_BRIDGE=1'])
if find_program('kwin_x11', required: false).found()
  if find_program('xdotool', required: false).found()
    test('terminal-tab-docking', find_program('bash'),
      args: [meson.current_source_dir() / 'tests/terminal-docking.sh', elder_terms_terminal], timeout: 90, is_parallel: false)
    if find_program('ffmpeg', required: false).found() and find_program('xmessage', required: false).found()
      test('terminal-title-native-docking', find_program('bash'),
        args: [meson.current_source_dir() / 'tests/terminal-title-native-docking.sh', elder_terms_terminal],
        timeout: 90, is_parallel: false)
    endif
    if find_program('import', required: false).found() and find_program('xmessage', required: false).found()
      test('terminal-tab-drag-feedback-x11', find_program('bash'),
        args: [meson.current_source_dir() / 'tests/terminal-tab-feedback-x11.sh', elder_terms_terminal],
        timeout: 90, is_parallel: false)
    endif
    test('terminal-tab-docking-blur', find_program('bash'),
      args: [meson.current_source_dir() / 'tests/terminal-docking-blur.sh', elder_terms_terminal],
      timeout: 90, is_parallel: false)
    if find_program('xwd', required: false).found() and find_program('convert', required: false).found() and find_program('xev', required: false).found()
      test('terminal-tab-docking-layout', find_program('bash'),
        args: [meson.current_source_dir() / 'tests/terminal-docking-layout.sh', elder_terms_terminal,
          meson.current_build_dir() / 'terminal-tab-docking-layout.mkv'],
        timeout: 90, is_parallel: false)
      test('terminal-tab-docking-layout-compact', find_program('bash'),
        args: [meson.current_source_dir() / 'tests/terminal-docking-layout.sh', elder_terms_terminal,
          meson.current_build_dir() / 'terminal-tab-docking-layout-compact.mkv'],
        env: ['ELDER_TERMS_LAYOUT_COMPACT=1'], timeout: 90, is_parallel: false)
      test('terminal-tab-docking-layout-narrow', find_program('bash'),
        args: [meson.current_source_dir() / 'tests/terminal-docking-layout.sh', elder_terms_terminal,
          meson.current_build_dir() / 'terminal-tab-docking-layout-narrow.mkv'],
        env: ['ELDER_TERMS_LAYOUT_NARROW=1'], timeout: 90, is_parallel: false)
    endif
    test('terminal-tab-docking-colored-close', find_program('bash'),
      args: [meson.current_source_dir() / 'tests/terminal-docking-group.sh', elder_terms_terminal],
      env: ['ELDER_TERMS_GROUP_COLOR_CLOSE=1'], timeout: 90, is_parallel: false)
    stream_docking_test = meson.current_source_dir() / 'tests/terminal-docking-stream.sh'
    test('terminal-tab-docking-local', find_program('bash'),
      args: [stream_docking_test, elder_terms_terminal, 'local'],
      depends: clipboard_write_helper, timeout: 90, is_parallel: false)
    test('terminal-tab-docking-stateful-encoding', find_program('bash'),
      args: [stream_docking_test, elder_terms_terminal, 'local', 'ISO-2022-JP'],
      depends: clipboard_write_helper, timeout: 90, is_parallel: false)
    if find_program('socat', required: false).found()
      foreach kind : ['telnet', 'serial']
        test('terminal-tab-docking-' + kind, find_program('bash'),
          args: [stream_docking_test, elder_terms_terminal, kind],
          depends: clipboard_write_helper, timeout: 90, is_parallel: false)
      endforeach
    endif
    if find_program('/usr/sbin/sshd', required: false).found() and find_program('socat', required: false).found() and find_program('/usr/lib/openssh/sftp-server', required: false).found()
      test('terminal-tab-docking-ssh', find_program('node'),
        args: [meson.current_source_dir() / 'tests/terminal-docking-ssh.mts', elder_terms_terminal],
        timeout: 120, is_parallel: false)
    endif
  endif
  test('titlebar-effects-window-manager-test', find_program('xvfb-run'),
    args: ['-a', 'dbus-run-session', '--', 'bash',
      meson.current_source_dir() / 'tests/titlebar-window-manager.sh', titlebar_effects_gtk_test],
    timeout: 45, env: ['G_DEBUG=fatal-criticals', 'NO_AT_BRIDGE=1'])
endif
if find_program('weston', required: false).found() and find_program('xdotool', required: false).found() and find_program('import', required: false).found()
  test('terminal-grid-drag-wayland', find_program('xvfb-run'),
    args: ['-a', '-s', '-screen 0 1600x1000x24', 'dbus-run-session', '--', 'node',
      meson.current_source_dir() / 'tests/terminal-grid-wayland.mts', elder_terms_terminal],
    timeout: 90, is_parallel: false)
  foreach mode : ['regular', 'compact']
    test('terminal-tab-docking-wayland-' + mode, find_program('node'),
      args: [meson.current_source_dir() / 'tests/terminal-docking-wayland.mjs', elder_terms_terminal, mode],
      timeout: 90, is_parallel: false)
  endforeach
endif
executable('titlebar-effects-demo',
  ['tests/cpp/titlebar-effects-demo.cpp'],
  dependencies: [connection_ui_dep, gtk_dep])

color_filter_test = executable('terminal-color-filter-test',
  ['tests/cpp/terminal-color-filter-test.cpp'],
  dependencies: [elder_terms_dep, boxrig_deps['boxrig-ui']])
test('terminal-color-filter-test', color_filter_test)

reverse_filter_test = executable('terminal-reverse-filter-test',
  ['tests/cpp/terminal-reverse-filter-test.cpp'],
  dependencies: [elder_terms_dep, boxrig_deps['boxrig-ui']])
test('terminal-reverse-filter-test', reverse_filter_test)

color_appearance_test = executable('color-appearance-test',
  ['tests/cpp/color-appearance-test.cpp', '../shared/src/color-appearance.cpp'],
  dependencies: elder_terms_dep)
test('color-appearance-test', color_appearance_test)

color_vision_test = executable('terminal-color-vision-test',
  ['tests/cpp/terminal-color-vision-test.cpp'],
  dependencies: [elder_terms_dep, boxrig_deps['boxrig-ui']])
test('terminal-color-vision-test', color_vision_test)

color_rendering_test = executable('terminal-color-rendering-test',
  'tests/cpp/terminal-color-rendering-test.cpp', dependencies: [boxrig_runtime_dep, elder_terms_dep])
foreach backend : ['cairo', 'opengl']
  test('terminal-color-rendering-' + backend + '-test', find_program('xvfb-run'),
    args: ['-a', color_rendering_test, backend], timeout: 60,
    env: ['LIBGL_ALWAYS_SOFTWARE=1', 'GTK_IM_MODULE=gtk-im-context-simple', 'NO_AT_BRIDGE=1', 'GDK_SCALE=1'] +
      (backend == 'cairo' ? ['GDK_GL=disable'] : []))
  test('terminal-color-rendering-' + backend + '-opaque-test', find_program('xvfb-run'),
    args: ['-a', color_rendering_test, backend, '--opaque'], timeout: 60,
    env: ['LIBGL_ALWAYS_SOFTWARE=1', 'GTK_IM_MODULE=gtk-im-context-simple', 'NO_AT_BRIDGE=1', 'GDK_SCALE=1'] +
      (backend == 'cairo' ? ['GDK_GL=disable'] : []))
endforeach

executable('terminal-color-vision-demo',
  ['tests/cpp/terminal-color-vision-demo.cpp'],
  dependencies: [elder_terms_dep, boxrig_deps['boxrig-ui']])

terminal_renderer_status_test = executable('terminal-renderer-status-test',
  ['tests/cpp/terminal-renderer-status-test.cpp', 'src/terminal-renderer-status.cpp'],
  dependencies: boxrig_deps['boxrig-gtk3'])
test('terminal-renderer-status-test', terminal_renderer_status_test)

executable('appearance-backdrop', 'tests/cpp/appearance-backdrop.cpp', dependencies: [gtk_dep])

background_image_test = executable('terminal-background-image-test',
  ['tests/cpp/terminal-background-image-test.cpp', 'src/terminal-background-image.cpp'], dependencies: [gtk_dep])
test('terminal-background-image-test', background_image_test, env: ['G_DEBUG=fatal-criticals'])

background_state_test = executable('terminal-background-state-test',
  ['tests/cpp/terminal-background-state-test.cpp', 'src/terminal-background.cpp', 'src/terminal-background-image.cpp'],
  dependencies: [boxrig_runtime_dep, boxrig_background_dep])
test('terminal-background-state-test', find_program('xvfb-run'), args: ['-a', background_state_test],
  env: ['GDK_GL=disable', 'NO_AT_BRIDGE=1', 'G_DEBUG=fatal-criticals'])

background_opacity_probe = executable('terminal-background-opacity-probe',
  ['tests/cpp/terminal-background-opacity-probe.cpp', 'src/terminal-background.cpp', 'src/terminal-background-image.cpp'],
  dependencies: [boxrig_runtime_dep, boxrig_background_dep])
foreach backend : ['cairo', 'opengl']
  foreach scale : ['1', '2']
    # Both policies must preserve default-background transparency.
    foreach mode : ['transparent', 'require-opaque']
      test('terminal-background-opacity-' + backend + '-' + scale + '-' + mode, find_program('xvfb-run'),
        args: ['-a', '-s', '-screen 0 2560x2048x24', background_opacity_probe, backend, mode],
        timeout: 60, env: ['G_DEBUG=fatal-criticals', 'NO_AT_BRIDGE=1', 'GDK_SCALE=' + scale,
          'LIBGL_ALWAYS_SOFTWARE=1', 'GTK_IM_MODULE=gtk-im-context-simple'] +
          (backend == 'cairo' ? ['GDK_GL=disable'] : []))
    endforeach
  endforeach
endforeach

terminal_dispatch_test = executable('terminal-dispatch-test',
  'tests/cpp/terminal-dispatch-test.cpp',
  objects: elder_terms_terminal.extract_all_objects(recursive: false),
  dependencies: [file_transfer_dep, cardio_dep, elder_terms_dep, canberra_dep, gio_dep, gtk_dep,
    liburing_dep, ssh_transport_dep, libudev_dep, boxrig_runtime_dep, boxrig_background_dep],
  link_with: libxyzm_async_static_library,
  link_args: ['-Wl,--wrap=main'])
test('terminal-dispatch-test', find_program('xvfb-run'),
  args: ['-a', terminal_dispatch_test, '--test-fixture'], timeout: 30,
  env: ['GDK_GL=disable', 'GSETTINGS_BACKEND=memory', 'NO_AT_BRIDGE=1'])

appearance_state_test = executable('terminal-appearance-state-test',
  'tests/cpp/terminal-appearance-state-test.cpp',
  objects: elder_terms_terminal.extract_all_objects(recursive: false),
  dependencies: [file_transfer_dep, cardio_dep, elder_terms_dep, canberra_dep, gio_dep, gtk_dep,
    liburing_dep, ssh_transport_dep, libudev_dep, boxrig_runtime_dep, boxrig_background_dep],
  link_with: libxyzm_async_static_library,
  link_args: ['-Wl,--wrap=main', '-Wl,--wrap=boxrig_gtk3_terminal_widget_frame'])
zoom_state_test = executable('terminal-zoom-state-test',
  'tests/cpp/terminal-zoom-state-test.cpp',
  objects: elder_terms_terminal.extract_all_objects(recursive: false),
  dependencies: [file_transfer_dep, cardio_dep, elder_terms_dep, canberra_dep, gio_dep, gtk_dep,
    liburing_dep, ssh_transport_dep, libudev_dep, boxrig_runtime_dep, boxrig_background_dep],
  link_with: libxyzm_async_static_library,
  link_args: ['-Wl,--wrap=main'])
foreach backend : ['cairo', 'opengl']
  test('terminal-zoom-state-' + backend, find_program('xvfb-run'), args: ['-a', zoom_state_test],
    timeout: 30, env: ['G_DEBUG=fatal-criticals', 'NO_AT_BRIDGE=1', 'LIBGL_ALWAYS_SOFTWARE=1'] +
      (backend == 'cairo' ? ['GDK_GL=disable'] : []))
endforeach
terminal_titlebar_test = executable('terminal-titlebar-test',
  'tests/cpp/terminal-titlebar-test.cpp',
  objects: elder_terms_terminal.extract_all_objects(recursive: false),
  dependencies: [file_transfer_dep, cardio_dep, elder_terms_dep, canberra_dep, gio_dep, gtk_dep,
    liburing_dep, ssh_transport_dep, libudev_dep, boxrig_runtime_dep, boxrig_background_dep],
  link_with: libxyzm_async_static_library,
  link_args: ['-Wl,--wrap=main'])
test('terminal-titlebar-test', find_program('xvfb-run'), args: ['-a', terminal_titlebar_test],
  timeout: 30, env: ['G_DEBUG=fatal-criticals', 'GDK_GL=disable', 'NO_AT_BRIDGE=1'])
tab_titlebars_test = executable('terminal-tab-titlebars-test',
  'tests/cpp/terminal-tab-titlebars-test.cpp',
  objects: elder_terms_terminal.extract_all_objects(recursive: false),
  dependencies: [file_transfer_dep, elder_terms_dep, canberra_dep, boxrig_runtime_dep, boxrig_background_dep, dependency('x11')],
  link_with: libxyzm_async_static_library, link_args: ['-Wl,--wrap=main'])
tab_titlebars_args = ['-a', tab_titlebars_test]
if find_program('ffmpeg', required: false).found()
  tab_titlebars_args += [meson.current_build_dir() / 'terminal-tab-titlebars.mkv']
endif
test('terminal-tab-titlebars-test', find_program('xvfb-run'), args: tab_titlebars_args,
  timeout: 45, env: ['G_DEBUG=fatal-criticals', 'GDK_GL=disable', 'NO_AT_BRIDGE=1', 'GTK_THEME=Adwaita'])
cell_width_test = executable('terminal-cell-width-test',
  'tests/cpp/terminal-cell-width-test.cpp',
  objects: elder_terms_terminal.extract_all_objects(recursive: false),
  dependencies: [file_transfer_dep, cardio_dep, elder_terms_dep, canberra_dep, gio_dep, gtk_dep,
    liburing_dep, ssh_transport_dep, libudev_dep, boxrig_runtime_dep, boxrig_background_dep],
  link_with: libxyzm_async_static_library,
  link_args: ['-Wl,--wrap=main', '-Wl,--wrap=boxrig_gtk3_terminal_widget_frame'])
selection_state_test = executable('terminal-selection-state-test',
  'tests/cpp/terminal-selection-state-test.cpp',
  objects: elder_terms_terminal.extract_all_objects(recursive: false),
  dependencies: [file_transfer_dep, cardio_dep, elder_terms_dep, canberra_dep, gio_dep, gtk_dep,
    liburing_dep, ssh_transport_dep, libudev_dep, boxrig_runtime_dep, boxrig_background_dep],
  link_with: libxyzm_async_static_library,
  link_args: ['-Wl,--wrap=main', '-Wl,--wrap=boxrig_gtk3_terminal_widget_frame',
    '-Wl,--wrap=boxrig_gtk3_terminal_widget_create', '-Wl,--wrap=boxrig_ui_view_update_selection',
    '-Wl,--wrap=boxrig_ui_view_begin_selection_with_options', '-Wl,--wrap=boxrig_ui_view_update_selection_with_options'])
foreach backend : ['cairo', 'opengl']
  foreach scale : ['1', '2']
    appearance_env = ['GSETTINGS_BACKEND=memory', 'NO_AT_BRIDGE=1', 'G_DEBUG=fatal-criticals',
      'GDK_SCALE=' + scale, 'LIBGL_ALWAYS_SOFTWARE=1']
    if backend == 'cairo'
      appearance_env += ['GDK_GL=disable']
    endif
    test('terminal-appearance-state-' + backend + '-' + scale, find_program('xvfb-run'),
      args: ['-a', '-s', '-screen 0 2560x2048x24', appearance_state_test], timeout: 60, env: appearance_env)
    test('terminal-selection-state-' + backend + '-' + scale, find_program('xvfb-run'),
      args: ['-a', '-s', '-screen 0 2560x2048x24', selection_state_test], timeout: 60,
      env: appearance_env + ['GTK_IM_MODULE=gtk-im-context-simple'])
    foreach scenario : ['baseline', 'integration', 'roundtrip-linear', 'roundtrip-rectangular',
        'pending-linear', 'pending-rectangular', 'history-linear', 'history-rectangular']
      test('terminal-selection-mode-' + scenario + '-' + backend + '-' + scale, find_program('xvfb-run'),
        args: ['-a', '-s', '-screen 0 2560x2048x24', selection_state_test, 'mode-' + scenario], timeout: 60,
        env: appearance_env + ['GTK_IM_MODULE=gtk-im-context-simple'])
    endforeach
    foreach width : ['narrow', 'wide', 'font', 'default']
      test('terminal-cell-width-' + backend + '-' + scale + '-' + width, find_program('xvfb-run'),
        args: ['-a', '-s', '-screen 0 2560x2048x24', cell_width_test, width], timeout: 60,
        env: appearance_env + ['FONTCONFIG_FILE=' + meson.project_build_root() / 'test-fonts/fonts.conf'])
    endforeach
    if scale == '1'
      foreach limit : ['rows', 'ranges', 'bytes', 'allocation']
        test('terminal-selection-limit-' + backend + '-' + limit, find_program('xvfb-run'),
          args: ['-a', '-s', '-screen 0 2560x2048x24', selection_state_test, limit], timeout: 60,
          env: appearance_env + ['GTK_IM_MODULE=gtk-im-context-simple'])
      endforeach
    endif
  endforeach
endforeach
endif

if get_option('build_tests')
boxrig_serial_transport_test = executable('boxrig-serial-transport-test',
  'tests/cpp/boxrig-serial-transport-test.cpp', dependencies: boxrig_runtime_dep,
  link_args: ['-Wl,--wrap=ioctl', '-Wl,--wrap=tcsetattr'])
test('boxrig-serial-settings-test', boxrig_serial_transport_test, timeout: 30)
test('boxrig-serial-signals-test', boxrig_serial_transport_test, args: ['signals'], timeout: 30)
test('boxrig-serial-handoff-settings-test', boxrig_serial_transport_test, args: ['handoff'], timeout: 30)

boxrig_macros_test = executable('boxrig-macros-test',
  ['tests/cpp/boxrig-macros-test.cpp', 'src/terminal-received-macros.cpp'],
  dependencies: [boxrig_deps['boxrig'], elder_terms_dep])
test('boxrig-macros-test', boxrig_macros_test)

boxrig_links_test = executable('boxrig-links-test',
  ['tests/cpp/boxrig-links-test.cpp', 'src/terminal-links.cpp',
   'src/terminal-hyperlink-action.cpp'],
  link_args: ['-Wl,--wrap=boxrig_terminal_query_hyperlink_ranges'],
  dependencies: [boxrig_deps['boxrig-ui'], elder_terms_dep])
test('boxrig-links-test', boxrig_links_test)

boxrig_local_links_test = executable('boxrig-local-links-test',
  ['tests/cpp/boxrig-local-links-test.cpp', 'src/terminal-links.cpp',
   'src/terminal-hyperlink-action.cpp'],
  dependencies: [boxrig_deps['boxrig-ui'], elder_terms_dep])
test('boxrig-local-links-test', boxrig_local_links_test)

boxrig_links_cache_test = executable('boxrig-links-cache-test',
  ['tests/cpp/boxrig-links-cache-test.cpp', 'src/terminal-links.cpp',
   'src/terminal-hyperlink-action.cpp'],
  cpp_args: ['-DELDER_TERMS_CACHE_TESTING'],
  dependencies: [boxrig_deps['boxrig-ui'], elder_terms_dep])
test('boxrig-links-cache-test', boxrig_links_cache_test)

executable('osc8-resolve-cost',
  ['tests/performance/osc8-resolve-cost.cpp', 'src/terminal-links.cpp',
   'src/terminal-hyperlink-action.cpp'],
  dependencies: [boxrig_deps['boxrig-ui'], elder_terms_dep])

gtk_initialization_test = executable('gtk-initialization-test',
  ['tests/cpp/gtk-initialization-test.cpp', 'src/gtk-initialization.cpp'], dependencies: gtk_dep)
foreach mode : ['default', 'override']
  test('gtk-initialization-' + mode + '-test', find_program('xvfb-run'),
    args: ['-a', gtk_initialization_test, mode], env: ['GDK_BACKEND=x11'], timeout: 30)
endforeach

boxrig_presentation_test = executable('boxrig-presentation-test',
  ['tests/cpp/boxrig-presentation-test.cpp', 'src/gtk-initialization.cpp'],
  dependencies: [boxrig_runtime_dep, dependency('epoxy')])
foreach backend : ['opengl', 'cairo']
  test('boxrig-presentation-' + backend + '-test', find_program('xvfb-run'),
    args: ['-a', boxrig_presentation_test, backend], timeout: 30,
    env: ['LIBGL_ALWAYS_SOFTWARE=1', 'GTK_IM_MODULE=gtk-im-context-simple'] +
      (backend == 'cairo' ? ['GDK_GL=disable'] : []))
endforeach

# Compile unchanged C protocol fixtures separately from the C++ application.
# Adding C to the project would also change how generated GTK resources build.
foreach ime : ['fcitx4', 'fcitx5', 'ibus']
  fixture_name = 'boxrig-' + ime + (ime == 'ibus' ? '-engine' : '-server')
  fixture_source = ime == 'ibus' ? '../deps/boxrig/tests/wayland/ibus_engine.c' : '../deps/boxrig/tests/ime/' + ime + '_server.c'
  fixture_args = []
  foreach flag : run_command(boxrig_pkg_config, '--cflags', '--libs', ime == 'ibus' ? 'ibus-1.0' : 'gio-2.0', check: true).stdout().strip().split()
    fixture_args += flag.startswith('-I') ? flag.replace('-I', '-isystem') : flag
  endforeach
  set_variable('boxrig_' + ime + '_fixture', custom_target(fixture_name,
    input: fixture_source, output: fixture_name,
    command: [find_program('cc'), '-std=c99', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
      '@INPUT@', '-o', '@OUTPUT@'] + fixture_args,
    build_by_default: true))
endforeach

boxrig_connection_test = executable('boxrig-connection-test',
  'tests/cpp/boxrig-connection-test.cpp',
  dependencies: [boxrig_runtime_dep],
)
test('boxrig-connection-test', boxrig_connection_test, timeout: 60)

boxrig_runtime_test = executable('boxrig-runtime-test',
  'tests/cpp/boxrig-runtime-test.cpp', dependencies: boxrig_runtime_dep)
test('boxrig-runtime-test', find_program('xvfb-run'),
  args: ['-a', boxrig_runtime_test], timeout: 30,
  env: ['GDK_GL=disable', 'GSETTINGS_BACKEND=memory', 'NO_AT_BRIDGE=1'])

terminal_render_work_test = executable('terminal-render-work-test',
  'tests/cpp/terminal-render-work-test.cpp', dependencies: boxrig_runtime_dep,
  link_args: ['-Wl,--wrap=boxrig_gtk3_terminal_widget_frame'])
test('terminal-render-work-test', find_program('xvfb-run'),
  args: ['-a', terminal_render_work_test], timeout: 30,
  env: ['GDK_GL=disable', 'GTK_IM_MODULE=gtk-im-context-simple', 'GSETTINGS_BACKEND=memory', 'NO_AT_BRIDGE=1'])
test('terminal-render-work-opengl-test', find_program('xvfb-run'),
  args: ['-a', terminal_render_work_test, 'opengl'], timeout: 30,
  env: ['LIBGL_ALWAYS_SOFTWARE=1', 'GTK_IM_MODULE=gtk-im-context-simple', 'GSETTINGS_BACKEND=memory', 'NO_AT_BRIDGE=1'])

boxrig_runtime_macros_test = executable('boxrig-runtime-macros-test',
  'tests/cpp/boxrig-runtime-macros-test.cpp', dependencies: boxrig_runtime_dep)
test('boxrig-runtime-macros-test', find_program('xvfb-run'),
  args: ['-a', boxrig_runtime_macros_test], timeout: 60,
  env: ['GDK_GL=disable', 'GTK_IM_MODULE=gtk-im-context-simple', 'GSETTINGS_BACKEND=memory', 'NO_AT_BRIDGE=1'])

boxrig_ime_test = executable('boxrig-ime-test', 'tests/cpp/boxrig-ime-test.cpp', dependencies: boxrig_runtime_dep)
test('boxrig-fcitx4-runtime-test', find_program('xvfb-run'),
  args: ['-a', 'dbus-run-session', '--config-file=' + meson.project_source_root() / 'deps/boxrig/tests/ime/session.conf',
    '--', 'env', '-u', 'GTK_IM_MODULE', '-u', 'FCITX_DBUS_ADDRESS', 'XMODIFIERS=@im=fcitx', 'IBUS_ADDRESS=',
    'bash', meson.project_source_root() / 'deps/boxrig/tests/ime/run_fcitx4.sh', '--display',
    boxrig_fcitx4_fixture, boxrig_ime_test],
  timeout: 60, env: ['GDK_GL=disable', 'GSETTINGS_BACKEND=memory', 'NO_AT_BRIDGE=1'])

# Compile the unchanged upstream probe with the application's C++20 toolchain.
boxrig_png_isolation_source = configure_file(
  input: '../deps/boxrig/tests/gtk/test_png_isolation.c',
  output: 'boxrig-png-isolation-test.cpp',
  copy: true,
)
boxrig_png_isolation_test = executable('boxrig-png-isolation-test',
  boxrig_png_isolation_source,
  cpp_args: ['-UNDEBUG'],
  dependencies: [boxrig_deps['boxrig'], dependency('gdk-pixbuf-2.0'), gio_dep],
)
test('boxrig-png-isolation-test', boxrig_png_isolation_test)

clipboard_read_helper = executable(
  'clipboard-read-helper',
  'tests/cpp/clipboard-read-helper.cpp',
  dependencies: [gtk_dep],
)

telnet_protocol_test = executable(
  'telnet-protocol-test',
  [
    'tests/cpp/telnet-protocol-test.cpp',
    telnet_protocol_source,
  ],
)

test('telnet-protocol-test', telnet_protocol_test)

terminal_text_stream_test = executable(
  'terminal-text-stream-test',
  [
    'tests/cpp/terminal-text-stream-test.cpp',
    'src/terminal-sessions/terminal-text-stream.cpp',
  ],
  dependencies: [
    elder_terms_dep,
  ],
)

test('terminal-text-stream-test', terminal_text_stream_test)

terminal_bell_test = executable(
  'terminal-bell-test',
  [
    'tests/cpp/terminal-bell-test.cpp',
    'src/terminal-bell.cpp',
  ],
  include_directories: include_directories('src'),
  dependencies: [
    elder_terms_dep,
  ],
)

test('terminal-bell-test', terminal_bell_test)

terminal_hyperlink_action_test = executable(
  'terminal-hyperlink-action-test',
  [
    'tests/cpp/terminal-hyperlink-action-test.cpp',
    'src/terminal-hyperlink-action.cpp',
  ],
  dependencies: [
    elder_terms_dep,
  ],
)

test('terminal-hyperlink-action-test', terminal_hyperlink_action_test)

terminal_text_send_runner_test = executable(
  'terminal-text-send-runner-test',
  [
    'tests/cpp/terminal-text-send-runner-test.cpp',
    'src/terminal-text-send.cpp',
    'src/terminal-text-send-runner.cpp',
    'src/terminal-sessions/terminal-text-stream.cpp',
  ],
  dependencies: [
    cardio_dep,
    elder_terms_dep,
    gio_dep,
  ],
)

test('terminal-text-send-runner-test', terminal_text_send_runner_test)

ssh_channel_connection_test = executable(
  'ssh-channel-connection-test',
  [
    'tests/cpp/ssh-channel-connection-test.cpp',
    telnet_protocol_source,
  ],
  dependencies: [
    cardio_dep,
    elder_terms_dep,
    gio_dep,
    file_transfer_dep,
    liburing_dep,
  ],
  link_args: ['-Wl,--wrap=ssh_channel_write', '-Wl,--wrap=ssh_channel_open_forward'],
)

test('ssh-channel-connection-test', ssh_channel_connection_test,
  timeout: 60)

terminal_transfer_runner_test = executable(
  'terminal-transfer-runner-test',
  [
    'tests/cpp/terminal-transfer-runner-test.cpp',
    'src/terminal-transfer.cpp',
    'src/terminal-transfer-runner.cpp',
  ],
  cpp_args: [
    '-I' + libxyzm_include_dir,
  ],
  dependencies: [
    cardio_dep,
    gio_dep,
  ],
  link_with: [
    libxyzm_async_static_library,
  ],
)

test('terminal-transfer-runner-unit-test', terminal_transfer_runner_test,
  args: [
    '--unit',
  ])

terminal_transfer_source_buffer_test = executable(
  'terminal-transfer-source-buffer-test',
  'tests/cpp/terminal-transfer-source-buffer-test.cpp',
  dependencies: [cardio_dep],
)

test('terminal-transfer-source-buffer-test',
  terminal_transfer_source_buffer_test)

terminal_transfer_sink_buffer_test = executable(
  'terminal-transfer-sink-buffer-test',
  'tests/cpp/terminal-transfer-sink-buffer-test.cpp',
  dependencies: [cardio_dep],
)
test('terminal-transfer-sink-buffer-test', terminal_transfer_sink_buffer_test)

terminal_transfer_send_buffer_test = executable(
  'terminal-transfer-send-buffer-test',
  'tests/cpp/terminal-transfer-send-buffer-test.cpp',
  cpp_args: ['-I' + libxyzm_include_dir],
  dependencies: [cardio_dep],
)
test('terminal-transfer-send-buffer-test', terminal_transfer_send_buffer_test)

terminal_socket_read_test = executable(
  'terminal-socket-read-test',
  'tests/cpp/terminal-socket-read-test.cpp',
  dependencies: [cardio_dep],
)
test('terminal-socket-read-test', terminal_socket_read_test)

terminal_zmodem_auto_start_test = executable(
  'terminal-zmodem-auto-start-test',
  [
    'tests/cpp/terminal-zmodem-auto-start-test.cpp',
    'src/terminal-transfer.cpp',
    'src/terminal-zmodem-auto-start.cpp',
  ],
)

test('terminal-zmodem-auto-start-test', terminal_zmodem_auto_start_test)

terminal_log_test = executable(
  'terminal-log-test',
  [
    'tests/cpp/terminal-log-test.cpp',
    'src/terminal-log.cpp',
  ],
  dependencies: [
    cardio_dep,
    elder_terms_dep,
    gio_dep,
    liburing_dep,
  ],
)

test('terminal-log-test', terminal_log_test)

terminal_transfer_test_protocols = ['xmodem', 'ymodem', 'zmodem']
terminal_transfer_test_directions = ['send', 'receive']
terminal_transfer_test_delays = ['250', '1000', '3000']
terminal_transfer_option_cases = [
  ['xmodem', 'send', 'xmodem-128'],
  ['xmodem', 'send', 'xmodem-1k'],
  ['xmodem', 'receive', 'xmodem-checksum'],
  ['xmodem', 'receive', 'xmodem-crc'],
  ['ymodem', 'receive', 'ymodem-g'],
]

xyzm_pause_peer = executable(
  'xyzm-pause-peer',
  'tests/cpp/xyzm-pause-peer.cpp',
  cpp_args: [
    '-I' + libxyzm_include_dir,
  ],
  link_with: [
    libxyzm_static_library,
  ],
)

foreach throughput_case : [
  ['zmodem', 'send', 'standard'],
  ['zmodem', 'receive', 'standard'],
  ['ymodem', 'send', 'ymodem-g'],
  ['ymodem', 'receive', 'ymodem-g'],
]
  test(
    'terminal-transfer-runner-throughput-' + throughput_case[0] + '-' +
      throughput_case[1],
    terminal_transfer_runner_test,
    args: ['--throughput-case', throughput_case[0], throughput_case[1],
           '0', throughput_case[2]],
    depends: xyzm_pause_peer,
    timeout: 45,
  )
endforeach

foreach protocol : terminal_transfer_test_protocols
  foreach direction : terminal_transfer_test_directions
    test(
      'terminal-transfer-runner-progress-' + protocol + '-' + direction,
      terminal_transfer_runner_test,
      args: ['--progress-case', protocol, direction, '0'],
      timeout: 45,
    )
    foreach delay : terminal_transfer_test_delays
      test(
        'terminal-transfer-runner-' + protocol + '-' + direction + '-' +
          delay + 'ms',
        terminal_transfer_runner_test,
        args: [
          '--transfer-case',
          protocol,
          direction,
          delay,
        ],
        timeout: 45,
      )
    endforeach
  endforeach
endforeach

foreach option_case : terminal_transfer_option_cases
  foreach delay : terminal_transfer_test_delays
    test(
      'terminal-transfer-runner-' + option_case[2] + '-' +
        option_case[1] + '-' + delay + 'ms',
      terminal_transfer_runner_test,
      args: [
        '--transfer-case',
        option_case[0],
        option_case[1],
        delay,
        option_case[2],
      ],
      timeout: 45,
    )
  endforeach
endforeach

foreach direction : terminal_transfer_test_directions
  test(
    'terminal-transfer-runner-zmodem-resume-' + direction,
    terminal_transfer_runner_test,
    args: [
      '--transfer-case',
      'zmodem',
      direction,
      '250',
      'zmodem-resume',
    ],
    timeout: 45,
  )
endforeach

serial_device_event_monitor_test = executable(
  'serial-device-event-monitor-test',
  [
    'tests/cpp/serial-device-event-monitor-test.cpp',
    '../shared/src/serial-device.cpp',
    '../shared/src/serial-device-match.cpp',
    '../shared/src/serial-device-event-monitor.cpp',
  ],
  cpp_args: [
    '-DELDER_TERMS_ENABLE_TEST_DOUBLES=1',
  ],
  dependencies: [
    gio_dep,
    libudev_dep,
  ],
  include_directories: elder_terms_shared_include_dir,
)

test('serial-device-event-monitor-test', serial_device_event_monitor_test)

serial_termios_test = executable(
  'serial-termios-test',
  [
    'tests/cpp/serial-termios-test.cpp',
    'src/terminal-sessions/serial-session/serial-termios.cpp',
  ],
  dependencies: [
    elder_terms_dep,
  ],
)

test('serial-termios-test', serial_termios_test)

serial_line_monitor_test = executable(
  'serial-line-monitor-test',
  [
    'tests/cpp/serial-line-monitor-test.cpp',
    'src/terminal-sessions/serial-session/serial-line-monitor.cpp',
  ],
  cpp_args: [
    '-DELDER_TERMS_ENABLE_TEST_DOUBLES=1',
  ],
  dependencies: [
    elder_terms_dep,
  ],
)

test('serial-line-monitor-test', serial_line_monitor_test)

serial_pty_helper = executable(
  'serial-pty-helper',
  'tests/cpp/serial-pty-helper.cpp',
)

endif

configure_file(
  input: 'src/main-window.ui',
  output: 'main-window.ui',
  copy: true,
)

install_data(
  [
    'src/main-window.ui',
    '../shared/indicators/green-on.png',
    '../shared/indicators/green-off.png',
  ],
  install_dir: elder_terms_private_install_dir / 'elder-terms-terminal',
)

install_symlink(
  'elder-terms-terminal',
  pointing_to: '..' / elder_terms_private_install_dir / 'elder-terms-terminal/elder-terms-terminal',
  install_dir: get_option('bindir'),
)

install_data(
  'packaging/applications/net.kekyo.elder-terms-terminal.desktop',
  install_dir: get_option('datadir') / 'applications',
)

configure_file(
  input: '../shared/indicators/green-on.png',
  output: 'green-on.png',
  copy: true,
)

configure_file(
  input: '../shared/indicators/green-off.png',
  output: 'green-off.png',
  copy: true,
)

if get_option('build_tests') and find_program('xvfb-run', required: false).found() and find_program('xdotool', required: false).found()
  test('terminal-tab-group-docking', find_program('bash'),
    args: [meson.current_source_dir() / 'tests/terminal-docking-group.sh', elder_terms_terminal],
    timeout: 90, is_parallel: false)
endif

if get_option('build_tests')
  terminal_dock_resume_test = executable('terminal-dock-resume-test',
    'tests/cpp/terminal-dock-resume-test.cpp')
  test('terminal-dock-resume-test', terminal_dock_resume_test)
endif

if wxgtk_dep.found()
  wx_smb1_worker = custom_target('wx-smb1-worker', input: smb1_worker,
    output: 'elder-terms-smb1-worker', command: ['ln', '-sfr', '@INPUT@', '@OUTPUT@'],
    build_by_default: true)
  wx_launcher_sources = [
    '../elder-terms/src/wx-local-launcher.cpp',
    '../elder-terms/src/wx-setting-controls.cpp',
    '../shared/src/settings-widget/settings-presentation.cpp',
    '../elder-terms/src/wx-connection-list.cpp',
    '../elder-terms/src/wx-connection-icon.cpp',
    '../elder-terms/src/connection-repository.cpp',
    '../elder-terms/src/wx-launcher-rules.cpp',
    '../elder-terms/src/wx-launcher-global.cpp',
    '../elder-terms/src/wx-launcher-desktop.cpp',
    '../elder-terms/src/hotkey-backend.cpp',
    '../elder-terms/src/hotkey-setup.cpp',
    '../elder-terms/src/tray-backend.cpp',
    '../elder-terms/src/wx-serial-ports.cpp',
    '../elder-terms/src/wx-address-chooser.cpp',
    '../elder-terms/src/connection-catalog.cpp',
  ]
  wx_launcher_library = static_library('wx-launcher-ui', wx_launcher_sources,
    include_directories: [elder_terms_launcher_include_dir, include_directories('../shared')],
    dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep,
                   elder_terms_launcher_xml_dep])
  wx_dock_deps = [dependency('x11'), dependency('xext'), dependency('xtst'), dependency('xfixes')]
  wx_shell_sources = ['src/terminal-dock-bus.cpp', 'src/titlebar-dock.cpp', 'src/dock-feedback.c',
                      'src/terminal-log.cpp', '../elder-terms/src/wx-launcher-control.cpp',
                      '../elder-terms/src/control-server.cpp', '../elder-terms/src/control-socket.cpp',
                      'src/wx/terminal-app.cpp', 'src/wx/terminal-caption-gtk.cpp',
                      'src/wx/wx-terminal-transfer-dialog.cpp']
  wx_modem = static_library('wx-modem',
    ['src/wx/wx-modem-transfer.cpp', 'src/wx/wx-modem-local.cpp', 'src/wx/modem-session.cpp'],
    cpp_args: ['-I' + libxyzm_include_dir],
    link_with: libxyzm_async_static_library, dependencies: [cardio_dep])
  wx_terminal_deps = [boxrig_runtime_dep, wxgtk_dep, ssh_transport_dep, connection_ui_dep,
                   boxrig_background_dep, canberra_dep, file_transfer_dep, libcurl_dep, libxml2_dep, openssl_dep, libsmb2_dep, nfs_dep, elder_terms_launcher_x11_dep] + wx_dock_deps
  wx_files = static_library('wx-file-ui', [
      '../elder-terms-file-transfer/src/file-transfer/wx-transfer-window.cpp',
      '../elder-terms-file-transfer/src/file-transfer/wx-transfer-context.cpp',
      '../elder-terms-file-transfer/src/file-transfer/wx-local-list.cpp',
      '../elder-terms-file-transfer/src/file-transfer/wx-file-profile.cpp',
      '../elder-terms-file-transfer/src/ftp/ftp-client.cpp',
      '../elder-terms-file-transfer/src/ftp/ftp-metadata.cpp',
      '../elder-terms-file-transfer/src/ftp/curl-ftp-session.cpp',
      '../elder-terms-file-transfer/src/http/http-client.cpp',
      '../elder-terms-file-transfer/src/http/http-crawler.cpp',
      '../elder-terms-file-transfer/src/http/curl-http-session.cpp',
      '../elder-terms-file-transfer/src/http/curl-http-stream.cpp',
      '../elder-terms-file-transfer/src/webdav/webdav-client.cpp',
      '../elder-terms-file-transfer/src/webdav/webdav-metadata.cpp',
      '../elder-terms-file-transfer/src/webdav/webdav-stream.cpp',
      '../elder-terms-file-transfer/src/webdav/webdav-url.cpp',
      '../elder-terms-file-transfer/src/smb/smb-client.cpp',
      '../elder-terms-file-transfer/src/smb/smb-share-list.cpp',
      '../elder-terms-file-transfer/src/smb/smb1-client.cpp',
      '../elder-terms-file-transfer/src/nfs/nfs-client.cpp',
      '../elder-terms-file-transfer/src/nfs/nfs-rpc.cpp',
      '../elder-terms-file-transfer/src/nfs/nfs-ssh-proxy.cpp',
      '../elder-terms-file-transfer/src/nfs/nfs-name.cpp',
      '../elder-terms-file-transfer/src/nfs/nfs-v2.cpp',
      '../elder-terms-file-transfer/src/tls/certificate-policy.cpp',
      '../elder-terms-file-transfer/src/file-transfer/file-hash.cpp',
      '../elder-terms-file-transfer/src/file-transfer/ssh-file-hash.cpp',
      '../elder-terms-file-transfer/src/file-transfer/wx-transfer-queue.cpp',
      '../elder-terms-file-transfer/src/file-transfer/file-transfer-job.cpp',
      '../elder-terms-file-transfer/src/file-transfer/file-transfer-engine.cpp'],
    include_directories: include_directories('../shared'),
    dependencies: wx_terminal_deps)
  wx_terminal = executable('wx-terminal',
    wx_shell_sources + ['src/wx/terminal-gtk.cpp', 'src/terminal-renderer-status.cpp',
      'src/terminal-background-image.cpp', 'src/terminal-bell.cpp', 'src/terminal-bell-player.cpp'],
    include_directories: include_directories('../shared'),
    cpp_args: ['-I' + libxyzm_include_dir], link_with: [wx_modem, wx_files, wx_launcher_library],
    dependencies: wx_terminal_deps)
  if get_option('build_tests') and find_program('xvfb-run', required: false).found()
    wx_transfer_context_test = executable('wx-transfer-context-test',
      '../elder-terms-file-transfer/tests/cpp/wx-transfer-context-test.cpp',
      link_with: wx_files, dependencies: [wxgtk_dep])
    test('wx-transfer-context', find_program('xvfb-run'),
      args: ['-a', wx_transfer_context_test], timeout: 30)
    wx_transfer_queue_test = executable('wx-transfer-queue-test',
      ['../elder-terms-file-transfer/tests/cpp/wx-transfer-queue-test.cpp', 'src/wx/terminal-caption-gtk.cpp'],
      include_directories: include_directories('../shared'),
      link_with: [wx_files, wx_launcher_library], dependencies: wx_terminal_deps)
    test('wx-transfer-queue', find_program('xvfb-run'),
      args: ['-a', wx_transfer_queue_test], timeout: 30)
    wx_transfer_layout_test = executable('wx-transfer-layout-test',
      ['../elder-terms-file-transfer/tests/cpp/wx-transfer-layout-test.cpp', 'src/wx/terminal-caption-gtk.cpp'],
      include_directories: include_directories('../shared'),
      link_with: [wx_files, wx_launcher_library], dependencies: wx_terminal_deps)
    test('wx-transfer-layout', find_program('xvfb-run'),
      args: ['-a', wx_transfer_layout_test], timeout: 30)
    wx_transfer_refresh_test = executable('wx-transfer-refresh-test',
      ['../elder-terms-file-transfer/tests/cpp/wx-transfer-refresh-test.cpp', 'src/wx/terminal-caption-gtk.cpp'],
      include_directories: include_directories('../shared'),
      link_with: [wx_files, wx_launcher_library], dependencies: wx_terminal_deps)
    test('wx-transfer-refresh', find_program('xvfb-run'),
      args: ['-a', wx_transfer_refresh_test], timeout: 30)
    wx_modem_test = executable('wx-modem-test', 'tests/cpp/wx-modem-transfer-test.cpp',
      cpp_args: ['-I' + libxyzm_include_dir], link_with: wx_modem, dependencies: [cardio_dep])
    test('wx-modem-stream', wx_modem_test)
    wx_transfer_mode_test = executable('wx-terminal-transfer-mode-test',
      ['tests/wx-terminal-transfer-mode-test.cpp', 'src/wx/wx-terminal-transfer-dialog.cpp'],
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep])
    test('wx-terminal-transfer-mode', wx_transfer_mode_test)
    test('wx-terminal-paste', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-paste.sh'), wx_terminal, clipboard_write_helper], timeout: 35)
    test('wx-terminal-log-actions', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-log-actions.sh'), wx_terminal], timeout: 35)
    test('wx-terminal-startup', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-startup.sh'), wx_terminal], timeout: 45)
    test('wx-file-settings', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-file-settings.sh'), wx_terminal], timeout: 35)
    wx_file_source = executable('wx-terminal-file-source', 'tests/wx-terminal-file-source.cpp', dependencies: wxgtk_dep)
    test('wx-terminal-file-drop', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-text-file.sh'), wx_terminal, wx_file_source], timeout: 35)
    test('wx-terminal-text-file', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-text-file.sh'), wx_terminal], timeout: 35)
    test('wx-terminal-keybindings', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-keybindings.sh'), wx_terminal], timeout: 35)
    test('wx-terminal-settings', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-settings.sh'), wx_terminal], timeout: 35)
    test('wx-terminal-reconnect', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-reconnect.sh'), wx_terminal], timeout: 30)
    if find_program('socat', required: false).found()
      test('wx-terminal-break-key', find_program('xvfb-run'),
        args: ['-a', 'bash', files('tests/wx-terminal-break-key.sh'), wx_terminal], timeout: 35)
      test('wx-terminal-remote-close', find_program('xvfb-run'),
        args: ['-a', 'bash', files('tests/wx-terminal-remote-close.sh'), wx_terminal], timeout: 35)
    endif
    test('wx-terminal-color-bell', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-color-bell.sh'), wx_terminal], timeout: 40)
    if find_program('kwin_x11', required: false).found() and find_program('dbus-run-session', required: false).found()
      test('wx-terminal-blur', find_program('bash'),
        args: [files('tests/wx-terminal-blur.sh'), wx_terminal], timeout: 60)
    endif
    test('wx-terminal-appearance', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-appearance.sh'), wx_terminal], timeout: 40)
    test('wx-terminal-exterior', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-exterior.sh'), wx_terminal], timeout: 30)
    test('wx-terminal-actions', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-actions.sh'), wx_terminal], timeout: 30)
    test('wx-terminal-profile', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-profile.sh'), wx_terminal], timeout: 30)
  endif
  if get_option('build_tests') and find_program('xvfb-run', required: false).found() and find_program('xdotool', required: false).found() and find_program('xprop', required: false).found()
    if find_program('socat', required: false).found()
      if find_program('rz', required: false).found() and find_program('sz', required: false).found()
        test('wx-terminal-modem-chooser', find_program('xvfb-run'),
          args: ['-a', 'bash', files('tests/wx-terminal-modem-chooser.sh'), wx_terminal], timeout: 65)
        test('wx-terminal-modem-menu', find_program('xvfb-run'),
          args: ['-a', 'bash', files('tests/wx-terminal-modem-chooser.sh'), wx_terminal, '--menu'], timeout: 65)
        test('wx-terminal-modem-drop', find_program('xvfb-run'),
          args: ['-a', 'bash', files('tests/wx-terminal-modem-chooser.sh'), wx_terminal, '--drop', wx_file_source], timeout: 65)
        test('wx-terminal-zmodem-auto', find_program('xvfb-run'),
          args: ['-a', 'bash', files('tests/wx-terminal-zmodem-auto.sh'), wx_terminal], timeout: 65)
        test('wx-terminal-modem', find_program('xvfb-run'),
          args: ['-a', files('tests/wx-terminal-modem.sh'), wx_terminal], timeout: 180)
      endif
      test('wx-terminal-telnet', find_program('xvfb-run'),
        args: ['-a', files('tests/wx-terminal-telnet.sh'), wx_terminal], timeout: 45)
      test('wx-terminal-inherited-port', find_program('xvfb-run'),
        args: ['-a', files('tests/wx-terminal-telnet.sh'), wx_terminal, '--launcher'], timeout: 45)
    endif
    test('wx-terminal-serial', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-serial.sh'), wx_terminal, serial_pty_helper], timeout: 45)
    if find_program('kwin_x11', required: false).found() and find_program('import', required: false).found() and find_program('dbus-run-session', required: false).found()
      test('wx-terminal-focus', find_program('xvfb-run'),
        args: ['-a', '-s', '-screen 0 2100x1100x24', 'dbus-run-session',
               '--config-file=' + meson.current_source_dir() / 'tests/wx-session-bus.conf', '--',
               files('tests/wx-terminal-focus.sh'), wx_terminal], timeout: 45)
    endif
    test('wx-launcher-session', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-launcher-session.sh'), wx_terminal], timeout: 30)
    test('wx-local-launcher', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-local-launcher.sh'), wx_terminal], timeout: 30,
      env: ['G_DEBUG=fatal-criticals'])
    test('wx-remote-launcher', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-remote-launcher.sh'), wx_terminal], timeout: 30)
    test('wx-ftp-launcher', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-ftp-launcher.sh'), wx_terminal], timeout: 40)
    test('wx-http-launcher', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-http-launcher.sh'), wx_terminal], timeout: 55)
    test('wx-nfs-launcher', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-nfs-launcher.sh'), wx_terminal], timeout: 55)
    test('wx-smb-launcher', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-smb-launcher.sh'), wx_terminal], timeout: 55)
    if find_program('podman', required: false).found()
      foreach version : ['1', '2', '3']
        test('wx-smb' + version, find_program('xvfb-run'),
          args: ['-a', files('tests/wx-terminal-smb.sh'), wx_terminal, version],
          depends: wx_smb1_worker, is_parallel: false, timeout: 120)
      endforeach
      if find_program('qemu-system-x86_64', required: false).found() and import('fs').exists('/dev/kvm')
        foreach version : ['2', '3', '4']
          test('wx-nfs' + version, find_program('node'),
            args: [files('../elder-terms-file-transfer/tests/nfs/run-vm.mts'),
                   '--ui-window-only', '--ui-version=' + version],
            env: ['ELDER_NFS_WX_TERMINAL=' + wx_terminal.full_path()],
            depends: wx_terminal, is_parallel: false, timeout: 300)
        endforeach
      endif
    endif
    foreach scenario : [['http', 'download'], ['http', 'cancel'], ['https', 'approve'],
                        ['http', 'context-file'], ['http', 'context-directory'], ['http', 'context-expand'],
                        ['https', 'cancel'], ['https', 'reject'], ['webdav', 'roundtrip'],
                        ['webdav', 'cancel'], ['webdav', 'collision'], ['http', 'readonly']]
      test('wx-' + scenario[0] + '-' + scenario[1], find_program('xvfb-run'),
        args: ['-a', find_program('node').full_path(), files('tests/wx-terminal-web.mts'), wx_terminal] + scenario,
        timeout: 65)
    endforeach
    foreach scenario : [['none', 'approve'], ['none', 'tree'], ['none', 'drag'], ['none', 'manage'], ['none', 'conflict'], ['none', 'cancel'], ['none', 'login'], ['none', 'anonymous'], ['explicit', 'approve'],
                        ['explicit', 'reject'], ['explicit', 'mismatch'], ['explicit', 'cancel'],
                        ['implicit', 'trusted']]
      test('wx-ftp-' + scenario[0] + '-' + scenario[1], find_program('xvfb-run'),
        args: ['-a', files('tests/wx-terminal-ftp.sh'), wx_terminal, ftp_test_server] + scenario,
        timeout: 75)
    endforeach
    test('wx-remote-editor', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-remote-editor.sh'), wx_terminal], timeout: 30)
    wx_desktop_test = executable('wx-desktop-test',
      ['../elder-terms/tests/wx-launcher-desktop-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-desktop', wx_desktop_test)
    if find_program('kwin_x11', required: false).found() and find_program('dbus-run-session', required: false).found() and find_program('xprop', required: false).found()
      test('wx-terminal-drag-tab', find_program('bash'),
        args: [files('tests/wx-terminal-dock.sh'), wx_terminal, '--tab'], timeout: 50)
      if find_program('socat', required: false).found()
        foreach scenario : ['telnet', 'reject']
          test('wx-terminal-dock-' + scenario, find_program('bash'),
            args: [files('tests/wx-terminal-dock.sh'), wx_terminal, '--' + scenario], timeout: 50)
        endforeach
      endif
      test('wx-terminal-dock', find_program('bash'),
        args: [files('tests/wx-terminal-dock.sh'), wx_terminal], timeout: 50)
    endif
    if find_program('xmessage', required: false).found()
      test('wx-terminal-desktop', find_program('xvfb-run'),
        args: ['-a', files('tests/wx-terminal-desktop.sh'), wx_terminal], timeout: 35)
    endif
    wx_ports_test = executable('wx-serial-ports-test',
      ['../elder-terms/tests/wx-serial-ports-test.cpp', '../elder-terms/src/wx-serial-ports.cpp'])
    test('wx-serial-ports', wx_ports_test)
    wx_selector_test = executable('wx-serial-selector-test',
      ['../elder-terms/tests/wx-serial-selector-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-serial-selector', find_program('xvfb-run'),
      args: ['-a', wx_selector_test], timeout: 30)
    wx_connection_list_test = executable('wx-connection-list-test',
      ['../elder-terms/tests/wx-connection-list-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-connection-list', wx_connection_list_test)
    test('wx-connection-list-ui', find_program('xvfb-run'),
      args: ['-a', 'bash', files('../elder-terms/tests/wx-connection-list-ui.sh'), wx_terminal], timeout: 45)
    wx_launcher_drafts_test = executable('wx-launcher-drafts-test',
      ['../elder-terms/tests/wx-launcher-drafts-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-icon', find_program('xvfb-run'),
      args: ['-a', 'bash', files('../elder-terms/tests/wx-launcher-icon.sh'), wx_terminal], timeout: 30)
    test('wx-launcher-language', find_program('xvfb-run'),
      args: ['-a', 'bash', files('../elder-terms/tests/wx-launcher-language.sh'), wx_terminal], timeout: 30)
    test('wx-launcher-drafts', find_program('xvfb-run'),
      args: ['-a', wx_launcher_drafts_test], timeout: 30)
    wx_launcher_themes_test = executable('wx-launcher-themes-test',
      ['../elder-terms/tests/wx-launcher-themes-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-themes', find_program('xvfb-run'),
      args: ['-a', wx_launcher_themes_test], timeout: 30)
    wx_setting_controls_test = executable('wx-setting-controls-test',
      ['../elder-terms/tests/wx-setting-controls-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-setting-controls-ja', find_program('xvfb-run'),
      args: ['-a', wx_setting_controls_test, '--ja'], timeout: 30,
      env: ['NO_AT_BRIDGE=1', 'G_DEBUG=fatal-warnings'])
    test('wx-setting-controls', find_program('xvfb-run'),
      args: ['-a', wx_setting_controls_test], timeout: 30)
    wx_address_chooser_test = executable('wx-address-chooser-test',
      ['../elder-terms/tests/wx-address-chooser-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-address-chooser', find_program('xvfb-run'),
      args: ['-a', wx_address_chooser_test], timeout: 25)
    wx_launcher_new_window_test = executable('wx-launcher-new-window-test',
      ['../elder-terms/tests/wx-launcher-new-window-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-new-window', find_program('xvfb-run'),
      args: ['-a', wx_launcher_new_window_test], timeout: 30)
    wx_launcher_tray_test = executable('wx-launcher-tray-test',
      ['../elder-terms/tests/wx-launcher-tray-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-tray', find_program('xvfb-run'),
      args: ['-a', wx_launcher_tray_test], timeout: 30,
      env: ['DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/elder-terms-wx-tray-no-bus', 'NO_AT_BRIDGE=1'])
    wx_launcher_about_test = executable('wx-launcher-about-test',
      ['../elder-terms/tests/wx-launcher-about-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-about', find_program('xvfb-run'),
      args: ['-a', wx_launcher_about_test], timeout: 30,
      env: ['DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/elder-terms-wx-tray-no-bus', 'NO_AT_BRIDGE=1'])
    wx_launcher_rules_test = executable('wx-launcher-rules-test',
      ['../elder-terms/tests/wx-launcher-rules-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-rules', find_program('xvfb-run'),
      args: ['-a', wx_launcher_rules_test], timeout: 30)
    wx_launcher_settings_test = executable('wx-launcher-settings-test',
      ['../elder-terms/tests/wx-launcher-settings-test.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-settings', find_program('xvfb-run'),
      args: ['-a', wx_launcher_settings_test], timeout: 30)
    wx_launcher_connect_enabled = executable('wx-launcher-connect-enabled',
      ['tests/wx-launcher-connect-enabled.cpp'], link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep])
    test('wx-launcher-connect-enabled', find_program('xvfb-run'),
      args: ['-a', wx_launcher_connect_enabled], timeout: 30)
    if find_program('/usr/sbin/sshd', required: false).found() and find_program('socat', required: false).found() and find_program('ssh-keygen', required: false).found()
      test('wx-terminal-ssh', find_program('xvfb-run'),
        args: ['-a', files('tests/wx-terminal-ssh.sh'), wx_terminal], timeout: 45)
      if find_program('/usr/lib/openssh/sftp-server', required: false).found()
        test('wx-standalone-sftp', find_program('xvfb-run'),
          args: ['-a', files('tests/wx-terminal-ssh.sh'), wx_terminal, '--standalone-sftp'], timeout: 40)
        foreach mode : ['none', 'explicit']
          test('wx-ftp-' + mode + '-gateway', find_program('xvfb-run'),
            args: ['-a', files('tests/wx-terminal-ftp.sh'), wx_terminal, ftp_test_server, mode, 'gateway'],
            timeout: 75)
        endforeach
        test('wx-file-gateway', find_program('xvfb-run'),
          args: ['-a', 'bash', files('tests/wx-file-gateway.sh'), wx_terminal], timeout: 40)
        test('wx-orphan-sftp', find_program('xvfb-run'),
          args: ['-a', files('tests/wx-terminal-ssh.sh'), wx_terminal, '--orphan-sftp'], timeout: 40)
        test('wx-terminal-sftp', find_program('xvfb-run'),
          args: ['-a', files('tests/wx-terminal-ssh.sh'), wx_terminal, '--sftp'], timeout: 65)
      endif
    endif
    wx_refuse = executable('wx-terminal-refuse',
      wx_shell_sources + ['tests/wx-terminal-refuse.cpp'], include_directories: include_directories('../shared'), link_with: wx_launcher_library,
      dependencies: [boxrig_runtime_dep, wxgtk_dep, connection_ui_dep, elder_terms_launcher_x11_dep] + wx_dock_deps)
    test('wx-terminal-refuse', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-refuse.sh'), wx_refuse], timeout: 30)
    test('wx-terminal-zoom', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-zoom.sh'), wx_terminal], timeout: 30)
    test('wx-terminal-group-keys', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-group-keys.sh'), wx_terminal], timeout: 40)
    test('wx-terminal-group-locked', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-group-keys.sh'), wx_terminal, '--locked'], timeout: 30)
    wx_atspi = dependency('atspi-2', required: false)
    if wx_atspi.found() and find_program('dbus-run-session', required: false).found()
      wx_labels = executable('wx-visible-labels', 'tests/wx-visible-labels.c', dependencies: [wx_atspi, dependency('gobject-2.0')])
      test('wx-terminal-information-ja', find_program('xvfb-run'),
        args: ['-a', 'dbus-run-session', '--', 'bash', files('tests/wx-terminal-information.sh'), wx_terminal, wx_labels, '--ja'], timeout: 30)
      test('wx-terminal-information', find_program('xvfb-run'),
        args: ['-a', 'dbus-run-session', '--', 'bash', files('tests/wx-terminal-information.sh'), wx_terminal, wx_labels], timeout: 30)
    endif
    test('wx-launcher-hotkey-setup', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-launcher-hotkey-setup.sh'), wx_terminal, etctl], timeout: 35)
    test('wx-launcher-connection-hotkeys', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-launcher-connection-hotkeys.sh'), wx_terminal], timeout: 45)
    test('wx-launcher-control', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-launcher-control.sh'), wx_terminal, etctl], timeout: 45)
    test('wx-terminal-join', find_program('xvfb-run'),
      args: ['-a', 'bash', files('tests/wx-terminal-join.sh'), wx_terminal], timeout: 40)
    test('wx-terminal-tabs', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-tabs.sh'), wx_terminal], timeout: 60)
    if find_program('ffmpeg', required: false).found()
      test('wx-terminal-indicators', find_program('xvfb-run'),
        args: ['-a', files('tests/wx-terminal-indicators.sh'), wx_terminal], timeout: 30)
    endif
    test('wx-terminal-compact', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-compact.sh'), wx_terminal], timeout: 30)
    test('wx-terminal-move', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal.sh'), wx_terminal], timeout: 30)
    test('wx-terminal-menus', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-menus.sh'), wx_terminal, clipboard_write_helper], timeout: 30)
    test('wx-terminal-clipboard', find_program('xvfb-run'),
      args: ['-a', files('tests/wx-terminal-clipboard.sh'), wx_terminal,
             clipboard_write_helper, clipboard_read_helper], timeout: 30)
  endif
  if get_option('build_tests') and find_program('xvfb-run', required: false).found() and find_program('xdotool', required: false).found() and find_program('xwininfo', required: false).found() and find_program('weston', required: false).found()
    test('wx-terminal-wayland-background', find_program('xvfb-run'),
      args: ['-a', '-s', '-screen 0 1320x840x24', 'bash', files('tests/wx-terminal-wayland-background.sh'), wx_terminal],
      timeout: 25)
    test('wx-terminal-wayland', find_program('xvfb-run'),
      args: ['-a', '-s', '-screen 0 3240x1400x24', files('tests/wx-terminal-wayland.sh'), wx_terminal],
      timeout: 30)
    if find_program('/usr/sbin/sshd', required: false).found() and find_program('socat', required: false).found() and find_program('ssh-keygen', required: false).found() and find_program('/usr/lib/openssh/sftp-server', required: false).found()
      test('wx-terminal-wayland-ssh-sftp', find_program('xvfb-run'),
        args: ['-a', '-s', '-screen 0 3240x1400x24', files('tests/wx-terminal-wayland-ssh-sftp.sh'), wx_terminal],
        timeout: 75)
    endif
  endif
endif

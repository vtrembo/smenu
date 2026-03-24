project('smenu', 'c',
  version: '0.1.0',
  default_options: [
    'c_std=c11',
    'warning_level=2',
    'werror=true',
  ],
)

cc = meson.get_compiler('c')

add_project_arguments(
  cc.get_supported_arguments(
    '-Wno-unused-parameter',
  ),
  '-D_GNU_SOURCE',
  language: 'c',
)

# Dependencies
wayland_client = dependency('wayland-client')
wayland_protos  = dependency('wayland-protocols')
xkbcommon       = dependency('xkbcommon')
pangocairo      = dependency('pangocairo')
cairo           = dependency('cairo')
math_lib        = cc.find_library('m', required: false)
rt_lib          = cc.find_library('rt', required: false)
librsvg         = dependency('librsvg-2.0', required: false)

if librsvg.found()
  add_project_arguments('-DHAVE_LIBRSVG', language: 'c')
endif

# wayland-scanner
wl_scanner_dep  = dependency('wayland-scanner', native: true)
wl_scanner      = find_program(wl_scanner_dep.get_variable('wayland_scanner'))
wl_proto_dir    = wayland_protos.get_variable('pkgdatadir')

# Protocol code generation
protocols_spec = {
  'xdg-shell':
    wl_proto_dir / 'stable' / 'xdg-shell' / 'xdg-shell.xml',
  'wlr-layer-shell-unstable-v1':
    meson.project_source_root() / 'protocols' / 'wlr-layer-shell-unstable-v1.xml',
  'fractional-scale-v1':
    wl_proto_dir / 'staging' / 'fractional-scale' / 'fractional-scale-v1.xml',
  'viewporter':
    wl_proto_dir / 'stable' / 'viewporter' / 'viewporter.xml',
}

protocol_sources = []
protocol_headers = []

foreach name, xml : protocols_spec
  protocol_headers += custom_target(
    name + '-client-header',
    input: xml,
    output: name + '-client-protocol.h',
    command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  protocol_sources += custom_target(
    name + '-private-code',
    input: xml,
    output: name + '-protocol.c',
    command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )
endforeach

sources = files(
  'src/main.c',
  'src/pool.c',
  'src/wayland.c',
  'src/input.c',
  'src/unicode.c',
  'src/fuzzy.c',
  'src/config.c',
  'src/render.c',
  'src/desktop.c',
  'src/icons.c',
)

smenu_deps = [wayland_client, xkbcommon, pangocairo, cairo, math_lib, rt_lib]
if librsvg.found()
  smenu_deps += librsvg
endif

smenu_exe = executable('smenu',
  sources + protocol_sources + protocol_headers,
  dependencies: smenu_deps,
  include_directories: include_directories('build'),
  install: true,
)

# Install wrapper scripts
install_data('scripts/smenu-clipboard',
  install_dir: get_option('bindir'),
  install_mode: 'rwxr-xr-x',
)
install_data('scripts/smenu-launcher',
  install_dir: get_option('bindir'),
  install_mode: 'rwxr-xr-x',
)

# Install default theme
install_data('data/themes/catppuccin-mocha.conf',
  install_dir: get_option('datadir') / 'smenu' / 'themes',
)

# Quality tools
clang_tidy = find_program('clang-tidy', required: false)
if clang_tidy.found()
  run_target('clang-tidy',
    command: [
      clang_tidy,
      '-p', meson.project_build_root(),
    ] + sources,
  )
endif

cppcheck_prog = find_program('cppcheck', required: false)
if cppcheck_prog.found()
  run_target('cppcheck',
    command: [
      cppcheck_prog,
      '--enable=warning,style,performance',
      '--suppress=missingIncludeSystem',
      '--project=' + meson.project_build_root() / 'compile_commands.json',
      '--error-exitcode=1',
      '--quiet',
    ],
  )
endif

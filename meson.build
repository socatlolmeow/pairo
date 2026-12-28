project(
  'pairo',
  'c',
  meson_version : '>= 1.3.0',
  version : '0.1',
  default_options : ['warning_level=3'],
)

dependencies = [
  dependency('gtk4'),
]

sources = [
  'src/main.c',
]

executable(
  'pairo',
  sources,
  dependencies : dependencies,
  install : true,
)
test_include = include_directories('../src/backend')

test_ask_text = executable('test-ask-text', ['test-ask-text.c', '../src/stamp-ask-text.c'],
  dependencies: dependency('glib-2.0'),
  include_directories: include_directories('../src'),
)
test('ask-text', test_ask_text)

test_ask_items = executable('test-ask-items', ['test-ask-items.c', '../src/stamp-ask-items.c'],
  dependencies: [dependency('glib-2.0'), dependency('gio-2.0')],
  include_directories: include_directories('../src'),
)
test('ask-items', test_ask_items)

test_ask_tools = executable('test-ask-tools', ['test-ask-tools.vala', ask_tools_source],
  dependencies: [dependency('gio-2.0'), dependency('marble-core-1'), dependency('json-glib-1.0')],
  build_by_default: false,
)
test('ask-tools', test_ask_tools)

# These need the backend or the whole app
if get_option('app')
  foreach name : ['conversation-query', 'account-manager']
    test_exe = executable('test-' + name, 'test-' + name + '.c',
      dependencies: [stamp_backend_dep, config_h],
      include_directories: test_include,
    )
    test(name, test_exe)
  endforeach

  # A window for checking Ask off-screen against a stand-in model service (see ask-harness.c); not installed
  ask_harness = executable('ask-harness',
    ['ask-harness.c', '../src/stamp-ask-reader.c', '../src/stamp-ask-text.c', '../src/stamp-ask-items.c', '../src/stamp-ask-items-eds.c', '../src/stamp-ask-writer.c', '../src/stamp-webview.c', stamp_resources],
    dependencies: [dependency('gtk4'), dependency('libadwaita-1', version: '>= 1.4'), dependency('webkitgtk-6.0'),
                   ask_tools_dep, dependency('marble-7'), dependency('marble-core-1'), dependency('json-glib-1.0'),
                   dependency('libecal-2.0'), dependency('libedataserver-1.2'), config_h],
    include_directories: include_directories('../src'),
  )
endif

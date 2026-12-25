# Has to come before the first target below, as meson requires of project arguments
if get_option('app') and dependency('libical-glib').version().version_compare('< 3.99')
  add_project_arguments('-include', meson.current_source_dir() / 'compat' / 'stamp-ical3.h', language: 'c')
endif

# Needs Marble with the tools API (use_tools, packs with `exclude`, context_source, private_content): oculus-marble 1.4.0 or later
# (its pkg-config files do not carry that version, so it cannot be asked for here). json-glib is in the Vala library's dependencies:
# marble-core's vapi exposes its types.
# The packs and providers Marble's tools ask for are written in Vala; the C panels call this (stamp-ask-tools.h)
ask_tools_source = files('stamp-ask-tools.vala') # also built into its test

ask_tools_lib = static_library('stamp-ask-tools', ask_tools_source,
  dependencies: [dependency('glib-2.0'), dependency('gobject-2.0'), dependency('gio-2.0'),
                 dependency('marble-core-1'), dependency('json-glib-1.0')],
  vala_header: 'stamp-ask-tools.h',
)
ask_tools_dep = declare_dependency(link_with: ask_tools_lib, include_directories: include_directories('.'))

if not get_option('app')
  subdir_done()
endif

types_headers = [
  'views/contact/contact-list/stamp-contact-list.h'
]

enums = gnome.mkenums_simple('stamp-type-builtins',
  sources: types_headers
)

stamp_sources = [
  'main.c',
  'stamp-application.c',
  'stamp-ask-items.c',
  'stamp-ask-items-eds.c',
  'stamp-ask-reader.c',
  'stamp-ask-text.c',
  'stamp-ask-writer.c',
  'stamp-credentials-prompter.c',
  'stamp-preferences.c',
  'stamp-preferences-account.c',
  'stamp-preferences-out-of-office.c',
  'stamp-preferences-signatures.c',
  'stamp-paned.c',
  'stamp-input-helpers.c',
  'stamp-time-helpers.c',
  'stamp-ui-helpers.c',
  'stamp-webview.c',
  'stamp-window.c',
  'views/stamp-avatar-loader.c',
  'views/stamp-header-bar.c',
  'views/stamp-item.c',
  'views/stamp-tag.c',
  'views/stamp-rich-text-editor.c',
  'views/stamp-date-time-picker.c',
  'views/contact/stamp-contact-details.c',
  'views/contact/stamp-contact-view.c',
  'views/contact/contact-list/stamp-contact-item.c',
  'views/contact/contact-list/stamp-contact-list.c',
  'views/contact/contact-list/stamp-contact-row.c',
  'views/contact/book-list/stamp-book-account-item.c',
  'views/contact/book-list/stamp-book-item.c',
  'views/contact/book-list/stamp-book-list.c',
  'views/contact/book-list/stamp-book-row.c',
  'views/mail/stamp-mail-view.c',
  'views/mail/conversation-list/stamp-conversation-item.c',
  'views/mail/conversation-list/stamp-conversation-list.c',
  'views/mail/conversation-list/stamp-conversation-list-store.c',
  'views/mail/conversation-list/stamp-conversation-row.c',
  'views/mail/composer/stamp-composer.c',
  'views/mail/composer/stamp-composer-from.c',
  'views/mail/composer/stamp-contact-completion.c',
  'views/mail/folder-list/stamp-account-item.c',
  'views/mail/folder-list/stamp-collection-item.c',
  'views/mail/folder-list/stamp-folder-item.c',
  'views/mail/folder-list/stamp-folder-list.c',
  'views/mail/folder-list/stamp-folder-row.c',
  'views/mail/message-list/stamp-attachment-button.c',
  'views/mail/message-list/stamp-message-list.c',
  'views/mail/message-list/stamp-message-list-item.c',
  'views/mail/message-list/stamp-meeting-details.c',
  'views/mail/message-list/stamp-message-header.c',
  enums,
]

blueprint_input = files(
  'shortcuts-dialog.blp',
  'stamp-preferences.blp',
  'stamp-preferences-account.blp',
  'stamp-preferences-out-of-office.blp',
  'stamp-preferences-account-editor.blp',
  'stamp-preferences-signatures.blp',
  'stamp-preferences-signatures-editor.blp',
  'stamp-window.blp',
  'views/stamp-header-bar.blp',
  'views/stamp-tag.blp',
  'views/stamp-rich-text-editor.blp',
  'views/stamp-date-time-picker.blp',
  'views/contact/stamp-contact-details.blp',
  'views/contact/stamp-contact-view.blp',
  'views/contact/contact-list/stamp-contact-list.blp',
  'views/contact/contact-list/stamp-contact-row.blp',
  'views/contact/book-list/stamp-book-list.blp',
  'views/contact/book-list/stamp-book-row.blp',
  'views/mail/stamp-mail-view.blp',
  'views/mail/conversation-list/stamp-conversation-list.blp',
  'views/mail/conversation-list/stamp-conversation-row.blp',
  'views/mail/composer/stamp-composer.blp',
  'views/mail/composer/stamp-contact-completion.blp',
  'views/mail/folder-list/stamp-folder-list.blp',
  'views/mail/folder-list/stamp-folder-row.blp',
  'views/mail/message-list/stamp-attachment-button.blp',
  'views/mail/message-list/stamp-message-header.blp',
  'views/mail/message-list/stamp-message-list.blp',
  'views/mail/message-list/stamp-message-list-item.blp',
  'views/mail/message-list/stamp-meeting-details.blp',
)

if get_option('calendar')
  blueprint_input += files('views/calendar/stamp-calendar-view.blp')
endif

blueprints = custom_target('blueprints',
  input: blueprint_input,
  output: '.',
  command: [find_program('blueprint-compiler'), 'batch-compile', '@OUTPUT@', '@CURRENT_SOURCE_DIR@', '@INPUT@'],
)

backend_sources = files(
  'backend/stamp-account.c',
  'backend/stamp-account-manager.c',
  'backend/stamp-folder-watcher.c',
  'backend/stamp-thread-tree.c',
  'backend/stamp-conversation-query.c',
  'backend/stamp-mail-move.c',
  'backend/stamp-bimi.c',
  'backend/stamp-category.c',
  'backend/stamp-crypto-keys.c',
  'backend/stamp-helper.c',
  'backend/stamp-m365-calendar.c',
  'backend/stamp-meeting-response.c',
  'backend/stamp-mime-parser.c',
  'backend/stamp-out-of-office.c',
  'backend/stamp-photo-cache.c',
  'backend/stamp-scheduler.c',
  'backend/stamp-session.c',
  'backend/stamp-settings.c',
  'backend/stamp-signature.c',
  'backend/stamp-signature-store.c',
)

backend_deps = [
  dependency('libical-glib'),
  dependency('gio-unix-2.0'),
  dependency('camel-1.2', version: '>= 3.28'),
  dependency('evolution-ews', version: '>= 3.62.2'),
  dependency('evolution-microsoft365'),
  dependency('libsoup-3.0'),
  dependency('libedataserver-1.2'),
  dependency('libebook-1.2'),
  dependency('libedata-book-1.2'),
  dependency('libebook-contacts-1.2'),
  dependency('libpsl'),
  dependency('nss'),
  dependency('gpgme'),
  dependency('gdk-pixbuf-2.0'),
  cc.find_library('resolv'),
  cc.find_library('m'),
]

libstamp_backend = static_library('stamp-backend',
  backend_sources,
  dependencies: [backend_deps, config_h],
  include_directories: include_directories('.', 'backend'),
)

stamp_backend_dep = declare_dependency(
  link_with: libstamp_backend,
  dependencies: backend_deps,
  include_directories: include_directories('backend'),
)

stamp_deps = [
  ask_tools_dep,
  dependency('gtk4'),
  dependency('gio-unix-2.0'),
  dependency('libadwaita-1', version: '>= 1.4'),
  dependency('granite-7', version: '>= 7.7.0'),
  dependency('marble-7'), # the Ask panel (ADR 0041)
  dependency('marble-core-1'),
  dependency('json-glib-1.0'),
  dependency('libecal-2.0'),
  dependency('gsettings-desktop-schemas'),
  dependency('gstreamer-1.0'),
  dependency('libedataserverui4-1.0'),
  dependency('libportal-gtk4', version: '>= 0.6'),
  dependency('webkitgtk-6.0'),
]

if get_option('calendar')
  stamp_deps += dependency('gcal-1', fallback: ['gnome-calendar', 'libgcal_dep'])
  stamp_sources += [
    'views/calendar/stamp-calendar-view.c',
    'views/calendar/stamp-calendar-list.c',
  ]
endif

stamp_resources = gnome.compile_resources('stamp-resources',
  'stamp.gresource.xml',
  c_name: 'stamp',
  dependencies: [blueprints, appstream_file],
)

stamp_sources += stamp_resources

stamp_includes = include_directories(
  '.',
  'backend',
  'views',
  'views/calendar',
  'views/contact',
  'views/contact/book-list',
  'views/contact/contact-list',
  'views/mail',
  'views/mail/composer',
  'views/mail/folder-list',
  'views/mail/conversation-list',
  'views/mail/message-list',
)

if get_option('calendar')
  stamp_sources += gnome.compile_resources('stamp-calendar-resources',
    'stamp-calendar.gresource.xml',
    c_name: 'stamp_calendar',
    dependencies: [blueprints],
  )
endif

executable('stamp', stamp_sources,
  dependencies: [stamp_deps, stamp_backend_dep, config_h],
  include_directories: stamp_includes,
       install: true,
)

subdir('web-process-extension')

application_id = 'com.oculusdesktop.stamp'

scalable_dir = 'hicolor' / 'scalable' / 'apps'
scalable_icon = application_id + (get_option('devel') ? '.Devel' : '')
install_data(
  scalable_dir / ('@0@.svg').format(scalable_icon),
  rename: ('@0@.svg').format(application_id),
  install_dir: get_option('datadir') / 'icons' / scalable_dir
)

symbolic_dir = 'hicolor' / 'symbolic' / 'apps'
install_data(
  symbolic_dir / ('@0@-symbolic.svg').format(application_id),
  install_dir: get_option('datadir') / 'icons' / symbolic_dir
)

# The archive action icon elementary Mail ships, which the elementary theme lacks
foreach size : ['16', '24']
  install_data(
    'elementary-mail' / 'mail-archive-' + size + '.svg',
    rename: 'mail-archive.svg',
    install_dir: get_option('datadir') / 'icons' / 'hicolor' / size + 'x' + size / 'actions',
  )
endforeach

# The tab icons: elementary Mail's and Calendar's app icons, private to this app
foreach name : ['mail', 'calendar']
  foreach size : ['24', '32']
    install_data(
      'elementary-mail' / 'tab-' + name + '-' + size + '.svg',
      rename: 'stamp-tab-' + name + '.svg',
      install_dir: get_option('datadir') / 'icons' / 'hicolor' / size + 'x' + size / 'actions',
    )
  endforeach
endforeach

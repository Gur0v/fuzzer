project('fuzzer', ['c', 'cpp'], version: '0.1.0', default_options: ['c_std=c11', 'cpp_std=c++17', 'warning_level=2'])

deps = [dependency('x11'), dependency('xrandr'), dependency('cairo'), dependency('librsvg-2.0', version: '>=2.46'),
        dependency('pangocairo'), dependency('pangoft2'), dependency('fontconfig'), dependency('glib-2.0'), dependency('fcft'),
        dependency('pixman-1'), dependency('tllist'), dependency('threads')]
upstream = meson.current_source_dir() / 'upstream/fuzzel'
patched = custom_target('fuzzel-adapted',
    input: ['patches/fuzzel.patch', 'upstream/fuzzel/application.c',
            'upstream/fuzzel/application.h', 'upstream/fuzzel/xdg.c', 'upstream/fuzzel/xdg.h', 'upstream/fuzzel/icon.h'],
    output: ['application.c', 'application.h', 'xdg.c', 'xdg.h', 'icon.h'],
    command: ['sh', files('prepare-fuzzel.sh'), upstream, meson.current_source_dir() / 'patches/fuzzel.patch', '@OUTDIR@'])
core = files('desktop.c', 'matcher.c', 'upstream/fuzzel/char32.c',
             'upstream/fuzzel/debug.c', 'upstream/fuzzel/log.c',
             'upstream/fuzzel/xmalloc.c', 'upstream/fuzzel/xsnprintf.c')
fuzzer = executable('fuzzer', ['main.cpp', 'ui.cpp', 'icon.cpp', 'config.cpp', 'history.cpp', core, patched], dependencies: deps,
           include_directories: include_directories('.', 'upstream/fuzzel'),
           c_args: ['-D_GNU_SOURCE'], install: true)
matcher_test = executable('test-matcher', ['test_matcher.c', 'matcher.c'], c_args: ['-UNDEBUG'])
test('matcher', matcher_test)
search_test = executable('test-search', ['test_search.cpp', 'matcher.c'], dependencies: dependency('glib-2.0'), cpp_args: ['-UNDEBUG'])
test('search', search_test)
icon_test = executable('test-icon', ['test_icon.cpp', 'icon.cpp'], dependencies: [dependency('cairo'), dependency('librsvg-2.0', version: '>=2.46')], cpp_args: ['-UNDEBUG'])
test('icon', icon_test)
config_test = executable('test-config', ['test_config.cpp', 'config.cpp'], cpp_args: ['-UNDEBUG'])
test('config', config_test, args: [fuzzer])
history_test = executable('test-history', ['test_history.cpp', 'history.cpp'], cpp_args: ['-UNDEBUG'])
test('history', history_test)
desktop_test = executable('test-desktop', ['test_desktop.c', 'desktop.c',
    'upstream/fuzzel/char32.c', 'upstream/fuzzel/debug.c', 'upstream/fuzzel/log.c',
    'upstream/fuzzel/xmalloc.c', 'upstream/fuzzel/xsnprintf.c', patched],
    dependencies: deps, include_directories: include_directories('.', 'upstream/fuzzel'),
    c_args: ['-D_GNU_SOURCE', '-UNDEBUG'])
test('desktop', desktop_test)
xtst = dependency('xtst', required: false)
if xtst.found()
  x11_test = executable('test-x11', 'test_x11.cpp', dependencies: [dependency('x11'), xtst, dependency('threads')])
  test('x11', x11_test, args: [fuzzer], timeout: 45)
endif

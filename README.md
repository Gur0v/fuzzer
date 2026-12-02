# fuzzer

An X11 application launcher and dmenu-style picker inspired by [fuzzel](https://codeberg.org/dnkl/fuzzel). Written in C++ with adapted fuzzel code, it provides fuzzy search, application icons, and a compact, configurable interface.

## Features

- Discover and launch desktop applications on X11
- Search applications or pick newline-delimited input in dmenu mode
- Display PNG and SVG application icons
- Remember frequently launched applications
- Configure fonts, colors, spacing, and window dimensions

## Installation

### Dependencies

- Git, Meson, Ninja, `patch`, and C11 and C++17 compilers
- Xlib, XRandR, Cairo, Pango, Fontconfig, and GLib
- pixman, fcft, and tllist

### Build from source

```sh
git clone --recurse-submodules https://github.com/Gur0v/fuzzer.git
cd fuzzer
meson setup build --buildtype=release
meson compile -C build
meson test -C build --print-errorlogs
```

If you already cloned without submodules, run `git submodule update --init` before configuring the build. The build applies [`patches/fuzzel.patch`](patches/fuzzel.patch) to copies of upstream files in the build directory; it does not modify the submodule.

X11 interaction tests require XTest and a dedicated test display. They skip unless `DISPLAY` and `FUZZER_TEST_DISPLAY` name the same display. For example, with Xvfb running on `:99`, run `DISPLAY=:99 FUZZER_TEST_DISPLAY=:99 meson test -C build x11 --print-errorlogs`. Do not use your active desktop for these tests; they generate keyboard input.

To install with the prefix configured by Meson:

```sh
meson install -C build
```

## Usage

Launch the application picker:

```sh
fuzzer
```

Or use dmenu mode to select from standard input:

```sh
printf 'one\ntwo\nthree\n' | fuzzer --dmenu
```

| Option | Description |
| --- | --- |
| `-d`, `--dmenu` | Read entries from standard input and print the selection. |
| `-p`, `--prompt` | Set the prompt text. |
| `-l`, `--lines` | Set the number of result lines. |
| `--index` | Print the selected entry's zero-based index in dmenu mode. |
| `-i` | Accepted for dmenu compatibility; search is case-insensitive. |
| `--config` | Use a specific configuration file. |
| `-h`, `--help` | Show usage. |

Run `./build/fuzzer` instead if you have not installed it. Press Escape to cancel.

For applications that require a terminal, set `TERMINAL` to a command including its execution option, such as `xterm -e`. Use `{cmd}` as a separate argument to choose where the application command is inserted.

## Configuration

Fuzzer reads `$XDG_CONFIG_HOME/fuzzer/fuzzer.ini`, or `~/.config/fuzzer/fuzzer.ini` when `XDG_CONFIG_HOME` is unset. To get started, copy the [example configuration](fuzzer.ini) to that location:

```sh
mkdir -p "${XDG_CONFIG_HOME:-$HOME/.config}/fuzzer"
cp fuzzer.ini "${XDG_CONFIG_HOME:-$HOME/.config}/fuzzer/fuzzer.ini"
```

The example lists supported settings. The repository copy is not loaded automatically, and unsupported options produce a warning. Window corner rounding is left to the compositor.

## License and attribution

Fuzzer's original code is licensed under the [BSD 2-Clause License](LICENSE). It uses code derived from [fuzzel](https://codeberg.org/dnkl/fuzzel) under the MIT license, including the adapted matching algorithm; see [fuzzel's license](upstream/fuzzel/LICENSE). The upstream checkout also includes NanoSVG under its own [license](upstream/fuzzel/3rd-party/nanosvg/LICENSE.txt).

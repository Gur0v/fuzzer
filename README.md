# fuzzer

An X11 application launcher and dmenu-style picker inspired by [fuzzel](https://codeberg.org/dnkl/fuzzel). It supports fuzzy search, PNG and SVG icons, launch history, and configurable appearance. The C++ interface uses adapted fuzzel code for desktop discovery and matching.

## Build and install

Dependencies: Git, Meson, Ninja, `patch`, C11 and C++17 compilers, and development files for Xlib, XRandR, Cairo, librsvg 2.46+, Pango, Fontconfig, GLib, pixman, fcft, and tllist.

```sh
git clone --recurse-submodules https://github.com/Gur0v/fuzzer.git
cd fuzzer
meson setup build --buildtype=release
meson compile -C build
meson install -C build
```

If you cloned without submodules, run `git submodule update --init` before building. Meson applies [`patches/fuzzel.patch`](patches/fuzzel.patch) to build-directory copies; the upstream checkout stays unchanged.

## Usage

Run `fuzzer` to launch applications, or use dmenu mode to select from standard input:

```sh
printf 'one\ntwo\nthree\n' | fuzzer --dmenu
```

Press Escape to cancel. Run `fuzzer --help` for options. Before installing, use `./build/fuzzer` instead.

For terminal applications, set `TERMINAL` with its execution option, for example `TERMINAL='xterm -e'`. A standalone `{cmd}` argument controls where the application command is inserted.

## Configuration

Fuzzer reads `$XDG_CONFIG_HOME/fuzzer/fuzzer.ini`, or `~/.config/fuzzer/fuzzer.ini` if `XDG_CONFIG_HOME` is unset. Copy the [example configuration](fuzzer.ini) to change the defaults:

```sh
mkdir -p "${XDG_CONFIG_HOME:-$HOME/.config}/fuzzer"
cp fuzzer.ini "${XDG_CONFIG_HOME:-$HOME/.config}/fuzzer/fuzzer.ini"
```

The example lists supported settings. Unsupported options produce a warning; corner rounding is left to the compositor.

## License

Original code is licensed under the [BSD 2-Clause License](LICENSE). Adapted fuzzel code is under the [MIT license](upstream/fuzzel/LICENSE).

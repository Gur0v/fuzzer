#include "config.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unistd.h>

int main() {
    char name[] = "/tmp/fuzzer-config-XXXXXX";
    int fd = mkstemp(name);
    assert(fd >= 0);
    close(fd);
    Config c;
    assert(c.ui.font == "monospace" && c.ui.lines == 15 && c.ui.icons_enabled && c.ui.icon_theme.empty() && c.ui.colors.at("background") == "fdf6e3ff");
    {
        std::ofstream f(name);
        f << "[main]\nfont=Sans:size=12\nprompt=go> \nlines=20\nwidth=40\n"
             "horizontal-pad=2\nvertical-pad=3\ninner-pad=4\nicon-theme=Adwaita\nicons-enabled=no\n"
             "unknown=ignored\n[colors]\nbackground=11223344\n[border]\nwidth=2\nradius=5\n";
    }
    assert(load_config(c, name));
    assert(c.ui.font == "Sans:size=12" && c.ui.prompt == "go>" && c.ui.lines == 20);
    assert(c.ui.width == 40 && c.ui.hpad == 2 && c.ui.vpad == 3 && c.ui.inner_pad == 4);
    assert(c.ui.border == 2 && c.ui.icon_theme == "Adwaita" && !c.ui.icons_enabled);
    assert(c.ui.colors.at("background") == "11223344");
    {
        std::ofstream f(name);
        f << "[main]\nlines=0\nwidth=12x\nicons-enabled=maybe\n[colors]\ntext=notcolor\n";
    }
    assert(!load_config(c, name));
    assert(c.ui.lines == 20 && c.ui.width == 40 && !c.ui.icons_enabled);
    const char* args[] = {"fuzzer", "--config", name};
    std::string path;
    assert(config_path_from_args(3, args, path) && path == name);
    const char* bad[] = {"fuzzer", "--config="};
    assert(!config_path_from_args(2, bad, path));
    std::remove(name);
    assert(!load_config(c, name));
}

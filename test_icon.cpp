#include "icon.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

static void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path);
    out << text;
    assert(out.good());
}

static void icon(const fs::path& path, const char* color) {
    write(path, std::string("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'><rect width='16' height='16' fill='") + color + "'/></svg>");
}

static unsigned pixel(const char* name, const char* theme = "child") {
    cairo_surface_t* surface = load_icon(name, theme, 16);
    assert(surface);
    cairo_surface_flush(surface);
    unsigned result = *reinterpret_cast<unsigned*>(cairo_image_surface_get_data(surface));
    cairo_surface_destroy(surface);
    return result;
}

int main() {
    char tmp[] = "/tmp/fuzzer-icon-XXXXXX";
    assert(mkdtemp(tmp));
    fs::path root(tmp), first = root / "first", second = root / "second";
    setenv("HOME", root.c_str(), 1);
    setenv("XDG_DATA_HOME", first.c_str(), 1);
    setenv("XDG_DATA_DIRS", second.c_str(), 1);
    auto theme = first / "icons/child";
    write(theme / "index.theme", "[Icon Theme]\nDirectories=a,b\nInherits=parent\n[a]\nSize=16\nType=Fixed\n[b]\nSize=16\nType=Fixed\n");
    write(first / "icons/parent/index.theme", "[Icon Theme]\nDirectories=a\nInherits=child\n[a]\nSize=16\nType=Fixed\n");
    icon(first / "icons/parent/a/inherited.svg", "#ff0000");
    icon(theme / "a/tie.svg", "#00ff00");
    icon(theme / "b/tie.svg", "#ff0000");
    icon(second / "icons/child/a/tie.svg", "#0000ff");
    assert(pixel("inherited") == 0xffff0000u);
    assert(pixel("tie") == 0xff00ff00u);
    assert(!load_icon("missing", "child", 16));
    // Metadata is retained, while icon existence is checked on each lookup.
    write(theme / "index.theme", "[Icon Theme]\nDirectories=b\n[b]\nSize=16\nType=Fixed\n");
    icon(theme / "a/missing.svg", "#0000ff");
    assert(pixel("missing") == 0xff0000ffu);
    fs::remove_all(root);
}

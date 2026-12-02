#include "icon.hpp"

#define NANOSVG_IMPLEMENTATION
#include "upstream/fuzzel/3rd-party/nanosvg/src/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "upstream/fuzzel/3rd-party/nanosvg/src/nanosvgrast.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <vector>
#include <sys/stat.h>

namespace {
using Strings = std::vector<std::string>;
using Section = std::map<std::string, std::string>;

std::string trim(const std::string& s) {
    auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}
Strings split(const std::string& s, char separator) {
    Strings result;
    std::istringstream input(s);
    std::string part;
    while (std::getline(input, part, separator)) {
        part = trim(part);
        if (!part.empty()) result.push_back(part);
    }
    return result;
}
bool safe_component(const std::string& s) {
    return !s.empty() && s != "." && s != ".." && s.find('/') == std::string::npos;
}
bool safe_dir(const std::string& s) {
    if (s.empty() || s.front() == '/') return false;
    for (const auto& part : split(s, '/')) if (!safe_component(part)) return false;
    return true;
}
bool exists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}
Strings roots() {
    Strings result;
    const char* home = std::getenv("HOME");
    const char* data = std::getenv("XDG_DATA_HOME");
    if (data && *data == '/') result.push_back(std::string(data) + "/icons");
    else if (home && *home == '/') result.push_back(std::string(home) + "/.local/share/icons");
    if (home && *home == '/') result.push_back(std::string(home) + "/.icons");
    const char* dirs = std::getenv("XDG_DATA_DIRS");
    for (const auto& d : split(dirs && *dirs ? dirs : "/usr/local/share:/usr/share", ':'))
        if (d.front() == '/') result.push_back(d + "/icons");
    return result;
}
int number(const Section& section, const char* key, int fallback) {
    auto it = section.find(key);
    if (it == section.end()) return fallback;
    char* end = nullptr;
    long n = std::strtol(it->second.c_str(), &end, 10);
    return end != it->second.c_str() && *end == '\0' && n > 0 && n <= 100000 ? static_cast<int>(n) : fallback;
}
using Sections = std::map<std::string, Section>;
struct ThemeCache {
    Strings bases = roots();
    Strings pixmaps;
    std::map<std::string, Sections> themes;

    ThemeCache() {
        const char* data = std::getenv("XDG_DATA_DIRS");
        for (const auto& dir : split(data && *data ? data : "/usr/local/share:/usr/share", ':'))
            if (dir.front() == '/') pixmaps.push_back(dir + "/pixmaps");
    }

    const Sections& metadata(const std::string& theme) {
        auto [it, inserted] = themes.try_emplace(theme);
        if (!inserted) return it->second;
        auto& sections = it->second;
        for (const auto& base : bases) {
            std::ifstream input(base + "/" + theme + "/index.theme");
            if (!input) continue;
            std::string line, section;
            while (std::getline(input, line)) {
                line = trim(line);
                if (line.empty() || line[0] == '#') continue;
                if (line.front() == '[' && line.back() == ']') section = line.substr(1, line.size() - 2);
                else {
                    auto eq = line.find('=');
                    if (eq != std::string::npos) sections[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
                }
            }
            break;
        }
        return sections;
    }
};

std::string lookup(const std::string& name, const std::string& theme, int size,
                   ThemeCache& cache, std::set<std::string>& visited) {
    if (!safe_component(theme) || !visited.insert(theme).second) return {};
    const auto& sections = cache.metadata(theme);
    static const Section empty;
    auto section = sections.find("Icon Theme");
    const auto& main = section == sections.end() ? empty : section->second;
    auto value = [](const Section& s, const char* key) {
        auto it = s.find(key);
        return it == s.end() ? std::string{} : it->second;
    };
    Strings dirs = split(value(main, "Directories"), ',');
    auto scaled = split(value(main, "ScaledDirectories"), ',');
    dirs.insert(dirs.end(), scaled.begin(), scaled.end());
    std::string best;
    int best_distance = std::numeric_limits<int>::max();
    for (const auto& dir : dirs) {
        if (!safe_dir(dir)) continue;
        auto found = sections.find(dir);
        const auto& meta = found == sections.end() ? empty : found->second;
        int nominal = number(meta, "Size", 0);
        if (!nominal) continue;
        int scale = number(meta, "Scale", 1);
        int min = nominal, max = nominal;
        auto type = meta.find("Type");
        if (type != meta.end() && type->second == "Scalable") {
            min = number(meta, "MinSize", nominal); max = number(meta, "MaxSize", nominal);
        } else if (type == meta.end() || type->second == "Threshold") {
            int threshold = number(meta, "Threshold", 2);
            min = std::max(0, nominal - threshold); max = nominal + threshold;
        }
        long long low = static_cast<long long>(min) * scale, high = static_cast<long long>(max) * scale;
        int distance = static_cast<int>(std::min<long long>(std::numeric_limits<int>::max(), size < low ? low - size : size > high ? size - high : 0));
        if (distance >= best_distance) continue;
        for (const auto& base : cache.bases) {
            for (const char* ext : {".png", ".svg"}) {
                std::string path = base + "/" + theme + "/" + dir + "/" + name + ext;
                if (exists(path)) { best = path; best_distance = distance; break; }
            }
            if (best_distance == distance) break;
        }
    }
    if (!best.empty()) return best;
    for (const auto& inherited : split(value(main, "Inherits"), ',')) {
        auto path = lookup(name, inherited, size, cache, visited);
        if (!path.empty()) return path;
    }
    return {};
}
cairo_surface_t* render(const std::string& path, int size) {
    cairo_surface_t* source = nullptr;
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".svg") {
        NSVGimage* image = nsvgParseFromFile(path.c_str(), "px", 96);
        if (!image) return nullptr;
        if (!std::isfinite(image->width) || !std::isfinite(image->height) || image->width <= 0 || image->height <= 0) { nsvgDelete(image); return nullptr; }
        source = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
        NSVGrasterizer* raster = nsvgCreateRasterizer();
        if (cairo_surface_status(source) != CAIRO_STATUS_SUCCESS || !raster) {
            if (raster) nsvgDeleteRasterizer(raster);
            cairo_surface_destroy(source); nsvgDelete(image); return nullptr;
        }
        std::vector<unsigned char> pixels(static_cast<size_t>(size) * size * 4);
        float scale = std::min(size / image->width, size / image->height);
        nsvgRasterize(raster, image, (size - image->width * scale) / 2, (size - image->height * scale) / 2, scale, pixels.data(), size, size, size * 4);
        unsigned char* out = cairo_image_surface_get_data(source);
        int stride = cairo_image_surface_get_stride(source);
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const unsigned char* p = &pixels[(static_cast<size_t>(y) * size + x) * 4];
            unsigned a = p[3];
            auto* row = reinterpret_cast<unsigned int*>(out + y * stride);
            row[x] = (a << 24) | ((p[0] * a / 255) << 16) | ((p[1] * a / 255) << 8) | (p[2] * a / 255);
        }
        cairo_surface_mark_dirty(source);
        nsvgDeleteRasterizer(raster); nsvgDelete(image);
        return source;
    }
    source = cairo_image_surface_create_from_png(path.c_str());
    if (cairo_surface_status(source) != CAIRO_STATUS_SUCCESS) { cairo_surface_destroy(source); return nullptr; }
    int w = cairo_image_surface_get_width(source), h = cairo_image_surface_get_height(source);
    if (w <= 0 || h <= 0) { cairo_surface_destroy(source); return nullptr; }
    cairo_surface_t* result = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t* cr = cairo_create(result);
    double scale = std::min(1.0, std::min(static_cast<double>(size) / w, static_cast<double>(size) / h));
    cairo_translate(cr, (size - w * scale) / 2, (size - h * scale) / 2);
    cairo_scale(cr, scale, scale);
    cairo_set_source_surface(cr, source, 0, 0);
    cairo_paint(cr);
    bool ok = cairo_status(cr) == CAIRO_STATUS_SUCCESS && cairo_surface_status(result) == CAIRO_STATUS_SUCCESS;
    cairo_destroy(cr); cairo_surface_destroy(source);
    if (!ok) { cairo_surface_destroy(result); return nullptr; }
    return result;
}
}

cairo_surface_t* load_icon(const std::string& name, const std::string& theme, int size) {
    if (name.empty() || size <= 0 || size > 4096 || name.find('\0') != std::string::npos) return nullptr;
    if (name.front() == '/') return render(name, size);
    if (!safe_component(name) || (!theme.empty() && !safe_component(theme))) return nullptr;
    static ThemeCache cache;
    std::set<std::string> visited;
    auto path = lookup(name, theme.empty() ? "hicolor" : theme, size, cache, visited);
    if (path.empty()) path = lookup(name, "hicolor", size, cache, visited);
    if (path.empty()) {
        for (const auto& dir : cache.pixmaps) {
            for (const char* ext : {".png", ".svg"}) {
                auto candidate = dir + "/" + name + ext;
                if (exists(candidate)) { path = candidate; break; }
            }
            if (!path.empty()) break;
        }
    }
    return path.empty() ? nullptr : render(path, size);
}

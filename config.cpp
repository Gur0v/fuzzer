#include "config.hpp"
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <fstream>
#include <iostream>

namespace {
std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

bool number(const std::string& s, int& out, int min) {
    if (s.empty()) return false;
    for (unsigned char c : s) if (!std::isdigit(c)) return false;
    errno = 0;
    char* end;
    long n = std::strtol(s.c_str(), &end, 10);
    if (errno || *end || n < min || n > INT_MAX) return false;
    out = static_cast<int>(n);
    return true;
}
}

bool config_path_from_args(int argc, const char* const argv[], std::string& path) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--") break;
        if (arg == "-p" || arg == "--prompt" || arg == "-l" || arg == "--lines") {
            if (i + 1 < argc) ++i;
        } else if (arg == "--config") {
            if (++i == argc || !argv[i][0] || argv[i][0] == '-') {
                std::cerr << "--config requires a path\n";
                return false;
            }
            path = argv[i];
        } else if (arg.compare(0, 9, "--config=") == 0) {
            path = arg.substr(9);
            if (path.empty()) {
                std::cerr << "--config requires a path\n";
                return false;
            }
        }
    }
    return true;
}

bool load_config(Config& config, const std::string& path) {
    std::string file = path;
    if (file.empty()) {
        const char* xdg = std::getenv("XDG_CONFIG_HOME");
        const char* home = std::getenv("HOME");
        if (xdg && xdg[0] == '/') file = std::string(xdg) + "/fuzzer/fuzzer.ini";
        else if (home && home[0] == '/') file = std::string(home) + "/.config/fuzzer/fuzzer.ini";
        else return true;
    }
    errno = 0;
    std::ifstream in(file);
    if (!in) {
        if (path.empty() && errno == ENOENT) return true;
        std::cerr << file << ": cannot open config\n";
        return false;
    }
    Config parsed = config;
    std::string section = "main", line;
    unsigned lineno = 0;
    bool ok = true;
    while (std::getline(in, line)) {
        ++lineno;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            if (section.empty()) {
                std::cerr << file << ':' << lineno << ": empty section name\n";
                ok = false;
            }
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos) {
            std::cerr << file << ':' << lineno << ": malformed line\n";
            ok = false;
            continue;
        }
        std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        bool known = true, valid = true;
        if (section == "main") {
            if (key == "font") { valid = !value.empty(); if (valid) parsed.ui.font = value; }
            else if (key == "prompt") parsed.ui.prompt = value;
            else if (key == "lines") valid = number(value, parsed.ui.lines, 1);
            else if (key == "width") valid = number(value, parsed.ui.width, 1);
            else if (key == "horizontal-pad") valid = number(value, parsed.ui.hpad, 0);
            else if (key == "vertical-pad") valid = number(value, parsed.ui.vpad, 0);
            else if (key == "inner-pad") valid = number(value, parsed.ui.inner_pad, 0);
            else if (key == "icon-theme") parsed.ui.icon_theme = value;
            else if (key == "icons-enabled") {
                if (value == "yes") parsed.ui.icons_enabled = true;
                else if (value == "no") parsed.ui.icons_enabled = false;
                else valid = false;
            } else known = false;
        } else if (section == "border") {
            if (key == "width") valid = number(value, parsed.ui.border, 0);
            else known = false;
        } else if (section == "colors" && parsed.ui.colors.count(key)) {
            valid = value.size() == 8;
            for (unsigned char c : value) if (!std::isxdigit(c)) valid = false;
            if (valid) parsed.ui.colors[key] = value;
        } else known = false;
        if (!known) std::cerr << file << ':' << lineno << ": unknown option [" << section << "] " << key << '\n';
        else if (!valid) {
            std::cerr << file << ':' << lineno << ": invalid value for [" << section << "] " << key << '\n';
            ok = false;
        }
    }
    if (in.bad()) { std::cerr << file << ": error reading config\n"; ok = false; }
    if (ok) config = parsed;
    return ok;
}

#ifndef FUZZER_CONFIG_HPP
#define FUZZER_CONFIG_HPP

#include "ui.hpp"
#include <map>
#include <string>

struct Config {
    UIConfig ui{"monospace", "> ", 15, 30, 40, 8, 0, 1};
};

// An empty path selects $XDG_CONFIG_HOME/fuzzer/fuzzer.ini (or ~/.config).
// Missing default files are OK; explicit paths and malformed values are errors.
bool load_config(Config& config, const std::string& path = {});
// Extract --config PATH or --config=PATH without modifying argv.
bool config_path_from_args(int argc, const char* const argv[], std::string& path);

#endif

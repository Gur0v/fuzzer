#include "config.hpp"
#include "desktop.h"
#include "history.hpp"
extern "C" {
#include "matcher.h"
}
#include <glib.h>
#include <algorithm>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

static std::string lower(const std::string& s) {
    char* p = g_utf8_strdown(s.c_str(), -1);
    if (!p) return {};
    std::string result(p); g_free(p); return result;
}

int main(int argc, char** argv) {
    std::setlocale(LC_ALL, "");
    try {
        Config config;
        std::string path;
        if (!config_path_from_args(argc, argv, path) || !load_config(config, path)) return 1;
        bool dmenu = std::string(argv[0]).substr(std::string(argv[0]).find_last_of('/') + 1) == "dmenu";
        bool index = false;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--config") { ++i; continue; }
            if (arg.compare(0, 9, "--config=") == 0) continue;
            if (arg == "-d" || arg == "--dmenu") dmenu = true;
            else if (arg == "--index") index = true;
            else if (arg == "-i") {}
            else if (arg == "-p" || arg == "--prompt" || arg == "-l" || arg == "--lines") {
                if (++i == argc) throw std::runtime_error(arg + " requires a value");
                if (arg == "-p" || arg == "--prompt") config.ui.prompt = argv[i];
                else {
                    char* end = nullptr; long n = std::strtol(argv[i], &end, 10);
                    if (!*argv[i] || *end || n < 1 || n > 1000) throw std::runtime_error("invalid line count");
                    config.ui.lines = static_cast<int>(n);
                }
            } else if (arg == "--help" || arg == "-h") {
                std::cout << "Usage: fuzzer [-d] [-p prompt] [-l lines] [-i] [--index] [--config path]\n";
                return 0;
            } else throw std::runtime_error("unknown option: " + arg);
        }
        if (index && !dmenu) throw std::runtime_error("--index requires --dmenu");
        std::vector<Entry> entries;
        std::unique_ptr<desktop_list, decltype(&desktop_free)> desktop(nullptr, desktop_free);
        if (dmenu) {
            std::string line;
            while (std::getline(std::cin, line)) entries.push_back({line, "", entries.size()});
            if (std::cin.bad()) throw std::runtime_error("error reading stdin");
        } else {
            const char* terminal = std::getenv("TERMINAL");
            desktop.reset(desktop_discover(terminal, 0));
            if (!desktop) throw std::runtime_error("cannot discover desktop applications");
            for (size_t i = 0; i < desktop_count(desktop.get()); ++i) {
                const char* name = desktop_name(desktop.get(), i);
                const char* icon = desktop_icon(desktop.get(), i);
                if (name) entries.push_back({name, icon ? icon : "", i});
            }
        }
        History history;
        std::string history_error;
        if (!dmenu && !read_history(history, history_error)) std::cerr << "fuzzer: " << history_error << '\n';
        std::vector<std::string> folded;
        for (const auto& entry : entries) folded.push_back(lower(entry.text));
        auto filter = [&](const std::string& input) {
            std::string query = lower(input);
            std::vector<std::pair<size_t, size_t>> scored;
            for (size_t i = 0; i < entries.size(); ++i) {
                size_t count = 0, score = 0;
                if (matcher_fzf(folded[i].c_str(), query.c_str(), nullptr, 0, &count, &score) == 1)
                    scored.emplace_back(i, score);
            }
            std::stable_sort(scored.begin(), scored.end(), [&](const auto& a, const auto& b) {
                if (a.second != b.second) return a.second > b.second;
                if (dmenu) return false;
                const char* aid = desktop_id(desktop.get(), entries[a.first].index);
                const char* bid = desktop_id(desktop.get(), entries[b.first].index);
                auto count = [&](const char* id) { auto it = history.find(id ? id : ""); return it == history.end() ? 0 : it->second; };
                return count(aid) > count(bid);
            });
            std::vector<size_t> result;
            for (const auto& item : scored) result.push_back(item.first);
            return result;
        };
        UIResult result = run_ui(config.ui, entries, filter);
        if (!result.accepted) return 1;
        if (dmenu) {
            if (index) {
                if (!result.has_selection) return 1;
                std::cout << result.selected << '\n';
            } else std::cout << (result.has_selection ? entries.at(result.selected).text : result.input) << '\n';
        } else if (result.has_selection) {
            if (desktop_launch(desktop.get(), result.selected) < 0) throw std::runtime_error(std::string("cannot launch application: ") + std::strerror(errno));
            const char* id = desktop_id(desktop.get(), result.selected);
            if (id && !increment_history(id, history_error)) std::cerr << "fuzzer: " << history_error << '\n';
        } else throw std::runtime_error("no matching application");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "fuzzer: " << e.what() << '\n';
        return 1;
    }
}

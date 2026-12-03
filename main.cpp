#include "config.hpp"
#include "desktop.h"
#include "history.hpp"
extern "C" {
#include "matcher.h"
}
#include "search.hpp"
#include <algorithm>
#include <clocale>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::setlocale(LC_ALL, "");
    try {
        Config config;
        std::string path;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--") break;
            if (arg == "--help" || arg == "-h") {
                std::cout << "Usage: fuzzer [-d] [-p prompt] [-l lines] [-i] [--index] [--config path]\n";
                return 0;
            }
            if (arg == "--config" || arg == "-p" || arg == "--prompt" || arg == "-l" || arg == "--lines") ++i;
        }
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
        std::vector<std::vector<SearchText>> fields;
        std::vector<std::uint64_t> counts;
        fields.reserve(entries.size());
        counts.reserve(entries.size());
        for (const auto& entry : entries) {
            fields.push_back({SearchText(entry.text, false)});
            if (!dmenu) {
                const char* id = desktop_id(desktop.get(), entry.index);
                auto it = history.find(id ? id : "");
                counts.push_back(it == history.end() ? 0 : it->second);
                const char* generic = desktop_generic_name(desktop.get(), entry.index);
                const char* file = desktop_file(desktop.get(), entry.index);
                if (generic) fields.back().emplace_back(generic, false);
                if (file) {
                    const char* basename = std::strrchr(file, '/');
                    fields.back().emplace_back(basename ? basename + 1 : file, false);
                }
            }
        }
        auto filter = [&](const std::string& input) {
            if (dmenu && input.empty()) {
                std::vector<size_t> result(entries.size());
                for (size_t i = 0; i < result.size(); ++i) result[i] = i;
                return result;
            }
            SearchQuery query(input);
            std::vector<std::pair<size_t, size_t>> scored;
            scored.reserve(entries.size());
            for (size_t i = 0; i < entries.size(); ++i) {
                auto match = search(fields[i], query, false);
                if (match.matched) scored.emplace_back(i, match.score);
            }
            std::stable_sort(scored.begin(), scored.end(), [&](const auto& a, const auto& b) {
                if (a.second != b.second) return a.second > b.second;
                if (dmenu) return false;
                return counts[a.first] > counts[b.first];
            });
            std::vector<size_t> result;
            result.reserve(scored.size());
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
            if (desktop_launch(desktop.get(), result.selected) < 0) {
                if (errno == ENXIO) throw std::runtime_error("terminal application requires TERMINAL, for example 'xterm -e'");
                if (errno == EINVAL) throw std::runtime_error("invalid desktop command or terminal configuration (for example, use TERMINAL='xterm -e')");
                throw std::runtime_error(std::string("cannot launch application: ") + std::strerror(errno));
            }
            const char* id = desktop_id(desktop.get(), result.selected);
            if (id && !increment_history(id, history_error)) std::cerr << "fuzzer: " << history_error << '\n';
        } else throw std::runtime_error("no matching application");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "fuzzer: " << e.what() << '\n';
        return 1;
    }
}

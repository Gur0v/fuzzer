#ifndef FUZZER_UI_HPP
#define FUZZER_UI_HPP

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct Entry { std::string text, icon; std::size_t index; };
struct UIConfig {
    std::string font, prompt;
    int lines, width, hpad, vpad, inner_pad, border;
    std::string icon_theme{};
    bool icons_enabled = true;
    std::map<std::string, std::string> colors{
        {"background", "fdf6e3ff"}, {"text", "657b83ff"},
        {"match", "cb4b16ff"}, {"selection", "eee8d5ff"},
        {"selection-text", "586e75ff"}, {"selection-match", "cb4b16ff"},
        {"border", "002b36ff"}};
};
struct UIResult { bool accepted; std::string input; std::size_t selected; bool has_selection; };

// The filter returns positions in entries, in display order. Invalid positions
// and invalid configuration cause an exception. selected is Entry::index.
UIResult run_ui(const UIConfig&, const std::vector<Entry>&,
                std::function<std::vector<std::size_t>(const std::string&)> filter);

#endif

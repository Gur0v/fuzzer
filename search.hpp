#ifndef FUZZER_SEARCH_HPP
#define FUZZER_SEARCH_HPP

extern "C" {
#include "matcher.h"
}
#include <glib.h>
#include <cstring>
#include <string>
#include <vector>

struct SearchText {
    std::string folded;
    std::vector<matcher_span> bytes;
    bool valid = false;

    explicit SearchText(const std::string& text) {
        if (!g_utf8_validate(text.c_str(), text.size(), nullptr)) return;
        for (const char* p = text.c_str(); *p;) {
            const char* next = g_utf8_next_char(p);
            char* part = g_utf8_casefold(p, next - p);
            folded += part;
            bytes.insert(bytes.end(), std::strlen(part), {static_cast<size_t>(p - text.c_str()), static_cast<size_t>(next - p)});
            g_free(part);
            p = next;
        }
        valid = true;
    }
};

struct SearchResult {
    bool matched = false;
    size_t score = 0;
    std::vector<matcher_span> spans;
};

// All whitespace-separated terms must match some field. Spans refer to fields[0]
// in original UTF-8 bytes; matches only in other fields have no name spans.
inline SearchResult search(const std::vector<SearchText>& fields, const std::string& input) {
    SearchResult result;
    if (!g_utf8_validate(input.c_str(), input.size(), nullptr)) return result;
    const char* p = input.c_str();
    while (*p) {
        while (*p && g_unichar_isspace(g_utf8_get_char(p))) p = g_utf8_next_char(p);
        const char* start = p;
        while (*p && !g_unichar_isspace(g_utf8_get_char(p))) p = g_utf8_next_char(p);
        if (p == start) break;
        SearchText term(std::string(start, p));
        bool found = false;
        size_t best_score = 0;
        std::vector<matcher_span> best_spans;
        for (size_t i = 0; i < fields.size(); ++i) {
            const auto& field = fields[i];
            if (!field.valid) continue;
            size_t count = 0, score = 0;
            if (matcher_fzf(field.folded.c_str(), term.folded.c_str(), nullptr, 0, &count, &score) != 1) continue;
            if (found && score <= best_score) continue;
            found = true; best_score = score; best_spans.clear();
            if (i == 0 && count) {
                std::vector<matcher_span> folded_spans(count);
                matcher_fzf(field.folded.c_str(), term.folded.c_str(), folded_spans.data(), count, &count, &score);
                for (const auto& span : folded_spans) {
                    const auto& first = field.bytes[span.start];
                    const auto& last = field.bytes[span.start + span.length - 1];
                    best_spans.push_back({first.start, last.start + last.length - first.start});
                }
            }
        }
        if (!found) return {};
        result.score += best_score;
        result.spans.insert(result.spans.end(), best_spans.begin(), best_spans.end());
    }
    result.matched = true;
    return result;
}
#endif

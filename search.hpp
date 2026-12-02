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

    explicit SearchText(const std::string& text, bool map_bytes = true) {
        if (!g_utf8_validate(text.c_str(), text.size(), nullptr)) return;
        if (!map_bytes) {
            char* result = g_utf8_casefold(text.c_str(), text.size());
            if (!result) return;
            folded = result;
            g_free(result);
            valid = true;
            return;
        }
        for (const char* p = text.c_str(); *p;) {
            const char* next = g_utf8_next_char(p);
            char* part = g_utf8_casefold(p, next - p);
            folded += part;
            if (map_bytes) bytes.insert(bytes.end(), std::strlen(part), {static_cast<size_t>(p - text.c_str()), static_cast<size_t>(next - p)});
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

struct SearchQuery {
    bool valid = false;
    std::vector<std::string> terms;

    explicit SearchQuery(const std::string& input) {
        if (!g_utf8_validate(input.c_str(), input.size(), nullptr)) return;
        const char* p = input.c_str();
        while (*p) {
            while (*p && g_unichar_isspace(g_utf8_get_char(p))) p = g_utf8_next_char(p);
            const char* start = p;
            while (*p && !g_unichar_isspace(g_utf8_get_char(p))) p = g_utf8_next_char(p);
            if (p == start) break;
            terms.push_back(SearchText(std::string(start, p), false).folded);
        }
        valid = true;
    }
};

// Spans refer to fields[0] in original UTF-8 bytes.
inline SearchResult search(const std::vector<SearchText>& fields, const SearchQuery& query, bool with_spans = true) {
    SearchResult result;
    if (!query.valid) return result;
    for (const auto& term : query.terms) {
        bool found = false;
        size_t best_score = 0, best_count = 0, best_field = 0;
        for (size_t i = 0; i < fields.size(); ++i) {
            const auto& field = fields[i];
            if (!field.valid) continue;
            size_t count = 0, score = 0;
            if (matcher_fzf(field.folded.c_str(), term.c_str(), nullptr, 0, &count, &score) != 1) continue;
            if (found && score <= best_score) continue;
            found = true; best_score = score; best_count = count; best_field = i;
        }
        if (!found) return {};
        result.score += best_score;
        if (with_spans && best_field == 0 && best_count && fields[0].bytes.size() == fields[0].folded.size()) {
            std::vector<matcher_span> spans(best_count);
            size_t score = 0;
            matcher_fzf(fields[0].folded.c_str(), term.c_str(), spans.data(), best_count, &best_count, &score);
            for (const auto& span : spans) {
                const auto& first = fields[0].bytes[span.start];
                const auto& last = fields[0].bytes[span.start + span.length - 1];
                result.spans.push_back({first.start, last.start + last.length - first.start});
            }
        }
    }
    result.matched = true;
    return result;
}

inline SearchResult search(const std::vector<SearchText>& fields, const std::string& input) {
    return search(fields, SearchQuery(input));
}
#endif

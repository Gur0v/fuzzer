extern "C" {
#include "matcher.h"
}
#include "search.hpp"
#include <cassert>

int main() {
    std::vector<SearchText> fields{SearchText("Firefox Browser"), SearchText("Web Navigator"), SearchText("org.example.firefox.desktop")};
    assert(search(fields, "browser fire").matched);
    assert(search(fields, "fire web").matched);
    assert(search(fields, "example navigator").matched);
    assert(!search(fields, "fire missing").matched);
    assert(search(fields, "  \t ").matched);
    auto unicode = search({SearchText("İstanbul Straße")}, "i strasse");
    assert(unicode.matched && unicode.spans.size() == 2);
    assert(unicode.spans[0].start == 0 && unicode.spans[0].length == 2);
    assert(unicode.spans[1].start == 10 && unicode.spans[1].length == 7);
    SearchQuery prepared("fire web");
    auto full = search(fields, prepared);
    auto score = search(fields, prepared, false);
    assert(full.matched && score.matched && full.score == score.score && score.spans.empty());
    assert(search(fields, SearchQuery("  \t "), false).matched);
    assert(!search(fields, SearchQuery("\xff"), false).matched);
    for (const char* text : {"İstanbul Straße", "Σίσυφος", "ﬃ", "hello"})
        assert(SearchText(text).folded == SearchText(text, false).folded);
    std::vector<SearchText> unmapped{SearchText("İstanbul Straße", false)};
    auto unicode_score = search(unmapped, SearchQuery("i strasse"), false);
    assert(unicode_score.matched && unicode_score.score == unicode.score && unicode_score.spans.empty());
    auto unmapped_highlight = search(unmapped, "i strasse");
    assert(unmapped_highlight.matched && unmapped_highlight.score == unicode.score && unmapped_highlight.spans.empty());
    assert(!search({SearchText("abc")}, "\xff").matched);
    assert(!search({SearchText("\xff")}, "a").matched);
}

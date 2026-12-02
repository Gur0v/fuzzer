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
    assert(!search({SearchText("abc")}, "\xff").matched);
    assert(!search({SearchText("\xff")}, "a").matched);
}

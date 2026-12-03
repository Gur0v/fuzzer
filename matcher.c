/* Adapted from fuzzel match.c, match_fzf.
 * MIT License
 * Copyright (c) 2019 Daniel Eklöf
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#include "matcher.h"

#include <stdint.h>
#include <string.h>

/* Validate UTF-8 and return the next code point boundary, or NULL. */
static const char *
next(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned n;
    uint32_t c;
    if (*p < 0x80) return *p ? s + 1 : NULL;
    if (*p >= 0xc2 && *p <= 0xdf) { n = 2; c = *p & 0x1f; }
    else if (*p >= 0xe0 && *p <= 0xef) { n = 3; c = *p & 0x0f; }
    else if (*p >= 0xf0 && *p <= 0xf4) { n = 4; c = *p & 7; }
    else return NULL;
    for (unsigned i = 1; i < n; i++) {
        if (p[i] == 0 || (p[i] & 0xc0) != 0x80) return NULL;
        c = (c << 6) | (p[i] & 0x3f);
    }
    if ((n == 3 && c < 0x800) || (n == 4 && c < 0x10000) ||
        (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff) return NULL;
    return s + n;
}

static int
valid(const char *s)
{
    while (*s) {
        s = next(s);
        if (!s) return 0;
    }
    return 1;
}

int
matcher_fzf(const char *candidate, const char *pattern,
            struct matcher_span *spans, size_t capacity,
            size_t *count, size_t *score)
{
    if (!count || !score) return -1;
    *count = *score = 0;
    if (!candidate || !pattern || (!spans && capacity) ||
        !valid(candidate) || !valid(pattern)) return -1;

    const char *original_pattern = pattern;
    const char *search = candidate;
    size_t total = 0, best_score = 0;
    int fallback = 0;
    while (*pattern) {
        const char *best = NULL, *best_end = NULL, *best_pattern = NULL;
        size_t longest = 0;
        for (const char *start = search; *start; start = next(start)) {
            const char *h = start, *p = pattern;
            size_t length = 0;
            while (*h && *p) {
                const char *hn = next(h), *pn = next(p);
                size_t bytes = (size_t)(hn - h);
                if (bytes != (size_t)(pn - p) || memcmp(h, p, bytes)) break;
                h = hn; p = pn; length++;
            }
            if (length > longest) {
                longest = length; best = start; best_end = h; best_pattern = p;
            }
            if (!*p || (fallback && length)) break;
        }
        if (!longest) {
            if (fallback) return 0;
            fallback = 1;
            search = candidate;
            pattern = original_pattern;
            total = best_score = 0;
            continue;
        }
        if (spans && total < capacity) {
            spans[total].start = (size_t)(best - candidate);
            spans[total].length = (size_t)(best_end - best);
        }
        total++;
        if (longest > best_score) best_score = longest;
        search = best_end;
        pattern = best_pattern;
    }
    if (spans && total > capacity) return -1;
    *count = total;
    *score = best_score;
    return 1;
}

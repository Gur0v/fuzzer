#ifndef FUZZER_MATCHER_H
#define FUZZER_MATCHER_H

#include <stddef.h>

struct matcher_span {
    size_t start; /* UTF-8 byte offset in candidate */
    size_t length; /* UTF-8 byte length */
};

/* Match one case-sensitive UTF-8 pattern using fuzzel's greedy fzf mode,
 * falling back to the earliest subsequence if its longest-run choice fails.
 * Returns 1 on match, 0 on no match, -1 on invalid input or insufficient space.
 * On success, count is the number of spans and score is the longest span in
 * Unicode code points. Pass spans=NULL and capacity=0 to query their count.
 * Empty patterns match with count and score zero. Inputs must be NUL-terminated.
 * count and score are required and reset to zero on failure.
 */
int matcher_fzf(const char *candidate, const char *pattern,
                struct matcher_span *spans, size_t capacity,
                size_t *count, size_t *score);

#endif

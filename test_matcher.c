#include "matcher.h"
#include <assert.h>

int main(void)
{
    struct matcher_span spans[4];
    size_t count, score;
    assert(matcher_fzf("aéx猫", "é猫", spans, 4, &count, &score) == 1);
    assert(count == 2 && score == 1);
    assert(spans[0].start == 1 && spans[0].length == 2);
    assert(spans[1].start == 4 && spans[1].length == 3);
    assert(matcher_fzf("firefox", "fox", spans, 4, &count, &score) == 1);
    assert(count == 1 && score == 3 && spans[0].start == 4);
    assert(matcher_fzf("abc", "ac", NULL, 0, &count, &score) == 1 && count == 2);
    assert(matcher_fzf("abc", "ac", spans, 1, &count, &score) == -1 && count == 0);
    assert(matcher_fzf("abc", "az", spans, 4, &count, &score) == 0 && count == 0);
    assert(matcher_fzf("abc", "", spans, 4, &count, &score) == 1 && count == 0 && score == 0);
    assert(matcher_fzf("\xc0\x80", "", spans, 4, &count, &score) == -1);
    assert(matcher_fzf("abc", "A", spans, 4, &count, &score) == 0);
    /* Upstream greedy longest-run choice does not backtrack. */
    assert(matcher_fzf("axabcx", "abac", spans, 4, &count, &score) == 0);
    return 0;
}

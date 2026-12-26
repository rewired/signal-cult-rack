#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <SheenBidi.h>

/* Exercise the same unity build with deterministic previous heap contents. */
static int fill;
static void *filled_malloc(size_t size)
{
    void *p = malloc(size);
    return p ? memset(p, fill, size) : NULL;
}

#define malloc filled_malloc
#define SB_CONFIG_UNITY
#include "../vendor/SheenBidi/Source/SheenBidi.c"
#undef malloc

static void check(char *text, const char *expected)
{
    size_t n = strlen(text);
    SBCodepointSequence seq = {SBStringEncodingUTF8, text, n};
    SBAlgorithmRef algo = SBAlgorithmCreate(&seq);
    assert(algo && strlen(expected) == n);
    SBParagraphRef para = SBAlgorithmCreateParagraph(algo, 0, n, SBLevelDefaultLTR);
    assert(para && !SBParagraphCreateLine(para, 0, 0));
    assert(!SBParagraphCreateLine(para, 0, n + 1));
    SBLineRef line = SBParagraphCreateLine(para, 0, n);
    assert(line);
    const SBRun *runs = SBLineGetRunsPtr(line);
    size_t count = SBLineGetRunCount(line);
    unsigned char seen[32] = {0};
    assert(n <= sizeof(seen) && count && count <= n);
    for (size_t r = 0; r < count; ++r) {
        SBRun run = runs[r];
        assert(run.offset < n && run.length && run.length <= n - run.offset);
        for (size_t i = run.offset; i < run.offset + run.length; ++i) {
            assert(!seen[i] && run.level == expected[i] - '0');
            seen[i] = 1;
        }
    }
    for (size_t i = 0; i < n; ++i) assert(seen[i]);
    SBLineRelease(line);
    SBParagraphRelease(para);
    SBAlgorithmRelease(algo);
}

int main(void)
{
    const int patterns[] = {0, SBBidiTypeBN, 255};
    for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); ++i) {
        fill = patterns[i];
        check("a", "0");
        check("abc   ", "000000");
        check("\xD7\x90" "1,2", "11222");
        check("\xD7\x90" "1,,2", "112112");
        check("\xD7\x90" "1\xD8\x8C" "2", "112222");
        check("\xD7\x90" "1\t2 ", "112121");
    }
    return 0;
}

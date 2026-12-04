#include "src/runtime/xl6_regex_internal.h"

bool xl6RegexTestV1(void* regex, xstrview text, bool full, int64_t size)
{
    if (!xl6RegexInput(regex, &text, 0, size)) return false;
    xregexresult result = full ? xrtRegexFullTest(regex, text) : xrtRegexTest(regex, text);
    return result == XREGEX_MATCH;
}

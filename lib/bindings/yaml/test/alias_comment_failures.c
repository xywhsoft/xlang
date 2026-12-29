#include <libfyaml.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Link with --wrap so a single alias allocation can fail without changing the SDK.
struct fy_atom;
struct fy_atom *__real_fy_token_comment_handle(struct fy_token *, enum fy_comment_placement, bool);
static int fail_once;
static unsigned hits;

struct fy_atom *__wrap_fy_token_comment_handle(struct fy_token *token, enum fy_comment_placement where, bool allocate)
{
    if (allocate && where == fycp_right && fy_token_get_type(token) == FYTT_ALIAS) {
        ++hits;
        if (fail_once) {
            fail_once = 0;
            return NULL;
        }
    }
    return __real_fy_token_comment_handle(token, where, allocate);
}

static void scan(const char *text, int fault)
{
    struct fy_parse_cfg cfg = { .flags = FYPCF_DEFAULT_DOC | FYPCF_PARSE_COMMENTS };
    struct fy_parser *parser = fy_parser_create(&cfg);
    struct fy_token *token;
    int ended = 0, aliases = 0;
    assert(parser);
    assert(fy_parser_set_string(parser, text, strlen(text)) == 0);
    fail_once = fault;
    hits = 0;
    while ((token = fy_scan(parser)) != NULL) {
        if (fy_token_get_type(token) == FYTT_ALIAS) {
            const char *note = fy_token_get_comment(token, fycp_right);
            assert(note && !strcmp(note, "early"));
            ++aliases;
        }
        if (fy_token_get_type(token) == FYTT_STREAM_END)
            ended = 1;
        fy_scan_token_free(parser, token);
    }
    assert(!fail_once && hits == 1);
    assert(ended == !fault && aliases == !fault);
    assert(!!fy_parser_get_stream_error(parser) == fault);
    fy_parser_destroy(parser);
}

int main(void)
{
    const char *inputs[] = { "a: &a 3\nb: *a # early\n", "a: &a 3\nb: [*a, # early\n 4]\n" };
    for (size_t n = 0; n < sizeof(inputs) / sizeof(*inputs); ++n) {
        scan(inputs[n], 0);
        scan(inputs[n], 1);
        scan(inputs[n], 0);
    }
    puts("alias comment faults and recovery ok");
    return 0;
}

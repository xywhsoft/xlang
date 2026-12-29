#include "../native/yaml_binding.h"
#include "../include/yaml_io_abi.h"
#include "../include/yaml_compose_abi.h"
#include "../include/yaml_stream_abi.h"
#include "../include/yaml_tree_abi.h"

#include <libfyaml/libfyaml-atomics.h>
#include <libfyaml/libfyaml-align.h>
#include <libfyaml/libfyaml-allocator.h>
#include <limits.h>
#include <assert.h>
#include <stddef.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define descriptor_number _fileno
#define clone_descriptor _dup
#else
#include <unistd.h>
#include <fcntl.h>
#define descriptor_number fileno
#define clone_descriptor dup
#endif

#ifdef XL_YAML_TEST_PARSE_GATE
static atomic_bool hold_parse;
void xl_yaml_test_before_parse(void)
{
    while (atomic_load_explicit(&hold_parse, memory_order_acquire))
        fy_cpu_relax();
}
#endif

static int fail_allocation;
static atomic_int call_count;

void *xl_yaml_test_malloc(size_t bytes)
{
    if (++call_count == fail_allocation) return NULL;
    return malloc(bytes);
}

void *xl_yaml_test_calloc(size_t items, size_t bytes)
{
    if (++call_count == fail_allocation) return NULL;
    return calloc(items, bytes);
}

void *xl_yaml_test_align_alloc(size_t alignment, size_t size)
{
    if (++call_count == fail_allocation) return NULL;
    return fy_align_alloc(alignment, size);
}

void *xl_yaml_test_cacheline_alloc(size_t size)
{
    if (++call_count == fail_allocation) return NULL;
    return fy_cacheline_alloc(size);
}

static int references;
static bool can_hold;
static bool hold(const void *data)
{
    assert(data == &references);
    if (!can_hold) return false;
    references++;
    return true;
}

static bool drop(const void *data)
{
    assert(data == &references && references > 0);
    references--;
    return true;
}

static int empty_input(void *buffer, int capacity, void *context)
{
    assert(buffer && capacity > 0 && context == &references && references == 1);
    return 0;
}

static int complete_output(int kind, const char *text, size_t length, void *context)
{
    assert(kind >= 0 && text && context == &references && references == 1);
    return (int)length;
}

#ifdef XL_YAML_TEST_FILE_FAILURES
static int fail_body, emitted_events;
static struct fy_document_iterator *failed_iterator;

struct fy_document_iterator *xl_yaml_test_iterator_create(const struct fy_document_iterator_cfg *cfg)
{
    if (fail_body == 1) return NULL;
    return fy_document_iterator_create_cfg(cfg);
}

struct fy_event *xl_yaml_test_iterator_next(struct fy_document_iterator *it)
{
    if (fail_body == 2 && emitted_events == 2) {
        failed_iterator = it;
        return NULL;
    }
    struct fy_event *event = fy_document_iterator_generate_next(it);
    if (event) ++emitted_events;
    return event;
}

bool xl_yaml_test_iterator_error(struct fy_document_iterator *it)
{
    if (failed_iterator && failed_iterator == it) {
        failed_iterator = NULL;
        return true;
    }
    return fy_document_iterator_get_error(it);
}

static void check_body_failures(void)
{
    const char source[] = "[one, two, three]";
    void *doc = xl_yaml_open(source, sizeof(source) - 1);
    assert(doc && xl_yaml_valid(doc));
    XlYamlOwner owner = {.reference = {.Data = &references}, .Hold = hold, .Drop = drop};
    can_hold = true;
    for (int pass = 1; pass <= 3; ++pass) {
        assert(!references);
        void *writer = xl_yaml_writer_output(0, 0, complete_output, &references, &owner);
        assert(writer && references == 1);
        assert(!xl_yaml_writer_document(writer, 1, 0, 0, NULL, NULL, 0));
        fail_body = pass < 3 ? pass : 0;
        emitted_events = 0;
        int status = xl_yaml_writer_body(writer, xl_yaml_tree(doc), NULL);
        assert(status == (fail_body ? -1 : 0));
        assert(emitted_events == (pass == 1 ? 0 : pass == 2 ? 2 : 5));
        assert(!failed_iterator);
        xl_yaml_writer_close(writer);
        assert(!references);
    }
    xl_yaml_close(doc);
}

static int fail_io, flushes, closes;

static int reads;

size_t xl_yaml_test_read(void *data, size_t size, size_t count, FILE *file)
{
    if (fail_io == 3) {
        if (++reads > 1) return 0;
        return fread(data, size, 1, file);
    }
    return fread(data, size, count, file);
}

static void check_digest_io(void)
{
    void *hasher = NULL;
    assert(!xl_yaml_blake3_open("", -1, 0, NULL, 0, &hasher) && hasher);
    xbytesview digest;
    xl_yaml_blake3_finish(hasher, &digest);
    assert(digest.Size == 32 && digest.Data);
    uint8_t empty[32];
    memcpy(empty, digest.Data, sizeof(empty));
    for (int mode = 2; mode <= 3; ++mode) {
        fail_io = mode;
        closes = reads = 0;
        assert(xl_yaml_blake3_file(hasher, __FILE__) == -1);
        assert(closes == 1 && (mode != 3 || reads == 2));
        xl_yaml_blake3_finish(hasher, &digest);
        assert(digest.Size == 32 && !memcmp(empty, digest.Data, sizeof(empty)));
    }
    fail_io = closes = 0;
    assert(!xl_yaml_blake3_file(hasher, __FILE__) && closes == 1);
    xl_yaml_blake3_finish(hasher, &digest);
    assert(digest.Size == 32 && memcmp(empty, digest.Data, sizeof(empty)));
    xl_yaml_blake3_close(hasher);
}

int xl_yaml_test_flush(FILE *file)
{
    ++flushes;
    int rc = fflush(file);
    return fail_io == 1 ? EOF : rc;
}

int xl_yaml_test_close(FILE *file)
{
    ++closes;
    int rc = fclose(file);
    return fail_io == 2 ? EOF : rc;
}
#endif

static void check_path_scan(void)
{
    const char source[] = "row: {count: 42pk, rate: 2.75, code: ' A17 label', bits: 0x3F, batch: 'LOT-2048/A', tax: '5%:3.75', long: '"
                          "123.50..........................................................................."
                          "...........................................................................'}";
    void *doc = xl_yaml_open(source, sizeof(source) - 1);
    assert(doc);
    struct fy_document *tree = xl_yaml_tree(doc);
    struct fy_node *root = fy_document_root(tree);
    struct fy_node *row = fy_node_by_path(root, "/row", 4, FYNWF_DONT_FOLLOW);
    int count;
    double rate;
    char code[9];
    unsigned bits;
    assert(fy_document_scanf(tree, "/row/count %d /row/rate %lf", &count, &rate) == 2);
    assert(fy_node_scanf(row, "/code %8s /bits %x /absent %d", code, &bits, &count) == 2);
    const char fmt[] = "/row/count %d /row/rate %lf";
    const char sub[] = "/code %8s /bits %x /absent %d";
    int kind;
    size_t next;
    int64_t s;
    uint64_t u;
    double real;
    xbytesview text;
    xl_yaml_scan_field(root, fmt, strlen(fmt), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == 1 && s == count && count == 42);
    xl_yaml_scan_field(root, fmt, strlen(fmt), next, &kind, &next, &s, &u, &real, &text);
    assert(kind == 3 && rate == real && real == 2.75 && next == strlen(fmt));
    xl_yaml_scan_field(row, sub, strlen(sub), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == 4 && text.Size == strlen(code) && text.Size == 3 && !memcmp(code, text.Data, text.Size));
    xl_yaml_scan_field(row, sub, strlen(sub), next, &kind, &next, &s, &u, &real, &text);
    assert(kind == 2 && u == bits && bits == 63);
    xl_yaml_scan_field(row, sub, strlen(sub), next, &kind, &next, &s, &u, &real, &text);
    assert(!kind && !text.Size && text.Data);
    const char batch[] = "/row/batch %*3c-%u /row/tax %*u%%:%lf";
    unsigned lot;
    double tax;
    assert(fy_document_scanf(tree, batch, &lot, &tax) == 2);
    xl_yaml_scan_field(root, batch, strlen(batch), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == 2 && u == lot && lot == 2048 && !s && !real && !text.Size);
    xl_yaml_scan_field(root, batch, strlen(batch), next, &kind, &next, &s, &u, &real, &text);
    assert(kind == 3 && real == tax && tax == 3.75 && !u && next == strlen(batch));
    const char lane[] = "/batch %*[^-]-%*u/%c /rate %*f:%u";
    char letter = 0;
    assert(fy_node_scanf(row, lane, &letter, &lot) == 1);
    xl_yaml_scan_field(row, lane, strlen(lane), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == 4 && text.Size == 1 && text.Data[0] == letter && letter == 'A' && !u);
    xl_yaml_scan_field(row, lane, strlen(lane), next, &kind, &next, &s, &u, &real, &text);
    assert(!kind && !real && !text.Size && next == strlen(lane));

    // libfyaml uses one output per path, even with skipped suffixes.
    const char suffix[] = "/row/count %dpk /row/batch %*3c-%u/%*c";
    count = 0;
    lot = 0;
    assert(fy_document_scanf(tree, suffix, &count, &lot) == 2 && count == 42 && lot == 2048);
    xl_yaml_scan_field_ex(root, suffix, strlen(suffix), 0, 1, &kind, &next, &s, &u, &real, &text);
    assert(kind == 1 && s == count && !u && !text.Size);
    xl_yaml_scan_field_ex(root, suffix, strlen(suffix), next, 1, &kind, &next, &s, &u, &real, &text);
    assert(kind == 2 && u == lot && !s && next == strlen(suffix));
    const char mismatch[] = "/count %dg /batch %*3c-%u/%*u";
    assert(fy_node_scanf(row, mismatch, &count, &lot) == 2 && count == 42 && lot == 2048);
    xl_yaml_scan_field(row, mismatch, strlen(mismatch), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == 1 && s == count);
    size_t second = next;
    xl_yaml_scan_field(row, mismatch, strlen(mismatch), second, &kind, &next, &s, &u, &real, &text);
    assert(kind == 2 && u == lot);
    xl_yaml_scan_field_ex(row, mismatch, strlen(mismatch), second, 1, &kind, &next, &s, &u, &real, &text);
    assert(kind == 0 && next == strlen(mismatch) && !u && !text.Size);

    // A late allocation failure must not return a previously parsed field.
    const char trailing[] = "/long %1c%*lf%*[.]";
    fail_allocation = call_count + 1;
    xl_yaml_scan_field_ex(row, trailing, strlen(trailing), 0, 1, &kind, &next, &s, &u, &real, &text);
    assert(kind == -3 && call_count == fail_allocation && !next && !text.Size);
    fail_allocation = 0;
    xl_yaml_scan_field_ex(row, trailing, strlen(trailing), 0, 1, &kind, &next, &s, &u, &real, &text);
    assert(kind == 4 && text.Size == 1 && text.Data[0] == '1' && next == strlen(trailing));

    const char skipped[] = "/long %*lf%2c";
    fail_allocation = call_count + 1;
    xl_yaml_scan_field(row, skipped, strlen(skipped), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == -3 && call_count == fail_allocation && !next && !text.Size);
    fail_allocation = 0;
    xl_yaml_scan_field(row, skipped, strlen(skipped), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == 4 && text.Size == 2 && !memcmp(text.Data, "..", 2) && !real);
    const char large[] = "/long %lf";
    fail_allocation = call_count + 1;
    xl_yaml_scan_field(row, large, strlen(large), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == -3 && call_count == fail_allocation);
    fail_allocation = 0;
    xl_yaml_scan_field(row, large, strlen(large), 0, &kind, &next, &s, &u, &real, &text);
    assert(kind == 3 && real == 123.5);
    xl_yaml_close(doc);
}

static void check_display(void)
{
    const char text[] = "load:\n  dock: west\n  units: 6";
    void *doc = xl_yaml_open(text, sizeof(text) - 1);
    assert(doc && xl_yaml_valid(doc));
    struct fy_document *tree = xl_yaml_tree(doc);
    assert(xl_yaml_display(tree, -1, 0, 0) == -1);
    assert(xl_yaml_display(tree, 1, FYECF_EXTENDED_CFG, 0) == -1);
    assert(xl_yaml_display(tree, 1, 0, FYEXCF_OUTPUT_FILE) == -1);
    const unsigned modes[] = {FYEXCF_COLOR_AUTO, FYEXCF_COLOR_NONE | FYEXCF_VISIBLE_WS,
        FYEXCF_COLOR_FORCE, FYEXCF_COLOR_FORCE | FYEXCF_VISIBLE_WS};
    for (unsigned i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        FILE *left = fopen("display-adapter.txt", "w+b");
        FILE *right = fopen("display-sdk.txt", "w+b");
        assert(left && right);
        unsigned flags = i ? FYECF_MODE_BLOCK : 0;
        assert(!xl_yaml_display(tree, descriptor_number(left), flags, modes[i]));
        // SDK chooses color and extended indicators from its own output file.
        struct fy_emitter_xcfg cfg = {
            .cfg.flags = flags | FYECF_EXTENDED_CFG,
            .xflags = FYEXCF_OUTPUT_FILE | modes[i],
            .output_fp = right
        };
        struct fy_emitter *emitter = fy_emitter_create(&cfg.cfg);
        assert(emitter && !fy_emit_document(emitter, tree));
        fy_emitter_destroy(emitter);
        assert(!fflush(right));
        assert(!fseek(left, 0, SEEK_SET) && !fseek(right, 0, SEEK_SET));
        char actual[2048], expected[2048];
        size_t n = fread(actual, 1, sizeof(actual), left);
        assert(n > 0 && n < sizeof(actual) && fread(expected, 1, sizeof(expected), right) == n);
        assert(!memcmp(actual, expected, n));
        actual[n] = 0;
        assert((strchr(actual, '\x1b') != NULL) == (i >= 2));
        assert((strstr(actual, "\xe2\x90\xa3") != NULL) == (i == 3));
#ifdef XL_YAML_TEST_FILE_FAILURES
        for (int mode = 1; mode <= 2; ++mode) {
            assert(!fseek(left, 0, SEEK_SET));
            flushes = closes = 0;
            fail_io = mode;
            assert(xl_yaml_display(tree, descriptor_number(left), flags, modes[i]) == -3);
            assert(flushes == 1 && closes == 1);
            fail_io = 0;
        }
#endif
        assert(!fclose(left) && !fclose(right));
        assert(!remove("display-adapter.txt") && !remove("display-sdk.txt"));
    }
    xl_yaml_close(doc);
}

#ifdef _WIN32
#include <windows.h>
#endif
static void check_heap_usage(void)
{
    size_t groups, blocks, payload, units, used, available, total;
    assert(!xl_yaml_heap_usage(NULL, 0, &groups, &blocks, &payload, &units, &used, &available, &total));
    assert(!groups && !blocks && !payload && !units && !used && !available && !total);
    assert(!xl_yaml_heap_dump(NULL));
    for (int kind = 0; kind < 3; ++kind) {
        void *pool = kind == 0 ? xl_yaml_heap_limited(3) :
                     kind == 1 ? xl_yaml_heap_segmented(4096, 3) : xl_yaml_heap_mapped(65536, 3);
        assert(pool && !xl_yaml_heap_usage(pool, 1, &groups, &blocks, NULL, &units, &used, &available, &total));
        void *keep = xl_yaml_heap_allocate(pool, 4, 1);
        assert(keep && xl_yaml_block_write(keep, 0, (const uint8_t *)"B119", 4));
        for (int round = 0; round < 32; ++round) {
            void *peer = xl_yaml_heap_group(pool);
            assert(peer);
            fail_allocation = call_count + 1;
            assert(!xl_yaml_heap_allocate(peer, 23, 8) && call_count == fail_allocation);
            fail_allocation = 0;
            assert(xl_yaml_heap_usage(peer, 0, &groups, &blocks, &payload, &units, &used, &available, &total));
            assert(groups == 1 && !blocks && !payload && !units && !used && !available && !total);
            void *empty = xl_yaml_heap_allocate(peer, 0, 1);
            void *data = xl_yaml_heap_allocate(peer, 17, 16);
            assert(empty && data);
            assert(xl_yaml_heap_usage(peer, 1, &groups, &blocks, &payload, &units, &used, &available, &total));
            assert(groups == 2 && blocks == 3 && payload == 21 && units >= 2);
            assert(used == (kind == 0 ? 22 : 37) && total > used + available);
            if (!round) assert(xl_yaml_heap_dump(pool));
            xl_yaml_block_close(empty);
            if (round % 2) {
                xl_yaml_heap_close(peer);
                assert(!xl_yaml_heap_dump(peer));
                assert(!xl_yaml_heap_usage(peer, 0, &groups, &blocks, &payload, &units, &used, &available, &total));
                assert(xl_yaml_heap_usage(pool, 1, &groups, &blocks, &payload, &units, &used, &available, &total));
                assert(groups == 2 && blocks == 2 && payload == 21);
                xl_yaml_block_close(data);
            } else {
                assert(xl_yaml_heap_reset(peer) == 1);
                assert(xl_yaml_heap_usage(peer, 0, &groups, &blocks, &payload, &units, &used, &available, &total));
                assert(groups == 1 && !blocks && !payload && !units && !total);
                xl_yaml_block_close(data);
                xl_yaml_heap_close(peer);
            }
            assert(xl_yaml_heap_usage(pool, 1, &groups, &blocks, &payload, &units, &used, &available, &total));
            assert(groups == 1 && blocks == 1 && payload == 4 && units == 1 && used == 4);
            xbytesview view;
            xl_yaml_block_snapshot(keep, &view);
            assert(view.Size == 4 && !memcmp(view.Data, "B119", 4));
        }
        xl_yaml_heap_close(pool);
        xl_yaml_block_close(keep);
    }
}

static void check_mapped_groups(void)
{
    size_t count, used, before, after, other;
    assert(!xl_yaml_heap_mapped(0, 1) && !xl_yaml_heap_mapped(SIZE_MAX, 1));
    assert(!xl_yaml_heap_mapped(1, 0) && !xl_yaml_heap_mapped(1, 32));
    for (int step = 1; step <= 2; ++step) {
        fail_allocation = call_count + step;
        assert(!xl_yaml_heap_mapped(1, 1) && call_count == fail_allocation);
        fail_allocation = 0;
    }
    void *root = xl_yaml_heap_mapped(262144, 2);
    assert(root);
    void *peer = xl_yaml_heap_group(root);
    assert(peer && !xl_yaml_heap_group(root));
    void *keep = xl_yaml_heap_allocate(peer, 3, 1);
    assert(keep && xl_yaml_block_write(keep, 0, (const uint8_t *)"B03", 3));
    assert(xl_yaml_heap_segments(peer, &count, &used, &other) == 1 && used == 3);
    for (unsigned round = 0; round < 32; ++round) {
        xl_yaml_heap_trim(root);
        void *ticket = xl_yaml_heap_allocate(root, 3, 4096);
        assert(ticket && xl_yaml_block_write(ticket, 0, (const uint8_t *)"A07", 3));
        xbytesview view;
        xl_yaml_block_snapshot(ticket, &view);
        const uint8_t *address = view.Data;
        assert(view.Size == 3 && !((uintptr_t)address & 4095));
        assert(xl_yaml_heap_segments(root, &count, &used, &before) == 1);
        assert(count == 1 && used == 3 + 4095 && before >= 262144);
#ifdef _WIN32
        MEMORY_BASIC_INFORMATION page;
        const void *tail = (const void *)((uintptr_t)address + 131072);
        assert(VirtualQuery(tail, &page, sizeof(page)) && page.State == MEM_COMMIT);
#endif
        xl_yaml_heap_trim(root);
        xl_yaml_heap_trim(root);
        assert(xl_yaml_heap_segments(root, &count, &used, &after) == 1);
        assert(count == 1 && used == 3 + 4095 && after > used && after < before);
#ifdef _WIN32
        assert(VirtualQuery(tail, &page, sizeof(page)) && page.State == MEM_RESERVE);
#endif
        xl_yaml_block_snapshot(ticket, &view);
        assert(view.Data == address && !memcmp(view.Data, "A07", 3));
        assert(xl_yaml_block_write(ticket, 2, (const uint8_t *)"8", 1));
        fail_allocation = call_count + 1;
        assert(!xl_yaml_heap_allocate(root, 64, 8) && call_count == fail_allocation);
        fail_allocation = 0;
        void *more = xl_yaml_heap_allocate(root, 131072, 64);
        assert(more && xl_yaml_block_write(more, 131071, (const uint8_t *)"X", 1));
        xl_yaml_heap_trim(root);
        assert(xl_yaml_heap_segments(root, &count, &used, &after) == 1 && count == 2);
        assert(!memcmp(address, "A08", 3));
        xl_yaml_block_snapshot(more, &view);
        assert(view.Size == 131072 && ((const uint8_t *)view.Data)[131071] == 'X');
        assert(xl_yaml_heap_reset(root) == 2);
        assert(!xl_yaml_block_valid(ticket) && !xl_yaml_block_valid(more));
        xl_yaml_block_close(ticket);
        xl_yaml_block_close(more);
        assert(xl_yaml_heap_segments(peer, &count, &used, &after) == 1 && after == other);
        xl_yaml_block_snapshot(keep, &view);
        assert(view.Size == 3 && !memcmp(view.Data, "B03", 3));
    }
    xl_yaml_heap_close(root);
    xl_yaml_heap_close(peer);
    xl_yaml_block_close(keep);
}

static void check_segmented_groups(void)
{
    size_t count, used, total, first_total = 0;
    assert(!xl_yaml_heap_segmented(0, 1) && !xl_yaml_heap_segmented(SIZE_MAX, 1));
    assert(!xl_yaml_heap_segmented(1, 0) && !xl_yaml_heap_segmented(1, 32));
    for (int step = 1; step <= 2; ++step) {
        fail_allocation = call_count + step;
        assert(!xl_yaml_heap_segmented(1, 1) && call_count == fail_allocation);
        fail_allocation = 0;
    }
    void *root = xl_yaml_heap_segmented(4096, 2);
    void *peer = xl_yaml_heap_group(root);
    assert(peer && !xl_yaml_heap_group(peer));
    assert(xl_yaml_heap_caps(root) & FYACF_CAN_FREE_TAG);
    assert(!(xl_yaml_heap_caps(peer) & FYACF_CAN_FREE_INDIVIDUAL));
    void *keep = xl_yaml_heap_allocate(peer, 3, 8);
    assert(keep && xl_yaml_block_write(keep, 0, (const uint8_t *)"B03", 3));
    for (unsigned round = 0; round < 128; ++round) {
        assert(xl_yaml_heap_segments(root, &count, &used, &total) == 1);
        assert(!count && !used && !total);
        void *a = xl_yaml_heap_allocate(root, 4096, 4096);
        void *b = xl_yaml_heap_allocate(root, 131072, 65536);
        assert(a && b && xl_yaml_heap_count(root) == 2);
        xbytesview view;
        xl_yaml_block_snapshot(a, &view);
        assert(view.Size == 4096 && !((uintptr_t)view.Data & 4095));
        assert(xl_yaml_block_write(a, 4095, (const uint8_t *)"X", 1));
        xl_yaml_block_snapshot(b, &view);
        assert(view.Size == 131072 && !((uintptr_t)view.Data & 65535));
        assert(!((const uint8_t *)view.Data)[131071]);
        assert(xl_yaml_block_write(b, 131071, (const uint8_t *)"Y", 1));
        xl_yaml_block_close(a);
        fail_allocation = call_count + 1;
        assert(!xl_yaml_heap_allocate(root, 10, 8) && call_count == fail_allocation);
        fail_allocation = 0;
        xl_yaml_heap_trim(root);
        assert(xl_yaml_heap_count(root) == 1);
        assert(xl_yaml_heap_segments(root, &count, &used, &total) == 1);
        assert(count == 2 && used == 4096 + 4095 + 131072 + 65535 && total > used);
        if (!round) first_total = total;
        assert(first_total == total);
        assert(xl_yaml_heap_reset(root) == 1 && !xl_yaml_block_valid(b));
        xl_yaml_block_snapshot(b, &view);
        assert(!view.Data && !view.Size);
        xl_yaml_block_close(b);
        xl_yaml_block_snapshot(keep, &view);
        assert(view.Size == 3 && !memcmp(view.Data, "B03", 3));
    }
    xl_yaml_heap_close(peer);
    assert(!xl_yaml_heap_caps(peer) && xl_yaml_heap_segments(peer, &count, &used, &total) < 0);
    xl_yaml_block_close(keep);
    assert(xl_yaml_heap_groups(root) == 1);
    xl_yaml_heap_close(root);
}

static void check_group_allocation(void)
{
    assert(!xl_yaml_heap_limited(0) && !xl_yaml_heap_limited(32));
    assert(xl_yaml_heap_set_limit(NULL, 1) < 0);
    void *root = xl_yaml_heap_limited(1);
    assert(root && !xl_yaml_heap_group(root));
    assert(xl_yaml_heap_set_limit(root, 0) < 0 && xl_yaml_heap_set_limit(root, 32) < 0);
    assert(xl_yaml_heap_set_limit(root, 31) == 1);
    void *queue = xl_yaml_heap_group(root);
    void *ticket = xl_yaml_heap_allocate(queue, 5, 256);
    assert(ticket && xl_yaml_block_write(ticket, 0, (const uint8_t *)"A-117", 5));
    xbytesview original, current;
    xl_yaml_block_snapshot(ticket, &original);
    xl_yaml_heap_close(root);
    fail_allocation = call_count + 1;
    for (unsigned i = 0; i < 64; ++i) {
        assert(xl_yaml_heap_set_limit(queue, 1) == 1);
        assert(!xl_yaml_heap_group(queue));
        assert(xl_yaml_heap_set_limit(queue, 31) == 1);
    }
    assert(call_count + 1 == fail_allocation);
    fail_allocation = 0;
    xl_yaml_block_snapshot(ticket, &current);
    assert(current.Size == 5 && current.Data == original.Data && !memcmp(current.Data, "A-117", 5));
    root = xl_yaml_heap_group(queue);
    assert(root);
    xl_yaml_heap_close(queue);
    assert(xl_yaml_heap_set_limit(queue, 1) < 0);
    assert(!xl_yaml_heap_set_limit(root, 1) && xl_yaml_heap_capacity(root) == 31);
    xl_yaml_block_close(ticket);
    assert(xl_yaml_heap_set_limit(root, 1) == 1 && xl_yaml_heap_capacity(root) == 1);
    xl_yaml_heap_close(root);

    void *groups[31];
    groups[0] = xl_yaml_heap_create();
    assert(groups[0] && xl_yaml_heap_capacity(groups[0]) == 31);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_heap_group(groups[0]) && call_count == fail_allocation);
    fail_allocation = 0;
    assert(xl_yaml_heap_groups(groups[0]) == 1);
    for (unsigned i = 1; i < 31; ++i) {
        groups[i] = xl_yaml_heap_group(groups[i - 1]);
        assert(groups[i] && xl_yaml_heap_groups(groups[i]) == i + 1);
    }
    assert(!xl_yaml_heap_group(groups[0]));
    void *block = xl_yaml_heap_allocate(groups[0], 7, 1);
    assert(block);
    xl_yaml_heap_close(groups[0]);
    assert(!xl_yaml_heap_group(groups[0]));
    assert(!xl_yaml_heap_group(groups[1]));
    xl_yaml_block_close(block);
    assert(xl_yaml_heap_groups(groups[1]) == 30);
    groups[0] = xl_yaml_heap_group(groups[1]);
    assert(groups[0] && xl_yaml_heap_groups(groups[0]) == 31);
    for (unsigned i = 0; i < 31; ++i) xl_yaml_heap_close(groups[i]);
}

static void check_group_reset(void)
{
    assert(!xl_yaml_heap_reset(NULL) && !xl_yaml_block_valid(NULL));
    xl_yaml_heap_trim(NULL);
    void *root = xl_yaml_heap_limited(2);
    void *peer = xl_yaml_heap_group(root);
    void *pending = xl_yaml_heap_allocate(peer, 1, 8);
    assert(root && peer && pending && xl_yaml_block_write(pending, 0, (const uint8_t *)"B", 1));
    void *blocks[65];
    for (unsigned i = 0; i < 65; ++i) {
        blocks[i] = xl_yaml_heap_allocate(root, i, (size_t)1 << (i % 13));
        assert(xl_yaml_block_valid(blocks[i]));
    }
    for (unsigned i = 1; i < 65; i += 2)
        xl_yaml_block_close(blocks[i]);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_heap_allocate(root, 10, 16) && call_count == fail_allocation);
    fail_allocation = call_count + 1;
    assert(xl_yaml_heap_count(root) == 33);
    xl_yaml_heap_trim(root);
    assert(xl_yaml_heap_reset(root) == 33 && !xl_yaml_heap_reset(root));
    assert(call_count + 1 == fail_allocation);
    fail_allocation = 0;
    assert(!xl_yaml_heap_count(root) && xl_yaml_heap_groups(root) == 2);
    assert(!xl_yaml_heap_group(root));
    void *fresh = xl_yaml_heap_allocate(root, 2, 16);
    assert(fresh && xl_yaml_block_valid(fresh));
    xl_yaml_heap_close(root);
    assert(!xl_yaml_heap_reset(root) && xl_yaml_block_valid(fresh));
    xl_yaml_heap_trim(root);
    xl_yaml_block_close(fresh);
    xbytesview view;
    xl_yaml_block_snapshot(pending, &view);
    assert(view.Size == 1 && !memcmp(view.Data, "B", 1));
    assert(xl_yaml_heap_groups(peer) == 1);
    xl_yaml_heap_close(peer);
    xl_yaml_block_close(pending);
    // The pool is gone. Each detached wrapper must still be safe to query and close.
    for (unsigned i = 0; i < 65; i += 2) {
        assert(!xl_yaml_block_valid(blocks[i]));
        assert(!xl_yaml_block_write(blocks[i], 0, NULL, 0));
        xl_yaml_block_snapshot(blocks[i], &view);
        assert(!view.Data && !view.Size);
        xl_yaml_block_close(blocks[i]);
    }
}

static void check_individual_blocks(void)
{
    fail_allocation = call_count + 1;
    assert(!xl_yaml_heap_create() && call_count == fail_allocation);
    fail_allocation = 0;
    void *heap = xl_yaml_heap_create();
    assert(heap && !xl_yaml_heap_count(heap));
    assert(!xl_yaml_heap_allocate(heap, SIZE_MAX, 8));
    assert(!xl_yaml_heap_allocate(heap, 1, SIZE_MAX));
    assert(!xl_yaml_heap_allocate(heap, 1, 0));
    assert(!xl_yaml_heap_allocate(heap, 1, 3));
    fail_allocation = call_count + 1;
    assert(!xl_yaml_heap_allocate(heap, 17, 1) && call_count == fail_allocation);
    fail_allocation = 0;
    void *blocks[64];
    const uint8_t data[] = { 12, 0, 17 };
    for (unsigned i = 0; i < 64; ++i) {
        size_t alignment = (size_t)1 << (i % 13);
        blocks[i] = xl_yaml_heap_allocate(heap, i, alignment);
        assert(blocks[i] && xl_yaml_heap_count(heap) == i + 1);
        xbytesview view;
        xl_yaml_block_snapshot(blocks[i], &view);
        assert(view.Size == i && !((uintptr_t)view.Data & (alignment - 1)));
        for (size_t j = 0; j < view.Size; j++) assert(((const uint8_t *)view.Data)[j] == 0);
        assert(xl_yaml_block_write(blocks[i], i, NULL, 0));
        assert(!xl_yaml_block_write(blocks[i], i, data, 1));
        assert(!xl_yaml_block_write(blocks[i], SIZE_MAX, data, 1));
        assert(!xl_yaml_block_write(blocks[i], 0, data, SIZE_MAX));
        if (i >= 3) assert(xl_yaml_block_write(blocks[i], i - 3, data, 3));
    }
    for (unsigned i = 1; i < 64; i += 2)
        xl_yaml_block_close(blocks[i]);
    assert(xl_yaml_heap_count(heap) == 32);
    xl_yaml_heap_close(heap);
    assert(!xl_yaml_heap_allocate(heap, 1, 1));
    for (int i = 62; i >= 0; i -= 2) {
        xbytesview view;
        xl_yaml_block_snapshot(blocks[i], &view);
        if (i >= 4) assert(!memcmp((const uint8_t *)view.Data + i - 3, data, 3));
        xl_yaml_block_close(blocks[i]);
    }
    xl_yaml_block_close(NULL);
    xl_yaml_heap_close(NULL);
}

static void check_descriptors(void)
{
    const char source[] = "dock: west";
    void *doc = xl_yaml_open(source, sizeof(source) - 1);
    assert(doc && xl_yaml_valid(doc));
    struct fy_document *tree = xl_yaml_tree(doc);
    assert(!xl_yaml_reader_fd(-1, 0));
    assert(xl_yaml_emit_fd(tree, -1, FYECF_DEFAULT) == -1);
    assert(xl_yaml_emit_fd(tree, 1, FYECF_EXTENDED_CFG) == -1);

    // Compare bytes and parser events against the raw SDK on a separate file.
    FILE *a = fopen("descriptor-adapter.yaml", "w+b");
    FILE *b = fopen("descriptor-sdk.yaml", "w+b");
    assert(a && b);
    assert(!setvbuf(a, NULL, _IONBF, 0) && !setvbuf(b, NULL, _IONBF, 0));
    assert(fwrite("skip:", 1, 5, a) == 5 && !fflush(a));
    assert(fwrite("skip:", 1, 5, b) == 5 && !fflush(b));
    int left = descriptor_number(a), right = descriptor_number(b);
    assert(!xl_yaml_emit_fd(tree, left, FYECF_DEFAULT));
    assert(!fy_emit_document_to_fd(tree, FYECF_DEFAULT, right));
    assert(!fseek(a, 0, SEEK_SET) && !fseek(b, 0, SEEK_SET));
    char actual[128], reference[128];
    size_t n = fread(actual, 1, sizeof(actual), a);
    assert(n > 5 && n < sizeof(actual) && fread(reference, 1, sizeof(reference), b) == n);
    assert(!memcmp(actual, "skip:", 5) && !memcmp(actual, reference, n));

    // Drop an unused input, fail a replacement, then parse at the current offset.
    assert(!fseek(a, 5, SEEK_SET) && !fseek(b, 5, SEEK_SET));
    struct XlYamlReader *reader = xl_yaml_reader_fd(left, 0);
    assert(reader);
    xl_yaml_reader_close(reader);
    reader = xl_yaml_reader_open("old", 3, 0);
    assert(reader);
    fail_allocation = call_count + 1;
    assert(xl_yaml_reader_reset_fd(reader, left) == -1);
    fail_allocation = 0;
    assert(xl_yaml_reader_event(reader)->type == FYET_STREAM_START);
    assert(!xl_yaml_reader_reset_fd(reader, left));
    struct fy_parse_cfg cfg = {.flags = FYPCF_DISABLE_MMAP_OPT | FYPCF_DISABLE_BUFFERING};
    struct fy_parser *parser = fy_parser_create(&cfg);
    int copy = clone_descriptor(right);
    assert(parser && copy >= 0 && !fy_parser_set_input_fd(parser, copy));
    struct fy_event *event;
    int count = 0;
    while ((event = fy_parser_parse(parser)) != NULL) {
        struct fy_event *got = xl_yaml_reader_event(reader);
        assert(got && got->type == event->type);
        if (event->type == FYET_SCALAR) {
            size_t glen = 0, slen = 0;
            const char *g = fy_token_get_text(got->scalar.value, &glen);
            const char *s = fy_token_get_text(event->scalar.value, &slen);
            assert(g && s && glen == slen && !memcmp(g, s, slen));
            count++;
        }
        fy_parser_event_free(parser, event);
    }
    assert(count == 2 && !fy_parser_get_stream_error(parser));
    fy_parser_destroy(parser);
    assert(!xl_yaml_reader_event(reader) && !xl_yaml_reader_failed(reader));
    xl_yaml_reader_close(reader);
    assert(!fclose(b));

#ifdef XL_YAML_TEST_FILE_FAILURES
    for (int mode = 1; mode <= 2; ++mode) {
        fail_io = mode;
        flushes = closes = 0;
        assert(!fseek(a, 5, SEEK_SET));
        assert(xl_yaml_emit_fd(tree, left, FYECF_DEFAULT) == -3);
        assert(flushes == 1 && closes == 1);
    }
    fail_io = 0;
#endif
    assert(!fseek(a, 5, SEEK_SET));
    assert(!xl_yaml_emit_fd(tree, left, FYECF_DEFAULT));
    assert(!fseek(a, 5, SEEK_SET));
    reader = xl_yaml_reader_fd(left, 0);
    assert(reader && !fclose(a));
    void *retained = xl_yaml_reader_document(reader);
    assert(retained && xl_yaml_valid(retained));
    xl_yaml_reader_close(reader);
    xl_yaml_close(retained);
    assert(!remove("descriptor-adapter.yaml") && !remove("descriptor-sdk.yaml"));
#ifndef _WIN32
    int pair[2];
    assert(!pipe(pair));
    assert(!fcntl(pair[0], F_SETFL, O_NONBLOCK));
    assert(!xl_yaml_reader_fd(pair[0], 0));
    assert(xl_yaml_emit_fd(tree, pair[0], FYECF_DEFAULT) == -2);
    assert(!close(pair[0]) && !close(pair[1]));
#endif
    xl_yaml_close(doc);
}

static void check_file_output(void)
{
    const char source[] = "count: 3";
    void *doc = xl_yaml_open(source, sizeof(source) - 1);
    assert(doc);
    struct fy_document *tree = xl_yaml_tree(doc);
    assert(tree && xl_yaml_emit_file(tree, NULL, FYECF_DEFAULT, 0) == -1);
    assert(xl_yaml_emit_file(tree, "", FYECF_DEFAULT, 0) == -1);
    assert(xl_yaml_emit_file(NULL, __FILE__, FYECF_DEFAULT, 0) == -1);
    assert(xl_yaml_emit_file(tree, __FILE__, FYECF_EXTENDED_CFG, 0) == -1);
#ifdef _WIN32
    fail_allocation = call_count + 1;
    assert(xl_yaml_emit_file(tree, __FILE__, FYECF_DEFAULT, 0) == -2);
    assert(call_count == fail_allocation);
    fail_allocation = 0;
#endif
#ifdef XL_YAML_TEST_FILE_FAILURES
    // Run in the test runner's private working directory. The real streams
    // are flushed and closed even when the simulated result is EOF.
    const char *outputs[] = {"ok.yaml", "flush.yaml", "close.yaml"};
    for (int mode = 0; mode < 3; ++mode) {
        fail_io = mode;
        flushes = closes = 0;
        int result = xl_yaml_emit_file(tree, outputs[mode], FYECF_DEFAULT, 0);
        assert(result == (mode ? -3 : 0));
        assert(flushes == 1 && closes == 1);
    }
    fail_io = 0;
#endif
    assert(xl_yaml_emit_file(tree, __FILE__, FYECF_DEFAULT, 0) == -2);
    assert(xl_yaml_valid(doc));
    xl_yaml_close(doc);
}

static void check_filename_modes(void)
{
    // Compare the path adapter against the SDK's own filename route.
    const char *names[] = {"order.1.json", "upper.JSON", "pack.json.yaml"};
    const unsigned modes[] = {FYPCF_JSON_AUTO, FYPCF_JSON_NONE, FYPCF_JSON_FORCE};
    void *doc = xl_yaml_open("qty: 3", 6);
    assert(doc && xl_yaml_valid(doc));
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i) {
        assert(!xl_yaml_emit_file(xl_yaml_tree(doc), names[i], FYECF_MODE_JSON_ONELINE, 0));
        for (size_t j = 0; j < sizeof(modes) / sizeof(*modes); ++j) {
            struct fy_parse_cfg cfg = {.flags = modes[j] | FYPCF_QUIET};
            struct fy_parser *parser = fy_parser_create(&cfg);
            assert(parser && !fy_parser_set_input_file(parser, names[i]));
            struct XlYamlReader *reader = xl_yaml_reader_file(names[i], modes[j]);
            assert(reader);
            struct fy_event *event;
            int count = 0;
            while ((event = fy_parser_parse(parser)) != NULL) {
                struct fy_event *copy = xl_yaml_reader_event(reader);
                assert(copy && event->type == copy->type);
                if (event->type == FYET_MAPPING_START) {
                    assert(fy_parser_is_in_json_mode(parser) == xl_yaml_reader_is_json(reader));
                    assert(xl_yaml_reader_is_json(reader) == (j == 2 || (i == 0 && j == 0)));
                }
                ++count;
                fy_parser_event_free(parser, event);
            }
            assert(count == 8 && !fy_parser_get_stream_error(parser));
            assert(!xl_yaml_reader_event(reader) && !xl_yaml_reader_failed(reader));
            fy_parser_destroy(parser);
            if (!i && !j) {
                fail_allocation = call_count + 1;
                assert(xl_yaml_reader_reset(reader, "qty: 4", 6) == -1);
                assert(call_count == fail_allocation);
                fail_allocation = 0;
                assert(!xl_yaml_reader_reset(reader, "qty: 4", 6));
                assert(xl_yaml_reader_event(reader)->type == FYET_STREAM_START);
                assert(xl_yaml_reader_event(reader)->type == FYET_DOCUMENT_START);
                assert(xl_yaml_reader_event(reader)->type == FYET_MAPPING_START);
                assert(xl_yaml_reader_is_yaml(reader));
            }
            xl_yaml_reader_close(reader);
        }
        assert(!remove(names[i]));
    }
    xl_yaml_close(doc);
}

static void check_file_input(void)
{
    // Open this translation unit without parsing it. It is present at build time.
    assert(!xl_yaml_reader_file(NULL, 0) && !xl_yaml_reader_file("", 0));
    assert(xl_yaml_reader_reset_file(NULL, __FILE__) == -1);
    struct XlYamlReader *reader = xl_yaml_reader_open("value", 5, 0);
    assert(reader && xl_yaml_reader_token(reader));
    fail_allocation = call_count + 1;
    assert(xl_yaml_reader_reset_file(reader, __FILE__) == -1);
    fail_allocation = 0;
    assert(xl_yaml_reader_token(reader));
    void *cursor = xl_yaml_cursor_open(reader);
    assert(cursor && xl_yaml_reader_reset_file(reader, __FILE__) == -1);
    xl_yaml_cursor_close(cursor);
    assert(!xl_yaml_reader_reset_file(reader, __FILE__));
    assert(!xl_yaml_reader_reset_file(reader, __FILE__));
    assert(!xl_yaml_reader_reset(reader, "again", 5));
    xl_yaml_reader_close(reader);
}

static void check_cursor(void)
{
    XlYamlOwner owner = {.reference = {.Data = &references}, .Hold = hold, .Drop = drop};
    struct XlYamlReader *reader = xl_yaml_reader_open("\"a\\0b\\nc\"", 9, 0);
    assert(reader && xl_yaml_reader_token(reader));
    can_hold = false;
    assert(xl_yaml_reader_reset_input(reader, empty_input, &references, &owner) == -1);
    can_hold = true;
    fail_allocation = call_count + 1;
    assert(xl_yaml_reader_reset_input(reader, empty_input, &references, &owner) == -1);
    assert(!references);
    for (int step = 1; step <= 2; ++step) {
        fail_allocation = call_count + step;
        assert(xl_yaml_reader_reset(reader, "valid", 5) == -1);
    }
    fail_allocation = 0;
    assert(xl_yaml_reader_token(reader));
    void *cursor = xl_yaml_cursor_open(reader);
    assert(cursor && xl_yaml_reader_pinned(reader));
    assert(!xl_yaml_cursor_open(reader) && !xl_yaml_reader_token(reader));
    assert(xl_yaml_reader_reset(reader, "", 0) == -1);
    void *data = reader;
    size_t length = 123;
    for (int mode = 0; mode <= 2; ++mode) {
        fail_allocation = call_count + 1;
        assert(xl_yaml_cursor_block(cursor, mode, 12, &data, &length) == -1);
        assert(!data && !length);
    }
    fail_allocation = 0;
    assert(xl_yaml_cursor_block(cursor, 2, 12, &data, &length) == 1);
    assert(length == 5 && !memcmp(data, "a\0b\nc", 5));
    xl_yaml_free(data);
    xl_yaml_cursor_close(cursor);
    assert(!xl_yaml_reader_pinned(reader));
    assert(!xl_yaml_reader_reset_input(reader, empty_input, &references, &owner));
    assert(references == 1 && xl_yaml_reader_token(reader));
    cursor = xl_yaml_cursor_open(reader);
    assert(cursor);
    xl_yaml_reader_close(reader);
    assert(references == 1);
    xl_yaml_cursor_rewind(cursor);
    xl_yaml_cursor_close(cursor);
    assert(!references);
}

static void check_callbacks(void)
{
    XlYamlOwner owner = {.reference = {.Data = &references}, .Hold = hold, .Drop = drop};
    char byte = 'x';
    assert(xl_yaml_input_copy(&byte, 1, "xx", 2) == -2 && byte == 'x');
    assert(xl_yaml_input_copy(&byte, 1, "", 1) == -3 && byte == 'x');
    assert(xl_yaml_input_copy(&byte, 1, "y", 1) == 1 && byte == 'y');
    assert(xl_yaml_input_copy(&byte, 1, NULL, 0) == 0);
    can_hold = false;
    assert(!xl_yaml_reader_input(0, empty_input, &references, &owner));
    assert(!xl_yaml_writer_output(0, 0, complete_output, &references, &owner));
    assert(!references);
    can_hold = true;
    fail_allocation = call_count + 1;
    assert(!xl_yaml_reader_input(0, empty_input, &references, &owner));
    fail_allocation = call_count + 1;
    assert(!xl_yaml_writer_output(0, 0, complete_output, &references, &owner));
    fail_allocation = 0;
    assert(!xl_yaml_writer_output(0, ~0u, complete_output, &references, &owner));
    assert(!references);
    struct XlYamlReader *reader = xl_yaml_reader_input(0, empty_input, &references, &owner);
    assert(reader && references == 1);
    assert(xl_yaml_reader_token(reader));
    xl_yaml_reader_close(reader);
    assert(!references);
    void *writer = xl_yaml_writer_output(0, 0, complete_output, &references, &owner);
    assert(writer && references == 1);
    const char *handles[] = {"!ex!"}, *prefixes[] = {"tag:example.org,2026:"};
    for (int offset = 1; offset <= 2; ++offset) {
        fail_allocation = call_count + offset;
        assert(xl_yaml_writer_document(writer, 0, 1, 2, handles, prefixes, 1) < 0);
        assert(references == 1);
    }
    fail_allocation = 0;
    xl_yaml_writer_close(writer);
    assert(!references);

    /* The SDK owns the retained callback after construction, including
     * destruction before a first document has been started. */
    writer = xl_yaml_writer_output(0, 0, complete_output, &references, &owner);
    assert(writer && references == 1);
    fy_emitter_destroy(writer);
    assert(!references);
    assert(xl_yaml_fragment_write(NULL, 0, 0, complete_output, NULL) == -1);

    unsigned flags = FYECF_DEFAULT | FYECF_MODE_BLOCK | FYECF_OUTPUT_COMMENTS;
    writer = xl_yaml_writer_output(flags, 0, complete_output, &references, &owner);
    assert(writer && references == 1);
    assert(!xl_yaml_writer_document(writer, 1, 0, 0, NULL, NULL, 0));
    assert(xl_yaml_writer_annotated(writer, FYSS_ANY, "a", 1, "", "", "b\0d", 3, "", 0) == -3);
    assert(xl_yaml_writer_annotated(writer, FYSS_ANY, "a\nb", 3, "", "", "", 0, "note", 4) == -3);
    char above[] = {'a', 'b'}, right[] = {'c', 'd'};
    assert(!xl_yaml_writer_annotated(writer, FYSS_ANY, "ok", 2, "", "", above, 2, right, 2));
    /* Early close must free the queued token and the retained output owner. */
    xl_yaml_writer_close(writer);
    assert(!references);
}

static void check_path(void)
{
    fail_allocation = call_count + 1;
    assert(!xl_yaml_path_parser(0));
    fail_allocation = call_count + 1;
    assert(!xl_yaml_path_executor(0));
    fail_allocation = call_count + 1;
    assert(!xl_yaml_path_compile(NULL, "/key", 4, 0));
    fail_allocation = 0;
    struct XlYamlParser *parser = xl_yaml_path_parser(0);
    struct XlYamlExecutor *executor = xl_yaml_path_executor(0);
    assert(parser && executor);
    assert(!xl_yaml_path_compile(parser, "/key\0tail", 9, 0));
    /* Failed allocation while capturing diagnostics must not poison the parser. */
    fail_allocation = call_count + 2;
    assert(!xl_yaml_path_compile(parser, "(", 1, 0));
    fail_allocation = 0;
    struct XlYamlExpression *invalid = xl_yaml_path_compile(parser, "(", 1, 0);
    assert(invalid && !xl_yaml_expression_value(invalid) && xl_yaml_expression_error(invalid)[0]);
    xl_yaml_expression_close(invalid);
    char source[] = "/items/*/id";
    struct XlYamlExpression *expr = xl_yaml_path_compile(parser, source, sizeof(source) - 1, 0);
    memset(source, 'x', sizeof(source));
    assert(expr && !xl_yaml_expression_error(expr));
    assert(xl_yaml_path_parser_reset(parser) == 0);
    xl_yaml_path_parser_close(parser);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_expression_dump(expr, FYET_NOTICE, "label"));
    fail_allocation = call_count + 1;
    assert(!xl_yaml_expression_document(expr));
    fail_allocation = 0;
    char *dump = xl_yaml_expression_dump(expr, FYET_NOTICE, "label");
    assert(dump && strstr(dump, "label") && strstr(dump, "every-child"));
    xl_yaml_free(dump);
    void *tree = xl_yaml_expression_document(expr);
    assert(tree);
    for (int i = 0; i < 4; ++i) {
        const char input[] = "items: [{id: one}, {id: two}]\n";
        void *doc = xl_yaml_open(input, sizeof(input) - 1);
        struct fy_node *root = xl_yaml_node(doc, "", 0);
        assert(root && xl_yaml_path_execute(executor, expr, root) == 0);
        struct fy_node *one = xl_yaml_path_next(executor);
        struct fy_node *two = xl_yaml_path_next(executor);
        assert(one && two && !xl_yaml_path_next(executor));
        assert(one == xl_yaml_json_pointer(root, "/items/0/id", 11, false, false));
        assert(two == xl_yaml_json_pointer(one, "2/1/id", 6, true, false));
        assert(fy_node_compare_text(one, "one", 3) && fy_node_compare_text(two, "two", 3));
        assert(xl_yaml_path_executor_reset(executor) == 0);
        xl_yaml_close(doc);
    }
    xl_yaml_path_executor_close(executor);
    xl_yaml_expression_close(expr);
    assert(xl_yaml_node(tree, "/chain/3/map-key", 16));
    xl_yaml_close(tree);
}

static int descending(int a, int b, void *context)
{
    int *calls = context;
    ++*calls;
    return (b > a) - (b < a);
}

static int tree_order(int side, void *a, void *b, int i, int j, void *user)
{
    int *calls = user;
    ++*calls;
    if (side) {
        assert(side == 1 || side == 2);
        assert(a && b && i != j);
        return (i > j) - (i < j);
    }
    assert(a && b && !i && !j);
    return !fy_node_compare(a, b);
}

static void check_tag_spans(void)
{
    const char input[] = "%TAG !p! tag:store.example,2026:\n--- !p!part%00key sample\n...\n";
    void *doc = xl_yaml_open(input, sizeof(input) - 1);
    struct fy_node *root = xl_yaml_node(doc, "", 0);
    assert(root);
    struct fy_token *token = fy_node_get_tag_token(root);
    void *copy = root;
    size_t length = 99;
    assert(token);
    const struct fy_tag *name = fy_tag_token_tag(token);
    assert(name && !strcmp(name->handle, "!p!") && !memcmp(name->prefix, "part\0key", 9));
    struct fy_token *directive;
    void *previous = NULL;
    const char *prefix = "tag:store.example,2026:";
    while ((directive = fy_document_tag_directive_iterate(fy_node_document(root), &previous))) {
        const struct fy_tag *pair = fy_tag_directive_token_tag(directive);
        assert(pair && pair->handle && pair->prefix);
        if (!strcmp(pair->handle, "!p!")) {
            assert(!strcmp(pair->prefix, prefix));
            break;
        }
    }
    assert(directive);
    fail_allocation = call_count + 1;
    assert(xl_yaml_token_part(token, 4, &copy, &length) == -1 && !copy && !length);
    fail_allocation = 0;
    assert(xl_yaml_token_part(token, 4, &copy, &length) == 1 && length == strlen(prefix));
    void *saved_prefix = copy;
    assert(xl_yaml_token_part(token, 1, &copy, &length) == 0 && !copy && !length);
    assert(xl_yaml_token_part(NULL, 0, &copy, &length) == 0 && !copy && !length);
    fail_allocation = call_count + 1;
    assert(xl_yaml_token_part(token, 3, &copy, &length) == -1 && !copy && !length);
    fail_allocation = 0;
    assert(xl_yaml_token_part(token, 3, &copy, &length) == 1 && length == 11);
    void *tags = xl_yaml_state_tags(fy_document_get_document_state(fy_node_document(root)));
    assert(tags);
    xl_yaml_close(doc);
    assert(!strcmp(saved_prefix, prefix));
    xl_yaml_free(saved_prefix);
    assert(!memcmp(copy, "!p!part\0key", 12));
    struct fy_tag *last = xl_yaml_tag_at(tags, 3);
    assert(last && !strcmp(last->handle, "!p!") && !strcmp(last->prefix, "tag:store.example,2026:"));
    assert(!xl_yaml_tag_at(tags, 4));
    xl_yaml_free(tags);
    xl_yaml_free(copy);
}

static void check_lookup_copy_fault(void)
{
    const char input[] = "{sample: \"a\\0b\", object: {}}";
    void *doc = xl_yaml_open(input, sizeof(input) - 1);
    struct fy_node *root = xl_yaml_node(doc, "", 0);
    void *data = root;
    size_t size = 9;
    assert(root);
    fail_allocation = call_count + 1;
    assert(xl_yaml_lookup_scalar(root, "sample", 6, &data, &size) == -1);
    assert(!data && !size);
    fail_allocation = 0;
    assert(xl_yaml_lookup_scalar(root, "object", 6, &data, &size) == 0);
    assert(!data && !size);
    assert(xl_yaml_lookup_scalar(root, "sample", 6, &data, &size) == 1);
    xl_yaml_close(doc);
    assert(data && size == 3 && !memcmp(data, "a\0b", 3));
    xl_yaml_free(data);
}

static void check_compare_faults(void)
{
    const char input[] = "{jobs: [{id: worker, retries: 2}], count: 1}";
    void *a = xl_yaml_open(input, sizeof(input) - 1);
    void *b = xl_yaml_open(input, sizeof(input) - 1);
    struct fy_node *x = xl_yaml_node(a, "", 0);
    struct fy_node *y = xl_yaml_node(b, "", 0);
    int calls = 0;
    assert(x && y);
    assert(xl_yaml_compare_tree(x, y, NULL, &calls) == -1);
    int start = call_count;
    assert(xl_yaml_compare_tree(x, y, tree_order, &calls) == 1);
    int allocations = call_count - start;
    assert(allocations == 4 && calls == 11);
    for (int i = 1; i <= allocations; ++i) {
        fail_allocation = call_count + i;
        assert(xl_yaml_compare_tree(x, y, tree_order, &calls) == -1);
        fail_allocation = 0;
        assert(fy_node_compare(x, y));
        assert(xl_yaml_compare_tree(x, y, tree_order, &calls) == 1);
    }
    xl_yaml_close(b);
    xl_yaml_close(a);
}

static void check_sort_faults(void)
{
    const char text[] = "[alpha, beta, gamma]";
    int hits = 0;
    void *doc = xl_yaml_open(text, sizeof(text) - 1);
    struct fy_node *node = xl_yaml_node(doc, "", 0);
    assert(node);
    for (int i = 1; i <= 2; ++i) {
        fail_allocation = call_count + i;
        assert(xl_yaml_sort_custom(node, descending, &hits) < 0 && !hits);
        assert(fy_node_compare_text(xl_yaml_node(doc, "/0", 2), "alpha", 5));
    }
    fail_allocation = 0;
    assert(!xl_yaml_sort_custom(node, descending, &hits) && hits);
    assert(fy_node_compare_text(xl_yaml_node(doc, "/0", 2), "gamma", 5));
    xl_yaml_close(doc);
}

static void check_copy_faults(void)
{
    const char left[] = "{key: value, items: []}";
    const char right[] = "{items: [one, two]}";
    int offset;
    for (offset = 1; offset < 30; ++offset) {
        call_count = fail_allocation = 0;
        void *dest = xl_yaml_open(left, sizeof(left) - 1);
        void *donor = xl_yaml_open(right, sizeof(right) - 1);
        assert(xl_yaml_valid(dest) && xl_yaml_valid(donor));
        assert(!xl_yaml_mapping_set(dest, xl_yaml_node(dest, "", 0), "new", 3, "text", 4));
        struct fy_node *key = xl_yaml_node(dest, "/key", 4);
        struct fy_node *root = xl_yaml_node(donor, "", 0);
        assert(key && root);
        assert(!xl_yaml_clone(donor, key));
        assert(xl_yaml_edit_node(dest, "", 0, donor, key, 0, 0) < 0);
        fail_allocation = call_count + offset;
        int status = xl_yaml_edit_node(dest, "", 0, donor, root, 0, 0);
        int hit = call_count >= fail_allocation;
        fail_allocation = 0;
        assert(root == xl_yaml_node(donor, "", 0));
        if (hit) {
            assert(status < 0 && xl_yaml_node(dest, "/key", 4) == key);
            assert(xl_yaml_count(xl_yaml_node(dest, "/items", 6)) == 0);
            assert(!xl_yaml_edit_node(dest, "", 0, donor, root, 0, 0));
        } else {
            assert(!status);
        }
        /* Re-importing A into B must not introduce an ownership cycle. */
        assert(!xl_yaml_edit_node(donor, "", 0, dest, xl_yaml_node(dest, "", 0), 0, 0));
        assert(xl_yaml_count(xl_yaml_node(donor, "/items", 6)) == 4);
        xl_yaml_close(donor);
        void *copy = xl_yaml_clone(dest, NULL);
        xl_yaml_close(dest);
        assert(copy);
        assert(fy_node_compare_text(xl_yaml_node(copy, "/items/1", 8), "two", 3));
        assert(fy_node_compare_text(xl_yaml_node(copy, "/new", 4), "text", 4));
        xl_yaml_close(copy);
        if (!hit) break;
    }
    assert(offset > 5 && offset < 30);
}

static void check_subtree(void)
{
    const char input[] = "[{key: [alpha, beta]}, [ignored], last]";
    struct XlYamlReader *reader = xl_yaml_reader_open(input, sizeof(input) - 1, 0);
    assert(reader && !xl_yaml_take_subtree(reader) && !xl_yaml_skip_subtree(reader));
    /* Fail each bridge allocation while retaining the input and adopting
     * the subtree. Keep the successful result across reader destruction. */
    void *tree = NULL;
    int i;
    for (i = 1; i < 20; ++i) {
        assert(!xl_yaml_reader_reset(reader, input, sizeof(input) - 1));
        for (int j = 0; j < 4; ++j) assert(xl_yaml_reader_event(reader));
        fail_allocation = call_count + i;
        tree = xl_yaml_take_subtree(reader);
        int hit = call_count >= fail_allocation;
        fail_allocation = 0;
        if (!hit) break;
        assert(!tree && xl_yaml_reader_failed(reader));
    }
    assert(i > 4 && tree && !xl_yaml_take_subtree(reader));
    assert(xl_yaml_reader_event(reader) && xl_yaml_skip_subtree(reader) == 1);
    assert(!xl_yaml_skip_subtree(reader));
    assert(xl_yaml_reader_event(reader));
    void *last = xl_yaml_take_subtree(reader);
    assert(last && !xl_yaml_reader_failed(reader));
    xl_yaml_reader_close(reader);
    assert(xl_yaml_scalar_length(xl_yaml_node(tree, "/key/1", 6)) == 4);
    assert(xl_yaml_scalar_length(xl_yaml_node(last, "", 0)) == 4);
    xl_yaml_close(tree);
    xl_yaml_close(last);
}

static void check_builder_preview(void)
{
    const char input[] = "--- {site: east, products: [tea, rice]}\n--- other\n";
    for (int stop = 1; stop < 20; ++stop) {
        struct XlYamlReader *reader = xl_yaml_reader_open(input, sizeof(input) - 1, 0);
        assert(reader && !xl_yaml_builder_can_preview(reader));
        for (int i = 0; i < stop; ++i) assert(xl_yaml_builder_step(reader));
        int ready = xl_yaml_builder_state(reader) == 3;
        if (stop <= 2) {
            assert(!xl_yaml_builder_can_preview(reader));
            assert(!xl_yaml_builder_preview(reader));
            xl_yaml_reader_close(reader);
            continue;
        }
        assert(xl_yaml_builder_can_preview(reader));
        void *copy = xl_yaml_builder_preview(reader);
        assert(copy);
        /* Exercise the two bridge allocations after the input has been retained.
         * Failed previews must restore the stack for another copy or teardown. */
        for (int i = 1; i <= 2; ++i) {
            fail_allocation = call_count + i;
            assert(!xl_yaml_builder_preview(reader));
            fail_allocation = 0;
            assert(!xl_yaml_reader_failed(reader));
        }
        void *again = xl_yaml_builder_preview(reader);
        assert(again);
        xl_yaml_reader_close(reader);
        char *a = xl_yaml_emit(copy);
        char *b = xl_yaml_emit(again);
        assert(a && b && !strcmp(a, b));
        if (stop >= 5) assert(strstr(a, "east"));
        xl_yaml_free(a);
        xl_yaml_free(b);
        xl_yaml_close(copy);
        xl_yaml_close(again);
        if (ready) return;
    }
    assert(0 && "missing document end");
}

static void check_prefix(void)
{
    void *doc;
    size_t used;
    for (int step = 1; step <= 2; ++step) {
        doc = &call_count;
        used = 1;
        fail_allocation = call_count + step;
        xl_yaml_open_prefix("[1]tail", 7, 0, 0, &doc, &used);
        assert(!doc && !used && call_count == fail_allocation);
        fail_allocation = 0;
    }
    xl_yaml_open_prefix("[1]tail", 7, 0, 2, &doc, &used);
    assert(!doc && !used);
    for (int i = 0; i < 10; ++i) {
        char input[] = "[1]tail";
        xl_yaml_open_prefix(input, sizeof(input) - 1, 0, 0, &doc, &used);
        memset(input, '#', sizeof(input));
        assert(doc && xl_yaml_valid(doc) && used == 3);
        xl_yaml_close(doc);

        xl_yaml_open_prefix(" [1,", 4, 0, 0, &doc, &used);
        assert(doc && !xl_yaml_valid(doc) && !used);
        xl_yaml_close(doc);

        const char block[] = "  dock: 2\nEND";
        xl_yaml_open_prefix(block, sizeof(block) - 1, 0, 1, &doc, &used);
        assert(doc && xl_yaml_valid(doc) && used == 10);
        xl_yaml_close(doc);
    }
}

static void check_pool(void)
{
    assert(!xl_yaml_pool_create(0) && !xl_yaml_pool_create(65));
    assert(!xl_yaml_batch_new(0) && !xl_yaml_batch_new(65));
    fail_allocation = call_count + 1;
    assert(!xl_yaml_pool_create(1) && call_count == fail_allocation);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_batch_new(2) && call_count == fail_allocation);
    fail_allocation = 0;

    void *pool = xl_yaml_pool_create(1);
    assert(pool && xl_yaml_pool_size(pool) == 1);
    for (int policy = 1; policy <= 3; ++policy) {
        void *mixed = xl_yaml_batch_new(3);
        assert(mixed && !xl_yaml_batch_join(mixed, pool, policy, 0));
        assert(xl_yaml_batch_add(mixed, "42", 2, 0));
        assert(xl_yaml_batch_add(mixed, "part: broken [", 14, 0));
        assert(xl_yaml_batch_add(mixed, "{}", 2, 0));
        assert(!xl_yaml_batch_join(mixed, pool, 4, 0));
        assert(!xl_yaml_batch_join(mixed, pool, 2, 8));
        assert(!xl_yaml_batch_join(mixed, pool, 3, 16777217));
        assert(!xl_yaml_pool_take_completed(pool));
        assert(xl_yaml_batch_join(mixed, pool, policy, policy == 3 ? 3 : 0));
        assert(xl_yaml_pool_take_completed(pool) == 3);
        assert(xl_yaml_batch_ready(mixed, 0) == -1);
        assert(!xl_yaml_batch_join(mixed, pool, policy, 0));
        assert(xl_yaml_batch_start(mixed, pool, 0) < 0);
        void *one = xl_yaml_batch_take(mixed, 2);
        assert(one && !xl_yaml_batch_take(mixed, 2));
        xl_yaml_close(one);
        xl_yaml_batch_close(mixed);
        assert(!xl_yaml_pool_reserved(pool, 0));
    }
    void *batch = xl_yaml_batch_new(2);
    assert(batch && xl_yaml_batch_add(batch, "bad: [", 6, 0));
    assert(xl_yaml_batch_start(batch, pool, 0) < 0);
    for (int step = 1; step <= 2; step++) {
        fail_allocation = call_count + step;
        assert(!xl_yaml_batch_add(batch, "ok", 2, 0));
        assert(call_count == fail_allocation);
        fail_allocation = 0;
    }
    assert(xl_yaml_batch_add(batch, "ok", 2, 0));
    assert(!xl_yaml_batch_add(batch, "extra", 5, 0));
    assert(!xl_yaml_batch_take(batch, 0));
    assert(xl_yaml_batch_start(batch, pool, 1) < 0);
    assert(xl_yaml_batch_start(batch, pool, 0) == 1);
    assert(xl_yaml_batch_start(batch, pool, 0) < 0);
    assert(!xl_yaml_batch_take(batch, 2));
    void *ok = xl_yaml_batch_take(batch, 1);
    assert(ok && xl_yaml_valid(ok) && !xl_yaml_batch_take(batch, 1));
    xl_yaml_batch_close(batch);  /* also discards the invalid first result */
    xl_yaml_close(ok);

    void *a = xl_yaml_batch_new(1), *b = xl_yaml_batch_new(1);
    char input[] = "A: 123";
    assert(a && b && xl_yaml_batch_add(a, input, 6, 0));
    memset(input, 0, sizeof(input));
    assert(xl_yaml_batch_add(b, "second", 6, 0));
    assert(xl_yaml_pool_take_completed(pool) == 2);
    assert(xl_yaml_batch_ready(a, 0) == -1);
#ifdef XL_YAML_TEST_PARSE_GATE
    atomic_store_explicit(&hold_parse, true, memory_order_release);
#endif
    assert(xl_yaml_batch_start(a, pool, 1) == 1);
    assert(xl_yaml_pool_reserved(pool, 0) && xl_yaml_pool_reserved(pool, 1));
    assert(!xl_yaml_batch_start(b, pool, 1));
    assert(xl_yaml_batch_ready(a, 4097) == -1);
#ifdef XL_YAML_TEST_PARSE_GATE
    // No timing assumption. Keep the sole worker from publishing a result.
    assert(!xl_yaml_batch_ready(a, 0) && !xl_yaml_batch_ready(a, 4096));
    assert(!xl_yaml_pool_take_completed(pool));
    atomic_store_explicit(&hold_parse, false, memory_order_release);
#endif
    ok = xl_yaml_batch_take(a, 0);
    assert(ok && xl_yaml_valid(ok));
    assert(xl_yaml_batch_ready(a, 0) == -1);
    assert(xl_yaml_pool_take_completed(pool) == 1);
    assert(!xl_yaml_pool_take_completed(pool));
    xl_yaml_batch_close(a);
    assert(!xl_yaml_pool_reserved(pool, 0));
    assert(xl_yaml_batch_start(b, pool, 1) == 1);
    xl_yaml_pool_release(pool);
    xl_yaml_batch_close(b);  /* wait for outstanding work before the last release */
    assert(xl_yaml_valid(ok));
    xl_yaml_close(ok);
}

static void check_tree_stream(void)
{
    char source[731];
    memset(source, 'x', sizeof(source));
    void *doc = xl_yaml_open(source, sizeof(source));
    assert(doc && xl_yaml_valid(doc));
    struct fy_document *tree = xl_yaml_tree(doc);
    XlYamlOwner owner = {.reference = {.Data = &references}, .Hold = hold, .Drop = drop};
    assert(!references);
    can_hold = false;
    assert(!xl_yaml_trees_output(0, 0, complete_output, &references, &owner));
    can_hold = true;
    fail_allocation = call_count + 1;
    assert(!xl_yaml_trees_output(0, 0, complete_output, &references, &owner));
    fail_allocation = 0;
    assert(!references);
    void *writer = xl_yaml_trees_output(0, 0, complete_output, &references, &owner);
    assert(writer && references == 1 && !xl_yaml_trees_take(writer));
    assert(!xl_yaml_trees_write(writer, tree, NULL));
    assert(!xl_yaml_trees_write(writer, tree, fy_document_root(tree)));
    xl_yaml_trees_close(writer);
    assert(!references);

    writer = xl_yaml_trees_open(0);
    assert(writer);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_trees_take(writer));
    fail_allocation = 0;
    char *text = xl_yaml_trees_take(writer);
    assert(text && !text[0]);
    xl_yaml_free(text);
    xl_yaml_trees_close(writer);

    for (int offset = 1; offset <= 3; ++offset) {
        writer = xl_yaml_trees_open(0);
        assert(writer);
        fail_allocation = call_count + offset;
        int status = xl_yaml_trees_write(writer, tree, NULL);
        bool failed = call_count >= fail_allocation;
        fail_allocation = 0;
        if (failed) {
            assert(status == -2 && xl_yaml_trees_failed(writer));
            assert(xl_yaml_trees_write(writer, tree, NULL) && !xl_yaml_trees_take(writer));
        } else {
            assert(offset == 3 && !status && !xl_yaml_trees_failed(writer));
            text = xl_yaml_trees_take(writer);
            assert(text && strlen(text) > sizeof(source));
            xl_yaml_free(text);
        }
        xl_yaml_trees_close(writer);
    }
    xl_yaml_close(doc);
}

static void check_custom_directives(void)
{
    char handle[] = "!wh!";
    char prefix[] = "tag:example.org,2026:stock/";
    const char *handles[] = {handle, handle};
    const char *prefixes[] = {prefix, prefix};
    assert(!xl_yaml_build_configured(0, 1, 2, NULL, prefixes, 1));
    assert(!xl_yaml_build_configured(0, 1, 2, handles, NULL, 1));
    assert(!xl_yaml_build_configured(0, 1, 2, handles, prefixes, -1));
    assert(!xl_yaml_build_configured(0, 1, 2, handles, prefixes, 2));
    for (int step = 1; step <= 2; ++step) {
        fail_allocation = call_count + step;
        assert(!xl_yaml_build_configured(0, 1, 2, handles, prefixes, 1));
        assert(call_count == fail_allocation);
        fail_allocation = 0;
    }
    void *builder = xl_yaml_build_configured(0, 1, 2, handles, prefixes, 1);
    assert(builder);
    handle[1] = 'x';
    prefix[0] = 'x';
    assert(!xl_yaml_build_scalar(builder, FYSS_PLAIN, "12", 2, "", "!wh!item"));
    void *doc = xl_yaml_build_take(builder);
    xl_yaml_build_close(builder);
    assert(doc && xl_yaml_valid(doc));
    xl_yaml_close(doc);
}

static void check_custom_events(void)
{
    for (int step = 1; step <= 2; ++step) {
        fail_allocation = call_count + step;
        assert(!xl_yaml_build_open(0));
        assert(call_count == fail_allocation);
        fail_allocation = 0;
    }
    // A pending pair owns the key even when the value frame allocation
    // fails. Retry the value or destroy the incomplete builder immediately.
    for (int i = 0; i < 32; ++i) {
        void *pending = xl_yaml_build_open((i & 2) ? FYPCF_DISABLE_ACCELERATORS : 0);
        assert(pending && !xl_yaml_build_begin(pending, 1, FYNS_ANY, "", ""));
        assert(xl_yaml_build_accept_key(pending) == -2);
        assert(!xl_yaml_build_scalar(pending, FYSS_PLAIN, "sku", 3, "entry", ""));
        assert(xl_yaml_build_accept_key(pending) == 1);
        assert(xl_yaml_build_accept_key(pending) == -2);
        fail_allocation = call_count + 1;
        assert(xl_yaml_build_begin(pending, 0, FYNS_FLOW, "", "") < 0);
        assert(call_count == fail_allocation);
        fail_allocation = 0;
        if (i & 1) {
            assert(!xl_yaml_build_begin(pending, 0, FYNS_FLOW, "", ""));
            assert(!xl_yaml_build_end(pending, 0));
            assert(!xl_yaml_build_scalar(pending, FYSS_PLAIN, "sku", 3, "", ""));
            assert(!xl_yaml_build_accept_key(pending));
            assert(!xl_yaml_build_end(pending, 1));
            void *doc = xl_yaml_build_take(pending);
            assert(doc && xl_yaml_valid(doc));
            xl_yaml_close(doc);
        }
        xl_yaml_build_close(pending);
    }
    void *draft = xl_yaml_build_open(0);
    assert(draft && !xl_yaml_build_begin(draft, 1, FYNS_ANY, "", ""));
    assert(!xl_yaml_build_scalar(draft, FYSS_PLAIN, "key", 3, "", ""));
    fail_allocation = call_count + 1;
    assert(xl_yaml_build_begin(draft, 0, FYNS_BLOCK, "", "") < 0);
    assert(call_count == fail_allocation);
    fail_allocation = 0;
    assert(!xl_yaml_build_begin(draft, 0, FYNS_BLOCK, "", ""));
    assert(!xl_yaml_build_begin(draft, 1, FYNS_FLOW, "", ""));
    assert(!xl_yaml_build_scalar(draft, FYSS_PLAIN, "key", 3, "", ""));
    assert(!xl_yaml_build_take(draft));
    xl_yaml_build_close(draft);

    for (int fail = 0; fail < 2; ++fail) {
        draft = xl_yaml_build_open(0);
        assert(draft && !xl_yaml_build_begin(draft, 0, FYNS_ANY, "", ""));
        assert(!xl_yaml_build_scalar(draft, FYSS_DOUBLE_QUOTED, "a\0b", 3, "one", "!!str"));
        assert(!xl_yaml_build_alias(draft, "one"));
        assert(!xl_yaml_build_end(draft, 0));
        if (fail) fail_allocation = call_count + 1;
        void *doc = xl_yaml_build_take(draft);
        assert(!xl_yaml_build_take(draft));
        xl_yaml_build_close(draft);
        if (fail) {
            assert(!doc && call_count == fail_allocation);
            fail_allocation = 0;
        } else {
            assert(doc && xl_yaml_valid(doc));
            xl_yaml_close(doc);
        }
    }
}

static void check_builder(void)
{
    const char input[] = "--- {first: [alpha, {inner: right}]}\n--- {second: beta}\n";
    struct XlYamlReader *reader = xl_yaml_reader_open(input, sizeof(input) - 1, 0);
    assert(reader && xl_yaml_builder_skip(reader) == 0);
    /* Tear down at every boundary, including an unattached mapping key,
     * a completed root before DOC_END and a ready but unclaimed document. */
    for (int stop = 1; ; stop++) {
        assert(stop < 20);
        assert(!xl_yaml_reader_reset(reader, input, sizeof(input) - 1));
        for (int j = 0; j < stop; ++j) assert(xl_yaml_builder_step(reader));
        if (xl_yaml_builder_state(reader) == 3) break;
    }
    assert(!xl_yaml_builder_step(reader));
    assert(xl_yaml_builder_skip(reader) == 1);
    void *tree = xl_yaml_builder_load(reader);
    assert(tree && !xl_yaml_builder_load(reader) && !xl_yaml_reader_failed(reader));
    for (int i = 1; i <= 5; ++i) {
        assert(!xl_yaml_reader_reset(reader, input, sizeof(input) - 1));
        while (xl_yaml_builder_state(reader) != 3) assert(xl_yaml_builder_step(reader));
        fail_allocation = call_count + i;
        assert(!xl_yaml_builder_load(reader) && xl_yaml_reader_failed(reader));
        fail_allocation = 0;
    }
    const char duplicate[] = "{key: 1, key: 2}";
    assert(!xl_yaml_reader_reset(reader, duplicate, sizeof(duplicate) - 1));
    while (xl_yaml_builder_step(reader)) {}
    assert(xl_yaml_reader_failed(reader));
    xl_yaml_reader_close(reader);
    char *text = xl_yaml_emit(tree);
    assert(text && strstr(text, "beta"));
    xl_yaml_free(text);
    xl_yaml_close(tree);
}

static void check_documents(void)
{
    const char input[] = "--- {first: alpha}\n--- {second: beta}\n";
    for (int index = 1; index <= 5; index++) {
        struct XlYamlReader *reader = xl_yaml_reader_open(input, sizeof(input) - 1, 0);
        assert(reader);
        fail_allocation = call_count + index;
        assert(!xl_yaml_reader_document(reader) && xl_yaml_reader_failed(reader));
        fail_allocation = 0;
        assert(!xl_yaml_reader_reset(reader, input, sizeof(input) - 1));
        void *first = xl_yaml_reader_document(reader);
        assert(first && xl_yaml_valid(first));
        fail_allocation = call_count + 2; /* sharing the bank with the next tree */
        assert(!xl_yaml_reader_document(reader) && xl_yaml_reader_failed(reader));
        fail_allocation = 0;
        xl_yaml_reader_close(reader);
        void *copy = xl_yaml_clone(first, NULL);
        assert(copy);
        xl_yaml_close(first);
        char *text = xl_yaml_emit(copy);
        assert(text && strstr(text, "alpha"));
        xl_yaml_free(text);
        xl_yaml_close(copy);
    }

    struct XlYamlReader *reader = xl_yaml_reader_open(input, sizeof(input) - 1, 0);
    void *first = xl_yaml_reader_document(reader);
    void *second = xl_yaml_reader_document(reader);
    assert(first && second && !xl_yaml_reader_document(reader) && !xl_yaml_reader_failed(reader));
    xl_yaml_reader_close(reader);
    xl_yaml_close(first);
    struct fy_document_iterator *walk = xl_yaml_events(xl_yaml_tree(second), NULL, FYDICF_WANT_STREAM_DOCUMENT_BODY_EVENTS);
    assert(walk);
    int count = 0;
    struct fy_event *event;
    while ((event = fy_document_iterator_generate_next(walk))) {
        count++;
        fy_document_iterator_event_free(walk, event);
    }
    assert(count == 8 && !fy_document_iterator_get_error(walk));
    fy_document_iterator_destroy(walk);
    walk = fy_document_iterator_create_on_document(xl_yaml_tree(second));
    assert(walk);
    fail_allocation = call_count + 1;
    assert(xl_yaml_walk_write(walk, 0, 0, complete_output, &references) == -1);
    fail_allocation = 0;
    references = 1;
    assert(!xl_yaml_walk_write(walk, 0, 0, complete_output, &references));
    references = 0;
    fy_document_iterator_destroy(walk);
    xl_yaml_close(second);
}

static int collect_report(const char *data, size_t length, void *user)
{
    assert(data && length);
    int *count = user;
    ++*count;
    return 0;
}

static void check_reports(void)
{
    const char text[] = "a: 1\na: 2\n";
    for (int i = 0; i < 3; ++i) {
        fail_allocation = call_count + i + 1;
        void *doc = xl_yaml_open_reports(text, sizeof(text) - 1, 0);
        fail_allocation = 0;
        if (i < 2) { assert(!doc); continue; }
        assert(doc && !xl_yaml_valid(doc));
        void *cursor = NULL, *record = NULL;
        xl_yaml_document_diagnostic(doc, NULL, &cursor, &record);
        assert(cursor && record);
        struct fy_diag_error *error = record;
        assert(error->type == FYET_ERROR && error->line == 2 && error->column == 1);
        xl_yaml_finish_reports(doc);
        xl_yaml_document_diagnostic(doc, NULL, &cursor, &record);
        assert(!record);
        xl_yaml_close(doc);
    }
    for (int i = 0; i < FYEM_MAX; ++i) {
        const char *name = xl_yaml_diag_name(1, i);
        assert(name && xl_yaml_diag_number(1, name, strlen(name)) == i);
    }
    void *doc = xl_yaml_open("key: value", 10);
    assert(doc && xl_yaml_valid(doc));
    struct fy_node *node = xl_yaml_node(doc, "/key", 4);
    assert(node);
    int calls = 0;
    const char bytes[] = {'%', 'd', '!', 'x'};
    struct fy_document *tree = fy_node_document(node);
    struct fy_diag *prior = fy_document_get_diag(tree);
    assert(prior);
    fy_diag_set_error(prior, true);
    void *owner, *entry;
    assert(!xl_yaml_node_diagnostic(node, FYET_WARNING, bytes, 3, "x.y", 1, 4, 7, &owner, &entry));
    struct fy_diag_error *issue = entry;
    assert(owner && issue && !strcmp(issue->file, "x") && !strcmp(issue->msg, "%d!"));
    assert(issue->line == 4 && issue->column == 7 && issue->type == FYET_WARNING);
    xl_yaml_diagnostic_close(owner);
    assert(xl_yaml_node_diagnostic(node, FYET_ERROR, bytes, 3, NULL, 0, 4, 7, &owner, &entry) == -2);
    assert(!owner && !entry);
    assert(!xl_yaml_node_diagnostic(node, FYET_ERROR, bytes, 3, NULL, 0, 0, 0, &owner, &entry));
    issue = entry;
    assert(issue && issue->line == 1 && issue->column == 6);
    xl_yaml_diagnostic_close(owner);
    struct fy_diag *after = fy_document_get_diag(tree);
    assert(after == prior && fy_diag_got_error(after));
    fy_diag_unref(after);
    fy_diag_unref(prior);
    assert(!xl_yaml_node_report(node, FYET_ERROR, bytes, 3, "file", 4, 1, 3, 0, collect_report, &calls));
    assert(calls == 1);
    xl_yaml_close(doc);

    /* Bad arguments leave the scanner token intact. Stopping consumes it.
     * Event tokens are retained across repeated calls. */
    struct XlYamlReader *reader = xl_yaml_reader_open("item", 4, 0);
    assert(reader);
    struct fy_token *token;
    do {
        token = xl_yaml_reader_token(reader);
        assert(token);
    } while (fy_token_get_type(token) != FYTT_SCALAR);
    assert(xl_yaml_reader_report(reader, -1, FYET_ERROR, bytes, 3, "file", 4, 0, 1, 0, collect_report, &calls) == -2);
    assert(!xl_yaml_reader_report(reader, -1, FYET_ERROR, bytes, 3, NULL, 0, 0, 0, 0, collect_report, &calls));
    assert(xl_yaml_reader_report(reader, -1, FYET_ERROR, bytes, 3, NULL, 0, 0, 0, 0, collect_report, &calls) == -3);
    assert(calls == 2);
    assert(!xl_yaml_reader_reset(reader, "item", 4));
    struct fy_event *event;
    do {
        event = xl_yaml_reader_event(reader);
        assert(event);
    } while (fy_event_get_type(event) != FYET_SCALAR);
    assert(xl_yaml_reader_report(reader, FYEP_TAG, FYET_INFO, bytes, 3, NULL, 0, 0, 0, 0, collect_report, &calls) == -3);
    for (int i = 0; i < 2; ++i)
        assert(!xl_yaml_reader_report(reader, FYEP_VALUE, FYET_INFO, bytes, 3, NULL, 0, 0, 0, 0, collect_report, &calls));
    assert(calls == 4);
    xl_yaml_reader_close(reader);
}

struct ComposeProbe {
    struct XlYamlReader *reader;
    int count, stop, complex;
};

static int visit_path(void *event, void *key, void *tag, const XlYamlPath *path, void *userdata)
{
    struct ComposeProbe *probe = userdata;
    (void)key;
    (void)tag;
    assert(event && path->text && xl_yaml_reader_busy(probe->reader));
    assert(xl_yaml_reader_reset(probe->reader, "abc", 3) < 0);
    assert(xl_yaml_compose(probe->reader, visit_path, probe) < 0);
    assert(xl_yaml_compose_batch(probe->reader, 1, visit_path, probe) < 0);
    if (path->complex) {
        assert(path->value && path->component && !strcmp(path->component, "[x, y]"));
        probe->complex++;
    }
    if (++probe->count == probe->stop) return 0;
    return 1;
}

static void check_composition(void)
{
    static const char source[] = "? [x, y]\n: hello\ntags: [a, b]\n";
    for (int mode = 0; mode < 2; mode++) {
        struct ComposeProbe probe = {0};
        probe.reader = xl_yaml_reader_open(source, sizeof(source) - 1, mode ? FYPCF_RESOLVE_DOCUMENT : 0);
        assert(probe.reader && xl_yaml_compose(probe.reader, visit_path, &probe) == 0);
        assert(probe.complex == 1 && probe.count > 10);
        const int total = probe.count;
        for (int boundary = 1; boundary <= total; ++boundary) {
            assert(!xl_yaml_reader_reset(probe.reader, source, sizeof(source) - 1));
            probe.count = 0;
            probe.complex = 0;
            int rc = xl_yaml_compose_batch(probe.reader, boundary, visit_path, &probe);
            assert(rc == (boundary == total ? 0 : 2));
            assert(probe.count == boundary && !xl_yaml_reader_busy(probe.reader));
            if (rc == 2) {
                assert(xl_yaml_compose(probe.reader, visit_path, &probe) < 0);
                fail_allocation = call_count + 1;
                assert(xl_yaml_reader_reset(probe.reader, "abc", 3) == -1);
                fail_allocation = 0;
                assert(!xl_yaml_compose_batch(probe.reader, total, visit_path, &probe));
            }
            assert(probe.count == total && probe.complex == 1);
        }
        assert(!xl_yaml_reader_reset(probe.reader, source, sizeof(source) - 1));
        fail_allocation = call_count + 1;
        assert(xl_yaml_compose_batch(probe.reader, 1, visit_path, &probe) == -1);
        fail_allocation = 0;
        assert(!xl_yaml_reader_busy(probe.reader));
        const int count = probe.count;
        for (int i = 1; i <= count; i++) {
            assert(!xl_yaml_reader_reset(probe.reader, source, sizeof(source) - 1));
            probe.count = 0;
            probe.stop = i;
            assert(xl_yaml_compose(probe.reader, visit_path, &probe) == 1);
            assert(probe.count == i && !xl_yaml_reader_busy(probe.reader));
            assert(!xl_yaml_reader_reset(probe.reader, source, sizeof(source) - 1));
            probe.count = 0;
            int status;
            do {
                status = xl_yaml_compose_batch(probe.reader, 1, visit_path, &probe);
            } while (status == 2 && probe.count < i);
            assert(status == 1);
            assert(probe.count == i && !xl_yaml_reader_busy(probe.reader));
        }
        xl_yaml_reader_close(probe.reader);
    }
}

static void checkpoint_lifetime(void)
{
    const char *const inputs[] = {
        "[]", "[&a first, *a, last]", "[1, 2, [x, y]]", "{k: [x, y]}", "- a\n- b\n",
        "a: x\nb: [c, d]\n", "[key, value]", "[[a, b], [c, d]]"
    };
    const int counts[] = {0, -1, 3, 1, 2, 2, 2, 2};
    for (unsigned i = 0; i < sizeof(inputs) / sizeof(*inputs); ++i) {
        struct XlYamlReader *reader = xl_yaml_reader_open(inputs[i], strlen(inputs[i]), 0);
        assert(reader);
        for (unsigned j = 0; j < 6; ++j) {
            assert(xl_yaml_reader_event(reader)->type == FYET_STREAM_START);
            assert(xl_yaml_reader_event(reader)->type == FYET_DOCUMENT_START);
            assert(xl_yaml_reader_event(reader));
            assert(xl_yaml_reader_item_count(reader) == counts[i]);
            const struct fy_event *peek = xl_yaml_reader_peek(reader);
            assert(peek && peek == xl_yaml_reader_peek(reader));
            enum fy_event_type type = peek->type;
            assert(xl_yaml_reader_mark(reader) && !xl_yaml_reader_mark(reader));
            assert(xl_yaml_reader_event(reader)->type == type);
            fail_allocation = call_count + 1;
            assert(xl_yaml_reader_reset(reader, "[]", 2) == -1);
            fail_allocation = 0;
            if (j == 5) break;
            if (j != 4) {
                assert(xl_yaml_reader_rollback(reader) == 1);
                assert(xl_yaml_reader_peek(reader)->type == type);
                assert(xl_yaml_reader_item_count(reader) == counts[i]);
                assert(xl_yaml_reader_mark(reader));
                if (j == 1) assert(xl_yaml_reader_unmark(reader));
                if (j == 2) {
                    while (xl_yaml_reader_event(reader)) {}
                    assert(!xl_yaml_reader_failed(reader) && !xl_yaml_reader_rollback(reader));
                }
            }
            assert(!xl_yaml_reader_reset(reader, inputs[i], strlen(inputs[i])));
            assert(!xl_yaml_reader_unmark(reader));
        }
        xl_yaml_reader_close(reader);
    }
}

static void check_key_faults(bool fragment)
{
    const char input[] = "{tasks: [{name: old}, {name: old}]}";
    int offset;
    for (offset = 1; offset < 32; ++offset) {
        call_count = fail_allocation = 0;
        void *doc = xl_yaml_open(input, sizeof(input) - 1);
        assert(xl_yaml_valid(doc));
        struct fy_node *mapping = xl_yaml_node(doc, "/tasks/1", 8);
        struct fy_node *before = xl_yaml_node(doc, "/tasks/1/name", 13);
        assert(before && mapping && fy_node_get_parent(before) == mapping);
        fail_allocation = call_count + offset;
        int status = fragment ? xl_yaml_mapping_replace_key(doc, mapping, 0, "code", 4)
                              : xl_yaml_mapping_rename(doc, mapping, "name", 4, "code", 4);
        bool failed = call_count >= fail_allocation;
        fail_allocation = 0;
        if (failed) {
            assert(status < 0);
            assert(xl_yaml_node(doc, "/tasks/1/name", 13) == before);
            assert(fy_node_get_parent(before) == mapping);
            assert(xl_yaml_mapping_rename(doc, mapping, "name", 4, "code", 4) == 1);
        } else {
            assert(status == (fragment ? 0 : 1));
        }
        struct fy_node *updated = xl_yaml_node(doc, "/tasks/1/code", 13);
        assert(fy_node_compare_text(updated, "old", 3));
        assert(fy_node_get_parent(updated) == xl_yaml_node(doc, "/tasks/1", 8));
        assert(fy_node_compare_text(xl_yaml_node(doc, "/tasks/0/name", 13), "old", 3));
        xl_yaml_close(doc);
        if (!failed) break;
    }
    assert(offset > 5 && offset < 32);
}

static void check_replace_faults(bool fragment)
{
    const char input[] = "{tasks: [{name: old}, {name: old}]}";
    int offset;
    for (offset = 1; offset < 32; ++offset) {
        call_count = fail_allocation = 0;
        void *doc = xl_yaml_open(input, sizeof(input) - 1);
        assert(xl_yaml_valid(doc));
        struct fy_node *mapping = xl_yaml_node(doc, "/tasks/1", 8);
        struct fy_node *before = xl_yaml_node(doc, "/tasks/1/name", 13);
        assert(before && mapping && fy_node_get_parent(before) == mapping);
        fail_allocation = call_count + offset;
        int status = fragment ? xl_yaml_mapping_set(doc, mapping, "name", 4, "new", 3)
                              : xl_yaml_mapping_put(doc, mapping, "name", 4, FYNT_SCALAR, "new", 3);
        bool failed = call_count >= fail_allocation;
        fail_allocation = 0;
        if (failed) {
            assert(status < 0);
            assert(xl_yaml_node(doc, "/tasks/1/name", 13) == before);
            assert(fy_node_compare_text(before, "old", 3) && fy_node_get_parent(before) == mapping);
            assert(!xl_yaml_mapping_put(doc, mapping, "name", 4, FYNT_SCALAR, "new", 3));
        } else {
            assert(!status);
        }
        struct fy_node *updated = xl_yaml_node(doc, "/tasks/1/name", 13);
        assert(fy_node_compare_text(updated, "new", 3));
        assert(fy_node_get_parent(updated) == xl_yaml_node(doc, "/tasks/1", 8));
        assert(fy_node_compare_text(xl_yaml_node(doc, "/tasks/0/name", 13), "old", 3));
        xl_yaml_close(doc);
        if (!failed) break;
    }
    assert(offset > 5 && offset < 32);
}

static void check_metadata(void)
{
    const char input[] = "{list: [one, two]}";
    void *doc = xl_yaml_open(input, sizeof(input) - 1);
    void *other = xl_yaml_open(input, sizeof(input) - 1);
    struct fy_node *node = xl_yaml_node(doc, "/list/1", 7);
    struct fy_node *list = xl_yaml_node(doc, "/list", 5);
    assert(node && list && xl_yaml_metadata_length(node) < 0);
    assert(xl_yaml_set_metadata(other, node, "x", 1) == -1);
    assert(xl_yaml_set_metadata(doc, node, NULL, 1) == -1);
    assert(xl_yaml_set_metadata(doc, node, "x", 16777217) == -1);
    xl_yaml_close(other);
    char raw[] = {'a', 0, 'b'};
    assert(!xl_yaml_set_metadata(doc, node, raw, 3));
    memset(raw, 0, 3);
    fail_allocation = call_count + 1;
    assert(xl_yaml_set_metadata(doc, node, "new", 3) == -2);
    assert(call_count == fail_allocation && xl_yaml_metadata_length(node) == 3);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_copy_metadata(node));
    assert(call_count == fail_allocation);
    fail_allocation = 0;
    char *saved = xl_yaml_copy_metadata(node);
    assert(!xl_yaml_set_metadata(doc, node, NULL, 0));
    assert(!xl_yaml_metadata_length(node));
    assert(!xl_yaml_set_metadata(doc, list, "list", 4));
    xl_yaml_clear_metadata(doc);
    xl_yaml_clear_metadata(doc);
    assert(xl_yaml_metadata_length(node) == -1 && !xl_yaml_copy_metadata(list));
    assert(!xl_yaml_set_metadata(doc, node, "again", 5));
    assert(xl_yaml_sequence_remove(list, 1) == 1);
    assert(!xl_yaml_set_metadata(doc, list, "last", 4));
    xl_yaml_close(doc);
    assert(saved && !memcmp(saved, "a\0b", 4));
    free(saved);
}

static void check_alias_ownership(void)
{
    const char input[] = "{source: &cfg {size: 4}, list: []}";
    void *doc = xl_yaml_open(input, sizeof(input) - 1);
    void *other = xl_yaml_open(input, sizeof(input) - 1);
    struct fy_node *target = xl_yaml_node(doc, "/source", 7);
    struct fy_node *sequence = xl_yaml_node(doc, "/list", 5);
    assert(target && sequence);
    assert(!xl_yaml_reference_name(target, xl_yaml_node(other, "/source", 7)));
    xl_yaml_close(other);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_reference_name(target, NULL));
    assert(call_count == fail_allocation);
    fail_allocation = 0;
    char *name = xl_yaml_reference_name(target, NULL);
    assert(name && !strcmp(name, "cfg"));
    assert(!xl_yaml_sequence_value(doc, sequence, 0, 3, name, 3));
    memset(name, 0, 3);
    free(name);
    assert(fy_node_dereference(xl_yaml_node(doc, "/list/0", 7)) == target);
    assert(xl_yaml_root_value(doc, 3, "cfg", 3) < 0);
    assert(xl_yaml_sequence_value(doc, sequence, 0, 3, "c\0g", 3) < 0);
    assert(xl_yaml_count(sequence) == 1);
    xl_yaml_close(doc);
}

static void check_value_ownership(void)
{
    void *doc = xl_yaml_open("{}", 2);
    void *other = xl_yaml_open("[]", 2);
    assert(xl_yaml_valid(doc) && xl_yaml_valid(other));
    struct fy_node *root = xl_yaml_node(doc, "", 0);
    struct fy_node *foreign = xl_yaml_node(other, "", 0);
    assert(xl_yaml_sequence_value(doc, foreign, -1, FYNT_SCALAR, "x", 1) < 0);
    assert(xl_yaml_mapping_value(other, root, "items", 5, FYNT_SEQUENCE, "", 0, 0) < 0);
    assert(xl_yaml_mapping_value(doc, root, "invalid", 7, 99, "", 0, 1) < 0);
    assert(!xl_yaml_count(root) && !xl_yaml_count(foreign));
    assert(!xl_yaml_mapping_value(doc, root, "items", 5, FYNT_SEQUENCE, "", 0, 0));
    assert(xl_yaml_mapping_value(doc, root, "items", 5, FYNT_MAPPING, "", 0, 1) == -2);
    struct fy_node *items = xl_yaml_node(doc, "/items", 6);
    char text[] = {'x', ':', ' ', 'y'};
    assert(!xl_yaml_sequence_value(doc, items, 0, FYNT_SCALAR, text, sizeof(text)));
    memset(text, 0, sizeof(text));
    assert(fy_node_compare_text(xl_yaml_node(doc, "/items/0", 8), "x: y", 4));
    assert(xl_yaml_sequence_value(doc, items, 0, FYNT_SCALAR, text, sizeof(text)) < 0);
    assert(xl_yaml_root_value(doc, FYNT_SCALAR, "a\0b", 3) < 0);
    assert(xl_yaml_count(items) == 1 && xl_yaml_count(root) == 1);
    assert(!xl_yaml_root_value(doc, FYNT_MAPPING, "", 0));
    xl_yaml_close(other);
    xl_yaml_close(doc);
}

static void check_shared_log(void)
{
    void *log = xl_yaml_log_create();
    struct XlYamlReader *reader = xl_yaml_reader_open("x", 1, 0);
    struct fy_emitter *writer = xl_yaml_writer_open(0);
    assert(log && reader && writer);
    assert(!xl_yaml_reader_log(reader) && !xl_yaml_writer_log(writer));
    assert(!xl_yaml_reader_set_log(reader, log) && !xl_yaml_writer_set_log(writer, log));
    assert(xl_yaml_reader_log(reader) == log && xl_yaml_writer_log(writer) == log);
    assert(!xl_yaml_writer_set_log(writer, log));
    xl_yaml_log_close(log);
    assert(xl_yaml_reader_log_message(reader, -2, FYET_WARNING, NULL, 1) == -2);
    assert(xl_yaml_reader_log_message(reader, -2, FYET_WARNING, "x", SIZE_MAX) == -2);
    assert(xl_yaml_reader_log_message(reader, -1, FYET_WARNING, "x", 1) == -4);
    assert(xl_yaml_reader_log_message(reader, FYEP_VALUE, FYET_WARNING, "x", 1) == -4);
    void *pending = NULL;
    size_t pending_size = 0;
    fail_allocation = call_count + 1;
    assert(!xl_yaml_reader_log_message(reader, -2, FYET_WARNING, "lost", 4));
    fail_allocation = 0;
    assert(xl_yaml_log_take(log, &pending, &pending_size) == -1 && !pending && !pending_size);
    assert(!xl_yaml_reader_log_message(reader, -2, FYET_WARNING, "retry", 5));
    assert(xl_yaml_log_take(log, &pending, &pending_size) == 1);
    assert(pending_size >= 5 && strstr(pending, "retry"));
    free(pending);
    /* The reader and writer are now the only two owners. */
    xl_yaml_reader_close(reader);
    log = xl_yaml_writer_log(writer);
    assert(log);
    void *data = NULL;
    size_t size = 0;
    struct fy_diag *diag = yaml_log_sink(log);
    assert(fy_diag_printf(diag, "%s", "before") >= 0);
    fail_allocation = call_count + 1;
    assert(fy_diag_printf(diag, "%0300d", 1) >= 0);
    fail_allocation = 0;
    assert(xl_yaml_log_take(log, &data, &size) == -1 && !data && !size);
    assert(fy_diag_printf(diag, "%s", "OK") >= 0);
    assert(fy_diag_printf(diag, "%0300d", 1) >= 0);
    assert(xl_yaml_log_take(log, &data, &size) == 1 && size == 302);
    assert(!memcmp(data, "OK0", 3) && ((char *)data)[301] == '1' && !((char *)data)[302]);
    free(data);
    assert(xl_yaml_log_take(log, &data, &size) == 0 && !data && !size);
    assert(!xl_yaml_writer_set_log(writer, NULL) && !xl_yaml_writer_log(writer));
    xl_yaml_writer_close(writer);
}

static void check_log_capture(void)
{
    fail_allocation = call_count + 1;
    assert(!xl_yaml_log_create());
    fail_allocation = 0;
    void *log = xl_yaml_log_create();
    assert(log);
    XlYamlLogFormat cfg;
    assert(!xl_yaml_log_format(log, &cfg));
    cfg.showType = 0;
    assert(!xl_yaml_log_configure(log, cfg));
    void *output = log;
    size_t length = 42;
    fail_allocation = call_count + 1;
    assert(xl_yaml_log_write(log, "lost", 4, FYET_ERROR, FYEM_DOC, -1, -1, "", 0, "",
                             &output, &length) == -1);
    assert(!output && !length && xl_yaml_log_error(log));
    fail_allocation = 0;
    xl_yaml_log_reset(log);
    assert(xl_yaml_log_write(log, "retry", 5, FYET_INFO, FYEM_DOC, -1, -1, "", 0, "",
                             &output, &length) == 1);
    assert(length == 6 && !memcmp(output, "retry\n", 6));
    xl_yaml_log_close(log);
    assert(!memcmp(output, "retry\n", 6));
    xl_yaml_free(output);
}

static void check_fixed_index(void)
{
    const size_t minimum = xl_yaml_set_minimum(7, 10);
    const uint8_t key[] = {'Q', 0, '7'};
    assert(minimum == 5264 && !xl_yaml_set_minimum(6, 6));
    assert(!xl_yaml_set_minimum(24, 23) && !xl_yaml_set_minimum(25, 30));
    assert(!xl_yaml_set_minimum(7, 31) && !xl_yaml_set_minimum(UINT_MAX, UINT_MAX));
    assert(!xl_yaml_set_indexed(minimum - 1, 7, 10));
    assert(!xl_yaml_set_indexed(SIZE_MAX, 7, 10));
    assert(!xl_yaml_set_indexed(minimum, 0, 0));
    for (int i = 1; i <= 2; ++i) {
        fail_allocation = call_count + i;
        assert(!xl_yaml_set_indexed(minimum, 7, 10));
        fail_allocation = 0;
        void *set = xl_yaml_set_indexed(minimum, 7, 10);
        assert(set);
        int64_t empty = xl_yaml_set_unused(set);
        assert(empty > 0 && empty < (int64_t)minimum);
        assert(xl_yaml_set_key(set, key, 1, key + 1, 2, 1) == 1);
        int64_t left = xl_yaml_set_unused(set);
        assert(left > 0 && left < empty);
        fail_allocation = call_count + i;
        assert(!xl_yaml_set_reset(set));
        fail_allocation = 0;
        assert(xl_yaml_set_count(set) == 1 && xl_yaml_set_unused(set) == left);
        assert(xl_yaml_set_key(set, key, 3, NULL, 0, 0) == 1);
        assert(xl_yaml_set_key(set, key, 3, NULL, 0, 1) == 0);
        assert(xl_yaml_set_unused(set) == left);
        assert(xl_yaml_set_reset(set) && !xl_yaml_set_count(set));
        assert(xl_yaml_set_unused(set) == empty);
        xl_yaml_set_close(set);
    }

    // With the same Bloom filter, doubling the number of buckets costs
    // 128 pointers and 128 occupancy bits on the two supported x64 hosts.
    void *a = xl_yaml_set_indexed(16384, 7, 10);
    void *b = xl_yaml_set_indexed(16384, 8, 10);
    assert(a && b);
    assert(xl_yaml_set_unused(a) - xl_yaml_set_unused(b) == 128 * 8 + 16);
    xl_yaml_set_close(a);
    xl_yaml_set_close(b);
}

static void check_byte_set(void)
{
    assert(!xl_yaml_set_open(FY_DEDUP_ALLOCATOR_IN_PLACE_MIN_SIZE - 1));
    assert(!xl_yaml_set_open(SIZE_MAX));
    const uint8_t a[] = { 'A', 0, 'B' };
    const size_t capacity = FY_DEDUP_ALLOCATOR_IN_PLACE_MIN_SIZE;
    for (int i = 1; i <= 2; ++i) {
        fail_allocation = call_count + i;
        assert(!xl_yaml_set_open(capacity));
        fail_allocation = 0;

        void *set = xl_yaml_set_open(capacity);
        assert(set && xl_yaml_set_count(set) == 0);
        assert(xl_yaml_set_key(set, NULL, 1, a, 1, 1) == -1);
        assert(xl_yaml_set_key(set, a, 1, NULL, 1, 1) == -1);
        assert(xl_yaml_set_key(set, a, SIZE_MAX, a, 2, 1) == -1);
        assert(xl_yaml_set_key(set, a, 2, a, SIZE_MAX, 0) == 0);
        assert(xl_yaml_set_key(set, a, 2, a + 2, 1, 1) == 1);
        assert(xl_yaml_set_key(set, a, 3, NULL, 0, 1) == 0);
        assert(xl_yaml_set_key(set, NULL, 0, NULL, 0, 1) == 1);
        fail_allocation = call_count + i;
        assert(!xl_yaml_set_reset(set));
        fail_allocation = 0;
        assert(xl_yaml_set_count(set) == 2);
        assert(xl_yaml_set_key(set, a, 1, a + 1, 2, 0) == 1);
        assert(xl_yaml_set_key(set, NULL, 0, NULL, 0, 0) == 1);
        assert(xl_yaml_set_reset(set) && !xl_yaml_set_count(set));
        assert(!xl_yaml_set_key(set, a, 3, NULL, 0, 0));
        assert(xl_yaml_set_key(set, a, 3, NULL, 0, 1) == 1);
        xl_yaml_set_close(set);
    }
    xl_yaml_set_close(NULL);
}

static void check_aligned_arena(void)
{
    assert(FY_CACHELINE_SIZE == 64);
    assert(xl_yaml_aligned_size(0, 1) == 0);
    assert(xl_yaml_aligned_size(SIZE_MAX, 64) == -1);
    assert(xl_yaml_aligned_size(PTRDIFF_MAX, 1) == PTRDIFF_MAX);
    assert(xl_yaml_aligned_size(11, 0) == -1);
    assert(xl_yaml_aligned_size(11, 3) == -1);
    assert(!xl_yaml_arena_aligned(0, 64) && !xl_yaml_arena_aligned(128, 4));
    assert(!xl_yaml_arena_aligned(128, 10) && !xl_yaml_arena_aligned(SIZE_MAX, 64));
    assert(!xl_yaml_arena_aligned(PTRDIFF_MAX, 8) && !xl_yaml_arena_aligned(7, SIZE_MAX));
    for (size_t align = 8; align <= 4096; align *= 2) {
#ifdef XL_YAML_TEST_FILE_FAILURES
        for (int step = 1; step <= 2; step++) {
            fail_allocation = call_count + step;
            assert(!xl_yaml_arena_aligned(42, align));
            fail_allocation = 0;
        }
#endif
        size_t length = 2 * align + 1;
        void *arena = xl_yaml_arena_aligned(length, align);
        assert(arena && xl_yaml_arena_available(arena) == length);
        for (int round = 0; round < 3; round++) {
            size_t pos;
            int ok;
            xbytesview view;
            uint8_t byte = 0x6a;
            xl_yaml_arena_snapshot(arena, &ok, &view);
            assert(ok && !view.Size && view.Data && (uintptr_t)view.Data % align == 0);
            if (round == 0) assert(xl_yaml_arena_reserve(arena, 1, 1, &pos));
            else assert(xl_yaml_arena_store(arena, &byte, 1, NULL, 0, 1, 0, &pos));
            assert(!pos);
            assert(xl_yaml_arena_store(arena, &byte, 1, &byte, 1, align, 1, &pos) && pos == align);
            assert(xl_yaml_arena_reserve(arena, 1, align, &pos) && pos == 2 * align);
            assert(!xl_yaml_arena_available(arena));
            assert(!xl_yaml_arena_reserve(arena, 1, 1, &pos));
            xl_yaml_arena_snapshot(arena, &ok, &view);
            assert(ok && view.Size == length && (uintptr_t)view.Data % align == 0);
            for (size_t i = 0; i < length; i++) {
                uint8_t expected = (i == align || i == align + 1 || (!i && round)) ? byte : 0;
                assert(((const uint8_t *)view.Data)[i] == expected);
            }
            assert(xl_yaml_arena_write(arena, 2, &byte, 1));
            xl_yaml_arena_reset(arena);
        }
        xl_yaml_arena_close(arena);
    }
}

static void check_linear_arena(void)
{
    assert(xl_yaml_allocator_available("linear"));
    assert(!xl_yaml_arena_open(FY_LINEAR_ALLOCATOR_IN_PLACE_MIN_SIZE - 1, 1));
    assert(!xl_yaml_arena_open(SIZE_MAX, 1));
    for (int in_place = 0; in_place <= 1; ++in_place) {
        for (int i = 1; i <= 2; ++i) {
            fail_allocation = call_count + i;
            assert(!xl_yaml_arena_open(1024, in_place));
            fail_allocation = 0;
        }
        void *arena = xl_yaml_arena_open(1024, in_place);
        assert(arena && xl_yaml_arena_caps(arena) == (FYACF_HAS_CONTAINS | FYACF_HAS_EFFICIENT_CONTAINS));
        size_t left = xl_yaml_arena_available(arena), pos;
        assert(left && left < 1024 && xl_yaml_arena_reserve(arena, left, 1, &pos) && !pos);
        uint8_t secret[1024];
        memset(secret, 0x71, sizeof(secret));
        assert(xl_yaml_arena_write(arena, 0, secret, left));
        assert(!xl_yaml_arena_write(arena, SIZE_MAX, secret, 1));
        xl_yaml_arena_reset(arena);
        assert(!xl_yaml_arena_reserve(arena, SIZE_MAX, 1, &pos));
        assert(!xl_yaml_arena_store(arena, secret, SIZE_MAX, secret, 2, 1, 1, &pos));
        assert(!xl_yaml_arena_store(arena, secret, 2, NULL, 1, 1, 1, &pos));
        assert(!xl_yaml_arena_store(arena, secret, 1, NULL, 0, 3, 0, &pos));
        assert(xl_yaml_arena_available(arena) == left);
        for (size_t alignment = 1; alignment <= 128; alignment *= 2) {
            xl_yaml_arena_reset(arena);
            assert(xl_yaml_arena_reserve(arena, 1, 1, &pos) && !pos);
            assert(xl_yaml_arena_store(arena, secret, 1, secret + 1, 2, alignment, 1, &pos));
            int ok;
            xbytesview view;
            xl_yaml_arena_snapshot(arena, &ok, &view);
            assert(ok && view.Size == pos + 3 && ((uintptr_t)view.Data + pos) % alignment == 0);
            for (size_t i = 0; i < pos; ++i) assert(!((const uint8_t *)view.Data)[i]);
            assert(!memcmp((const uint8_t *)view.Data + pos, secret, 3));
        }
        xl_yaml_arena_close(arena);
    }
    xl_yaml_arena_close(NULL);
}

static void check_size_value(int bits, unsigned long long value)
{
    unsigned width = xl_yaml_size_width(bits, value);
    assert(width > 0 && width <= 9);
    uint8_t block[12];
    memset(block, 0x5a, sizeof(block));
    for (size_t left = 0; left < width; ++left) {
        assert(!xl_yaml_size_encode(bits, value, block + 1, left));
        assert(block[0] == 0x5a && block[1] == 0x5a && block[left + 1] == 0x5a);
    }
    assert(xl_yaml_size_encode(bits, value, block + 1, width) == (int)width);
    assert(block[0] == 0x5a && block[width + 1] == 0x5a);
    for (size_t count = 1; count <= sizeof(block); ++count) {
        unsigned long long decoded = 17;
        int consumed = xl_yaml_size_decode(bits, block, count, 1, &decoded);
        assert(consumed == (count > width ? (int)width : 0));
        assert(decoded == (count > width ? value : 0));
        assert(xl_yaml_size_skip(bits, block, count, 1) == consumed);
    }
}

static void check_size_codec(void)
{
    for (int bits = 0; bits <= 64; bits += 32) {
        check_size_value(bits, 0);
        check_size_value(bits, bits == 32 ? UINT32_MAX : UINT64_MAX);
        for (int shift = 7; shift <= (bits == 32 ? 28 : 56); shift += 7) {
            unsigned long long first = 1ULL << shift;
            check_size_value(bits, first - 1);
            check_size_value(bits, first);
            check_size_value(bits, first + 1);
        }
    }
    assert(!xl_yaml_size_width(32, (uint64_t)UINT32_MAX + 1));
    assert(!xl_yaml_size_width(7, 0));
    assert(!xl_yaml_size_encode(64, 1, NULL, 1));
    assert(!xl_yaml_size_skip(32, NULL, 1, 0));
    uint8_t prefix[] = {0xff, 0xff, 0xff, 0xff, 0xff};
    unsigned long long value;
    assert(!xl_yaml_size_skip(64, prefix, sizeof(prefix), SIZE_MAX));
    assert(xl_yaml_size_decode(32, prefix, sizeof(prefix), 0, &value) == 5 && value == UINT32_MAX);
}

static void check_bounded_emission(void)
{
    const char input[] = "sku: 42\n";
    void *doc = xl_yaml_open(input, sizeof(input) - 1);
    assert(doc);
    struct fy_document *tree = xl_yaml_tree(doc);
    struct fy_node *node = fy_document_root(tree);
    char block[32];
    memset(block, 0x5a, sizeof(block));
    int count = xly_emit_document_to_buffer(tree, FYECF_DEFAULT, block + 1, sizeof(block) - 2);
    assert(count > 1 && count < 30 && block[1 + count] == 0);
    for (size_t room = 0; room <= (size_t)count + 1; ++room) {
        memset(block, 0x5a, sizeof(block));
        int result = xly_emit_document_to_buffer(tree, FYECF_DEFAULT, block + 1, room);
        assert(result == (room > (size_t)count ? count : -1));
        assert(block[0] == 0x5a && block[room + 1] == 0x5a);
    }
    assert(xly_emit_node_to_buffer(node, FYECF_DEFAULT, NULL, 1) == -1);
    assert(xly_emit_node_to_buffer(node, FYECF_DEFAULT, block, (size_t)INT_MAX + 1) == -1);
    assert(xly_emit_node_to_buffer(node, FYECF_DEFAULT, block, sizeof(block)) > 0);
    xl_yaml_close(doc);

    struct XlYamlReader *reader = xl_yaml_reader_open(input, sizeof(input) - 1, 0);
    assert(reader);
    void *result = reader;
    assert(xl_yaml_reader_bounded(reader, 0, SIZE_MAX, &result) == -1 && !result);
    fail_allocation = call_count + 1;
    assert(xl_yaml_reader_bounded(reader, 0, 31, &result) == -1 && !result);
    fail_allocation = 0;
    assert(!xl_yaml_reader_bounded(reader, 0, 31, &result));
    xl_yaml_reader_close(reader);
    assert(result && strstr(result, "sku: 42"));
    xl_yaml_free(result);

    reader = xl_yaml_reader_open(input, sizeof(input) - 1, 0);
    assert(reader && xl_yaml_reader_bounded(reader, 0, 1, &result) == -2 && !result);
    xl_yaml_reader_close(reader);
}

/* Only the preview adapter is compiled with the setter redirected here.
 * Force failure after the other two placements have acquired input refs. */
static int reject_comment;
int xl_yaml_test_set_comment(struct fy_token *token, enum fy_comment_placement placement,
                             const char *text, size_t size)
{
    if (reject_comment) return -1;
    return fy_token_set_comment(token, placement, text, size);
}

static void check_alias_comment(void)
{
    const char text[] = "base: &box 7\nslot: *box\nnext: *box\n";
    void *doc = xl_yaml_open_flags(text, sizeof(text) - 1, 0);
    assert(xl_yaml_valid(doc));
    struct fy_node *base = xl_yaml_node(doc, "/base", 5);
    struct fy_node *alias = xl_yaml_node(doc, "/slot", 5);
    struct fy_node *next = xl_yaml_node(doc, "/next", 5);
    assert(base && alias && next && fy_node_resolve_alias(alias) == base);
    assert(!xl_yaml_node_set_comment(alias, fycp_right, "first", 5));
    struct fy_token *saved = fy_node_get_scalar_token(alias);
    assert(saved && !strcmp(fy_token_get_comments(saved), "first\n"));
    reject_comment = 1;
    for (int i = 0; i < 32; ++i) {
        assert(xl_yaml_node_set_comment(alias, fycp_top, "retry", 5) == -2);
        assert(fy_node_get_scalar_token(alias) == saved);
        assert(!strcmp(fy_node_get_comments(alias), "first\n"));
        assert(fy_node_resolve_alias(alias) == base);
    }
    reject_comment = 0;
    assert(!xl_yaml_node_set_comment(alias, fycp_top, "second", 6));
    assert(!strcmp(fy_node_get_comments(alias), "second\nfirst\n"));
    assert(fy_node_resolve_alias(alias) == base && fy_node_resolve_alias(next) == base);
    assert(!fy_node_get_comments(next) && !fy_node_get_comments(base));
    xl_yaml_close(doc);
}

static void check_edit_comment(void)
{
    void *doc = xl_yaml_open_flags("n: 7", 4, 0);
    assert(xl_yaml_valid(doc));
    struct fy_node *item = xl_yaml_node(doc, "/n", 2);
    assert(item && !xl_yaml_node_set_comment(item, fycp_right, "old", 3));
    assert(!xl_yaml_node_set_comment(item, fycp_top, "top", 3));
    assert(!xl_yaml_node_set_comment(item, fycp_bottom, "bottom", 6));
    struct fy_token *saved = fy_node_get_scalar_token(item);
    assert(saved && !strcmp(fy_token_get_comments(saved), "top\nold\nbottom\n"));
    reject_comment = 1;
    for (int i = 0; i < 32; ++i) {
        assert(xl_yaml_node_set_comment(item, fycp_right, "retry", 5) == -2);
        assert(fy_node_get_scalar_token(item) == saved);
        assert(!strcmp(fy_node_get_comments(item), "top\nold\nbottom\n"));
    }
    reject_comment = 0;
    assert(!xl_yaml_node_set_comment(item, fycp_right, "new", 3));
    assert(!strcmp(fy_node_get_comments(item), "top\nnew\nbottom\n"));
    assert(!xl_yaml_node_set_comment(item, fycp_bottom, "", 0));
    assert(!strcmp(fy_node_get_comments(item), "top\nnew\n"));
    assert(xl_yaml_node_set_comment(item, fycp_max, "", 0) == -1);
    assert(xl_yaml_node_set_comment(item, fycp_top, "x\xc3", 2) == -1);
    assert(xl_yaml_node_set_comment(item, fycp_top, "x\xff", 2) == -1);
    assert(!strcmp(fy_node_get_comments(item), "top\nnew\n"));
    assert(xl_yaml_node_set_comment(item, fycp_top, NULL, 1) == -1);
    xl_yaml_close(doc);
}

static void check_remove_pair(void)
{
    static const char repeated[] = "{x: first, y: keep, x: last}";
    for (int i = 0; i < 32; i++) {
        unsigned flags = FYPCF_ALLOW_DUPLICATE_KEYS;
        if (i & 1) flags |= FYPCF_DISABLE_ACCELERATORS;
        void *doc = xl_yaml_open_flags(repeated, sizeof repeated - 1, flags);
        assert(xl_yaml_valid(doc));
        struct fy_node *mapping = xl_yaml_node(doc, "", 0);
        struct fy_node *kept = xl_yaml_node(doc, "/y", 2);
        assert(mapping && kept);
        assert(xl_yaml_mapping_remove_at(mapping, -1) == -1);
        assert(xl_yaml_mapping_remove_at(kept, 0) == -1);
        assert(xl_yaml_mapping_remove_at(mapping, 3) == 0);
        int index = i & 2 ? 0 : 2;
        int before = call_count;
        fail_allocation = before + 1;
        assert(xl_yaml_mapping_remove_at(mapping, index) == 1);
        fail_allocation = 0;
        assert(before == call_count);
        assert(xl_yaml_node(doc, "/y", 2) == kept);
        assert(fy_node_get_parent(kept) == mapping);
        const char *remaining = index ? "first" : "last";
        assert(fy_node_compare_text(xl_yaml_node(doc, "/x", 2), remaining, strlen(remaining)));
        xl_yaml_close(doc);
    }
}

static void check_dynamic_formats(void)
{
    const int widths[] = {-4096, -12, -1, 0, 1, 7, 24, 4096};
    const int precisions[] = {-2, -1, 0, 1, 4, 20, 4096};
    const long long values[] = {-9223372036854775807LL - 1, -3, 0, 17, 9223372036854775807LL};
    const char *patterns[] = {"%+*.*lld", "%1$+*3$.*2$lld"};
    char expected[4100];
    for (size_t i = 0; i < sizeof(widths) / sizeof(widths[0]); ++i)
    for (size_t j = 0; j < sizeof(precisions) / sizeof(precisions[0]); ++j)
    for (size_t k = 0; k < sizeof(values) / sizeof(values[0]); ++k) {
        int n = snprintf(expected, sizeof(expected), "%+*.*lld", widths[i], precisions[j], values[k]);
        assert(n >= 0 && n < (int)sizeof(expected));
        for (int mode = 0; mode < 2; ++mode) {
            const char *pattern = patterns[mode];
            long long args[] = {widths[i], precisions[j], values[k]};
            void *builder = xl_yaml_format_open(pattern, strlen(pattern), (size_t)n);
            assert(builder);
            for (int arg = 0; arg < 3; ++arg) {
                int slot = xl_yaml_format_next(builder, 3);
                assert(slot == (mode ? 3 - arg : 1 + arg));
                assert(xl_yaml_format_arg(builder, 2, "", 0, args[arg], 0, 0) == 0);
            }
            assert(xl_yaml_format_next(builder, 3) == 0);
            void *text = NULL;
            assert(xl_yaml_format_take(builder, &text) == 0);
            xl_yaml_format_close(builder);
            assert(text && !strcmp(text, expected));
            free(text);
        }
    }
}

static void check_format_allocations(void)
{
    const char pattern[] = "box %0256d %%";
    for (int i = 1; i <= 5; ++i) {
        call_count = 0;
        fail_allocation = i;
        void *builder = xl_yaml_format_open(pattern, sizeof(pattern) - 1, 512);
        if (i == 1) {
            assert(!builder);
            continue;
        }
        assert(builder);
        int rc = xl_yaml_format_arg(builder, 2, "", 0, 17, 0, 0);
        if (i <= 3) {
            assert(rc == -3 && call_count == i);
        } else if (i == 4) {
            void *result = builder;
            assert(rc == 0 && xl_yaml_format_take(builder, &result) == -3);
            assert(!result && call_count == i);
        } else {
            void *result = NULL;
            assert(rc == 0 && xl_yaml_format_take(builder, &result) == 0);
            assert(result && strlen(result) == 262 && !strcmp((char *)result + 258, "17 %"));
            free(result);
        }
        xl_yaml_format_close(builder);
    }
    // Numbered arguments need a separate map. Allocation of that map, or
    // the output it feeds, must be recoverable without emitting an event.
    const char indexed[] = "%2$0*1$d/%2$d";
    for (int i = 1; i <= 5; ++i) {
        call_count = 0;
        fail_allocation = i;
        void *builder = xl_yaml_format_open(indexed, sizeof(indexed) - 1, 512);
        if (i == 1) {
            assert(!builder);
            continue;
        }
        assert(builder);
        int rc = xl_yaml_format_next(builder, 2);
        if (i == 2 || i == 3) {
            assert(rc == -3 && call_count == i);
        } else {
            assert(rc == 1 && xl_yaml_format_next(builder, 2) == 1);
            assert(xl_yaml_format_arg(builder, 2, "", 0, 128, 0, 0) == 0);
            assert(xl_yaml_format_next(builder, 2) == 2);
            rc = xl_yaml_format_arg(builder, 2, "", 0, 42, 0, 0);
            if (i == 4) {
                assert(rc == -3 && call_count == i);
            } else {
                // Allocate the next segment after all three fault sites.
                fail_allocation = 0;
                assert(rc == 0 && xl_yaml_format_next(builder, 2) == 2);
                assert(xl_yaml_format_arg(builder, 2, "", 0, 42, 0, 0) == 0);
                assert(xl_yaml_format_next(builder, 2) == 0);
                void *result = NULL;
                assert(xl_yaml_format_take(builder, &result) == 0);
                assert(result && strlen(result) == 131 && !strcmp((char *)result + 126, "42/42"));
                free(result);
            }
        }
        xl_yaml_format_close(builder);
    }
    fail_allocation = 0;
    call_count = 0;
}

static void check_relative_location(void)
{
    const char source[] = "lane: [{id: 1}, {id: 1}]";
    void *doc = xl_yaml_open(source, sizeof(source) - 1);
    assert(doc && xl_yaml_valid(doc));
    struct fy_node *root = fy_document_root(xl_yaml_tree(doc));
    struct fy_node *leaf = xl_yaml_json_pointer(root, "/lane/1/id", 10, false, false);
    assert(leaf);
    void *key = doc;
    size_t size = 8;
    int index = 5;
    fail_allocation = call_count + 1;
    assert(xl_yaml_pointer_location(leaf, "0#", 2, &key, &size, &index) == -1);
    assert(!key && !size && index == -1);
    fail_allocation = 0;
    assert(xl_yaml_pointer_location(leaf, "1#", 2, &key, &size, &index) == 1);
    assert(!key && !size && index == 1);
    assert(xl_yaml_pointer_location(leaf, "1-1#", 4, &key, &size, &index) == 1);
    assert(!key && !size && index == 0);
    assert(!xl_yaml_pointer_location(leaf, "1-2#", 4, &key, &size, &index));
    assert(!xl_yaml_pointer_location(leaf, "", SIZE_MAX, &key, &size, &index));
    assert(!xl_yaml_pointer_location(leaf, NULL, 2, &key, &size, &index));
    assert(!key && !size && index == -1);
    assert(xl_yaml_pointer_location(leaf, "2#", 2, &key, &size, &index) == 1);
    xl_yaml_close(doc);
    assert(size == 4 && index == -1 && !memcmp(key, "lane", 4));
    free(key);
}

int main(void)
{
    check_relative_location();
    check_format_allocations();
    check_dynamic_formats();
    check_key_faults(true);
    check_key_faults(false);
    check_replace_faults(true);
    check_replace_faults(false);
    check_value_ownership();
    check_alias_ownership();
    check_metadata();
    checkpoint_lifetime();
    const char source[] = "key: value\n";
    for (fail_allocation = 1; fail_allocation <= 2; ++fail_allocation) {
        call_count = 0;
        assert(!xl_yaml_open(source, sizeof(source) - 1));
        call_count = 0;
        assert(!xl_yaml_reader_open(source, sizeof(source) - 1, 0));
    }
    fail_allocation = 0;
    void *document = xl_yaml_open(source, sizeof(source) - 1);
    assert(xl_yaml_valid(document));
    void *node = xl_yaml_node(document, "/key", 4);
    assert(node && xl_yaml_scalar_length(node) == 5);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_copy_scalar(node));
    fail_allocation = 0;
    void *scalar = xl_yaml_copy_scalar(node);
    assert(scalar);
    xl_yaml_free(scalar);

    fail_allocation = call_count + 1;
    assert(xl_yaml_replace_root(document, "[other]", 7) == -1);
    assert(xl_yaml_node(document, "/key", 4) == node);
    void *mapping = xl_yaml_node(document, "", 0);
    for (int offset = 1; offset <= 2; ++offset) {
        fail_allocation = call_count + offset;
        assert(xl_yaml_mapping_set(document, mapping, "key", 3, "changed", 7) == -1);
        assert(xl_yaml_node(document, "/key", 4) == node);
    }
    char tag[] = "!!str";
    fail_allocation = call_count + 1;
    assert(xl_yaml_node_set_tag(document, node, tag, sizeof(tag) - 1) == -1);
    assert(!xl_yaml_node_tag(node));
    fail_allocation = 0;
    assert(!xl_yaml_node_set_tag(document, node, tag, sizeof(tag) - 1));
    memset(tag, 'x', sizeof(tag));
    char *emitted = xl_yaml_emit(document);
    assert(emitted);
    xl_yaml_close(document);
    assert(strstr(emitted, "!!str"));
    xl_yaml_free(emitted);

    struct XlYamlReader *reader = xl_yaml_reader_open(source, sizeof(source) - 1, 0);
    assert(reader);
    struct fy_token *token = xl_yaml_reader_token(reader);
    assert(token);
    fail_allocation = call_count + 1;
    assert(!xl_yaml_token_copy(token));
    void *copy = &call_count;
    size_t length = 10;
    fail_allocation = call_count + 1;
    xl_yaml_token_snapshot(token, &copy, &length);
    assert(!copy && !length);
    fail_allocation = 0;
    char *text = xl_yaml_token_copy(token);
    assert(text);
    xl_yaml_reader_close(reader);
    xl_yaml_free(text);
    check_fixed_index();
    check_byte_set();
    check_aligned_arena();
    check_linear_arena();
    check_size_codec();
    check_bounded_emission();
    check_shared_log();
    check_log_capture();
    check_reports();
    check_callbacks();
#ifdef XL_YAML_TEST_FILE_FAILURES
    check_digest_io();
#endif
    check_path_scan();
    check_display();
    check_heap_usage();
    check_mapped_groups();
    check_segmented_groups();
    check_group_allocation();
    check_group_reset();
    check_individual_blocks();
    check_descriptors();
    check_file_output();
    check_filename_modes();
    check_file_input();
    check_cursor();
    check_documents();
    check_builder_preview();
    check_prefix();
    check_pool();
#ifdef XL_YAML_TEST_FILE_FAILURES
    check_body_failures();
#endif
    check_tree_stream();
    check_custom_directives();
    check_custom_events();
    check_builder();
    check_subtree();
    check_composition();
    check_path();
    check_copy_faults();
    check_sort_faults();
    check_compare_faults();
    check_tag_spans();
    check_alias_comment();
    check_edit_comment();
    check_remove_pair();
    check_lookup_copy_fault();
    puts("YAML binding allocation failures ok");
    return 0;
}

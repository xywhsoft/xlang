/* Linux sanitizer fixture. Build as a separate shared object and a
 * small executable so process initialization follows the normal loader path.
 * On Windows, XL_MONGO_TEST_POOL_ONLY builds a standalone checkout test. */
#ifdef XL_MONGO_TEST_MAIN
int mongo_test_ownership(void);
int main(void) { return mongo_test_ownership(); }
#else
#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>

static int fail_next;
static void *test_calloc(size_t n, size_t size)
{
    if (fail_next <= 0 || --fail_next != 0) return calloc(n, size);
    return NULL;
}

#define calloc test_calloc
#include "mongodb_binding.c"
#include "mongodb_operations.c"
#include "mongodb_bson.c"
#include "mongodb_gridfs.c"
#include "mongodb_bulk.c"
#include "mongodb_policy.c"
#include "mongodb_socket.c"
#include "mongodb_net_stream.c"
#include "mongodb_stream.c"
#include "mongodb_monitor.c"
#include "mongodb_namespace.c"
#include "mongodb_modify.c"
#include "mongodb_vector.c"
#undef calloc

typedef struct {
    MongoBsonInput *input;
    const uint8_t *bytes;
    size_t length;
    int calls;
} ReaderPart;

static int read_part(void *state, void *target, int wanted)
{
    ReaderPart *part = state;
    assert(wanted > 0 && part->input->user == state && part->input->read == read_part);
    assert(!xl_bson_reader_switch(part->input));
    ++part->calls;
    if (!part->length) return 0;
    *(uint8_t *)target = *part->bytes++;
    --part->length;
    return 1;
}

typedef struct {
    int decision;
    int calls;
    bool large;
} FieldDecision;

static int stage_inspection(void *context, void *document)
{
    FieldDecision *request = context;
    bson_t *draft = document;
    assert(bson_empty(draft) && draft->len == 5);
    ++request->calls;
    assert(bson_append_int32(draft, "units", -1, 18));
    if (request->large) {
        uint8_t payload[8192];
        memset(payload, 0x4d, sizeof(payload));
        assert(bson_append_binary(draft, "notes", -1, BSON_SUBTYPE_BINARY, payload, sizeof(payload)));
    }
    return request->decision;
}

static void test_staged_fields(void)
{
    bson_t destination = BSON_INITIALIZER;
    assert(bson_append_int32(&destination, "units", -1, 3));
    FieldDecision request = {0};
    assert(xl_bson_append_fields(NULL, stage_inspection, &request) == -1 && !request.calls);
    assert(xl_bson_append_fields(&destination, NULL, &request) == -1);
    for (int round = 0; round < 16; ++round) {
        request.large = (round % 2) != 0;
        bson_t *expected = bson_copy(&destination);
        for (int decision = -1; decision <= 2; ++decision) {
            if (decision == 1) continue;
            request.decision = decision;
            request.calls = 0;
            int status = xl_bson_append_fields(&destination, stage_inspection, &request);
            assert(status == (decision == 0 ? 0 : -1) && request.calls == 1);
            assert(bson_equal(expected, &destination));
        }
        request.decision = 1;
        request.calls = 0;
        bson_t reference;
        bson_init(&reference);
        assert(stage_inspection(&request, &reference) == 1);
        assert(bson_concat(expected, &reference));
        bson_destroy(&reference);
        assert(xl_bson_append_fields(&destination, stage_inspection, &request) == 1);
        assert(request.calls == 2 && bson_equal(expected, &destination));
        assert(bson_validate(&destination, BSON_VALIDATE_NONE, NULL));
        bson_destroy(expected);
    }
    bson_destroy(&destination);
}

static void test_bounded_strings(void)
{
    const uint8_t input[] = { 'a', 0, 'c' };
    assert(xl_bson_cstring_length((xbytesview){input, 3}, INT64_MAX) == 1);
    assert(xl_bson_cstring_length((xbytesview){input, 3}, -1) == -1);
    assert(xl_bson_cstring_length((xbytesview){NULL, 1}, 1) == -1);
    assert(xl_bson_cstring_length((xbytesview){0}, 8) == 0);
    assert(xl_bson_cstring_compare("Dock", "dock") == 0);
    void *copy = NULL;
    assert(xl_bson_cstring_prefix("AB", INT_MAX, &copy) == 2 && !strcmp(copy, "AB"));
    bson_free(copy);
    assert(xl_bson_cstring_prefix("AB", -1, &copy) == -1 && !copy);
    assert(!xl_bson_cstring_copy("tail", NULL, 0));
    assert(xl_bson_cstring_copy("tail", NULL, 1) == -1);
    assert(!xl_bson_format_into("%s", 1, "in", 0, 0, NULL, 0));

    // Compare the whole destination, including bytes outside the write window.
    for (size_t capacity = 0; capacity <= 24; ++capacity) {
        char observed[26], expected[26];
        memset(expected, '!', sizeof(expected));
        memset(observed, '!', sizeof(observed));
        bson_strncpy(expected + 1, "A17", capacity);
        int n = xl_bson_cstring_copy("A17", observed + 1, capacity);
        assert(n == (int)bson_strnlen(expected + 1, capacity));
        assert(!memcmp(expected, observed, sizeof(expected)));
        for (int i = -3; i <= 3; ++i) {
            int count = bson_snprintf(expected + 1, capacity, "Q/%+08d:%%", i);
            n = xl_bson_format_into("Q/%+08d:%%", 2, "", i, 0, observed + 1, capacity);
            assert(n == count && !memcmp(expected, observed, sizeof(expected)));
        }
        int count = bson_snprintf(expected + 1, capacity, "[%-6.4s]", "A17-12");
        n = xl_bson_format_into("[%-6.4s]", 1, "A17-12", 0, 0, observed + 1, capacity);
        assert(n == count && !memcmp(expected, observed, sizeof(expected)));
        count = bson_snprintf(expected + 1, capacity, "%.3f", 1.25);
        n = xl_bson_format_into("%.3f", 3, "", 0, 1.25, observed + 1, capacity);
        assert(n == count && !memcmp(expected, observed, sizeof(expected)));
    }

    char expected[40];
    int count = bson_snprintf(expected, sizeof(expected), "X/%#X", UINT_MAX);
    assert(xl_bson_format_bytes("X/%#X", 2, "", UINT_MAX, 0, &copy) == count);
    assert(copy && !strcmp(copy, expected));
    bson_free(copy);
    assert(xl_bson_format_bytes("%4096s", 1, "A", 0, 0, &copy) == 4096);
    assert(((char *)copy)[4095] == 'A' && !((char *)copy)[4096]);
    bson_free(copy);
    const char *invalid[] = { "%", "%*d", "%n", "%s", "%1$d", "%d%d", "%#d", "%lld", "%.5000d" };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        char guard[6] = "guard";
        assert(xl_bson_format_bytes(invalid[i], 2, "", 0, 0, &copy) == -1 && !copy);
        assert(xl_bson_format_into(invalid[i], 2, "", 0, 0, guard, 5) == -1);
        assert(!strcmp(guard, "guard"));
    }
}

static void test_reader_open_status(void)
{
    /* The exported ABI returns a count, never an unowned message pointer. */
    unsigned int domain = 71, code = 82;
    char message[6] = ".....";
    void *reader = message;
    int copied = xl_bson_reader_file_status("", 64, 0, message + 1, 3, &reader, &domain, &code);
    assert(!reader && copied == 0 && domain == 0 && code == 0);
    copied = xl_bson_reader_file_status("missing/record.bson", 64, 0, message + 1, 3, &reader, &domain, &code);
    assert(!reader && domain == BSON_ERROR_READER && code == BSON_ERROR_READER_BADFD);
    assert(copied > 0 && copied <= 3 && message[0] == '.' && message[4] == '.');
    copied = xl_json_reader_file_status("missing/order.json", NULL, 0, &reader, &domain, &code);
    assert(!reader && !copied && domain == BSON_ERROR_READER && code == BSON_ERROR_READER_BADFD);
    fail_next = 1;
    copied = xl_json_reader_file_status("missing/order.json", message, 5, &reader, &domain, &code);
    assert(!reader && !copied && !domain && !code && !fail_next);
    fail_next = 1;
    copied = xl_bson_reader_file_status("missing/record.bson", 64, 0, message, 5, &reader, &domain, &code);
    assert(!reader && !copied && !domain && !code && !fail_next);
}

static void test_reader_handoff(void)
{
    test_staged_fields();
    test_bounded_strings();
    test_reader_open_status();
    xbytesview empty = {0};
    bson_t out = BSON_INITIALIZER;
    const uint8_t packet[] = {5, 0, 0, 0, 0};
    assert(!xl_bson_reader_switch(NULL));
    MongoBsonInput *input = xl_bson_reader_open(empty, 0, 5);
    assert(input && !xl_bson_reader_switch(input));
    xl_bson_reader_close(input);
    input = xl_bson_reader_open(empty, 1, 5);
    assert(input && xl_bson_reader_switch(input));
    for (int round = 0; round < 64; ++round) {
        ReaderPart part = {input, packet, sizeof(packet), 0};
        assert(xl_bson_reader_next(input, &out, read_part, &part) == 1);
        assert(part.calls == 5 && !part.length && !input->read && !input->user);
        assert(input->reader && bson_empty(&out));
        assert(xl_bson_reader_tell(input) == (round + 1) * 5);
        if (round % 2) {
            assert(xl_bson_reader_next(input, &out, read_part, &part) == 0);
            assert(part.calls == 6 && !input->read && !input->user);
        }
        assert(xl_bson_reader_switch(input) && !input->reader);
        assert(xl_bson_reader_tell(input) == (round + 1) * 5);
    }
    ReaderPart short_part = {input, packet, 2, 0};
    assert(xl_bson_reader_next(input, &out, read_part, &short_part) < 0);
    assert(!input->read && !input->user && !xl_bson_reader_switch(input));
    assert(xl_bson_reader_tell(input) == 320);
    xl_bson_reader_close(input);
    bson_destroy(&out);
}

static void test_server_api_overrides(void)
{
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            void *source = xl_mongo_server_api_new("1", NULL);
            assert(source);
            if (a >= 0) xl_mongo_server_api_set_flag(source, true, a != 0);
            if (b >= 0) xl_mongo_server_api_set_flag(source, false, b != 0);
            for (int x = -2; x <= 1; ++x) {
                for (int y = -2; y <= 1; ++y) {
                    void *target = xl_mongo_server_api_new("1", NULL);
                    assert(target);
                    assert(!xl_mongo_server_api_derive(target, source, x, 2));
                    assert(!xl_mongo_server_api_derive(target, source, -3, y));
                    assert(!xl_mongo_server_api_derive(target, target, x, y));
                    assert(!xl_mongo_server_api_derive(target, NULL, x, y));
                    assert(!xl_mongo_server_api_derive(NULL, source, x, y));
                    assert(xl_mongo_server_api_derive(target, source, x, y));
                    int expected_a = x == -2 ? a : x, expected_b = y == -2 ? b : y;
                    if (expected_a >= 0 || expected_b >= 0)
                        assert(!xl_mongo_server_api_derive(target, source, -1, -1));
                    assert(xl_mongo_server_api_flag(target, true) == expected_a);
                    assert(xl_mongo_server_api_flag(target, false) == expected_b);
                    xl_mongo_server_api_close(target);
                }
            }
            assert(xl_mongo_server_api_flag(source, true) == a);
            assert(xl_mongo_server_api_flag(source, false) == b);
            xl_mongo_server_api_close(source);
        }
    }
}

static void test_driver_wait_accounting(const char *uri)
{
    MongoConnection *root = xl_mongo_open(uri);
    assert(root && root->client);
    assert(!xl_mongo_watch_waits(NULL, true));
    int64_t n, requested, elapsed, longest, last_requested, last_elapsed, last_start;
    assert(!xl_mongo_driver_waits(root, false, &n, &requested, &elapsed, &longest,
                                  &last_requested, &last_elapsed, &last_start));
    assert(!n && !requested && !elapsed && !longest && !last_requested && !last_elapsed && !last_start);
    for (int i = 0; i < 32; ++i) {
        assert(xl_mongo_watch_waits(root, true));
        observe_driver_wait(1000, &root->waits);
        assert(xl_mongo_watch_waits(root, false));
        assert(!xl_mongo_driver_waits(root, false, &n, &requested, &elapsed, &longest,
                                      &last_requested, &last_elapsed, &last_start));
        assert(n == i + 1 && requested == n * 1000 && last_requested == 1000);
        assert(last_start > 0 && last_elapsed >= 0 && elapsed >= longest && longest >= last_elapsed);
    }
    root->waits.calls = INT64_MAX;
    root->waits.requested = INT64_MAX - 1;
    root->waits.elapsed = INT64_MAX;
    assert(xl_mongo_watch_waits(root, true));
    observe_driver_wait(1000, &root->waits);
    assert(xl_mongo_driver_waits(root, true, &n, &requested, &elapsed, &longest,
                                 &last_requested, &last_elapsed, &last_start) == 1);
    assert(n == INT64_MAX && requested == INT64_MAX && elapsed == INT64_MAX);
    assert(xl_mongo_driver_waits(root, false, &n, &requested, &elapsed, &longest,
                                 &last_requested, &last_elapsed, &last_start) == 1);
    assert(!n && !requested && !elapsed && !longest && !last_requested && !last_elapsed && !last_start);
    xl_mongo_close(root);
}

static void test_pool_wait(const char *uri)
{
    test_server_api_overrides();
    test_driver_wait_accounting(uri);
    mongoc_uri_t *bounded = mongoc_uri_new(uri);
    assert(bounded && mongoc_uri_set_option_as_int32(bounded, MONGOC_URI_WAITQUEUETIMEOUTMS, 40));
    MongoPool *queue = xl_mongo_uri_pool(bounded, NULL);
    assert(mongoc_uri_set_option_as_int32(bounded, MONGOC_URI_WAITQUEUETIMEOUTMS, 0));
    MongoPool *unbounded = xl_mongo_uri_pool(bounded, NULL);
    mongoc_uri_destroy(bounded);
    assert(unbounded && !xl_mongo_pool_error(unbounded) && !xl_mongo_pool_wait_ms(unbounded));
    assert(!xl_mongo_pop(unbounded) && !unbounded->used && unbounded->references == 1);
    xl_mongo_pool_close(unbounded);
    assert(queue && xl_mongo_pool_wait_ms(queue) == 40);
    xl_mongo_pool_max_size(queue, 1);
    fail_next = 1;
    assert(!xl_mongo_pop(queue) && !fail_next && !queue->used && queue->references == 1);
    MongoConnection *reader = xl_mongo_pop(queue);
    assert(xl_mongo_ready(reader) && queue->references == 2 && queue->used);
    int64_t before_wait = bson_get_monotonic_time();
    MongoConnection *expired = xl_mongo_pop(queue);
    assert(bson_get_monotonic_time() - before_wait >= 20000);
    assert(expired && !xl_mongo_ready(expired) && queue->references == 2);
    xl_mongo_close(expired);
    xl_mongo_close(reader);
    assert(queue->references == 1);
    MongoConnection *resumed = xl_mongo_pop(queue);
    assert(xl_mongo_ready(resumed) && queue->references == 2);
    xl_mongo_pool_close(queue);
    xl_mongo_close(resumed);
    puts("MongoDB bounded pool ownership ok");
}

/* Keep this test independent of a running server. Do not pass a Windows
 * CRT descriptor to a driver DLL that may use another descriptor table. */
static int open_reader_fixture(const char *path, const uint8_t *data, size_t bytes)
{
#ifdef _WIN32
    int fd = _open(path, _O_RDWR | _O_CREAT | _O_EXCL | _O_BINARY | _O_NOINHERIT,
                   _S_IREAD | _S_IWRITE);
    assert(fd >= 0 && _write(fd, data, (unsigned)bytes) == (int)bytes && !_lseek(fd, 0, SEEK_SET));
#else
    int fd = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    assert(fd >= 0 && write(fd, data, bytes) == (ssize_t)bytes && !lseek(fd, 0, SEEK_SET));
#endif
    return fd;
}

static void test_transferred_descriptors(void)
{
    const char path[] = "xl-bson-reader-ownership.tmp";
    const uint8_t json[] = "{\"qty\":32}";
    bson_t expected = BSON_INITIALIZER;
    assert(BSON_APPEND_INT32(&expected, "qty", 32));
    for (int i = 0; i < 32; ++i) {
        bool binary = !(i & 1), read_row = (i & 2) != 0;
        int fd = binary ? open_reader_fixture(path, bson_get_data(&expected), expected.len)
                        : open_reader_fixture(path, json, sizeof(json) - 1);
        // Constructor failures leave the original usable, without advancing it.
        fail_next = 1;
        assert(!xl_bson_reader_take_fd(fd, 1024) && !fail_next);
        fail_next = 1;
        assert(!xl_json_reader_take_fd(fd) && !fail_next);
        assert(!xl_bson_reader_take_fd(fd, 4));
        void *input = binary ? xl_bson_reader_take_fd(fd, expected.len) : xl_json_reader_take_fd(fd);
        assert(input);
        int extra = mongo_input_copy_fd(fd);
        assert(extra >= 0);
        mongo_input_close_fd(extra);
#ifdef _WIN32
        HANDLE original = (HANDLE)_get_osfhandle(fd);
        assert(original != INVALID_HANDLE_VALUE);
#endif
        bson_t saved = BSON_INITIALIZER;
        if (read_row) {
            int rc = binary ? xl_bson_reader_next(input, &saved, NULL, NULL)
                            : xl_json_reader_next(input, &saved, NULL, NULL);
            assert(rc == 1);
        }
        if (binary) xl_bson_reader_close(input);
        else xl_json_reader_close(input);
#ifdef _WIN32
        DWORD flags;
        assert(!GetHandleInformation(original, &flags) && GetLastError() == ERROR_INVALID_HANDLE);
#else
        assert(fcntl(fd, F_GETFD) < 0 && errno == EBADF);
#endif
        if (read_row) assert(bson_equal(&expected, &saved));
        bson_destroy(&saved);
        if (binary) {
            /* The preflighted driver owns its file even before next(). */
            int64_t records = -1, bytes = -1;
            void *archive = &saved;
            fail_next = 1;
            assert(xl_bson_reader_archive(path, expected.len, &archive, &records, &bytes) == -5);
            assert(!fail_next && !archive && !records && !bytes);
            assert(xl_bson_reader_archive(path, expected.len - 1, &archive, &records, &bytes) == -2);
            assert(!archive && !records && !bytes);
            assert(xl_bson_reader_archive(path, expected.len, &archive, &records, &bytes) == 1);
            assert(archive && records == 1 && bytes == expected.len);
            assert(((MongoBsonInput *)archive)->driver_file && !xl_bson_reader_tell(archive));
            assert(!xl_bson_reader_reset(archive) && !xl_bson_reader_switch(archive));
#ifdef _WIN32
            FILE *writer = fopen(path, "ab");
            assert(!writer);
#endif
            if (read_row) {
                bson_t value = BSON_INITIALIZER;
                assert(xl_bson_reader_next(archive, &value, NULL, NULL) == 1);
                assert(xl_bson_reader_tell(archive) == expected.len && bson_equal(&value, &expected));
                assert(xl_bson_reader_next(archive, &value, NULL, NULL) == 0);
                assert(!xl_bson_reader_switch(archive));
                xl_bson_reader_close(archive);
                assert(bson_equal(&value, &expected));
                bson_destroy(&value);
            } else {
                xl_bson_reader_close(archive);
            }
            // The driver opens and closes its own file in both environments.
            bson_error_t err = {0};
            bson_reader_t *sdk = bson_reader_new_from_file(path, &err);
            assert(sdk);
            bool eof = false;
            const bson_t *row = bson_reader_read(sdk, &eof);
            assert(row && !eof && bson_equal(&expected, row));
            assert(bson_reader_tell(sdk) == (int64_t)expected.len);
            assert(!bson_reader_read(sdk, &eof) && eof);
            bson_reader_destroy(sdk);
            MongoBsonInput *file = xl_bson_reader_file(path, expected.len, 0);
            bson_t copy = BSON_INITIALIZER;
            assert(file && xl_bson_reader_next(file, &copy, NULL, NULL) == 1);
            assert(xl_bson_reader_tell(file) == expected.len && bson_equal(&copy, &expected));
            assert(xl_bson_reader_next(file, &copy, NULL, NULL) == 0);
            xl_bson_reader_close(file);
            bson_destroy(&copy);
        }
#ifndef _WIN32
        int owned = open(path, O_RDONLY | O_CLOEXEC);
        assert(owned >= 0);
        if (binary) {
            bson_reader_t *sdk = bson_reader_new_from_fd(owned, true);
            assert(sdk);
            bson_reader_destroy(sdk);
        } else {
            bson_json_reader_t *sdk = bson_json_reader_new_from_fd(owned, true);
            assert(sdk);
            bson_json_reader_destroy(sdk);
        }
        assert(fcntl(owned, F_GETFD) < 0 && errno == EBADF);
#endif
        assert(!remove(path));
    }
    bson_destroy(&expected);
}

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

/* Test-only constructors from the pinned driver's private callback header.
 * These are exported by both fixture SDKs. Do not link them into the binding. */
mongoc_oidc_callback_params_t *mongoc_oidc_callback_params_new(void);
void mongoc_oidc_callback_params_destroy(mongoc_oidc_callback_params_t *);
void mongoc_oidc_callback_params_set_user_data(mongoc_oidc_callback_params_t *, void *);
void mongoc_oidc_callback_params_set_timeout(mongoc_oidc_callback_params_t *, int64_t);
void mongoc_oidc_callback_params_unset_timeout(mongoc_oidc_callback_params_t *);
void mongoc_oidc_callback_params_set_username(mongoc_oidc_callback_params_t *, const char *);
bool mongoc_oidc_callback_params_get_cancelled_with_timeout(const mongoc_oidc_callback_params_t *);

typedef struct {
    mongoc_oidc_callback_params_t *params;
    void *client, *pool, *source;
    int mode, calls;
} OidcFixture;

#ifdef _WIN32
static DWORD WINAPI oidc_other_thread(LPVOID data)
#else
static void *oidc_other_thread(void *data)
#endif
{
    assert(!oidc_scope && !mongo_oidc_dispatch(data));
    return 0;
}

static int oidc_work(void *data, void *handle)
{
    OidcFixture *test = data;
    mongoc_oidc_callback_params_t *params = test->params;
    MongoOidc *owner = test->pool ? &((MongoPool *)test->pool)->oidc : &((MongoConnection *)test->client)->oidc;
    assert(oidc_scope && oidc_scope->owner == owner && owner->active && owner->installed);
    if (handle) {
        assert(owner->calling && !mongo_oidc_dispatch(params));
        assert(xl_mongo_oidc_busy(test->pool ? test->pool : test->client, !!test->pool, false));
        if (test->client) assert(!xl_mongo_ready(test->client));
        assert(xl_mongo_oidc_version(handle) == 1);
        ++test->calls;
        if (test->mode == 0) {
            assert(!xl_mongo_oidc_username(handle) && xl_mongo_oidc_deadline(handle) == -1);
            assert(xl_mongo_oidc_remaining(-1) == -1);
        } else {
            assert(!strcmp(xl_mongo_oidc_username(handle), "fixture"));
            assert(xl_mongo_oidc_deadline(handle) > 0 && xl_mongo_oidc_remaining(xl_mongo_oidc_deadline(handle)) > 0);
        }
        if (test->mode == 1) return 0;
        if (test->mode == 2) return 2;
        assert(xl_mongo_oidc_supply(handle, test->source));
        assert(!xl_mongo_oidc_supply(handle, test->source));
        if (test->mode == 3) mongoc_oidc_callback_params_set_timeout(params, 0);
        return test->mode == 4 ? -1 : 1;
    }
    assert(!owner->calling);
    assert(!xl_mongo_client_oidc(test->client, oidc_work, test));
    assert(!xl_mongo_pool_oidc(test->pool, oidc_work, test));
    assert(!mongo_oidc_dispatch(params)); /* no owner */
    mongoc_oidc_callback_params_set_user_data(params, owner);
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, oidc_other_thread, params, 0, NULL);
    assert(thread && WaitForSingleObject(thread, 30000) == WAIT_OBJECT_0);
    assert(CloseHandle(thread));
#else
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, oidc_other_thread, params));
    assert(!pthread_join(thread, NULL));
#endif
    assert(!test->calls);
    if (test->mode) {
        mongoc_oidc_callback_params_set_username(params, "fixture");
        int64_t deadline = test->mode == 5 ? 0 : bson_get_monotonic_time() + INT64_C(60000000);
        mongoc_oidc_callback_params_set_timeout(params, deadline);
    } else {
        mongoc_oidc_callback_params_unset_timeout(params);
    }
    mongoc_oidc_credential_t *reply = mongo_oidc_dispatch(params);
    assert(!owner->calling && test->calls == (test->mode == 5 ? 0 : 1));
    if (test->mode == 0 || test->mode == 6) {
        assert(reply && reply != test->source);
        assert(!strcmp(xl_mongo_oidc_token(reply), xl_mongo_oidc_token(test->source)));
        assert(xl_mongo_oidc_token(reply) != xl_mongo_oidc_token(test->source));
        assert(xl_mongo_oidc_lifetime(reply) == xl_mongo_oidc_lifetime(test->source));
        xl_mongo_oidc_close(reply);
    } else assert(!reply);
    assert(mongoc_oidc_callback_params_get_cancelled_with_timeout(params) ==
           (test->mode == 2 || test->mode == 3 || test->mode == 5));
    if (test->mode == 4) assert(!mongo_oidc_dispatch(params) && test->calls == 1);
    return 1;
}

static void test_oidc_hooks(void)
{
    const char *uri = "mongodb://localhost:1/?authMechanism=MONGODB-OIDC&tls=true";
    assert(!xl_mongo_oidc_credential(NULL, 0) && !xl_mongo_oidc_credential("", 0));
    assert(!xl_mongo_oidc_credential("fixture", -2));
    for (int pooled = 0; pooled < 2; ++pooled) {
        OidcFixture state = {0};
        if (pooled) state.pool = xl_mongo_pool_open(uri);
        else state.client = xl_mongo_open(uri);
        for (int mode = 0; mode <= 6; ++mode) {
            state.mode = mode;
            state.calls = 0;
            state.params = mongoc_oidc_callback_params_new();
            state.source = xl_mongo_oidc_credential("fixture", mode ? INT64_C(4294967297) : -1);
            int rc = pooled ? xl_mongo_pool_oidc(state.pool, oidc_work, &state)
                            : xl_mongo_client_oidc(state.client, oidc_work, &state);
            assert(rc == (mode == 4 ? -1 : 1));
            assert(!oidc_scope && !mongo_oidc_dispatch(state.params));
            assert(!xl_mongo_oidc_busy(pooled ? state.pool : state.client, pooled, true));
            assert(!strcmp(xl_mongo_oidc_token(state.source), "fixture"));
            mongoc_oidc_callback_params_destroy(state.params);
            xl_mongo_oidc_close(state.source);
        }
        xl_mongo_pool_close(state.pool);
        xl_mongo_close(state.client);
    }
    puts("MongoDB OIDC callback lifetime and deadlines ok");
}

static void test_field_index(void)
{
    void *index = &index;
    bson_t doc = BSON_INITIALIZER;
    assert(!xl_bson_index_new(NULL, 1, &index) && !index);
    assert(!xl_bson_index_new(&doc, -1, &index) && !index);
    assert(xl_bson_index_new(&doc, 0, &index) == 1);
    assert(xl_bson_index_count(index) == 0);
    assert(xl_bson_index_find(index, "", 0) == -1);
    xl_bson_index_close(index);
    bson_destroy(&doc);

    // Bad Boolean, missing UTF-8 terminator and a premature end marker.
    const uint8_t corrupt[][14] = {
        {9,0,0,0, BSON_TYPE_BOOL, 'b',0, 2,0},
        {14,0,0,0, BSON_TYPE_UTF8, 's',0, 2,0,0,0, 'a','b',0},
        {8,0,0,0, 0,0,0,0}
    };
    for (size_t i = 0; i < 3; ++i) {
        assert(bson_init_static(&doc, corrupt[i], corrupt[i][0]));
        assert(!xl_bson_index_new(&doc, 10, &index) && !index);
        bson_destroy(&doc);
    }

    bson_oid_t oid;
    bson_oid_init_from_string(&oid, "6553f1000011223344556677");
    bson_decimal128_t decimal;
    assert(bson_decimal128_from_string("-1200.007500", &decimal));
    const int64_t dates[] = {INT64_MIN, -4102444800001LL, -1001, -1, 0, 999, 4102444800123LL, INT64_MAX};
    for (int n = 0; n < 256; ++n) {
        bson_init(&doc);
        char data[256];
        for (int j = 0; j < n; ++j) data[j] = (j % 5) ? 'a' : 0;
        data[n] = 0;
        assert(BSON_APPEND_INT32(&doc, "", INT32_MIN + n));
        assert(bson_append_utf8(&doc, "s", -1, data, n));
        assert(BSON_APPEND_INT64(&doc, "", INT64_MAX - n));
        assert(BSON_APPEND_DOUBLE(&doc, "d", (n - 100) * 0.125));
        assert(BSON_APPEND_BOOL(&doc, "b", n % 2));
        assert(BSON_APPEND_DATE_TIME(&doc, "t", dates[n % 8]));
        assert(BSON_APPEND_OID(&doc, "id", &oid));
        assert(BSON_APPEND_CODE(&doc, "rule", "return 4"));
        assert(BSON_APPEND_DECIMAL128(&doc, "amount", &decimal));
        assert(BSON_APPEND_NULL(&doc, "skip"));
        assert(xl_bson_index_new(&doc, 9, &index) == -2 && !index);
        fail_next = 1;
        assert(xl_bson_index_new(&doc, 10, &index) == -1 && !index && !fail_next);
        assert(xl_bson_index_new(&doc, 10, &index) == 1 && index);
        assert(xl_bson_index_count(index) == 10);
        assert(xl_bson_index_find(index, "", 0) == 0 && xl_bson_index_find(index, "", 1) == 2);
        assert(xl_bson_index_find(index, "d", 4) == -1 && xl_bson_index_find(index, "d", -1) == -1);
        assert(!xl_bson_index_key(index, -1) && !xl_bson_index_kind(index, INT64_MAX));
        bson_iter_t it;
        assert(bson_iter_init(&it, &doc));
        int i = 0;
        while (bson_iter_next(&it)) {
            assert(xl_bson_index_kind(index, i) == (unsigned)bson_iter_type(&it));
            assert(!strcmp(xl_bson_index_key(index, i), bson_iter_key(&it)));
            if (i == 0) assert(xl_bson_index_integer(index, i) == bson_iter_int32(&it));
            if (i == 1 || i == 7) {
                uint32_t len;
                const char *value = i == 1 ? bson_iter_utf8(&it, &len) : bson_iter_code(&it, &len);
                xstrview text = xl_bson_index_text(index, i);
                assert(text.Size == len && !memcmp(text.Data, value, len));
                if (i == 1) assert(xl_bson_index_utf8_size(index, i) == n);
            }
            if (i == 2) assert(xl_bson_index_integer(index, i) == bson_iter_int64(&it));
            if (i == 3) assert(xl_bson_index_double(index, i) == bson_iter_double(&it));
            if (i == 4) assert(xl_bson_index_bool(index, i) == bson_iter_bool(&it));
            if (i == 5) {
                int64_t sec, micro, expected;
                int fraction;
                xl_bson_index_parts(index, i, &sec, &micro);
                xl_bson_timeval(&it, &expected, &fraction);
                assert(sec == expected && micro == fraction);
                assert(xl_bson_index_date(index, i) == bson_iter_date_time(&it));
            }
            if (i == 6) {
                xbytesview bytes = xl_bson_index_oid(index, i);
                assert(bytes.Size == 12 && !memcmp(bytes.Data, bson_iter_oid(&it)->bytes, 12));
            }
            if (i == 8) assert(!strcmp(xl_bson_index_decimal(index, i), "-1200.007500"));
            ++i;
        }
        assert(i == 10);
        bson_destroy(&doc);
        assert(xl_bson_index_integer(index, 2) == INT64_MAX - n);
        assert(xl_bson_index_text(index, 1).Size == (size_t)n);
        assert(!xl_bson_index_integer(index, 9) && !xl_bson_index_double(index, 9));
        assert(!xl_bson_index_bool(index, 9) && !xl_bson_index_date(index, 9));
        assert(!xl_bson_index_text(index, 9).Data && xl_bson_index_utf8_size(index, 9) == -1);
        assert(!xl_bson_index_oid(index, 9).Data && !xl_bson_index_decimal(index, 9));
        xl_bson_index_close(index);
    }
    puts("MongoDB indexed field comparisons and allocator recovery ok");
}

static void test_id_list(void)
{
    uint8_t wire[1 + 257 * 12] = {0};
    xbytesview source = {wire + 1, sizeof(wire) - 1};
    for (size_t i = 0; i < 257; ++i) {
        uint8_t *p = wire + 1 + i * 12;
        p[0] = (uint8_t)((i / 3) * 2 + 1);
        p[7] = 0xff;
    }
    void *ids = wire;
    fail_next = 1;
    assert(xl_bson_ids_new(source, false, &ids) == -1 && !ids && !fail_next);
    assert(xl_bson_ids_new(source, false, &ids) == 1 && ids);
    assert(xl_bson_ids_length(ids) == 257 && xl_bson_ids_sorted(ids));
    assert(!xl_bson_ids_at(ids, -1) && !xl_bson_ids_at(ids, 257));
    assert(!xl_bson_ids_at(ids, INT64_MAX) && xl_bson_ids_time(ids, -1) == -1);
    assert(!xl_bson_ids_hash(ids, INT64_MAX));
    fail_next = 1;
    assert(!xl_bson_ids_at(ids, 3) && !fail_next);
    for (size_t i = 0; i < 257; ++i) {
        uint8_t *p = wire + 1 + i * 12;
        bson_oid_t ref;
        bson_oid_init_from_data(&ref, p);
        XlObjectId *entry = xl_bson_ids_at(ids, (int64_t)i);
        assert(entry && bson_oid_equal(&entry->value, &ref));
        assert(xl_bson_ids_time(ids, i) == bson_oid_get_time_t(&ref));
        assert(xl_bson_ids_hash(ids, i) == bson_oid_hash(&ref));
        xl_bson_id_close(entry);
    }
    // Compare every one-byte search prefix with a linear SDK reference.
    for (unsigned n = 0; n <= UINT8_MAX; ++n) {
        XlObjectId key = {0};
        key.value.bytes[0] = (uint8_t)n;
        key.value.bytes[7] = 0xff;
        int64_t pos = 0, found = -1;
        for (; pos < 257; ++pos) {
            bson_oid_t ref;
            bson_oid_init_from_data(&ref, wire + 1 + pos * 12);
            if (bson_oid_compare(&ref, &key.value) < 0) continue;
            if (bson_oid_equal(&ref, &key.value)) found = pos;
            break;
        }
        assert(xl_bson_ids_lower_bound(ids, &key) == pos);
        assert(xl_bson_ids_find(ids, &key) == found);
    }
    memset(wire, 0, sizeof(wire));
    xbytesview packed = xl_bson_ids_bytes(ids);
    assert(packed.Size == 257 * 12 && ((const uint8_t *)packed.Data)[0] == 1);
    XlObjectId *saved = xl_bson_ids_at(ids, 256);
    xl_bson_ids_close(ids);
    assert(saved && saved->value.bytes[0] == 171);
    xl_bson_id_close(saved);

    uint8_t text[48];
    memset(text, 'F', 24);
    memset(text + 24, '0', 24);
    source = (xbytesview){text, sizeof text};
    for (size_t i = 0; i < sizeof text; ++i) {
        uint8_t saved_char = text[i];
        text[i] = (uint8_t)(i % 2 ? 0 : 'z');
        assert(xl_bson_ids_new(source, true, &ids) == 0 && !ids);
        text[i] = saved_char;
    }
    assert(xl_bson_ids_new(source, true, &ids) == 1 && !xl_bson_ids_sorted(ids));
    XlObjectId key = {0};
    assert(xl_bson_ids_find(ids, &key) == 1 && xl_bson_ids_lower_bound(ids, &key) == -1);
    assert(xl_bson_ids_time(ids, 0) == UINT32_MAX);
    xl_bson_ids_close(ids);
    assert(!xl_bson_ids_new((xbytesview){NULL, 12}, false, &ids) && !ids);
    assert(!xl_bson_ids_new((xbytesview){text, 23}, true, &ids) && !ids);
    assert(!xl_bson_ids_new((xbytesview){text, 11}, false, &ids) && !ids);
    assert(!xl_bson_ids_new((xbytesview){text, SIZE_MAX}, false, &ids) && !ids);
    assert(xl_bson_ids_new((xbytesview){NULL, 0}, true, &ids) == 1);
    assert(xl_bson_ids_length(ids) == 0 && xl_bson_ids_sorted(ids));
    packed = xl_bson_ids_bytes(ids);
    assert(packed.Data && !packed.Size);
    assert(xl_bson_ids_lower_bound(ids, &key) == 0 && xl_bson_ids_find(ids, &key) == -1);
    xl_bson_ids_close(ids);
    puts("MongoDB packed ObjectId lookup and allocator recovery ok");
}

static void test_binary_numbers(void)
{
    unsigned char bytes[10] = { 0 };
    xbytesview span = { bytes, sizeof(bytes) };
    // The prefix makes the values unaligned. Compare bit representations,
    // including signed zero, subnormals, infinities and quiet NaNs.
    const uint64_t patterns[] = {
        0, 1, UINT64_MAX, UINT64_C(0x8000000080000000), UINT64_C(0x8000000000000000),
        UINT64_C(0x7ff000007f800000), UINT64_C(0x7ff0000000000000),
        UINT64_C(0x7ff800017fc00042), UINT64_C(0x0123456789abcdef)
    };
    for (unsigned order = 0; order < 2; ++order) {
        for (size_t n = 0; n < sizeof(patterns) / sizeof(patterns[0]); ++n) {
            uint64_t bits = patterns[n];
            for (size_t i = 0; i < 8; ++i)
                bytes[1 + (order ? 7 - i : i)] = (unsigned char)(bits >> (i * 8));
            assert(xl_bson_read_u64(span, 1, order) == bits);
            double d = xl_bson_read_f64(span, 1, order);
            uint64_t d_bits;
            memcpy(&d_bits, &d, sizeof(d_bits));
            assert(d_bits == bits);
            int start = order ? 5 : 1;
            assert(xl_bson_read_u32(span, start, order) == (uint32_t)bits);
            float f = xl_bson_read_f32(span, start, order);
            uint32_t f_bits;
            memcpy(&f_bits, &f, sizeof(f_bits));
            assert(f_bits == (uint32_t)bits);
        }
        for (unsigned n = 0; n <= UINT16_MAX; ++n) {
            bytes[order ? 2 : 1] = (unsigned char)n;
            bytes[order ? 1 : 2] = (unsigned char)(n >> 8);
            assert(xl_bson_read_u16(span, 1, order) == n);
        }
    }
    memset(bytes, 0xff, sizeof(bytes));
    assert(xl_bson_read_u16(span, 8, false) == UINT16_MAX);
    assert(xl_bson_read_u16(span, 9, false) == 0);
    assert(xl_bson_read_u32(span, -1, true) == 0);
    assert(xl_bson_read_u64(span, INT64_MAX, false) == 0);
    assert(xl_bson_read_f32(span, 7, false) == 0);
    assert(xl_bson_read_f64(span, 3, true) == 0);
    span.Data = NULL;
    assert(xl_bson_read_u64(span, 0, false) == 0);
    puts("MongoDB unaligned binary numbers and floating bits ok");
}

static void test_cursor_target(void)
{
    MongoConnection *c = xl_mongo_open("mongodb://127.0.0.1:1/");
    assert(c && xl_mongo_ready(c));
    const char *overflow[] = {"{\"serverId\":4294967296}", "{\"serverId\":4294967297}",
                              "{\"serverId\":{\"$numberLong\":\"9223372036854775807\"}}"};
    bson_t reply = BSON_INITIALIZER;
    for (size_t i = 0; i < sizeof overflow / sizeof *overflow; ++i) {
        assert(!xl_mongo_query(c, "local", "stock", "{}", overflow[i]));
        assert(strstr(c->error.message, "serverId exceeds") && c->references == 1);
        assert(!xl_mongo_cursor_from_reply(c, &reply, overflow[i]));
        assert(strstr(c->error.message, "serverId exceeds") && c->references == 1);
    }
    bson_destroy(&reply);

    for (unsigned int i = 1; i <= 32; ++i) {
        MongoCursor *row = xl_mongo_query(c, "local", "stock", "{}", "{}");
        assert(row && c->references == 2 && !xl_mongo_cursor_server_id(row));
        assert(!xl_mongo_cursor_set_server_id(row, 0));
        assert(xl_mongo_cursor_set_server_id(row, UINT32_MAX));
        assert(mongoc_cursor_get_server_id(row->cursor) == UINT32_MAX);
        assert(!xl_mongo_cursor_set_server_id(row, i));
        fail_next = 1;
        assert(!xl_mongo_cursor_clone(row) && !fail_next && c->references == 2);
        MongoCursor *copy = xl_mongo_cursor_clone(row);
        assert(copy && !xl_mongo_cursor_server_id(copy) && c->references == 3);
        assert(mongoc_cursor_set_server_id(copy->cursor, i));
        assert(!xl_mongo_cursor_set_server_id(copy, i) && xl_mongo_cursor_server_id(copy) == i);
        assert(xl_mongo_cursor_server_id(row) == UINT32_MAX);
        xl_mongo_cursor_close(row);
        assert(c->references == 2 && xl_mongo_cursor_server_id(copy) == i);
        xl_mongo_cursor_close(copy);
        assert(c->references == 1);
    }
    xl_mongo_close(c);
    puts("MongoDB cursor targets and independent clones ok");
}

/* Self-contained firstBatch, no server or socket. Run before starting
 * pooled monitor threads. Only the child resets the inherited client. */
static void test_process_reset(void)
{
    assert(mongo_initialize());
    void *settings = xl_mongo_uri_default();
    assert(settings);
    MongoConnection *c = xl_mongo_uri_connect(settings, NULL);
    xl_mongo_uri_destroy(settings);
    assert(c && xl_mongo_ready(c));
    const char *json = "{\"ok\":1,\"cursor\":{\"id\":{\"$numberLong\":\"0\"},"
                       "\"ns\":\"stock.orders\",\"firstBatch\":[{\"boxes\":11}]}}";
    bson_t *document = xl_bson_parse(json, (int)strlen(json));
    assert(document);
    MongoCursor *page = xl_mongo_cursor_from_reply(c, document, "{}");
    assert(page && !c->generation && c->references == 2);
    c->generation = UINT32_MAX;
    assert(!xl_mongo_reset_after_fork(c) && c->generation == UINT32_MAX);
    c->generation = 0;
    ++c->transaction_callbacks;
    assert(!xl_mongo_reset_after_fork(c) && !c->generation);
    --c->transaction_callbacks;
#ifndef _WIN32
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
#endif
    {
        assert(xl_mongo_reset_after_fork(c) && c->generation == 1);
        assert(!xl_mongo_cursor_clone(page));
        assert(!xl_mongo_next(page));
        assert(c->error.domain == MONGOC_ERROR_CURSOR);
        assert(c->error.code == MONGOC_ERROR_CURSOR_INVALID_CURSOR);
        bson_error_t sdk_error = {0};
        assert(mongoc_cursor_error(page->cursor, &sdk_error));
        assert(sdk_error.domain == c->error.domain && sdk_error.code == c->error.code);
        xl_mongo_cursor_close(page);
        MongoCursor *fresh = xl_mongo_cursor_from_reply(c, document, "{}");
        assert(fresh);
        void *record = xl_mongo_next(fresh);
        assert(record && strstr(record, "boxes"));
        xl_mongo_free(record);
        xl_mongo_cursor_close(fresh);
        bson_destroy(document);
        xl_mongo_close(c);
#ifndef _WIN32
        _exit(0);
#endif
    }
#ifndef _WIN32
    int status = 0;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(!c->generation && c->references == 2);
    void *record = xl_mongo_next(page);
    assert(record && strstr(record, "boxes"));
    xl_mongo_free(record);
    xl_mongo_cursor_close(page);
    bson_destroy(document);
    xl_mongo_close(c);
    puts("MongoDB child reset preserved parent cursor");
#endif
}

typedef struct {
    MongoConnection *client;
    int bodies, dials;
} InitiatorProbe;

static int probe_initiator(void *data, void *request)
{
    InitiatorProbe *probe = data;
    MongoConnection *c = probe->client;
    assert(xl_mongo_stream_scope(c) && c->references == 2);
    assert(!xl_mongo_reset_after_fork(c) && !xl_mongo_with_initiator(c, probe_initiator, data));
    if (request) {
        ++probe->dials;
        assert(!xl_mongo_ready(c));
        assert(xl_mongo_stream_host(request));
        assert(xl_mongo_stream_timeout(request) == 725);
        assert(!xl_mongo_stream_take(request, NULL));
        return -1;
    }
    ++probe->bodies;
    assert(xl_mongo_ready(c));
    bson_error_t error = {0};
    assert(!mongoc_client_select_server(c->client, false, NULL, &error));
    assert(error.domain == MONGOC_ERROR_SERVER_SELECTION && error.code);
    assert(strstr(error.message, "initiator declined"));
    assert(xl_mongo_ready(c));
    return 1;
}

static int cancel_dial(void *data, void *request)
{
    assert(request);
    ++*(int *)data;
    return -1;
}

static void test_tls_clients(void)
{
    assert(mongo_initialize());
    mongoc_uri_t *uri = xl_mongo_uri_default();
    assert(uri && !mongoc_uri_get_tls(uri));
    void *out = uri;
    assert(!xl_mongo_client_uses_tls(NULL));
    for (int i = 0; i < 2; ++i) {
        bool pooled = i != 0;
        fail_next = 1;
        assert(!xl_mongo_uri_tls_open(uri, NULL, pooled, "", "", "", &out));
        assert(!out && !fail_next && !mongoc_uri_has_option(uri, MONGOC_URI_TLS));
        assert(xl_mongo_uri_tls_open(uri, NULL, pooled, "", "", "", &out) == 1 && out);
        assert(!mongoc_uri_has_option(uri, MONGOC_URI_TLS));
        if (pooled) {
            MongoPool *pool = out;
            assert(pool->pool && !pool->used && pool->references == 1);
            xl_mongo_pool_close(out);
        } else {
            MongoConnection *client = out;
            assert(client->client && xl_mongo_client_uses_tls(client));
            assert(mongoc_uri_get_tls(mongoc_client_get_uri(client->client)));
            client->in_initiator = true;
            assert(!xl_mongo_client_uses_tls(client));
            client->in_initiator = false;
            xl_mongo_close(client);
        }
        assert(xl_mongo_uri_tls_open(uri, NULL, pooled, "", "relative", "", &out) ==
               (xl_mongo_tls_files() ? -3 : -2));
        assert(!out);
    }
    assert(mongoc_uri_set_option_as_bool(uri, MONGOC_URI_TLS, false));
    assert(xl_mongo_uri_tls_open(uri, NULL, true, "", "", "", &out) == -1 && !out);
    assert(mongoc_uri_set_option_as_bool(uri, MONGOC_URI_TLS, true));
    assert(mongoc_uri_set_option_as_bool(uri, MONGOC_URI_TLSALLOWINVALIDHOSTNAMES, true));
    assert(xl_mongo_uri_tls_open(uri, NULL, false, "", "", "", &out) == -1 && !out);
    mongoc_uri_destroy(uri);
    puts("MongoDB TLS client and pool snapshots ok");
}

static void test_tls_ownership(void)
{
    assert(mongo_initialize());
    fail_next = 1;
    assert(!xl_mongo_tls_open() && !fail_next);
    assert(!xl_mongo_tls_take(NULL));
    xl_mongo_tls_close(NULL);
    const mongoc_ssl_opt_t *defaults = mongoc_ssl_opt_get_default();
    assert(defaults && !defaults->weak_cert_validation && !defaults->allow_invalid_hostname);
    const xbytesview host = {(const uint8_t *)"dispatch.example", 16};
    assert(mongo_tls_name(host));
    for (int trial = 0; trial < 4; ++trial) {
        void *listener = xl_mongo_socket_tcp(false);
        void *connection = xl_mongo_socket_tcp(false);
        const char *local = "127.0.0.1";
        assert(listener && connection);
        assert(!xl_mongo_socket_address(listener, local, 0, true, 0));
        assert(xl_mongo_socket_listen(listener, 1));
        int port = xl_mongo_socket_local(listener);
        assert(port > 0 && !xl_mongo_socket_address(connection, local, port, false, 5000));
        void *peer = xl_mongo_socket_accept(listener, 5000);
        assert(peer && xl_mongo_socket_close(listener));
        mongoc_stream_t *base = xl_mongo_socket_move(connection, trial == 0 ? 32 : 0);
        MongoTlsHandshake *h = xl_mongo_tls_open();
        assert(base && h && !xl_mongo_tls_take(h));
        assert(xl_mongo_tls_start(h, base, (xbytesview){(const uint8_t *)"a\0b", 3}) == -1);
        assert(!h->stream && !h->hostname[0]);
        if (!trial) {
            assert(xl_mongo_tls_start(h, base, host) == -2 && !h->stream);
            assert(xl_mongo_net_close(base));
        } else {
            assert(xl_mongo_tls_start(h, base, host) == 1);
            assert(mongoc_stream_get_base_stream(h->stream) == base);
            assert(!xl_mongo_tls_start(h, base, host));
            assert(xl_mongo_tls_advance(h, 2147484, true) < 0 && h->stream);
            assert(xl_mongo_tls_advance(h, -1, false) < 0 && h->stream);
            assert(xl_mongo_tls_wait(h, 0) == -1);
            if (trial >= 2) {
                int pending = xl_mongo_tls_advance(h, 1000, false);
                assert(pending > 0 && pending <= 3 && !xl_mongo_tls_take(h));
                fail_next = 1;
                assert(xl_mongo_tls_wait(h, 0) == -1 && !fail_next && h->stream);
                if (trial == 3) {
                    assert(xl_mongo_tls_advance(h, 25, true) == -1);
                    assert(!h->stream && !xl_mongo_tls_take(h));
                    assert(xl_mongo_tls_message(h)[0] && xl_mongo_tls_wait(h, 0) == -1);
                }
            }
        }
        xl_mongo_tls_close(h);
        assert(xl_mongo_socket_close(peer));
    }
    assert(!defaults->weak_cert_validation && !defaults->allow_invalid_hostname);
    puts("MongoDB TLS owner, hostname, allocation and timeout ok");
}

static void test_stream_initiator(void)
{
    assert(mongo_initialize());
    Monitor *diagnostics = xl_mongo_classic_logs(8, 4096);
    assert(diagnostics);
    mongoc_uri_t *settings = xl_mongo_uri_default();
    assert(settings && mongoc_uri_set_option_as_int32(settings, MONGOC_URI_CONNECTTIMEOUTMS, 725));
    assert(mongoc_uri_set_option_as_bool(settings, MONGOC_URI_SERVERSELECTIONTRYONCE, true));
    MongoConnection *c = xl_mongo_uri_connect(settings, NULL);
    assert(c && c->references == 1 && !xl_mongo_stream_scope(c));
    InitiatorProbe probe = {c, 0, 0};
    ++c->transaction_callbacks;
    assert(!xl_mongo_with_initiator(c, probe_initiator, &probe));
    --c->transaction_callbacks;
    assert(xl_mongo_with_initiator(c, probe_initiator, &probe) == -1);
    assert(probe.bodies == 1 && probe.dials == 1);
    assert(c->references == 1 && xl_mongo_ready(c) && !xl_mongo_stream_scope(c));
    int calls = 0;
    MongoStreamScope scope = {c, cancel_dial, &calls, false};
    bson_error_t error = {0};
    assert(!mongo_initiate_stream(settings, mongoc_uri_get_hosts(settings), &scope, &error));
    assert(error.domain == MONGOC_ERROR_STREAM && error.code == MONGOC_ERROR_STREAM_CONNECT);
    assert(scope.cancelled && !c->in_initiator);
    assert(!mongo_initiate_stream(settings, mongoc_uri_get_hosts(settings), &scope, &error));
    assert(calls == 1);
    assert(mongoc_uri_set_option_as_bool(settings, MONGOC_URI_TLS, true));
    assert(mongoc_uri_get_tls(settings));
    scope.cancelled = false;
    assert(!mongo_initiate_stream(settings, mongoc_uri_get_hosts(settings), &scope, &error));
    assert(calls == 1 && !scope.cancelled);
    xl_mongo_close(c);
#ifdef MONGOC_ENABLE_SSL
    c = xl_mongo_uri_connect(settings, NULL);
    probe.client = c;
    assert(c && c->client && !xl_mongo_with_initiator(c, probe_initiator, &probe));
    assert(probe.bodies == 1 && probe.dials == 1);
    xl_mongo_close(c);
#endif
    xl_mongo_uri_destroy(settings);
    xl_mongo_monitor_close(diagnostics);
}

static void test_buffer_ownership(void)
{
    assert(!xl_bson_storage_new(4));
    for (int i = 1; i <= 2; ++i) {
        fail_next = i;
        assert(!xl_bson_storage_new(32) && !fail_next);
    }
    bson_t fields = BSON_INITIALIZER;
    bson_t snapshot = BSON_INITIALIZER;
    assert(BSON_APPEND_INT32(&fields, "units", 9));
    MongoBsonStorage *storage = xl_bson_storage_new(5);
    assert(storage && xl_bson_storage_used(storage) == 5);
    assert(xl_bson_storage_required(storage, &fields) == fields.len);
    assert(!xl_bson_storage_append(storage, &fields));
    assert(!xl_bson_storage_append(storage, storage->document));
    assert(xl_bson_storage_reserve(storage, (int)fields.len));
    assert(xl_bson_storage_append(storage, &fields));
    assert(!memcmp(storage->bytes, bson_get_data(&fields), fields.len));
    assert(bson_get_data(storage->document) == storage->bytes);

    uint8_t *previous = storage->bytes;
    fail_next = 1;
    assert(!xl_bson_storage_reserve(storage, 1024) && !fail_next);
    assert(storage->bytes == previous && storage->capacity == fields.len);
    assert(bson_equal(storage->document, &fields));
    assert(xl_bson_storage_reserve(storage, 1024));
    assert(bson_get_data(storage->document) == storage->bytes);
    assert(bson_equal(storage->document, &fields));
    assert(!xl_bson_storage_copy(storage, &snapshot));
    assert(!xl_bson_storage_trim(NULL, 5) && !xl_bson_storage_trim(storage, 4));
    assert(xl_bson_storage_trim(storage, INT_MAX) && storage->capacity == 1024);
    for (int i = 0; i < 32; ++i) {
        previous = storage->bytes;
        fail_next = 1;
        assert(xl_bson_storage_trim(storage, 1024) && fail_next == 1);
        assert(!xl_bson_storage_trim(storage, 5) && !fail_next);
        assert(storage->bytes == previous && storage->capacity == 1024);
        assert(bson_equal(storage->document, &snapshot));
        assert(xl_bson_storage_trim(storage, 64) && storage->capacity == 64);
        assert(xl_bson_storage_trim(storage, 5) && storage->capacity == snapshot.len);
        assert(bson_get_data(storage->document) == storage->bytes);
        assert(!xl_bson_storage_append(storage, &fields));
        assert(bson_equal(storage->document, &snapshot));
        assert(xl_bson_storage_reserve(storage, 1024));
        assert(bson_equal(storage->document, &fields));
    }
    // The SDK allocator aborts on OOM. Exercise only valid sizes here,
    // independently of the fallible caller allocation path above.
    size_t size = 5;
    uint8_t *bytes = bson_array_alloc0(size, sizeof(*bytes));
    assert(bytes && !memcmp(bytes, (uint8_t[5]){0}, 5));
    bytes[0] = 5;
    bson_t *sdk = bson_new_from_buffer(&bytes, &size, bson_realloc_ctx, NULL);
    assert(sdk && bson_concat(sdk, &fields) && size >= fields.len);
    assert(bson_equal(sdk, &snapshot));
    bytes = bson_realloc(bytes, fields.len);
    size = fields.len;
    assert(bson_get_data(sdk) == bytes && bson_equal(sdk, &snapshot));
    bytes = bson_realloc_ctx(bytes, 1024, NULL);
    size = 1024;
    assert(bson_equal(sdk, storage->document));
    bson_destroy(sdk);
    bson_zero_free(bytes, size);

    xl_bson_storage_clear(storage);
    assert(xl_bson_storage_used(storage) == 5 && xl_bson_storage_capacity(storage) == 1024);
    assert(xl_bson_storage_trim(storage, 5) && storage->capacity == 5);
    assert(!xl_bson_storage_append(storage, &fields));
    assert(xl_bson_storage_reserve(storage, (int)fields.len));
    assert(xl_bson_storage_append(storage, &fields));
    xl_bson_storage_destroy(storage);
    assert(bson_equal(&fields, &snapshot));
    bson_destroy(&fields);
    bson_destroy(&snapshot);
    puts("MongoDB caller-owned BSON storage rollback ok");
}

#ifdef XL_MONGO_TEST_POOL_ONLY
int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--oidc")) {
        test_oidc_hooks();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--field-index")) {
        test_field_index();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--id-list")) {
        test_id_list();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--binary-numbers")) {
        test_binary_numbers();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--cursor-target")) {
        test_cursor_target();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--tls-clients")) {
        test_tls_clients();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--tls")) {
        test_tls_ownership();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--initiator")) {
        test_stream_initiator();
        puts("MongoDB initiator ownership and stream errors ok");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--reset")) {
        test_process_reset();
        puts("MongoDB client generations and SDK cursor errors ok");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--storage")) {
        assert(mongo_initialize());
        test_buffer_ownership();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--readers")) {
        assert(mongo_initialize());
        test_transferred_descriptors();
        puts("MongoDB owned descriptors and SDK file readers ok");
        return 0;
    }
    const char *uri = getenv("XLANG_MONGODB_URI");
    assert(uri && *uri && mongo_initialize());
    test_reader_handoff();
    test_pool_wait(uri);
    return 0;
}
#else
typedef struct {
    const uint8_t *bytes;
    size_t remaining;
} TestBsonFeed;

static int chunked_bson(void *data, void *target, int requested)
{
    TestBsonFeed *feed = data;
    size_t count = (size_t)requested;
    if (count > 97) count = 97;
    if (count > feed->remaining) count = feed->remaining;
    if (count) memcpy(target, feed->bytes, count);
    feed->remaining -= count;
    feed->bytes += count;
    return (int)count;
}

static int grid_test_output(void *user, const uint8_t *bytes, int size)
{
    assert(size == 4 && memcmp(bytes, "a\0bc", 4) == 0);
    return *(const int *)user;
}

static int grid_test_excess(void *user, void *target, int limit)
{
    (void)user;
    (void)target;
    return limit + 1;
}

static void test_wire_transfer(void)
{
    void *data = (void *)1;
    unsigned int size = 42;
    assert(!xl_bson_take_wire(NULL, &data, &size) && !data && !size);
    for (int i = 0; i < 2; ++i) {
        bson_t *doc = bson_new();
        assert(doc && BSON_APPEND_INT32(doc, "qty", 7));
        uint8_t large[4096] = {0};
        if (i) assert(BSON_APPEND_BINARY(doc, "raw", BSON_SUBTYPE_BINARY, large, sizeof large));
        bson_t *copy = bson_copy(doc);
        const uintptr_t saved = (uintptr_t)bson_get_data(doc);
        assert(xl_bson_take_wire(doc, &data, &size));
        assert(size == copy->len && !memcmp(data, bson_get_data(copy), size));
        if (i) assert((uintptr_t)data == saved);
        else assert((uintptr_t)data != saved);
        xl_mongo_free(data);
        for (unsigned mode = 0; mode <= BSON_JSON_MODE_RELAXED; ++mode) {
            for (int array = 0; array < 2; ++array) {
                bson_json_opts_t *opts = bson_json_opts_new((bson_json_mode_t)mode, BSON_MAX_LEN_UNLIMITED);
                assert(opts);
                bson_json_opts_set_outermost_array(opts, array != 0);
                char *expected = bson_as_json_with_opts(copy, NULL, opts);
                char *actual = xl_bson_json_options(copy, mode, BSON_MAX_LEN_UNLIMITED, array != 0);
                assert(expected && actual && !strcmp(actual, expected));
                bson_free(expected);
                xl_mongo_free(actual);
                bson_json_opts_destroy(opts);
            }
        }
        bson_destroy(copy);
    }
}

static void test_bson_vectors(void)
{
    fail_next = 1;
    assert(!xl_bson_vector_new());
    assert(!xl_bson_vector_data_length(XL_VECTOR_FLOAT32, INT64_MAX));
    assert(!xl_bson_vector_data_length(XL_VECTOR_PACKED_BIT, INT64_MAX));
    assert(xl_bson_vector_data_length(XL_VECTOR_INT8, UINT32_MAX - 2) == UINT32_MAX);
    assert(xl_bson_vector_data_length(XL_VECTOR_INT8, UINT32_MAX - 1) == 0);
    assert(xl_bson_vector_data_length(XL_VECTOR_PACKED_BIT, 8LL * (UINT32_MAX - 2)) == UINT32_MAX);
    for (int i = 0; i < 42; ++i) {
        MongoVector *v = xl_bson_vector_new();
        assert(v && xl_bson_vector_init(v, XL_VECTOR_PACKED_BIT, i));
        bool input[42], output[42];
        for (int k = 0; k < i; ++k) {
            input[k] = (k % 3) == 0;
            assert(xl_bson_vector_set_bit(v, k, input[k]));
        }
        xbytesview raw = xl_bson_vector_bytes(v);
        bson_vector_packed_bit_const_view_t view;
        assert(bson_vector_packed_bit_const_view_init(&view, raw.Data, (uint32_t)raw.Size));
        assert(bson_vector_packed_bit_const_view_length(view) == (size_t)i);
        assert(bson_vector_packed_bit_const_view_length_bytes(view) == (size_t)((i + 7) / 8));
        assert(bson_vector_packed_bit_const_view_padding(view) == (unsigned)((8 - i % 8) % 8));
        assert(bson_vector_packed_bit_const_view_unpack_bool(view, output, (size_t)i, 0));
        assert(!memcmp(input, output, (size_t)i * sizeof(bool)));
        uint8_t packed[6] = {0};
        assert(bson_vector_packed_bit_const_view_read_packed(view, packed, (size_t)((i + 7) / 8), 0));
        assert(!memcmp(raw.Data + BSON_VECTOR_HEADER_LEN, packed, (size_t)((i + 7) / 8)));
        xl_bson_vector_close(v);
    }
    MongoVector *v = xl_bson_vector_new();
    assert(v && xl_bson_vector_init(v, XL_VECTOR_FLOAT32, 3));
    assert(xl_bson_vector_set_float(v, 1, 2.25));
    xbytesview raw = xl_bson_vector_bytes(v);
    bson_vector_float32_const_view_t view;
    float values[3] = {0};
    assert(bson_vector_float32_const_view_init(&view, raw.Data, (uint32_t)raw.Size));
    assert(bson_vector_float32_const_view_length(view) == 3);
    assert(bson_vector_float32_const_view_read(view, values, 3, 0));
    assert(values[0] == 0 && values[1] == 2.25f && values[2] == 0);
    xl_bson_vector_close(v);
    puts("MongoDB vector boundaries and SDK comparison ok");
}

static void test_grid_callbacks(void)
{
    GridTransfer t = {0};
    t.stream.readv = grid_input;
    t.stream.writev = grid_output;
    char data[4] = {0};
    mongoc_iovec_t v = {.iov_base = data, .iov_len = sizeof(data)};
    assert(grid_input(&t.stream, &v, 1, 1, 0) == -1);
    assert(grid_output(&t.stream, &v, 1, 0) == -1);
    t.read = grid_test_excess;
    assert(mongoc_stream_read(&t.stream, data, sizeof(data), 1, 0) == -1);
    TestBsonFeed feed = {(const uint8_t *)"a\0bc", 4};
    t.read = chunked_bson;
    t.user = &feed;
    assert(grid_input(&t.stream, &v, 2, 1, 0) == -1 && feed.remaining == 4);
    assert(mongoc_stream_read(&t.stream, data, sizeof(data), 1, 0) == 4);
    assert(mongoc_stream_read(&t.stream, data, sizeof(data), 1, 0) == 0);
    int n = 4;
    t.user = &n;
    t.write = grid_test_output;
    assert(mongoc_stream_write(&t.stream, data, sizeof(data), 0) == 4);
    for (n = -1; n <= 5; ++n) {
        if (n != 4) assert(mongoc_stream_write(&t.stream, data, sizeof(data), 0) == -1);
    }
    puts("MongoDB GridFS adapter ok");
}

static void test_field_edits(void)
{
    bson_t doc = BSON_INITIALIZER;
    const uint8_t data[] = {0, 1, 2};
    assert(BSON_APPEND_BINARY(&doc, "bin", BSON_SUBTYPE_USER, data, sizeof(data)));
    bson_iter_t *it = xl_bson_fields(&doc);
    assert(it && bson_iter_next(it));
    bson_iter_t *fork = xl_bson_branch(it, false);
    assert(fork);
    xbytesview before = xl_bson_fields_wire(it);
    assert(before.Data != bson_get_data(&doc) && before.Data != xl_bson_fields_wire(fork).Data);
    assert(!xl_bson_overwrite_binary(it, BSON_SUBTYPE_USER, (xbytesview){NULL, 3}));
    assert(!xl_bson_overwrite_binary(it, BSON_SUBTYPE_USER, (xbytesview){data, SIZE_MAX}));
    assert(!xl_bson_overwrite_binary(it, BSON_SUBTYPE_BINARY, (xbytesview){data, 3}));
    assert(!xl_bson_overwrite_binary(it, BSON_SUBTYPE_USER, (xbytesview){data, 2}));
    assert(!memcmp(before.Data, bson_get_data(&doc), doc.len));
    const uint8_t replacement[] = {3, 0, 4};
    assert(xl_bson_overwrite_binary(it, BSON_SUBTYPE_USER, (xbytesview){replacement, 3}));
    assert(!bson_iter_next(it));
    xbytesview after = xl_bson_fields_wire(it);
    assert(after.Data == before.Data && after.Size == doc.len);
    assert(memcmp(after.Data, bson_get_data(&doc), doc.len));
    assert(!memcmp(xl_bson_fields_wire(fork).Data, bson_get_data(&doc), doc.len));
    xl_bson_fields_destroy(it);
    xl_bson_fields_destroy(fork);
    bson_destroy(&doc);
}

typedef struct {
    int calls;
    int action;
} VisitTest;

static int visit_quantity(void *data, void *cursor)
{
    VisitTest *state = data;
    const bson_iter_t *iter = cursor;
    ++state->calls;
    assert(!strcmp(bson_iter_key(iter), "qty") && bson_iter_int32(iter) == state->calls);
    return state->action;
}

static int write_nested_value(void *user, void *child)
{
    int decision = *(int *)user;
    assert(BSON_APPEND_INT32((bson_t *)child, "count", 7));
    return decision;
}

static int write_nested_array(void *user, void *child)
{
    assert(bson_array_builder_append_int32((bson_array_builder_t *)child, 4));
    return *(int *)user;
}

static int fill_binary(void *user, void *sink)
{
    int mode = *(int *)user;
    uint8_t bytes[] = {1, 0, 255};
    assert(xl_bson_binary_chunk(sink, (xbytesview){NULL, 0}));
    assert(xl_bson_binary_chunk(sink, (xbytesview){bytes, 1}));
    if (mode == 0) return 1;
    if (mode == 1) {
        assert(!xl_bson_binary_chunk(sink, (xbytesview){bytes, SIZE_MAX}));
        assert(!xl_bson_binary_chunk(sink, (xbytesview){bytes + 1, 2}));
        return 1;
    }
    if (mode == 2) {
        assert(!xl_bson_binary_chunk(sink, (xbytesview){NULL, 2}));
        return 1;
    }
    assert(xl_bson_binary_chunk(sink, (xbytesview){bytes + 1, 2}));
    if (mode == 3) assert(!xl_bson_binary_chunk(sink, (xbytesview){bytes, 1}));
    return mode == 4 ? -1 : 1;
}

static int file_closed, file_failed;

static ssize_t BSON_CALL test_file_short(mongoc_stream_t *stream, mongoc_iovec_t *iov,
                                         size_t count, int32_t timeout)
{
    (void)stream;
    (void)timeout;
    assert(count == 1 && iov[0].iov_len == 3);
    assert(!memcmp(iov[0].iov_base, "abc", 3));
    return 2;
}

static ssize_t BSON_CALL test_file_read(mongoc_stream_t *stream, mongoc_iovec_t *iov,
                                        size_t count, size_t min_bytes, int32_t timeout)
{
    (void)stream;
    (void)timeout;
    assert(count == 2 && min_bytes == 1);
    assert(iov[0].iov_len == 2 && iov[1].iov_len == 2);
    memcpy(iov[0].iov_base, "ab", 2);
    memcpy(iov[1].iov_base, "cd", 2);
    return 3;
}

static int BSON_CALL test_file_close(mongoc_stream_t *stream)
{
    (void)stream;
    ++file_closed;
    return -1;
}

static void BSON_CALL test_file_failed(mongoc_stream_t *stream)
{
    (void)stream;
    assert(file_closed == 1);
    ++file_failed;
}

static ssize_t BSON_CALL test_net_read(mongoc_stream_t *stream, mongoc_iovec_t *iov,
                                        size_t count, size_t minimum, int32_t timeout)
{
    (void)stream;
    assert(count == 2 && minimum == 3 && timeout == 10);
    assert(iov[0].iov_len == 2 && iov[1].iov_len == 2);
    memcpy(iov[0].iov_base, "AB", 2);
    memcpy(iov[1].iov_base, "C", 1);
    /* Simulate the SDK consuming part of a vector before another read. */
    iov[0].iov_base = (char *)iov[0].iov_base + 1;
    iov[0].iov_len--;
    return 3;
}

static void test_net_ownership(void)
{
    mongoc_stream_t stream = {0};
    stream.readv = test_net_read;
    MongoParts *batch = xl_mongo_parts_open(2, false);
    assert(batch && xl_mongo_parts_add(batch, 2, (xbytesview){0}));
    assert(xl_mongo_parts_add(batch, 2, (xbytesview){0}));
    const void *original = batch->vectors[0].iov_base;
    assert(xl_mongo_net_io(&stream, batch, 5, 10) == -1 && !batch->submitted);
    fail_next = 1;
    assert(xl_mongo_net_io(&stream, batch, 3, 10) == -2 && !fail_next && !batch->submitted);
    assert(xl_mongo_net_io(&stream, batch, 3, 10) == 3);
    assert(batch->vectors[0].iov_base == original);
    xbytesview first = xl_mongo_parts_view(batch, 0), last = xl_mongo_parts_view(batch, 1);
    assert(first.Size == 2 && !memcmp(first.Data, "AB", 2));
    assert(last.Size == 1 && *last.Data == 'C');
    assert(xl_mongo_net_io(&stream, batch, 3, 10) == -1);
    xl_mongo_parts_close(batch);
    assert(!xl_mongo_socket_move(NULL, 0));
    assert(xl_mongo_net_close(NULL));
    puts("MongoDB stream descriptor ownership ok");
}

static void test_socket_ownership(void)
{
    fail_next = 1;
    assert(!xl_mongo_socket_tcp(false) && !fail_next);
    fail_next = 1;
    assert(!xl_mongo_poll_open(2) && !fail_next);

    void *listener = xl_mongo_socket_tcp(false);
    void *client = xl_mongo_socket_tcp(false);
    assert(listener && client && !xl_mongo_socket_name(listener, true));
    assert(xl_mongo_socket_address(listener, "not-an-ip", 0, true, 0) == -2);
    assert(!xl_mongo_socket_address(listener, "127.0.0.1", 0, true, 0));
    int port = xl_mongo_socket_local(listener);
    assert(port > 0 && !strcmp(xl_mongo_socket_name(listener, false), "ipv4 127.0.0.1"));
    assert(xl_mongo_socket_listen(listener, 1));
    assert(!xl_mongo_socket_address(client, "127.0.0.1", port, false, 5000));
    fail_next = 1;
    assert(!xl_mongo_socket_accept(listener, 0) && !fail_next);
    void *accepted = xl_mongo_socket_accept(listener, 5000);
    assert(accepted && xl_mongo_socket_close(listener));
    assert(xl_mongo_socket_name(accepted, true) && xl_mongo_socket_name(accepted, true));

    void *poll_set = xl_mongo_poll_open(1);
    assert(poll_set && xl_mongo_poll_wait(poll_set, 0) == -1);
    assert(!xl_mongo_poll_add(poll_set, accepted, 4));
    assert(xl_mongo_poll_add(poll_set, accepted, 1));
    assert(!xl_mongo_poll_add(poll_set, client, 2));
    assert(xl_mongo_poll_events(poll_set, 0) == -1);
    assert(!xl_mongo_poll_wait(poll_set, 0) && !xl_mongo_poll_events(poll_set, 0));
    assert(xl_mongo_poll_wait(poll_set, 0) == -1);
    assert(xl_mongo_poll_events(poll_set, 1) == -1);
    xl_mongo_poll_close(poll_set);

    void *in = xl_mongo_parts_open(1, false);
    assert(in && xl_mongo_socket_recv(accepted, in, 0, 0) == -1);
    assert(xl_mongo_parts_add(in, 0, (xbytesview){0}));
    assert(xl_mongo_socket_recv(accepted, in, 0, 0) == -1);
    assert(xl_mongo_socket_sendv(accepted, in, 0) == -1);
    xl_mongo_parts_close(in);
    assert(xl_mongo_socket_send(client, (xbytesview){NULL, 3}, 0) == -1);
    assert(!xl_mongo_socket_option(client, SOL_SOCKET, SO_KEEPALIVE, (xbytesview){NULL, 3}));
    assert(xl_mongo_socket_close(client) && xl_mongo_socket_close(accepted));
    assert(xl_mongo_socket_close(NULL));
    puts("MongoDB socket ownership ok");
}

static void test_file_vectors(void)
{
    mongoc_stream_t file = {0};
    file.writev = test_file_short;
    file.readv = test_file_read;
    file.close = test_file_close;
    file.flush = test_file_close;
    file.failed = test_file_failed;
    assert(!xl_mongo_file_open(NULL, false) && !xl_mongo_file_open("", true));
    assert(!xl_mongo_parts_open(0, false) && !xl_mongo_parts_open(1025, true));
    fail_next = 1;
    assert(!xl_mongo_parts_open(2, false) && !fail_next);
    void *out = xl_mongo_parts_open(2, true);
    xbytesview empty = {0};
    uint8_t source[] = {'a', 'b', 'c'};
    assert(out && !xl_mongo_parts_add(out, 3, (xbytesview){NULL, 3}));
    assert(!xl_mongo_parts_add(out, 3, (xbytesview){source, 2}));
    assert(xl_mongo_parts_add(out, 3, (xbytesview){source, 3}));
    source[2] = 'Z';
    assert(xl_mongo_parts_transfer(&file, out) == -1);
    assert(xl_mongo_parts_add(out, 0, empty));
    assert(!xl_mongo_parts_add(out, 0, empty));
    assert(xl_mongo_parts_transfer(&file, out) == -1);
    assert(!xl_mongo_parts_view(out, 0).Size);
    xl_mongo_parts_close(out);
    void *in = xl_mongo_parts_open(2, false);
    assert(in && !xl_mongo_parts_add(in, -1, empty));
    assert(!xl_mongo_parts_add(in, 1, (xbytesview){source, 1}));
    assert(xl_mongo_parts_add(in, 2, empty));
    assert(!xl_mongo_parts_add(in, 1 << 26, empty));
    fail_next = 1;
    assert(!xl_mongo_parts_add(in, 2, empty) && !fail_next);
    assert(xl_mongo_parts_add(in, 2, empty));
    assert(!xl_mongo_parts_view(in, 0).Size);
    assert(xl_mongo_parts_transfer(&file, in) == 3);
    assert(xl_mongo_parts_transfer(&file, in) == -1);
    xbytesview a = xl_mongo_parts_view(in, 0), b = xl_mongo_parts_view(in, 1);
    assert(a.Size == 2 && !memcmp(a.Data, "ab", 2));
    assert(b.Size == 1 && !memcmp(b.Data, "c", 1));
    assert(!xl_mongo_parts_view(in, -1).Size && !xl_mongo_parts_view(in, 2).Size);
    xl_mongo_parts_close(in);
    assert(!xl_mongo_file_flush(&file));
    file_closed = file_failed = 0;
    assert(!xl_mongo_file_close(&file, false));
    assert(file_closed == 1 && file_failed == 1);
    assert(xl_mongo_file_close(NULL, true));
    puts("MongoDB file vector allocation and short transfer ok");
}

static void test_binary_writers(void)
{
    bson_t doc = BSON_INITIALIZER;
    bson_array_builder_t *list = bson_array_builder_new();
    int action = 5;
    assert(list && !xl_bson_binary_chunk(NULL, (xbytesview){NULL, 0}));
    assert(!xl_bson_write_binary(NULL, NULL, "", 0, 3, fill_binary, &action));
    assert(!xl_bson_write_binary(&doc, list, "b", 0, 3, fill_binary, &action));
    assert(!xl_bson_write_binary(&doc, NULL, NULL, 0, 3, fill_binary, &action));
    assert(!xl_bson_write_binary(&doc, NULL, "b", 0, 3, NULL, NULL));
    assert(!xl_bson_write_binary(&doc, NULL, "b", 256, 3, fill_binary, &action));
    assert(!xl_bson_write_binary(NULL, list, "", 0, UINT32_MAX, fill_binary, &action));
    for (action = 0; action <= 5; ++action) {
        assert(xl_bson_write_binary(&doc, NULL, "b", 2, 3, fill_binary, &action) == (action == 5));
        assert(xl_bson_write_binary(NULL, list, "", 2, 3, fill_binary, &action) == (action == 5));
        assert(bson_count_keys(&doc) == (action == 5 ? 1u : 0u));
    }
    bson_t *items = xl_bson_array_take(list);
    bson_array_builder_destroy(list);
    assert(items && bson_count_keys(items) == 1);
    for (int i = 0; i < 2; ++i) {
        bson_iter_t it;
        assert(bson_iter_init_find(&it, i ? items : &doc, i ? "0" : "b"));
        bson_subtype_t type;
        uint32_t size;
        const uint8_t *data;
        bson_iter_binary(&it, &type, &size, &data);
        assert(type == BSON_SUBTYPE_BINARY_DEPRECATED && size == 3 && !memcmp(data, "\x01\0\xff", 3));
    }
    bson_destroy(items);
    bson_destroy(&doc);
    puts("MongoDB binary reservation and cancellation ok");
}

static void test_nested_writers(void)
{
    bson_t destination = BSON_INITIALIZER;
    bson_array_builder_t *list = bson_array_builder_new();
    int decision = 1;
    assert(!xl_bson_write_child(NULL, NULL, "x", false, write_nested_value, &decision));
    assert(!xl_bson_write_child(&destination, list, "x", false, write_nested_value, &decision));
    assert(!xl_bson_write_child(&destination, NULL, NULL, false, write_nested_value, &decision));
    assert(!xl_bson_write_child(&destination, NULL, "x", false, NULL, NULL));

    for (decision = -1; decision <= 1; ++decision) {
        bool commit = decision == 1;
        assert(xl_bson_write_child(&destination, NULL, "d", false, write_nested_value, &decision) == commit);
        assert(xl_bson_write_child(&destination, NULL, "a", true, write_nested_array, &decision) == commit);
        assert(xl_bson_write_child(NULL, list, "", false, write_nested_value, &decision) == commit);
        assert(xl_bson_write_child(NULL, list, "", true, write_nested_array, &decision) == commit);
        assert(bson_count_keys(&destination) == (commit ? 2 : 0));
    }
    bson_t *items = xl_bson_array_take(list);
    bson_array_builder_destroy(list);
    assert(items && bson_count_keys(items) == 2);
    bson_iter_t outer, inner;
    assert(bson_iter_init_find(&outer, items, "0") && BSON_ITER_HOLDS_DOCUMENT(&outer));
    assert(bson_iter_recurse(&outer, &inner) && bson_iter_next(&inner) && bson_iter_int32(&inner) == 7);
    assert(bson_iter_next(&outer) && !strcmp(bson_iter_key(&outer), "1") && BSON_ITER_HOLDS_ARRAY(&outer));
    assert(bson_iter_recurse(&outer, &inner) && bson_iter_next(&inner) && bson_iter_int32(&inner) == 4);
    bson_destroy(items);
    bson_destroy(&destination);
    puts("MongoDB nested writer publication and cancellation ok");
}

static void test_typed_arrays(void)
{
    bson_array_builder_t *builder = bson_array_builder_new();
    bson_t invalid = BSON_INITIALIZER;
    assert(BSON_APPEND_INT32(&invalid, "0", 1));
    assert(BSON_APPEND_INT32(&invalid, "2", 2));
    assert(!xl_bson_push_array(builder, &invalid));
    bson_destroy(&invalid);
    char text[] = {'a', 0, 'b'};
    assert(!xl_bson_push_utf8(builder, "\xff", 1));
    assert(!xl_bson_push_decimal(builder, "not-a-decimal"));
    assert(xl_bson_push_utf8(builder, text, sizeof(text)));
    text[0] = 'z';
    bson_t *first = xl_bson_array_take(builder);
    assert(first && bson_count_keys(first) == 1);
    assert(xl_bson_push_array(builder, first));
    bson_destroy(first);
    bson_t *second = xl_bson_array_take(builder);
    bson_array_builder_destroy(builder);
    bson_iter_t outer, inner;
    assert(second && bson_iter_init_find(&outer, second, "0") && BSON_ITER_HOLDS_ARRAY(&outer));
    assert(bson_iter_recurse(&outer, &inner) && bson_iter_next(&inner));
    uint32_t length = 0;
    const char *saved = bson_iter_utf8(&inner, &length);
    assert(!strcmp(bson_iter_key(&inner), "0") && length == 3 && !memcmp(saved, "a\0b", 3));
    assert(!bson_iter_next(&inner) && !bson_iter_next(&outer));
    bson_destroy(second);
}

static void test_field_visits(void)
{
    VisitTest state = {0, 0};
    bson_t doc = BSON_INITIALIZER;
    assert(xl_bson_visit(NULL, visit_quantity, &state) < 0);
    assert(xl_bson_visit(&doc, NULL, &state) < 0);
    assert(xl_bson_visit(&doc, visit_quantity, &state) == 0 && !state.calls);
    assert(BSON_APPEND_INT32(&doc, "qty", 1));
    assert(BSON_APPEND_INT32(&doc, "qty", 2));
    for (int i = -1; i <= 1; ++i) {
        state.calls = 0;
        state.action = i;
        assert(xl_bson_visit(&doc, visit_quantity, &state) == i);
        assert(state.calls == (i ? 1 : 2));
    }
    bson_destroy(&doc);

    const uint8_t bad_text[] = {14,0,0,0, BSON_TYPE_UTF8,'x',0, 2,0,0,0, 0xff,0,0};
    const uint8_t bad_type[] = {8,0,0,0, 0x42,'x',0,0};
    state.calls = 0;
    assert(bson_init_static(&doc, bad_text, sizeof(bad_text)));
    assert(xl_bson_visit(&doc, visit_quantity, &state) == -1 && !state.calls);
    bson_destroy(&doc);
    assert(bson_init_static(&doc, bad_type, sizeof(bad_type)));
    assert(xl_bson_visit(&doc, visit_quantity, &state) == -1 && !state.calls);
    bson_destroy(&doc);
    puts("MongoDB visitor stop, corrupt type and invalid UTF-8 ok");
}

static void test_object_ids(void)
{
    const char *hex = "6553f10000112233445566ff";
    bson_oid_t expected;
    bson_oid_init_from_string_unsafe(&expected, hex);
    assert(!xl_bson_context_new(16));
    assert(!xl_bson_id_valid((xbytesview){NULL, 24}));
    assert(!xl_bson_id_from_bytes((xbytesview){NULL, 12}));
    void *context = xl_bson_context_new(BSON_CONTEXT_DISABLE_PID_CACHE);
    assert(context);
    void *first = xl_bson_id_generate(context);
    xl_bson_context_close(context);
    void *next = xl_bson_id_generate(NULL);
    assert(first && next && !xl_bson_id_equal(first, next));
    xl_bson_id_close(first);
    xl_bson_id_close(next);
    void *value = xl_bson_id_parse(hex);
    assert(value && xl_bson_id_hash(value) == bson_oid_hash_unsafe(&expected));
    assert(xl_bson_id_time(value) == (int64_t)bson_oid_get_time_t_unsafe(&expected));
    xbytesview data = xl_bson_id_bytes(value);
    assert(data.Size == 12 && !memcmp(data.Data, expected.bytes, data.Size));
    fail_next = 1;
    assert(!xl_bson_id_copy(value) && !fail_next);
    void *saved = xl_bson_id_copy(value);
    assert(saved && xl_bson_id_equal(value, saved));
    xl_bson_id_close(value);
    bson_t doc;
    bson_init(&doc);
    assert(xl_bson_id_append(&doc, "_id", saved));
    bson_iter_t iter;
    assert(bson_iter_init_find(&iter, &doc, "_id"));
    fail_next = 1;
    assert(!xl_bson_id_read(&iter) && !fail_next);
    void *detached = xl_bson_id_read(&iter);
    bson_destroy(&doc);
    assert(detached && xl_bson_id_compare(saved, detached) == 0);
    xl_bson_id_close(saved);
    assert(!strcmp(xl_bson_id_hex(detached), hex));
    xl_bson_id_close(detached);
    puts("MongoDB ObjectId retention and allocation rollback ok");
}

static void test_validation_and_json(void)
{
    bson_t doc;
    bson_init(&doc);
    assert(BSON_APPEND_INT32(&doc, "qty", 12));
    assert(BSON_APPEND_UTF8(&doc, "site.code", "West"));
    bson_error_t error;
    size_t position;
    assert(!bson_validate_with_error_and_offset(&doc, BSON_VALIDATE_DOT_KEYS, &position, &error));
    unsigned int domain, code, offset;
    void *detail = NULL;
    xbytesview wire = {bson_get_data(&doc), doc.len};
    assert(xl_bson_validate_bytes(wire, BSON_VALIDATE_DOT_KEYS, &domain, &code, &offset, &detail) == 1);
    assert(domain == error.domain && code == error.code && offset == position);
    for (int mode = BSON_JSON_MODE_LEGACY; mode <= BSON_JSON_MODE_RELAXED; ++mode) {
        for (int limit = -1; limit < 20; ++limit) {
            bson_json_opts_t *opts = bson_json_opts_new((bson_json_mode_t)mode, limit);
            for (int array = 0; array <= 1; ++array) {
                bson_json_opts_set_outermost_array(opts, array);
                char *direct = bson_as_json_with_opts(&doc, NULL, opts);
                char *copy = xl_bson_json_options(&doc, mode, limit, array);
                assert(copy && direct && !strcmp(copy, direct));
                bson_free(copy);
                bson_free(direct);
            }
            bson_json_opts_destroy(opts);
        }
    }
    assert(!xl_bson_json_options(&doc, 3, -1, false));
    assert(!xl_bson_json_options(&doc, 0, -2, false));
    bson_destroy(&doc);
    assert(detail && !strcmp(detail, error.message));
    bson_free(detail);
    assert(xl_bson_validate_bytes((xbytesview){0}, 0, &domain, &code, &offset, &detail) == -1);
    assert(!detail && !domain && !code && !offset);
    puts("MongoDB validation and JSON modes ok");
}

static void test_field_ranges(void)
{
    bson_t *doc = bson_new();
    assert(bson_append_utf8(doc, "A", 1, "a\0b", 3));
    assert(bson_append_utf8(doc, "b", 1, "", 0));
    assert(bson_append_int32(doc, "", 0, 27));
    bson_iter_t *cursor = xl_bson_fields(doc);
    bson_destroy(doc);
    assert(cursor && xl_bson_fields_first_case(cursor, "a"));
    void *data = NULL;
    unsigned int n = 0;
    xl_bson_dup_utf8(cursor, &data, &n);
    assert(data && n == 3);
    const unsigned char frame[] = {0xff, 'b', 0, 'b'};
    xbytesview input = {frame, sizeof frame};
    assert(xl_bson_find_span(cursor, input, 1, INT64_MAX) < 0);
    assert(xl_bson_find_span(cursor, input, INT64_MIN, 1) < 0);
    assert(xl_bson_find_span(cursor, input, 1, 2) < 0);
    assert(xl_bson_find_span(cursor, (xbytesview){NULL, 4}, 0, 4) < 0);
    assert(!strcmp(bson_iter_key(cursor), "A"));
    assert(xl_bson_find_span(cursor, input, 1, 1) == 1);
    void *empty = NULL;
    xl_bson_dup_utf8(cursor, &empty, &n);
    assert(empty && !n);
    assert(xl_bson_find_span(cursor, (xbytesview){0}, 0, -1) == 1);
    void *invalid = data;
    n = 7;
    xl_bson_dup_utf8(cursor, &invalid, &n);
    assert(!invalid && !n);
    xl_bson_fields_destroy(cursor);
    assert(!memcmp(data, "a\0b\0", 4) && !*(char *)empty);
    xl_mongo_free(data);
    xl_mongo_free(empty);
}

static void test_field_branches(void)
{
    const char input[] = "{\"jobs\":[{}, {\"id\":213,\"tag\":\"red\"}]}";
    bson_t *doc = bson_new_from_json((const uint8_t *)input, -1, NULL);
    assert(doc);
    bson_iter_t *cursor = xl_bson_fields(doc);
    assert(cursor && xl_bson_descend(cursor, "jobs.1"));
    bson_iter_t *row = xl_bson_branch(cursor, true);
    assert(row && bson_iter_next(row));
    bson_iter_t *copy = xl_bson_branch(row, false);
    assert(copy && bson_iter_offset(copy) == 4);
    assert(row->raw != copy->raw && bson_iter_key_len(copy) == 2);
    bson_destroy(doc);
    xl_bson_fields_destroy(cursor);
    assert(bson_iter_find_case(row, "TAG"));
    bson_iter_t *end = xl_bson_branch(row, false);
    assert(end && bson_iter_offset(end) > 4 && !xl_bson_branch(row, true));
    xl_bson_fields_destroy(row);
    assert(bson_iter_int32(copy) == 213);
    assert(bson_iter_find(copy, "tag") && !strcmp(bson_iter_utf8(copy, NULL), "red"));
    xl_bson_fields_destroy(copy);
    assert(!strcmp(bson_iter_utf8(end, NULL), "red"));
    assert(!bson_iter_next(end));
    xl_bson_fields_destroy(end);
}

static void test_json_streams(void)
{
    char text[] = "{\"item\":1}\n{\"item\":2}";
    size_t size = sizeof(text) - 1;
    fail_next = 1;
    assert(!xl_json_reader_open(text, size, false, 32));
    assert(!xl_json_reader_open(text, size, true, 1));
    assert(!xl_json_reader_open(text, size, false, 0));
    MongoJsonInput *reader = xl_json_reader_open("", 0, true, 3);
    TestBsonFeed feed = {(const uint8_t *)text, size};
    bson_t first = BSON_INITIALIZER, second = BSON_INITIALIZER;
    assert(reader && !xl_json_reader_reset(reader));
    assert(xl_json_reader_next(reader, &first, chunked_bson, &feed) == 1);
    assert(!reader->user && !reader->read && feed.remaining > 0);
    assert(xl_json_reader_next(reader, &second, chunked_bson, &feed) == 1);
    assert(!reader->user && !reader->read && reader->eof && !feed.remaining);
    xl_json_reader_close(reader);
    reader = xl_json_reader_open(text, size, false, 32);
    memset(text, 0, sizeof(text));
    bson_t copy = BSON_INITIALIZER;
    assert(reader && xl_json_reader_next(reader, &copy, NULL, NULL) == 1);
    assert(bson_equal(&first, &copy) && !bson_equal(&first, &second));
    assert(xl_json_reader_reset(reader));
    bson_reinit(&copy);
    assert(xl_json_reader_next(reader, &copy, NULL, NULL) == 1 && bson_equal(&first, &copy));
    bson_reinit(&copy);
    assert(xl_json_reader_next(reader, &copy, NULL, NULL) == 1);
    xl_json_reader_close(reader);
    assert(bson_equal(&second, &copy));
    bson_destroy(&copy);
    bson_destroy(&second);
    bson_destroy(&first);
    puts("MongoDB JSON adapter ok");
}

static void test_input_descriptors(void)
{
    const char text[] = "{\"units\":13}\r\n{\"units\":26}";
    bson_t row = BSON_INITIALIZER, out = BSON_INITIALIZER;
    assert(BSON_APPEND_INT32(&row, "units", 13));
    FILE *file = tmpfile();
    assert(file && fputc('X', file) == 'X');
    for (int i = 0; i < 2; i++)
        assert(fwrite(bson_get_data(&row), 1, row.len, file) == row.len);
    assert(fwrite("\x55\x00\x00\x00", 1, 4, file) == 4);
    assert(!fseek(file, 1, SEEK_SET));
#ifdef _WIN32
    int fd = _fileno(file);
#else
    int fd = fileno(file);
    int pair[2];
    assert(pipe(pair) == 0);
    assert(fcntl(pair[0], F_SETFL, O_NONBLOCK) == 0);
    for (int i = 0; i < 2; i++) {
        assert(!xl_json_reader_fd(pair[i]) && !xl_bson_reader_fd(pair[i], 4096));
        assert(close(pair[i]) == 0);
    }
#endif
    assert(fd >= 0);
    fail_next = 1;
    assert(!xl_json_reader_fd(fd));
    fail_next = 1;
    assert(!xl_bson_reader_fd(fd, 4096));
    assert(!xl_json_reader_fd(-1) && !xl_bson_reader_fd(-1, 4096));
    assert(!xl_bson_reader_fd(fd, 4));
    MongoBsonInput *first = xl_bson_reader_fd(fd, row.len);
    assert(first && !xl_bson_reader_reset(first));
    assert(xl_bson_reader_next(first, &out, NULL, NULL) == 1);
    assert(xl_bson_reader_tell(first) == row.len);
    int copy = first->fd;
    assert(copy >= 0 && copy != fd);
    xl_bson_reader_close(first);
    assert(bson_equal(&row, &out));
#ifndef _WIN32
    assert(fcntl(copy, F_GETFD) < 0 && errno == EBADF);
#endif
    /* The next descriptor must still see the second record, even on a pipe. */
    bson_reinit(&out);
    MongoBsonInput *second = xl_bson_reader_fd(fd, row.len);
    assert(second && xl_bson_reader_next(second, &out, NULL, NULL) == 1);
    assert(bson_equal(&row, &out));
    bson_reinit(&out);
    assert(xl_bson_reader_next(second, &out, NULL, NULL) == -2);
    assert(xl_bson_reader_tell(second) == row.len);
    xl_bson_reader_close(second);
#ifndef _WIN32
    assert(lseek(fd, 1, SEEK_SET) == 1);
    bson_reader_t *sdk = bson_reader_new_from_fd(fd, false);
    bool eof = false;
    for (int i = 0; i < 2; i++) {
        const bson_t *doc = bson_reader_read(sdk, &eof);
        assert(doc && !eof && bson_equal(&row, doc));
    }
    bson_reader_destroy(sdk);
    assert(fcntl(fd, F_GETFD) >= 0);
#endif
    assert(!fclose(file));
    file = tmpfile();
    assert(file && fputc('X', file) == 'X' && fwrite(text, 1, sizeof(text)-1, file) == sizeof(text)-1);
    assert(!fseek(file, 1, SEEK_SET));
#ifdef _WIN32
    fd = _fileno(file);
#else
    fd = fileno(file);
#endif
    MongoJsonInput *json = xl_json_reader_fd(fd);
    assert(json && !xl_json_reader_reset(json));
    assert(!fclose(file)); /* Only the duplicate remains. */
    assert(xl_json_reader_next(json, &out, NULL, NULL) == 1 && bson_equal(&row, &out));
    bson_reinit(&out);
    bson_reinit(&row);
    assert(BSON_APPEND_INT32(&row, "units", 26));
    assert(xl_json_reader_next(json, &out, NULL, NULL) == 1);
    assert(bson_equal(&row, &out));
    bson_reinit(&out);
    assert(xl_json_reader_next(json, &out, NULL, NULL) == 0);
    xl_json_reader_close(json);
    bson_destroy(&out);
    bson_destroy(&row);
    puts("MongoDB borrowed input descriptors ok");
}

static void test_binary_streams(void)
{
    xbytesview empty = {0};
    fail_next = 1;
    assert(!xl_bson_reader_open(empty, 0, 4096));
    fail_next = 1;
    assert(!xl_bson_writer_open(4096, empty));
    bson_t doc = BSON_INITIALIZER;
    uint8_t bytes[3300] = {1, 0, 2};
    assert(BSON_APPEND_BINARY(&doc, "payload", BSON_SUBTYPE_BINARY, bytes, sizeof(bytes)));
    void *writer = xl_bson_writer_open((int)doc.len + 5, empty);
    assert(writer && xl_bson_writer_append(writer, &doc));
    assert(!xl_bson_writer_append(writer, &doc));
    bson_t dst = BSON_INITIALIZER;
    assert(xl_bson_writer_append(writer, &dst));
    assert(!xl_bson_writer_append(writer, &dst));
    xbytesview batch = xl_bson_writer_view(writer);
    assert(batch.Size == doc.len + 5);
    void *source = xl_bson_reader_open(empty, 1, 4096);
    TestBsonFeed feed = {batch.Data, batch.Size};
    assert(xl_bson_reader_next(source, &dst, chunked_bson, &feed) == 1);
    assert(bson_equal(&doc, &dst) && xl_bson_reader_tell(source) == doc.len);
    bson_reinit(&dst);
    assert(xl_bson_reader_next(source, &dst, chunked_bson, &feed) == 1);
    assert(xl_bson_reader_next(source, &dst, chunked_bson, &feed) == 0);
    assert(!feed.remaining && !xl_bson_reader_reset(source));
    xl_bson_reader_close(source);

    fail_next = 1;
    assert(!xl_bson_reader_file("missing.bson", 4096, 0) && fail_next == 0);
    assert(!xl_bson_reader_file(NULL, 4096, 0));
    assert(!xl_bson_reader_file("", 4096, 0));
    assert(!xl_bson_reader_file("missing.bson", 4096, -1));
    MongoBsonInput *disk = xl_bson_reader_open(empty, 1, 4096);
    assert(disk);
    disk->file = tmpfile();
    assert(!xl_bson_reader_switch(disk));
    assert(disk->file && fwrite(batch.Data, 1, batch.Size, disk->file) == batch.Size);
    assert(!mongo_stream_position(disk->file, (int64_t)batch.Size + 1));
    assert(mongo_stream_position(disk->file, 0));
    assert(xl_bson_reader_next(disk, &dst, NULL, NULL) == 1);
    assert(bson_equal(&doc, &dst) && xl_bson_reader_tell(disk) == doc.len);
    assert(!xl_bson_reader_reset(disk));
    bson_reinit(&dst);
    assert(xl_bson_reader_next(disk, &dst, NULL, NULL) == 1);
    assert(xl_bson_reader_next(disk, &dst, NULL, NULL) == 0);
    assert(xl_bson_reader_tell(disk) == (int64_t)batch.Size && bson_empty(&dst));
    xl_bson_reader_close(disk);
    puts("MongoDB bounded BSON file adapter ok");
    source = xl_bson_reader_open(batch, 0, 4096);
    assert(xl_bson_writer_reset(writer));
    xl_bson_writer_close(writer);
    assert(xl_bson_reader_next(source, &dst, NULL, NULL) == 1);
    xl_bson_reader_close(source);
    assert(bson_equal(&doc, &dst));
    bson_destroy(&doc);
    bson_destroy(&dst);
}

typedef struct {
    Monitor *monitor;
    pthread_barrier_t gate;
} TestEvent;

// Pause between the callback's early check and submission. The application
// closes its end while the driver still owns the callback context.
static void *test_late_event(void *arg)
{
    TestEvent *test = arg;
    assert(monitor_listening(test->monitor));
    bson_t doc = BSON_INITIALIZER;
    assert(BSON_APPEND_UTF8(&doc, "kind", "late"));
    pthread_barrier_wait(&test->gate);
    pthread_barrier_wait(&test->gate);
    monitor_send(test->monitor, &doc, true);
    assert(!monitor_listening(test->monitor));
    mongo_monitor_detach(test->monitor);
    return NULL;
}

// Hold the queue lock until a driver callback has selected its reader.
// A concurrent close must wait for that callback before freeing the queue.
#ifdef _WIN32
#define CLASSIC_THREAD DWORD WINAPI
typedef HANDLE ClassicThread;
typedef LPTHREAD_START_ROUTINE ClassicTask;
static ClassicThread classic_start(ClassicTask fn, void *arg)
{
    HANDLE thread = CreateThread(NULL, 0, fn, arg, 0, NULL);
    assert(thread);
    return thread;
}
static void classic_join(ClassicThread thread)
{
    assert(WaitForSingleObject(thread, 30000) == WAIT_OBJECT_0);
    assert(CloseHandle(thread));
}
static bool classic_busy(void)
{
    if (!TryAcquireSRWLockExclusive(&classic_gate)) return true;
    classic_unlock();
    Sleep(1);
    return false;
}
#else
#define CLASSIC_THREAD void *
typedef pthread_t ClassicThread;
static ClassicThread classic_start(void *(*fn)(void *), void *arg)
{
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, fn, arg));
    return thread;
}
static void classic_join(ClassicThread thread) { assert(!pthread_join(thread, NULL)); }
static bool classic_busy(void)
{
    if (pthread_mutex_trylock(&classic_gate) != 0) return true;
    classic_unlock();
    usleep(1000);
    return false;
}
#endif

static CLASSIC_THREAD classic_write_worker(void *unused)
{
    (void)unused;
    mongoc_log(MONGOC_LOG_LEVEL_WARNING, "pack", "A17");
    return 0;
}

static CLASSIC_THREAD classic_close_worker(void *arg)
{
    xl_mongo_monitor_close(arg);
    return 0;
}

static void test_classic_close(void)
{
    Monitor *reader = xl_mongo_classic_logs(8, 512);
    assert(reader);
    monitor_lock(reader);
    ClassicThread writer = classic_start(classic_write_worker, NULL);
    int tries = 0;
    while (!classic_busy()) assert(++tries < 30000);
    ClassicThread closer = classic_start(classic_close_worker, reader);
    monitor_unlock(reader);
    classic_join(writer);
    classic_join(closer);
    assert(!classic_reader);
}

#undef CLASSIC_THREAD

static void test_classic_logs(void)
{
    fail_next = 1;
    assert(!xl_mongo_classic_logs(4, 512));
    fail_next = 2;
    assert(!xl_mongo_classic_logs(4, 512));
    Monitor *first = xl_mongo_classic_logs(4, 512);
    assert(first && !xl_mongo_classic_logs(4, 512));
    const char invalid[] = {(char)0xff, 0};
    mongoc_log(MONGOC_LOG_LEVEL_INFO, "reader", "%s", invalid);
    mongoc_log(MONGOC_LOG_LEVEL_WARNING, invalid, "%d", 10);
    assert(xl_mongo_monitor_stat(first, 0) == 0 && xl_mongo_monitor_stat(first, 1) == 2);
    char label[] = "A17";
    mongoc_log(MONGOC_LOG_LEVEL_INFO, label, "%s %d", label, 45);
    label[0] = 'B';
    assert(xl_mongo_classic_stop(first));
    Monitor *second = xl_mongo_classic_logs(4, 512);
    assert(second && !xl_mongo_classic_stop(first));
    bson_t event = BSON_INITIALIZER;
    bson_iter_t item;
    assert(xl_mongo_monitor_next(first, &event) == 1);
    assert(bson_iter_init_find(&item, &event, "domain") && !strcmp(bson_iter_utf8(&item, NULL), "A17"));
    assert(bson_iter_init_find(&item, &event, "message") && !strcmp(bson_iter_utf8(&item, NULL), "A17 45"));
    bson_destroy(&event);
    xl_mongo_monitor_close(first);
    assert(!xl_mongo_classic_write(-1, "scale", "bad level"));
    assert(!xl_mongo_classic_write(0, NULL, "bad domain"));
    assert(!xl_mongo_classic_write(0, "scale", NULL));
    assert(xl_mongo_classic_write(0, "scale", "95%"));
    assert(xl_mongo_monitor_stat(second, 0) == 1);
    xl_mongo_monitor_close(second);
    assert(!classic_reader);
}

static void test_event_lifetime(void)
{
    fail_next = 1;
    assert(!monitor_create(4, 512, false));
    fail_next = 2;
    assert(!monitor_create(4, 512, false));
    TestEvent test = {.monitor = monitor_create(4, 512, false)};
    assert(test.monitor && !pthread_barrier_init(&test.gate, NULL, 2));
    pthread_t producer;
    assert(!pthread_create(&producer, NULL, test_late_event, &test));
    pthread_barrier_wait(&test.gate);
    xl_mongo_monitor_close(test.monitor);
    pthread_barrier_wait(&test.gate);
    assert(!pthread_join(producer, NULL));
    pthread_barrier_destroy(&test.gate);
}

static void test_modify_options(MongoConnection *client, const char *database)
{
    fail_next = 1;
    assert(!xl_mongo_modify_options());
    ModifyOptions *source = xl_mongo_modify_options();
    ModifyOptions *copy = xl_mongo_modify_options();
    bson_t empty = BSON_INITIALIZER;
    bson_t changes = BSON_INITIALIZER;
    assert(source && copy);
    assert(BSON_APPEND_DOCUMENT(&changes, "$set", &empty));
    assert(xl_mongo_modify_set(source, 0, &empty));
    assert(xl_mongo_modify_set(source, 1, &changes));
    bson_destroy(&changes);
    MongoConnection *session = xl_mongo_session(client);
    assert(session && session->session);
    MongoConnection *db = xl_mongo_database(session, database);
    assert(db);
    MongoConnection *target = xl_mongo_collection(db, "items", false, "{}");
    assert(target && target->session == session->session);
    fail_next = 1;
    assert(!xl_mongo_modify_with_opts(target, &empty, source));
    assert(!fail_next && target->error.code && !target->failure);
    assert(modify_session(target, source, copy));
    assert(copy->present == 3 && source->present == 3);
    bson_t original, extra;
    assert(modify_read(source, 3, &original) && bson_empty(&original));
    assert(modify_read(copy, 3, &extra) && bson_has_field(&extra, "sessionId"));
    bson_destroy(&original);
    bson_destroy(&extra);
    xl_mongo_close(session);
    xl_mongo_close(db);
    xl_mongo_close(target);
    xl_mongo_modify_free(source);
    assert(xl_mongo_modify_get(copy, 1, &empty));
    assert(bson_has_field(&empty, "$set"));
    bson_destroy(&empty);
    xl_mongo_modify_free(copy);
}

static void test_session_defaults(void)
{
    void *options = xl_mongo_session_options(NULL, NULL);
    void *tx = xl_mongo_tx_options(NULL, NULL, NULL);
    MongoPolicy *p = xl_mongo_policy_new(NULL, NULL);
    assert(options && tx && p);
    assert(xl_mongo_session_causal(options) && !xl_mongo_session_snapshot(options));
    assert(mongoc_read_concern_set_level(p->read, "snapshot"));
    mongoc_write_concern_set_wmajority(p->write, 1400);
    xl_mongo_tx_set_policy(tx, p, 0);
    xl_mongo_tx_set_timeout(tx, INT64_C(4294967297));
    xl_mongo_session_set_defaults(options, tx);
    xl_mongo_tx_options_close(tx);
    xl_mongo_policy_destroy(p);
    void *settings = xl_mongo_session_options(options, NULL);
    xl_mongo_session_options_close(options);
    assert(settings);
    void *copied = xl_mongo_tx_options(NULL, settings, NULL);
    xl_mongo_session_options_close(settings);
    assert(copied && xl_mongo_tx_timeout(copied) == INT64_C(4294967297));
    fail_next = 1;
    assert(!xl_mongo_tx_policy(copied) && !fail_next);
    MongoPolicy *retry = xl_mongo_tx_policy(copied);
    xl_mongo_tx_options_close(copied);
    assert(retry && !strcmp(mongoc_read_concern_get_level(retry->read), "snapshot"));
    assert(mongoc_write_concern_get_wmajority(retry->write));
    xl_mongo_policy_destroy(retry);
    puts("MongoDB session option ownership ok");
}

static void test_cursor_ownership(void)
{
    MongoConnection *c = xl_mongo_open("mongodb://127.0.0.1:27017");
    assert(c && xl_mongo_ready(c));
    MongoCursor *original = xl_mongo_query(c, "local", "inventory", "{}", "{}");
    assert(original && c->references == 2 && !xl_mongo_cursor_host(original));
    assert(!xl_mongo_cursor_set_limit(original, INT64_MIN));
    fail_next = 1;
    assert(!xl_mongo_cursor_clone(original) && !fail_next && c->references == 2);
    MongoCursor *copy = xl_mongo_cursor_clone(original);
    assert(copy && c->references == 3);
    xl_mongo_cursor_close(original);
    const char *json = "{\"ok\":1,\"cursor\":{\"id\":{\"$numberLong\":\"0\"},\"ns\":\"local.inventory\","
                       "\"firstBatch\":[{\"part\":\"A-12\",\"description\":\"Long document stored outside "
                       "of the inline BSON buffer to exercise transfer into the driver\"}]}}";
    bson_t *doc = xl_bson_parse(json, (int)strlen(json));
    assert(doc && doc->len > 128);
    fail_next = 1;
    assert(!xl_mongo_cursor_from_reply(c, doc, "{}") && !fail_next && c->references == 2);
    MongoCursor *page = xl_mongo_cursor_from_reply(c, doc, "{}");
    assert(page && c->references == 3);
    bson_destroy(doc);
    xl_mongo_close(c);
    xl_mongo_cursor_close(copy);
    assert(c->references == 1);
    void *row = xl_mongo_next(page);
    void *snapshot = xl_mongo_cursor_current(page);
    assert(row && snapshot && row != snapshot && !strcmp(row, snapshot));
    xl_mongo_free(row);
    xl_mongo_cursor_close(page);
    assert(strstr(snapshot, "A-12"));
    xl_mongo_free(snapshot);
    puts("MongoDB cursor ownership ok");
}

static void test_uri_ownership(void)
{
    unsigned int domain = 0, code = 0;
    void *invalid = NULL;
    xl_mongo_uri_parse("invalid", &invalid, &domain, &code);
    assert(!invalid && domain && code);
    void *settings = xl_mongo_uri_host("localhost", 27017);
    assert(settings && xl_mongo_uri_host("localhost", 0) == NULL);
    assert(xl_mongo_uri_set_appname(settings, "stock-check"));
    void *copy = xl_mongo_uri_copy(settings);
    xl_mongo_uri_destroy(settings);
    assert(copy && !strcmp(xl_mongo_uri_get_appname(copy), "stock-check"));
    fail_next = 1;
    assert(!xl_mongo_uri_policy(copy) && !fail_next);
    fail_next = 1;
    assert(!xl_mongo_uri_connect(copy, NULL) && !fail_next);
    fail_next = 1;
    assert(!xl_mongo_uri_pool(copy, NULL) && !fail_next);
    void *policy = xl_mongo_uri_policy(copy);
    assert(policy && xl_mongo_uri_apply_policy(copy, policy));
    MongoConnection *client = xl_mongo_uri_connect(copy, NULL);
    MongoPool *pool = xl_mongo_uri_pool(copy, NULL);
    xl_mongo_uri_destroy(copy);
    assert(xl_mongo_policy_valid(policy));
    assert(client && xl_mongo_ready(client) && pool && !xl_mongo_pool_error(pool));
    xl_mongo_policy_destroy(policy);
    xl_mongo_pool_close(pool);
    xl_mongo_close(client);
    puts("MongoDB URI ownership ok");
}

static void test_driver_settings(void)
{
    const char *local = "mongodb://127.0.0.1:27017";
    assert(!xl_mongo_driver_setup(NULL, NULL, "", 0));
    for (int pooled = 0; pooled < 2; ++pooled) {
        MongoConnection *c = pooled ? NULL : xl_mongo_open(local);
        MongoPool *pool = pooled ? xl_mongo_pool_open(local) : NULL;
        assert(pooled ? pool && !xl_mongo_pool_error(pool) : c && xl_mongo_ready(c));
        assert(!xl_mongo_driver_setup(c, pool, "", 3));
        assert(xl_mongo_driver_setup(c, pool, "inventory", 2));
        assert(!xl_mongo_driver_layer(c, pool, "", NULL, NULL));
        assert(xl_mongo_driver_layer(c, pool, "xlang", "1", "scanner"));
        assert(xl_mongo_driver_layer(c, pool, "xlang", "1", "scanner"));
        assert(xl_mongo_driver_layer(c, pool, "audit", NULL, NULL));
        if (pooled) {
            assert(pool->references == 1);
            pool->used = true;
        } else {
            assert(c->references == 1);
            MongoConnection *database = xl_mongo_database(c, "inventory");
            assert(database && !xl_mongo_driver_layer(database, NULL, "scope", NULL, NULL));
            assert(!xl_mongo_driver_setup(database, NULL, "", 1));
            xl_mongo_close(database);
            assert(c->references == 1);
        }
        if (pool) {
            assert(!xl_mongo_driver_setup(NULL, pool, "", 2));
            assert(!xl_mongo_driver_layer(NULL, pool, "late", NULL, NULL));
            xl_mongo_pool_close(pool);
        } else {
            xl_mongo_close(c);
        }
    }
    puts("MongoDB driver settings and owner guards ok");
}

static void test_server_api_ownership(void)
{
    const char *local = "mongodb://127.0.0.1:27017";
    assert(!xl_mongo_server_api_new("v1", NULL));
    void *api = xl_mongo_server_api_new("1", NULL);
    assert(api && !strcmp(xl_mongo_server_api_version(api), "1"));
    assert(xl_mongo_server_api_flag(api, true) == -1 && xl_mongo_server_api_flag(api, false) == -1);
    xl_mongo_server_api_set_flag(api, true, false);
    xl_mongo_server_api_set_flag(api, false, true);
    void *copy = xl_mongo_server_api_new("1", api);
    xl_mongo_server_api_close(api);
    assert(copy && xl_mongo_server_api_flag(copy, true) == 0 && xl_mongo_server_api_flag(copy, false) == 1);
    fail_next = 1;
    assert(!xl_mongo_open_api(local, copy) && !fail_next);
    fail_next = 1;
    assert(!xl_mongo_pool_open_api(local, copy) && !fail_next);
    MongoConnection *client = xl_mongo_open_api(local, copy);
    MongoPool *pool = xl_mongo_pool_open_api(local, copy);
    assert(client && xl_mongo_ready(client) && pool && !xl_mongo_pool_error(pool));
    bson_error_t error = {0};
    assert(!mongoc_client_set_server_api(client->client, copy, &error));
    assert(error.code == MONGOC_ERROR_CLIENT_API_ALREADY_SET);
    assert(!mongoc_client_pool_set_server_api(pool->pool, copy, &error));
    assert(error.code == MONGOC_ERROR_POOL_API_ALREADY_SET);
    void *options = xl_mongo_log_options();
    assert(options && xl_mongo_log_set_all(options, MONGOC_STRUCTURED_LOG_LEVEL_WARNING));
    Monitor *logs = xl_mongo_logs(client, NULL, options, 4, 512, 0);
    assert(logs && xl_mongo_monitor_stat(logs, 3));
    for (int n = 1; n <= 2; ++n) {
        fail_next = n;
        assert(!xl_mongo_logs(client, NULL, options, 4, 512, 0) && !fail_next);
        assert(client->logs == logs && xl_mongo_monitor_stat(logs, 3));
        fail_next = n;
        assert(!xl_mongo_logs(NULL, pool, options, 4, 512, 0) && !fail_next && !pool->logs);
    }
    Monitor *pool_logs = xl_mongo_logs(NULL, pool, options, 4, 512, 0);
    assert(pool_logs && !xl_mongo_logs(NULL, pool, options, 4, 512, 0));
    xl_mongo_log_destroy(options);
    assert(xl_mongo_disable_logs(client) && !xl_mongo_monitor_stat(logs, 3));
    xl_mongo_monitor_close(logs);
    xl_mongo_server_api_close(copy);
    xl_mongo_pool_close(pool);
    xl_mongo_close(client);
    assert(!xl_mongo_monitor_stat(pool_logs, 3));
    xl_mongo_monitor_close(pool_logs);
    puts("MongoDB server API ownership ok");
}

int mongo_test_ownership(void)
{
    test_tls_clients();
    test_tls_ownership();
    test_stream_initiator();
    puts("MongoDB initiator ownership and stream errors ok");
    test_process_reset();
    test_uri_ownership();
    test_driver_settings();
    test_server_api_ownership();
    test_oidc_hooks();
    test_field_index();
    test_id_list();
    test_binary_numbers();
    test_cursor_target();
    test_cursor_ownership();
    test_session_defaults();
    test_classic_close();
    test_classic_logs();
    test_event_lifetime();
    test_net_ownership();
    test_socket_ownership();
    test_file_vectors();
    test_binary_writers();
    test_nested_writers();
    test_typed_arrays();
    test_field_visits();
    test_object_ids();
    test_validation_and_json();
    test_field_ranges();
    test_field_branches();
    test_field_edits();
    test_json_streams();
    test_transferred_descriptors();
    puts("MongoDB archive ownership and preflight ok");
    test_input_descriptors();
    test_reader_handoff();
    test_binary_streams();
    test_grid_callbacks();
    test_buffer_ownership();
    test_wire_transfer();
    test_bson_vectors();
    const char *uri = getenv("XLANG_MONGODB_URI");
    const char *db = getenv("XLANG_MONGODB_TEST_DB");
    assert(uri && db && *db);
    fail_next = 1;
    assert(!xl_mongo_open(uri));
    fail_next = 1;
    assert(!xl_mongo_pool_open(uri));
    test_pool_wait(uri);
    MongoPool *pool = xl_mongo_pool_open(uri);
    assert(pool && !xl_mongo_pool_error(pool));
    fail_next = 2;
    assert(!xl_mongo_monitor(NULL, pool, 7, 256, 1048576, 1) && !pool->monitor);
    Monitor *events = xl_mongo_monitor(NULL, pool, 7, 256, 1048576, 1);
    assert(events && pool->monitor == events);
    xl_mongo_pool_max_size(pool, 1);
    fail_next = 1;
    assert(!xl_mongo_try_pop(pool) && pool->references == 1);

    for (int i = 0; i < 20; i++) {
        MongoConnection *c = xl_mongo_try_pop(pool);
        assert(xl_mongo_ready(c) && pool->references == 2);
        fail_next = 1;
        assert(!xl_mongo_policy_new(c, NULL));
        MongoPolicy *settings = xl_mongo_policy_new(c, NULL);
        assert(settings && !c->pool_defaults);
        xl_mongo_policy_set_majority(settings, 7280);
        fail_next = 1;
        assert(!xl_mongo_policy_apply(c, settings) && !c->pool_defaults);
        assert(xl_mongo_policy_apply(c, settings) && c->pool_defaults);
        xl_mongo_policy_destroy(settings);
        fail_next = 1;
        assert(!xl_mongo_servers(c));

        fail_next = 1;
        assert(!xl_mongo_database(c, "scope_test") && c->references == 1);
        // Reject unusable routes before a server can be selected.
        assert(!xl_mongo_client_command(c, -1, "admin", "{}", "{}", NULL, 0) && c->error.code);
        assert(!xl_mongo_client_command(c, 5, "admin", "{}", "{}", NULL, 0) && c->error.code);
        assert(!xl_mongo_client_command(c, 1, "admin", "{}", "{}", NULL, 1) && c->error.code);
        assert(!xl_mongo_client_command(c, 4, "admin", "{}", "{\"x\":1}", NULL, 0) && c->error.code);
        assert(!xl_mongo_client_command(c, 3, "admin", "{", "{}", NULL, 0) && c->error.code);
        assert(!xl_mongo_client_command(c, 2, "admin", "{\"ping\":1}", "[", NULL, 0) && c->error.code);
        assert(c->references == 1);
        assert(!xl_mongo_client_watch(c, "[", "{}") && c->error.code);
        assert(!xl_mongo_client_watch(c, "[]", "{\"sessionId\":1}") && c->error.code);
        if (!i) {
            /* Invalid batchSize fails inside the driver before any I/O.
             * The allocated stream must also be destroyed on wrapper failure. */
            const char *bad = "{\"batchSize\":\"large\"}";
            fail_next = 1;
            assert(!xl_mongo_client_watch(c, "[]", bad) && c->error.code);
            assert(!fail_next && c->references == 1);
            MongoCursor *stream = xl_mongo_client_watch(c, "[]", bad);
            assert(stream && stream->stream && c->references == 2);
            xl_mongo_cursor_error(stream);
            assert(c->error.code);
            xl_mongo_cursor_close(stream);
            assert(c->references == 1);
            puts("MongoDB cluster stream allocation rollback ok");
        }
        MongoConnection *scope_database = xl_mongo_database(c, "scope_test");
        assert(scope_database);
        assert(!xl_mongo_client_watch(scope_database, "[]", "{}") && scope_database->error.code);
        assert(scope_database && c->references == 2);
        fail_next = 1;
        assert(!xl_mongo_collection(scope_database, "items", false, "{}") && c->references == 2);
        MongoConnection *collection = xl_mongo_collection(scope_database, "items", false, "{}");
        assert(collection && c->references == 3);
        fail_next = 1;
        assert(!xl_mongo_scope_copy(collection) && c->references == 3);
        MongoConnection *snapshot = xl_mongo_scope_copy(collection);
        assert(snapshot && c->references == 4);
        xl_mongo_close(collection);
        xl_mongo_close(scope_database);
        assert(c->references == 2 && !strcmp(xl_mongo_scope_name(snapshot), "items"));
        fail_next = 1;
        assert(!xl_mongo_create_indexes(snapshot, "[{\"key\":{\"sku\":1}}]", "{}"));
        assert(!fail_next && snapshot->error.code);
        assert(!xl_mongo_create_indexes(snapshot, "[{\"key\":{\"sku\":1}},{}]", "{}"));
        assert(snapshot->error.code && c->references == 2);
        fail_next = 1;
        assert(!xl_collection_bulk_named(c, db, "scratch", false) && c->references == 2);
        fail_next = 1;
        assert(!xl_collection_bulk_new(snapshot, "{}") && snapshot->references == 1);
        assert(!xl_collection_bulk_new(snapshot, "{\"sessionId\":1}") && snapshot->references == 1);
        MongoCollectionBulk *pending = xl_collection_bulk_new(snapshot, "{\"ordered\":false}");
        assert(pending && snapshot->references == 2 && xl_collection_bulk_owner(pending) == snapshot);
        xl_mongo_close(snapshot);
        bson_t row = BSON_INITIALIZER;
        assert(BSON_APPEND_INT32(&row, "n", 5));
        assert(xl_collection_bulk_add(pending, 0, &row, NULL, "{}", false, false));
        bson_destroy(&row);
        assert(!xl_collection_bulk_configure(pending, 2, 0, NULL));
        assert(!strcmp(xl_collection_bulk_name(pending, false), "items"));
        xl_collection_bulk_close(pending);
        assert(c->references == 1);
        void *chosen = xl_mongo_server_select(c, true, NULL);
        assert(chosen && xl_mongo_server_id(chosen));
        xl_mongo_server_destroy(chosen);
        MongoServers *list = xl_mongo_servers(c);
        assert(list && list->count > 0 && !xl_mongo_servers_copy(list, -1));
        void *description = xl_mongo_servers_copy(list, 0);
        xl_mongo_servers_destroy(list);
        assert(description && *xl_mongo_server_host(description));
        xl_mongo_server_destroy(description);
        fail_next = 1;
        assert(!xl_mongo_session(c) && c->references == 1);
        test_modify_options(c, db);
        assert(c->references == 1);
        fail_next = 1;
        assert(!xl_mongo_bulk_new(c) && c->references == 1);
        MongoBulk *bulk = xl_mongo_bulk_new(NULL);
        assert(bulk && xl_mongo_bulk_bind(bulk, c) && c->references == 2);
        assert(!xl_mongo_bulk_bind(bulk, c) && c->references == 2);
        assert(!xl_mongo_bulk_append(bulk, UPDATE_ONE, "db.test", "{}", "{", "{}"));
        assert(!xl_mongo_bulk_append(bulk, DELETE_ONE, "db.test", "{}", "", "{\"hint\":\"x\",\"bad\":1}"));
        assert(xl_mongo_bulk_append(bulk, INSERT_ONE, "db.test", "{}", "", "{}"));
        assert(!xl_mongo_bulk_execute(bulk, "{\"writeConcern\":{\"w\":0,\"j\":true}}"));
        xl_mongo_bulk_close(bulk);
        assert(c->references == 1);
        fail_next = 1;
        assert(!xl_mongo_query(c, db, "lifetime", "{}", "{}") && c->references == 1);
        fail_next = 1;
        assert(!xl_grid_bucket(c, db, "{}") && c->references == 1);
        GridBucket *bucket = xl_grid_bucket(c, db, "{}");
        assert(bucket && c->references == 2);
        fail_next = 1;
        assert(!xl_grid_upload(bucket, "unused", "{}") && bucket->references == 1);
        bson_t file = BSON_INITIALIZER;
        assert(!xl_grid_upload_id(bucket, NULL, "invalid", "{}"));
        assert(!xl_grid_upload_from(bucket, NULL, "invalid", "{}", NULL, NULL));
        assert(!xl_grid_upload_from(bucket, &file, "invalid", "{}", chunked_bson, NULL));
        xl_grid_download_to(bucket, &file, grid_test_output, NULL);
        assert(c->error.code && !bucket->active && bucket->references == 1);
        assert(!xl_grid_upload_id(bucket, &file, "missing", "{}") && bucket->references == 1);
        assert(BSON_APPEND_INT32(&file, "_id", 1));
        fail_next = 1;
        assert(!xl_grid_upload_id(bucket, &file, "unused", "{}"));
        assert(!bucket->active && bucket->references == 1);
        fail_next = 1;
        assert(!xl_grid_download(bucket, &file) && bucket->references == 1);
        bson_destroy(&file);
        xl_grid_bucket_close(bucket);

        MongoConnection *session = xl_mongo_session(c);
        assert(xl_mongo_ready(session) && c->references == 2);
        MongoCursor *cursor = xl_mongo_query(session, db, "lifetime", "{}", "{\"limit\":1}");
        assert(cursor && session->references == 2);
        xl_mongo_close(c);
        xl_mongo_close(session);
        MongoConnection *unavailable = xl_mongo_try_pop(pool);
        assert(unavailable && !xl_mongo_ready(unavailable));
        xl_mongo_close(unavailable);
        void *json = xl_mongo_next(cursor);
        assert(!xl_mongo_error_code(xl_mongo_cursor_owner(cursor)));
        xl_mongo_free(json);
        xl_mongo_cursor_close(cursor);
        assert(pool->references == 1);

        bson_t *doc = xl_bson_parse("{\"x\":1}", 7);
        assert(doc);
        bson_iter_t *iter = xl_bson_fields(doc);
        bson_destroy(doc);
        assert(iter && bson_iter_next(iter) && bson_iter_int32(iter) == 1);
        xl_bson_fields_destroy(iter);
    }
    MongoConnection *last = xl_mongo_try_pop(pool);
    assert(xl_mongo_ready(last));
    xl_mongo_pool_close(pool);
    void *json = xl_mongo_command(last, "admin", "{\"ping\":1}");
    assert(json);
    xl_mongo_free(json);
    xl_mongo_close(last);
    assert(!xl_mongo_monitor_stat(events, 3) && xl_mongo_monitor_stat(events, 0) > 0);
    bson_t first = BSON_INITIALIZER;
    assert(xl_mongo_monitor_next(events, &first) == 1);
    xl_mongo_monitor_close(events);
    assert(bson_has_field(&first, "kind"));
    bson_destroy(&first);
    puts("MongoDB monitor ownership ok");
    puts("MongoDB native ownership ok");
    return 0;
}
#endif /* XL_MONGO_TEST_POOL_ONLY */
#endif

/* Compile separately against the pinned SDK. No xlang calls on producer threads. */
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#endif
#include "../include/rocksdb_log_abi.h"

static int fail_alloc;
static void *checked_alloc(size_t n, size_t size)
{
    return fail_alloc ? NULL : calloc(n, size);
}

#define calloc checked_alloc
#include "../native/rocksdb_log.inc"
#undef calloc

static atomic_uint started;
static atomic_int closing;

#ifdef _WIN32
static DWORD WINAPI produce(void *token)
#else
static void *produce(void *token)
#endif
{
    char data[] = "a\0bc";
    for (int i = 0; i < 500; i++) rocks_log_message(token, 2, data, 4);
    atomic_fetch_add(&started, 1);
    while (!atomic_load(&closing)) rocks_log_message(token, 2, data, 4);
    for (int i = 0; i < 500; i++) rocks_log_message(token, 2, data, 4);
    return 0;
}

int main(void)
{
    fail_alloc = 1;
    assert(!xl_rocksdb_log_new(1, 1) && !rocks_logs);
    fail_alloc = 0;
    assert(!xl_rocksdb_log_new(0, 1) && !xl_rocksdb_log_new(65536, 1048576));
    XlRocksLog *log = xl_rocksdb_log_new(2, 3);
    assert(log);
    void *token = (void *)log->token;
    char data[] = "a\0bc";
    rocks_log_message(token, 0, "first", 5);
    rocks_log_message(token, 3, data, 4);
    memset(data, 0, sizeof(data));
    rocks_log_message(token, 4, "end", 3);
    assert(xl_rocksdb_log_count(log) == 2 && xl_rocksdb_log_dropped(log) == 1);
    int level;
    size_t size;
    xbytesview view;
    xl_rocksdb_log_take(log, &level, &size, &view);
    assert(level == 3 && size == 4 && view.Size == 3 && !memcmp(view.Data, "a\0b", 3));
    for (int i = 0; i < 8; i++) rocks_log_message(token, 1, "new", 3);
    assert(!memcmp(view.Data, "a\0b", 3) && xl_rocksdb_log_dropped(log) == 8);
    xl_rocksdb_log_take(log, &level, &size, &view);
    assert(level == 1 && !memcmp(view.Data, "new", 3));
    xl_rocksdb_log_take(log, &level, &size, &view);
    xl_rocksdb_log_take(log, &level, &size, &view);
    assert(level == -1 && size == 0 && !view.Size && view.Data);

#ifdef _WIN32
    HANDLE threads[4];
    for (int i = 0; i < 4; i++) {
        threads[i] = CreateThread(NULL, 0, produce, token, 0, NULL);
        assert(threads[i]);
    }
    while (atomic_load(&started) != 4) Sleep(1);
#else
    pthread_t threads[4];
    for (int i = 0; i < 4; i++) assert(!pthread_create(&threads[i], NULL, produce, token));
    while (atomic_load(&started) != 4) sched_yield();
#endif
    assert(xl_rocksdb_log_count(log) == 2 && xl_rocksdb_log_dropped(log) >= 2006);
    xl_rocksdb_log_take(log, &level, &size, &view);
    assert(level == 2 && size == 4 && !memcmp(view.Data, "a\0b", 3));
    xl_rocksdb_log_close(log);
    XlRocksLog *next = xl_rocksdb_log_new(2, 3);
    assert(next && (void *)next->token != token);
    atomic_store(&closing, 1);
    for (int i = 0; i < 4; i++) {
#ifdef _WIN32
        assert(WaitForSingleObject(threads[i], 30000) == WAIT_OBJECT_0);
        CloseHandle(threads[i]);
#else
        assert(!pthread_join(threads[i], NULL));
#endif
    }
    assert(!xl_rocksdb_log_count(next) && !xl_rocksdb_log_dropped(next));
    xl_rocksdb_log_close(next);
    rocks_next_log_token = UINTPTR_MAX;
    next = xl_rocksdb_log_new(1, 1);
    assert(next && !xl_rocksdb_log_new(1, 1));
    xl_rocksdb_log_close(next);
    assert(!rocks_logs);
    const char *path = getenv("XLANG_KV_PATH");
    assert(path);
    rocksdb_options_t *settings = rocksdb_options_create();
    rocksdb_options_set_create_if_missing(settings, 1);
    rocksdb_options_set_error_if_exists(settings, 1);
    char prefix[] = "xl-prefix-marker";
    assert(xl_rocksdb_log_stderr(settings, 1, prefix));
    memset(prefix, 'z', sizeof(prefix) - 1);
    char *error = NULL;
    rocksdb_t *db = rocksdb_open(settings, path, &error);
    assert(db && !error);
    rocksdb_options_destroy(settings);
    rocksdb_close(db);
    puts("RocksDB log allocation, four producers, clipping and teardown ok");
    return 0;
}

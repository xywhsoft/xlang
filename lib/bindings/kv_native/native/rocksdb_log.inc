#include "../include/rocksdb_log_abi.h"

/* The C logger has no release hook for its private pointer. Copies of Options,
 * open databases and background jobs can outlive the xlang queue. Give the SDK
 * a never-reused integer token instead of a pointer into the queue. */
#ifdef _WIN32
#include <windows.h>
static SRWLOCK rocks_log_lock = SRWLOCK_INIT;
static void log_lock(void) { AcquireSRWLockExclusive(&rocks_log_lock); }
static void log_unlock(void) { ReleaseSRWLockExclusive(&rocks_log_lock); }
#else
#include <pthread.h>
static pthread_mutex_t rocks_log_lock = PTHREAD_MUTEX_INITIALIZER;
static void log_lock(void) { pthread_mutex_lock(&rocks_log_lock); }
static void log_unlock(void) { pthread_mutex_unlock(&rocks_log_lock); }
#endif

typedef struct {
    size_t length;
    unsigned level;
    unsigned char *bytes;
} XlRocksLogSlot;

typedef struct XlRocksLog {
    struct XlRocksLog *next;
    uintptr_t token;
    size_t capacity, max_bytes, count, head;
    uint64_t dropped;
    unsigned char *scratch;
    XlRocksLogSlot slots[];
} XlRocksLog;

static XlRocksLog *rocks_logs;
static uintptr_t rocks_next_log_token = 1;

void *xl_rocksdb_log_new(size_t capacity, size_t max_bytes)
{
    if (!capacity || capacity > 65536 || !max_bytes || max_bytes > 1048576 ||
        capacity > 67108864 / max_bytes) return NULL;
    size_t offset = sizeof(XlRocksLog) + capacity * sizeof(XlRocksLogSlot);
    XlRocksLog *log = calloc(1, offset + (capacity + 1) * max_bytes);
    if (!log) return NULL;
    log->capacity = capacity;
    log->max_bytes = max_bytes;
    log->scratch = (unsigned char *)log + offset;
    for (size_t i = 0; i < capacity; i++) log->slots[i].bytes = log->scratch + (i + 1) * max_bytes;
    log_lock();
    if (!rocks_next_log_token) {
        log_unlock();
        free(log);
        return NULL;
    }
    log->token = rocks_next_log_token++;
    log->next = rocks_logs;
    rocks_logs = log;
    log_unlock();
    return log;
}

void xl_rocksdb_log_close(void *handle)
{
    if (!handle) return;
    log_lock();
    XlRocksLog **slot = &rocks_logs;
    while (*slot && *slot != handle) slot = &(*slot)->next;
    XlRocksLog *log = *slot;
    if (log) *slot = log->next;
    log_unlock();
    free(log);
}

/* Native worker threads only copy bytes. No allocation, SDK calls or xlang
 * callbacks while holding the registry lock. Evict the oldest on overflow. */
static void rocks_log_message(void *token, unsigned level, char *data, size_t length)
{
    log_lock();
    XlRocksLog *log = rocks_logs;
    while (log && log->token != (uintptr_t)token) log = log->next;
    if (log) {
        size_t tail = (log->head + log->count) % log->capacity;
        if (log->count == log->capacity) {
            log->head = (log->head + 1) % log->capacity;
            if (log->dropped != UINT64_MAX) log->dropped++;
        } else {
            log->count++;
        }
        XlRocksLogSlot *slot = &log->slots[tail];
        slot->level = level;
        slot->length = length;
        if (length) memcpy(slot->bytes, data, length < log->max_bytes ? length : log->max_bytes);
    }
    log_unlock();
}

size_t xl_rocksdb_log_count(void *handle)
{
    log_lock();
    size_t count = ((XlRocksLog *)handle)->count;
    log_unlock();
    return count;
}

uint64_t xl_rocksdb_log_dropped(void *handle)
{
    log_lock();
    uint64_t dropped = ((XlRocksLog *)handle)->dropped;
    log_unlock();
    return dropped;
}

void xl_rocksdb_log_take(void *handle, int *level, size_t *original, xbytesview *out)
{
    XlRocksLog *log = handle;
    *level = -1;
    *original = 0;
    *out = (xbytesview){(const unsigned char *)"", 0};
    log_lock();
    if (!log->count) {
        log_unlock();
        return;
    }
    XlRocksLogSlot *slot = &log->slots[log->head];
    *level = slot->level;
    *original = slot->length;
    /* The single consumer's view stays valid until the next take or close,
     * even if a producer immediately overwrites every slot in the ring. */
    unsigned char *spare = log->scratch;
    log->scratch = slot->bytes;
    slot->bytes = spare;
    *out = (xbytesview){log->scratch, slot->length < log->max_bytes ? slot->length : log->max_bytes};
    log->head = (log->head + 1) % log->capacity;
    log->count--;
    log_unlock();
}

static int install_log(rocksdb_options_t *options, rocksdb_logger_t *logger)
{
    if (!logger) return 0;
    rocksdb_options_set_info_log(options, logger);
    rocksdb_logger_destroy(logger); /* Options copied the shared_ptr. */
    return 1;
}

int xl_rocksdb_log_capture(rocksdb_options_t *options, void *handle, int level)
{
    XlRocksLog *log = handle;
    return install_log(options, rocksdb_logger_create_callback_logger(level, rocks_log_message, (void *)log->token));
}

int xl_rocksdb_log_stderr(rocksdb_options_t *options, int level, const char *prefix)
{
    return install_log(options, rocksdb_logger_create_stderr_logger(level, prefix));
}

int xl_rocksdb_log_copy(rocksdb_options_t *options, rocksdb_options_t *source)
{
    /* Both pinned versions ignore set_info_log(options, NULL). The default
     * options return a valid wrapper around an empty shared_ptr instead. */
    rocksdb_options_t *defaults = source ? NULL : rocksdb_options_create();
    if (!source && !defaults) return 0;
    rocksdb_logger_t *logger = rocksdb_options_get_info_log(source ? source : defaults);
    if (defaults) rocksdb_options_destroy(defaults);
    return install_log(options, logger);
}

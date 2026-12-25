/* Included by mongodb_monitor.c. libmongoc reads gLogFunc before it locks
 * its global mutex. Install the dispatcher once at application startup, then
 * switch subscribers here without changing that function or its context.
 * Never call back into the logger or xlang while a queue is locked. */
#ifdef _WIN32
static SRWLOCK classic_gate = SRWLOCK_INIT;
static void classic_lock(void) { AcquireSRWLockExclusive(&classic_gate); }
static void classic_unlock(void) { ReleaseSRWLockExclusive(&classic_gate); }
#else
static pthread_mutex_t classic_gate = PTHREAD_MUTEX_INITIALIZER;
static void classic_lock(void) { pthread_mutex_lock(&classic_gate); }
static void classic_unlock(void) { pthread_mutex_unlock(&classic_gate); }
#endif

static Monitor *classic_reader;
static bool classic_installed;

static void classic_dispatch(mongoc_log_level_t level, const char *domain, const char *message, void *unused)
{
    (void)unused;
    if (!domain) domain = "";
    if (!message) message = "";
    classic_lock();
    Monitor *m = classic_reader;
    if (!m) {
        classic_unlock();
        mongoc_log_default_handler(level, domain, message, NULL);
        return;
    }

    // Do not allocate a large BSON object for a message the reader cannot keep.
    size_t d = strlen(domain), n = strlen(message);
    bson_t event = BSON_INITIALIZER;
    bool ok = d <= m->limit && n <= m->limit - d && d + n <= INT32_MAX - 128u &&
              bson_utf8_validate(domain, d, false) && bson_utf8_validate(message, n, false) &&
              BSON_APPEND_UTF8(&event, "kind", "classicLog") &&
              BSON_APPEND_INT32(&event, "level", (int32_t)level) &&
              BSON_APPEND_UTF8(&event, "domain", domain) && BSON_APPEND_UTF8(&event, "message", message);
    monitor_send(m, &event, ok);
    classic_unlock();
}

API bool xl_mongo_classic_stop(void *handle)
{
    classic_lock();
    bool active = handle && classic_reader == handle;
    if (active) {
        classic_reader = NULL;
        mongo_monitor_detach(handle);
    }
    classic_unlock();
    return active;
}

API void *xl_mongo_classic_logs(int capacity, int limit)
{
    if (!mongo_initialize()) return NULL;
    Monitor *m = monitor_create(capacity, limit, false);
    if (!m) return NULL;
    classic_lock();
    if (classic_reader) {
        classic_unlock();
        mongo_monitor_detach(m);
        monitor_release(m, false);
        return NULL;
    }
    if (!classic_installed) {
        // No dispatcher is reachable before this first installation.
        mongoc_log_set_handler(classic_dispatch, NULL);
        classic_installed = true;
    }
    classic_reader = m;
    classic_unlock();
    return m;
}

API const char *xl_mongo_classic_level(int level)
{
    return mongoc_log_level_str((mongoc_log_level_t)level);
}

API bool xl_mongo_classic_write(int level, const char *domain, const char *message)
{
    if (!domain || !message || level < MONGOC_LOG_LEVEL_ERROR || level > MONGOC_LOG_LEVEL_TRACE ||
        !mongo_initialize()) return false;
    mongoc_log((mongoc_log_level_t)level, domain, "%s", message);
    return true;
}

API bool xl_mongo_classic_trace(bool enabled)
{
    if (enabled) mongoc_log_trace_enable();
    else mongoc_log_trace_disable();
    return enabled && MONGOC_TRACE_ENABLED;
}

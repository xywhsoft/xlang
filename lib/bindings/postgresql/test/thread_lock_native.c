#include "pg_binding.h"

#include <libpq-fe.h>
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static SRWLOCK shared_mutex = SRWLOCK_INIT;
#else
#include <pthread.h>
static pthread_mutex_t shared_mutex = PTHREAD_MUTEX_INITIALIZER;
#endif

static atomic_uint entries;
static atomic_uint exits;
static atomic_uint inside;
static unsigned protected_count;
static int last_signal;

static void shared_lock(int acquire)
{
    if (acquire) {
#ifdef _WIN32
        AcquireSRWLockExclusive(&shared_mutex);
#else
        assert(pthread_mutex_lock(&shared_mutex) == 0);
#endif
        assert(atomic_fetch_add_explicit(&inside, 1, memory_order_relaxed) == 0);
        atomic_fetch_add_explicit(&entries, 1, memory_order_relaxed);
    } else {
        assert(atomic_fetch_sub_explicit(&inside, 1, memory_order_relaxed) == 1);
        atomic_fetch_add_explicit(&exits, 1, memory_order_relaxed);
#ifdef _WIN32
        ReleaseSRWLockExclusive(&shared_mutex);
#else
        assert(pthread_mutex_unlock(&shared_mutex) == 0);
#endif
    }
}

static void record_signal(int acquire)
{
    last_signal = acquire;
}

static void *opaque_lock(pgthreadlock_t lock)
{
    void *opaque = NULL;
    _Static_assert(sizeof(lock) == sizeof(opaque), "libpq thread lock pointer width");
    memcpy(&opaque, &lock, sizeof(opaque));
    return opaque;
}

enum { WORKERS = 4, ITERATIONS = 250 };

#ifdef _WIN32
static DWORD WINAPI locked_worker(LPVOID address)
#else
static void *locked_worker(void *address)
#endif
{
    for (int i = 0; i < ITERATIONS; ++i) {
        assert(xl_pg_call_thread_lock(address, 1));
        ++protected_count;
        assert(xl_pg_call_thread_lock(address, 0));
    }
    return 0;
}

static void verify_concurrent_calls(void *address)
{
#ifdef _WIN32
    HANDLE threads[WORKERS];
    for (int i = 0; i < WORKERS; ++i) {
        threads[i] = CreateThread(NULL, 0, locked_worker, address, 0, NULL);
        assert(threads[i] != NULL);
    }
    assert(WaitForMultipleObjects(WORKERS, threads, TRUE, 10000) == WAIT_OBJECT_0);
    for (int i = 0; i < WORKERS; ++i)
        assert(CloseHandle(threads[i]));
#else
    pthread_t threads[WORKERS];
    for (int i = 0; i < WORKERS; ++i)
        assert(pthread_create(&threads[i], NULL, locked_worker, address) == 0);
    for (int i = 0; i < WORKERS; ++i)
        assert(pthread_join(threads[i], NULL) == 0);
#endif
    unsigned expected = WORKERS * ITERATIONS;
    assert(protected_count == expected && atomic_load(&inside) == 0);
    assert(atomic_load(&entries) == expected && atomic_load(&exits) == expected);
}

static void verify_handshake(const char *options, bool expect_login)
{
    unsigned before = atomic_load(&entries);
    PGconn *connection = PQconnectdb(options);
    assert(connection != NULL);
    if (expect_login) {
        if (PQstatus(connection) != CONNECTION_OK)
            fputs(PQerrorMessage(connection), stderr);
        assert(PQstatus(connection) == CONNECTION_OK);
        assert(PQsslInUse(connection) && PQconnectionUsedGSSAPI(connection));
        PGresult *identity = PQexec(connection, "SELECT current_user");
        assert(PQresultStatus(identity) == PGRES_TUPLES_OK);
        assert(strcmp(PQgetvalue(identity, 0, 0), "xlang_gss_fixture") == 0);
        PQclear(identity);
    } else {
        assert(PQstatus(connection) == CONNECTION_BAD && PQerrorMessage(connection)[0]);
    }
    PQfinish(connection);
    unsigned after = atomic_load(&entries);
    assert(after > before && atomic_load(&exits) == after && atomic_load(&inside) == 0);
    printf("PostgreSQL cooperative lock used in GSS handshake (%s, %u pairs)\n",
           expect_login ? "login accepted" : "login rejected", after - before);
}

int main(void)
{
    assert(xl_pg_call_thread_lock(NULL, 1) == 0);
    void *original = xl_pg_register_thread_lock(NULL);
    assert(original != NULL);
    void *address = opaque_lock(shared_lock);
    void *default_lock = xl_pg_register_thread_lock(address);
    assert(default_lock != NULL && default_lock != address);
    assert(PQregisterThreadLock(record_signal) == shared_lock);
    void *signal = xl_pg_register_thread_lock(address);
    assert(signal == opaque_lock(record_signal));
    assert(xl_pg_call_thread_lock(signal, -7) == 1 && last_signal == -7);
    assert(xl_pg_call_thread_lock(signal, 0) == 1 && last_signal == 0);
    verify_concurrent_calls(address);
    const char *options = getenv("XLANG_PG_GSS_TEST_CONNINFO");
    if (options) {
        const char *mode = getenv("XLANG_PG_GSS_TEST_MODE");
        assert(mode && (strcmp(mode, "success") == 0 || strcmp(mode, "failure") == 0));
        verify_handshake(options, strcmp(mode, "success") == 0);
    }
    assert(xl_pg_register_thread_lock(NULL) == address);
    assert(xl_pg_register_thread_lock(original) == default_lock);
    puts("PostgreSQL native cooperative thread lock ok");
    return 0;
}

#include "pg_observers.h"

#include <libpq-events.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned held;
    unsigned dropped;
    unsigned seen;
    bool reject_hold;
    bool reject_event;
} capture;

static bool hold(const void *user)
{
    capture *state = (capture *)user;
    if (state->reject_hold)
        return false;
    ++state->held;
    return true;
}

static bool drop(const void *user)
{
    capture *state = (capture *)user;
    ++state->dropped;
    return true;
}

static int receive(const xl_pg_notice_view *notice, void *user)
{
    capture *state = user;
    ++state->seen;
    assert(xl_pg_notice_status(notice) == PGRES_NONFATAL_ERROR);
    assert(xl_pg_notice_message(notice).Size > 0);
    return 0;
}

static int event(const xl_pg_event_view *view, void *user)
{
    capture *state = user;
    if (xl_pg_event_kind(view) == PGEVT_REGISTER && state->reject_event)
        return 0;
    ++state->seen;
    return 1;
}

typedef struct {
    void *procedure;
    unsigned registered;
    unsigned destroyed;
    unsigned ready;
} peer;

static int native_event(PGEventId kind, void *payload, peer *state)
{
    if (kind == PGEVT_REGISTER) {
        PGEventRegister *registered = payload;
        assert(xl_pg_native_connection_set_event_data(registered->conn, state->procedure, state));
        ++state->registered;
    } else if (kind == PGEVT_RESULTCREATE) {
        PGEventResultCreate *created = payload;
        assert(xl_pg_native_connection_event_data(created->conn, state->procedure) == state);
        assert(xl_pg_native_result_event_data(created->result, state->procedure) == NULL);
        assert(xl_pg_native_result_set_event_data(created->result, state->procedure, state));
        ++state->ready;
    } else if (kind == PGEVT_RESULTDESTROY) {
        PGEventResultDestroy *destroyed = payload;
        assert(xl_pg_native_result_event_data(destroyed->result, state->procedure) == state);
        ++state->destroyed;
    }
    return 1;
}

static int first_peer(PGEventId kind, void *payload, void *user)
{
    return native_event(kind, payload, user);
}

static int second_peer(PGEventId kind, void *payload, void *user)
{
    return native_event(kind, payload, user);
}

static void *opaque_procedure(PGEventProc procedure)
{
    void *opaque = NULL;
    _Static_assert(sizeof(procedure) == sizeof(opaque), "libpq procedure pointer width");
    memcpy(&opaque, &procedure, sizeof(opaque));
    return opaque;
}

int main(void)
{
    const char *options = getenv("XLANG_PG_CONNINFO");
    assert(options && *options);
    PGconn *connection = PQconnectdb(options);
    assert(connection && PQstatus(connection) == CONNECTION_OK);
    xl_pg_callback_owner owner = {{0}, hold, drop};

    capture old = {0}, fresh = {0}, refused = {.reject_hold = true};
    assert(xl_pg_set_notice_receiver(connection, receive, &old, &owner) == 1);
    assert(xl_pg_set_notice_receiver(connection, receive, &refused, &owner) == 0);
    assert(refused.held == 0 && refused.dropped == 0);

    PGresult *original = PQexec(connection, "SELECT 5 AS n");
    assert(original && PQresultStatus(original) == PGRES_TUPLES_OK);
    assert(PQgetvalue(original, 99, 0) == NULL && old.seen == 1);
    void *copy = NULL;
    void *pin = NULL;
    assert(xl_pg_copy_result(original, NULL, PG_COPYRES_TUPLES | PG_COPYRES_NOTICEHOOKS, &copy, &pin));
    assert(copy && pin);
    PQclear(original);
    assert(xl_pg_set_notice_receiver(connection, receive, &fresh, &owner) == 1);

    capture managed = {.reject_event = true}, duplicate = {0};
    assert(!xl_pg_register_events(connection, "reject", event, &managed, &owner));
    assert(managed.held == 1 && managed.dropped == 1);
    managed.reject_event = false;
    assert(xl_pg_register_events(connection, "managed", event, &managed, &owner));
    assert(!xl_pg_register_events(connection, "duplicate", event, &duplicate, &owner));
    assert(duplicate.held == 1 && duplicate.dropped == 1 && duplicate.seen == 0);

    peer first = {.procedure = opaque_procedure(first_peer)};
    peer second = {.procedure = opaque_procedure(second_peer)};
    assert(xl_pg_register_native_event(connection, first.procedure, "first", &first));
    assert(xl_pg_register_native_event(connection, second.procedure, "second", &second));
    assert(first.registered == 1 && second.registered == 1);
    assert(xl_pg_native_connection_event_data(connection, first.procedure) == &first);
    assert(xl_pg_native_connection_event_data(connection, second.procedure) == &second);
    PGresult *later = PQexec(connection, "SELECT 17 AS n");
    assert(later && PQresultStatus(later) == PGRES_TUPLES_OK);
    assert(first.ready == 1 && second.ready == 1);
    assert(xl_pg_native_result_event_data(later, first.procedure) == &first);
    assert(xl_pg_native_result_event_data(later, second.procedure) == &second);

    PQfinish(connection);
    assert(old.dropped == 0 && fresh.dropped == 0 && managed.dropped == 1);
    assert(PQgetvalue(later, 99, 0) == NULL && fresh.seen == 1);
    PQclear(later);
    assert(first.destroyed == 1 && second.destroyed == 1 && managed.dropped == 2);
    assert(old.dropped == 0 && fresh.dropped == 0);
    assert(PQgetvalue(copy, 99, 0) == NULL && old.seen == 2 && fresh.seen == 1);
    PQclear(copy);
    xl_pg_release_observer_pin(pin);
    assert(old.held == 1 && old.dropped == 1 && fresh.held == 1 && fresh.dropped == 1);
    puts("PostgreSQL callback ownership ok");
    return 0;
}

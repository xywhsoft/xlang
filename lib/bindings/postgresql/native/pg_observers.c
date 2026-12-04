#include "pg_observers.h"

#include <libpq-events.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct observer_state observer_state;

typedef struct notice_hook {
    observer_state *state;
    struct notice_hook *next;
    xl_pg_callback_owner owner;
    void *user;
    union {
        xl_pg_notice_receiver receiver;
        xl_pg_notice_processor processor;
    } invoke;
} notice_hook;

struct observer_state {
    _Atomic(PGconn *) connection;
    atomic_size_t references;
    atomic_uint_fast64_t failures;
    notice_hook *notices;
    PQnoticeReceiver default_receiver;
    PQnoticeProcessor default_processor;
};

typedef struct {
    observer_state *state;
    atomic_size_t references;
    xl_pg_event_handler handler;
    xl_pg_callback_owner owner;
    void *user;
} event_registration;

struct xl_pg_notice_view {
    const PGresult *result;
};

struct xl_pg_event_view {
    PGEventId kind;
    PGconn *connection;
    PGresult *result;
    const PGresult *source;
};

typedef struct callback_frame {
    const struct callback_frame *previous;
    const PGconn *connection;
    const PGresult *result;
    const PGresult *source;
} callback_frame;

static _Thread_local const callback_frame *active_callback;

int xl_pg_callback_active(void *connection, void *result)
{
    for (const callback_frame *frame = active_callback; frame; frame = frame->previous) {
        if ((connection && frame->connection == connection) ||
            (result && (frame->result == result || frame->source == result)))
            return 1;
    }
    return 0;
}

static xstrview text_view(const char *text)
{
    return (xstrview){text, text ? strlen(text) : 0};
}

static int keep_owner(const xl_pg_callback_owner *owner, void *user)
{
    return owner && owner->Hold && owner->Drop && user && owner->Hold(user);
}

static void retain_state(observer_state *state)
{
    if (state)
        atomic_fetch_add_explicit(&state->references, 1, memory_order_relaxed);
}

static void release_state(observer_state *state)
{
    if (!state || atomic_fetch_sub_explicit(&state->references, 1, memory_order_acq_rel) != 1)
        return;
    notice_hook *hook = state->notices;
    while (hook) {
        notice_hook *next = hook->next;
        hook->owner.Drop(hook->user);
        free(hook);
        hook = next;
    }
    free(state);
}

static int observe_lifetime(PGEventId kind, void *payload, void *user)
{
    observer_state *state = user;
    switch (kind) {
        case PGEVT_CONNDESTROY:
            atomic_store_explicit(&state->connection, NULL, memory_order_release);
            release_state(state);
            break;
        case PGEVT_RESULTCREATE:
            retain_state(state);
            PQresultSetInstanceData(((PGEventResultCreate *)payload)->result, observe_lifetime, state);
            break;
        case PGEVT_RESULTCOPY:
            retain_state(state);
            PQresultSetInstanceData(((PGEventResultCopy *)payload)->dest, observe_lifetime, state);
            break;
        case PGEVT_RESULTDESTROY:
            release_state(state);
            break;
        default:
            break;
    }
    return 1;
}

static observer_state *ensure_state(PGconn *connection)
{
    observer_state *state = PQinstanceData(connection, observe_lifetime);
    if (state)
        return state;
    state = calloc(1, sizeof(*state));
    if (!state)
        return NULL;
    atomic_init(&state->connection, connection);
    atomic_init(&state->references, 1);
    atomic_init(&state->failures, 0);
    state->default_receiver = PQsetNoticeReceiver(connection, NULL, NULL);
    state->default_processor = PQsetNoticeProcessor(connection, NULL, NULL);
    if (!PQregisterEventProc(connection, observe_lifetime, "xlang observers", state)) {
        free(state);
        return NULL;
    }
    PQsetInstanceData(connection, observe_lifetime, state);
    return state;
}

static notice_hook *add_hook(observer_state *state, void *user, const xl_pg_callback_owner *owner)
{
    notice_hook *hook = malloc(sizeof(*hook));
    if (!hook)
        return NULL;
    if (!keep_owner(owner, user)) {
        free(hook);
        return NULL;
    }
    hook->state = state;
    hook->next = state->notices;
    hook->owner = *owner;
    hook->user = user;
    state->notices = hook;
    return hook;
}

static void receive_notice(void *context, const PGresult *result)
{
    notice_hook *hook = context;
    const callback_frame frame = {active_callback, atomic_load_explicit(&hook->state->connection, memory_order_acquire), result, NULL};
    const xl_pg_notice_view view = {result};
    active_callback = &frame;
    if (hook->invoke.receiver(&view, hook->user) != 0)
        atomic_fetch_add_explicit(&hook->state->failures, 1, memory_order_relaxed);
    active_callback = frame.previous;
}

static void process_notice(void *context, const char *message)
{
    notice_hook *hook = context;
    const callback_frame frame = {active_callback, atomic_load_explicit(&hook->state->connection, memory_order_acquire), NULL, NULL};
    active_callback = &frame;
    if (hook->invoke.processor((void *)message, hook->user) != 0)
        atomic_fetch_add_explicit(&hook->state->failures, 1, memory_order_relaxed);
    active_callback = frame.previous;
}

int xl_pg_set_notice_receiver(void *connection, xl_pg_notice_receiver handler,
                              void *user, const xl_pg_callback_owner *owner)
{
    if (xl_pg_callback_active(connection, NULL))
        return 0;
    observer_state *state = handler ? ensure_state(connection) : PQinstanceData(connection, observe_lifetime);
    if (!handler) {
        if (state)
            PQsetNoticeReceiver(connection, state->default_receiver, NULL);
        return 1;
    }
    notice_hook *hook = state ? add_hook(state, user, owner) : NULL;
    if (!hook)
        return 0;
    hook->invoke.receiver = handler;
    PQsetNoticeReceiver(connection, receive_notice, hook);
    return 1;
}

int xl_pg_set_notice_processor(void *connection, xl_pg_notice_processor handler,
                               void *user, const xl_pg_callback_owner *owner)
{
    if (xl_pg_callback_active(connection, NULL))
        return 0;
    observer_state *state = handler ? ensure_state(connection) : PQinstanceData(connection, observe_lifetime);
    if (!handler) {
        if (state)
            PQsetNoticeProcessor(connection, state->default_processor, NULL);
        return 1;
    }
    notice_hook *hook = state ? add_hook(state, user, owner) : NULL;
    if (!hook)
        return 0;
    hook->invoke.processor = handler;
    PQsetNoticeProcessor(connection, process_notice, hook);
    return 1;
}

uint64_t xl_pg_callback_failures(void *connection)
{
    const observer_state *state = PQinstanceData(connection, observe_lifetime);
    return state ? atomic_load_explicit(&state->failures, memory_order_relaxed) : 0;
}

int xl_pg_notice_status(const xl_pg_notice_view *notice)
{
    return PQresultStatus(notice->result);
}

xstrview xl_pg_notice_diagnostic(const xl_pg_notice_view *notice, int field)
{
    return text_view(PQresultErrorField(notice->result, field));
}

xstrview xl_pg_notice_message(const xl_pg_notice_view *notice)
{
    return text_view(PQresultErrorMessage(notice->result));
}

void *xl_pg_notice_verbose(const xl_pg_notice_view *notice, int verbosity, int context)
{
    return PQresultVerboseErrorMessage(notice->result, (PGVerbosity)verbosity, (PGContextVisibility)context);
}

const char *xl_pg_observer_message(void *text)
{
    return text;
}

static void release_registration(event_registration *registration)
{
    if (atomic_fetch_sub_explicit(&registration->references, 1, memory_order_acq_rel) != 1)
        return;
    registration->owner.Drop(registration->user);
    release_state(registration->state);
    free(registration);
}

static int dispatch_event(PGEventId kind, void *payload, void *user)
{
    event_registration *registration = user;
    xl_pg_event_view view = {kind, NULL, NULL, NULL};
    switch (kind) {
        case PGEVT_REGISTER: view.connection = ((PGEventRegister *)payload)->conn; break;
        case PGEVT_CONNRESET: view.connection = ((PGEventConnReset *)payload)->conn; break;
        case PGEVT_CONNDESTROY: view.connection = ((PGEventConnDestroy *)payload)->conn; break;
        case PGEVT_RESULTCREATE:
            view.connection = ((PGEventResultCreate *)payload)->conn;
            view.result = ((PGEventResultCreate *)payload)->result;
            break;
        case PGEVT_RESULTCOPY:
            view.source = ((PGEventResultCopy *)payload)->src;
            view.result = ((PGEventResultCopy *)payload)->dest;
            break;
        case PGEVT_RESULTDESTROY: view.result = ((PGEventResultDestroy *)payload)->result; break;
        default: return 1;
    }
    PGconn *connection = view.connection ? view.connection :
        atomic_load_explicit(&registration->state->connection, memory_order_acquire);
    const callback_frame frame = {active_callback, connection, view.result, view.source};
    active_callback = &frame;
    int accepted = registration->handler(&view, registration->user);
    active_callback = frame.previous;
    if (accepted < 0) {
        atomic_fetch_add_explicit(&registration->state->failures, 1, memory_order_relaxed);
        accepted = 0;
    }

    if (accepted && (kind == PGEVT_RESULTCREATE || kind == PGEVT_RESULTCOPY))
        atomic_fetch_add_explicit(&registration->references, 1, memory_order_relaxed);
    if (kind == PGEVT_CONNDESTROY || kind == PGEVT_RESULTDESTROY)
        release_registration(registration);
    return accepted != 0;
}

int xl_pg_register_events(void *connection, const char *name, xl_pg_event_handler handler,
                           void *user, const xl_pg_callback_owner *owner)
{
    if (!handler || !name || !*name || xl_pg_callback_active(connection, NULL))
        return 0;
    observer_state *state = ensure_state(connection);
    if (!state)
        return 0;
    event_registration *registration = malloc(sizeof(*registration));
    if (!registration)
        return 0;
    if (!keep_owner(owner, user)) {
        free(registration);
        return 0;
    }
    registration->state = state;
    registration->handler = handler;
    registration->owner = *owner;
    registration->user = user;
    atomic_init(&registration->references, 1);
    retain_state(state);
    if (!PQregisterEventProc(connection, dispatch_event, name, registration)) {
        release_registration(registration);
        return 0;
    }
    return 1;
}

int xl_pg_event_kind(const xl_pg_event_view *event)
{
    return event->kind;
}

int xl_pg_event_result_status(const xl_pg_event_view *event)
{
    return event->result ? (int)PQresultStatus(event->result) : -1;
}

void *xl_pg_event_data(const xl_pg_event_view *event)
{
    return event->result ? PQresultInstanceData(event->result, dispatch_event) :
        PQinstanceData(event->connection, dispatch_event);
}

int xl_pg_event_set_data(const xl_pg_event_view *event, void *data)
{
    return event->result ? PQresultSetInstanceData(event->result, dispatch_event, data) :
        PQsetInstanceData(event->connection, dispatch_event, data);
}

void *xl_pg_event_connection_data(const xl_pg_event_view *event)
{
    return event->connection ? PQinstanceData(event->connection, dispatch_event) : NULL;
}

void *xl_pg_event_source_data(const xl_pg_event_view *event)
{
    return event->source ? PQresultInstanceData(event->source, dispatch_event) : NULL;
}

void *xl_pg_connection_event_data(void *connection)
{
    return PQinstanceData(connection, dispatch_event);
}

int xl_pg_connection_set_event_data(void *connection, void *data)
{
    return PQsetInstanceData(connection, dispatch_event, data);
}

void *xl_pg_result_event_data(void *result)
{
    return PQresultInstanceData(result, dispatch_event);
}

int xl_pg_result_set_event_data(void *result, void *data)
{
    return PQresultSetInstanceData(result, dispatch_event, data);
}

int xl_pg_fire_result_create(void *connection, void *result)
{
    return PQfireResultCreateEvents(connection, result);
}

int xl_pg_make_empty_result(void *connection, int status, void **result, void **pin)
{
    *pin = NULL;
    *result = PQmakeEmptyPGresult(connection, (ExecStatusType)status);
    if (!*result)
        return 0;
    observer_state *state = PQinstanceData(connection, observe_lifetime);
    retain_state(state);
    *pin = state;
    return 1;
}

int xl_pg_copy_result(void *source, void *source_pin, int flags, void **result, void **pin)
{
    observer_state *state = NULL;
    *pin = NULL;
    if (flags & PG_COPYRES_NOTICEHOOKS) {
        state = source_pin ? source_pin : PQresultInstanceData(source, observe_lifetime);
        retain_state(state);
    }
    *result = PQcopyResult(source, flags);
    if (!*result) {
        release_state(state);
        return 0;
    }
    *pin = state;
    return 1;
}

void xl_pg_release_observer_pin(void *pin)
{
    release_state(pin);
}

int xl_pg_set_result_attrs(void *result, const xl_pg_result_attribute *attributes, int count)
{
    if (!result || PQnfields(result) > 0)
        return 0;
    if (!attributes || count <= 0)
        return PQsetResultAttrs(result, count, NULL);

    if ((size_t)count > SIZE_MAX / sizeof(PGresAttDesc))
        return 0;
    PGresAttDesc *native = malloc((size_t)count * sizeof(*native));
    if (!native)
        return 0;
    for (int i = 0; i < count; ++i) {
        const xl_pg_result_attribute *attribute = attributes + i;
        native[i] = (PGresAttDesc){
            .name = (char *)attribute->name,
            .tableid = attribute->table_id,
            .columnid = attribute->column_id,
            .format = attribute->format,
            .typid = attribute->type_id,
            .typlen = attribute->type_length,
            .atttypmod = attribute->type_modifier,
        };
    }
    int status = PQsetResultAttrs(result, count, native);
    free(native);
    if (status)
        return 1;
    return PQnfields(result) > 0 ? -1 : 0;
}

int xl_pg_set_result_cell(void *result, int row, int column,
                          const char *value, size_t length, int present)
{
    if (length > INT_MAX || (length && !value) || xl_pg_callback_active(NULL, result))
        return 0;
    /* A notice processor only receives text. Pin the result for either notice hook. */
    const callback_frame frame = {active_callback, NULL, result, NULL};
    active_callback = &frame;
    int status = PQsetvalue(result, row, column,
                            present ? (char *)(value ? value : "") : NULL,
                            present ? (int)length : -1);
    active_callback = frame.previous;
    return status;
}

xstrview xl_pg_ssl_name(void *names, size_t index)
{
    return text_view(((const char *const *)names)[index]);
}

static PGEventProc native_procedure(void *opaque)
{
    PGEventProc procedure = NULL;
    _Static_assert(sizeof(procedure) == sizeof(opaque), "libpq event procedure pointer width");
    memcpy(&procedure, &opaque, sizeof(procedure));
    return procedure;
}

int xl_pg_register_native_event(void *connection, void *procedure, const char *name, void *passthrough)
{
    if (!procedure || !name || !*name || xl_pg_callback_active(connection, NULL))
        return 0;
    return PQregisterEventProc(connection, native_procedure(procedure), name, passthrough);
}

void *xl_pg_native_connection_event_data(void *connection, void *procedure)
{
    return procedure ? PQinstanceData(connection, native_procedure(procedure)) : NULL;
}

int xl_pg_native_connection_set_event_data(void *connection, void *procedure, void *data)
{
    return procedure ? PQsetInstanceData(connection, native_procedure(procedure), data) : 0;
}

void *xl_pg_native_result_event_data(void *result, void *procedure)
{
    return procedure ? PQresultInstanceData(result, native_procedure(procedure)) : NULL;
}

int xl_pg_native_result_set_event_data(void *result, void *procedure, void *data)
{
    return procedure ? PQresultSetInstanceData(result, native_procedure(procedure), data) : 0;
}

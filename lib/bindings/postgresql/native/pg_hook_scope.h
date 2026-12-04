#ifndef XLANG_PG_HOOK_SCOPE_H
#define XLANG_PG_HOOK_SCOPE_H

#include "pg_observers.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef void (*xl_pg_hook_address)(void);
typedef struct xl_pg_hook_scope xl_pg_hook_scope;

struct xl_pg_hook_scope {
    xl_pg_hook_scope *previous;
    xl_pg_hook_address previous_hook;
    const void *thread;
    size_t references;
    xl_pg_callback_owner owner;
    void *user;
};

typedef struct {
    atomic_flag lock;
    xl_pg_hook_scope *active;
    xl_pg_hook_address (*get)(void);
    void (*set)(xl_pg_hook_address);
    xl_pg_hook_address dispatch;
} xl_pg_hook_registry;

static _Thread_local unsigned char xl_pg_hook_thread;

static void xl_pg_hook_lock(xl_pg_hook_registry *registry)
{
    while (atomic_flag_test_and_set_explicit(&registry->lock, memory_order_acquire)) {
    }
}

static void xl_pg_hook_unlock(xl_pg_hook_registry *registry)
{
    atomic_flag_clear_explicit(&registry->lock, memory_order_release);
}

static void xl_pg_hook_release(xl_pg_hook_registry *registry, xl_pg_hook_scope *scope)
{
    xl_pg_hook_lock(registry);
    bool last = --scope->references == 0;
    xl_pg_hook_unlock(registry);
    if (last) {
        xl_pg_hook_scope *previous = scope->previous;
        scope->owner.Drop(scope->user);
        free(scope);
        if (previous)
            xl_pg_hook_release(registry, previous);
    }
}

static xl_pg_hook_scope *xl_pg_hook_acquire(xl_pg_hook_registry *registry)
{
    xl_pg_hook_lock(registry);
    xl_pg_hook_scope *scope = registry->active;
    if (scope)
        ++scope->references;
    xl_pg_hook_unlock(registry);
    return scope;
}

static bool xl_pg_hook_push(xl_pg_hook_registry *registry, xl_pg_hook_scope *scope,
                           const xl_pg_callback_owner *owner, void *user)
{
    if (!scope || !owner || !owner->Hold || !owner->Drop || !user || !owner->Hold(user)) {
        free(scope);
        return false;
    }
    *scope = (xl_pg_hook_scope){.thread = &xl_pg_hook_thread, .references = 1,
                                .owner = *owner, .user = user};

    xl_pg_hook_lock(registry);
    xl_pg_hook_scope *previous = registry->active;
    if (previous && previous->thread != &xl_pg_hook_thread) {
        xl_pg_hook_unlock(registry);
        xl_pg_hook_release(registry, scope);
        return false;
    }
    scope->previous = previous;
    if (previous)
        ++previous->references;
    scope->previous_hook = registry->get();
    registry->active = scope;
    if (scope->previous_hook != registry->dispatch)
        registry->set(registry->dispatch);
    xl_pg_hook_unlock(registry);
    return true;
}

static int xl_pg_hook_pop(xl_pg_hook_registry *registry, xl_pg_hook_scope *scope)
{
    xl_pg_hook_lock(registry);
    if (!scope || scope != registry->active || scope->thread != &xl_pg_hook_thread) {
        xl_pg_hook_unlock(registry);
        return 0;
    }
    registry->active = scope->previous;
    if (scope->previous_hook != registry->dispatch && registry->get() == registry->dispatch)
        registry->set(scope->previous_hook);
    xl_pg_hook_unlock(registry);
    xl_pg_hook_release(registry, scope);
    return 1;
}

static void *xl_pg_hook_get_raw(xl_pg_hook_registry *registry)
{
    xl_pg_hook_lock(registry);
    xl_pg_hook_address hook = registry->get();
    xl_pg_hook_unlock(registry);
    void *opaque = NULL;
    _Static_assert(sizeof(hook) == sizeof(opaque), "libpq hook pointer width");
    memcpy(&opaque, &hook, sizeof(opaque));
    return opaque;
}

static int xl_pg_hook_set_raw(xl_pg_hook_registry *registry, void *opaque)
{
    xl_pg_hook_address hook = NULL;
    _Static_assert(sizeof(hook) == sizeof(opaque), "libpq hook pointer width");
    memcpy(&hook, &opaque, sizeof(hook));
    xl_pg_hook_lock(registry);
    if (registry->active) {
        xl_pg_hook_unlock(registry);
        return 0;
    }
    registry->set(hook);
    xl_pg_hook_unlock(registry);
    return 1;
}

#endif

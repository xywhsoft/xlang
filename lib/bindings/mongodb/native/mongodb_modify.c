#include "mongodb_internal.h"

/* The SDK returns {} for both an omitted field and an explicitly empty one.
 * Keep the three presence bits when building a one-operation session copy. */
typedef struct {
    mongoc_find_and_modify_opts_t *options;
    unsigned present;
} ModifyOptions;

API void *xl_mongo_modify_options(void)
{
    if (!mongo_initialize()) return NULL;
    ModifyOptions *state = calloc(1, sizeof(*state));
    if (!state) return NULL;
    state->options = mongoc_find_and_modify_opts_new();
    if (!state->options) {
        free(state);
        return NULL;
    }
    return state;
}

API void xl_mongo_modify_free(void *opaque)
{
    ModifyOptions *state = opaque;
    if (!state) return;
    mongoc_find_and_modify_opts_destroy(state->options);
    free(state);
}

API bool xl_mongo_modify_set(void *opaque, int field, void *doc)
{
    ModifyOptions *state = opaque;
    bool accepted;
    switch (field) {
    case 0: accepted = mongoc_find_and_modify_opts_set_sort(state->options, doc); break;
    case 1: accepted = mongoc_find_and_modify_opts_set_update(state->options, doc); break;
    case 2: accepted = mongoc_find_and_modify_opts_set_fields(state->options, doc); break;
    case 3:
        return !bson_has_field(doc, "sessionId") &&
            mongoc_find_and_modify_opts_append(state->options, doc);
    default: return false;
    }
    if (accepted) state->present |= 1u << field;
    return accepted;
}

static bool modify_read(const ModifyOptions *state, int field, bson_t *doc)
{
    switch (field) {
    case 0: mongoc_find_and_modify_opts_get_sort(state->options, doc); break;
    case 1: mongoc_find_and_modify_opts_get_update(state->options, doc); break;
    case 2: mongoc_find_and_modify_opts_get_fields(state->options, doc); break;
    case 3: mongoc_find_and_modify_opts_get_extra(state->options, doc); break;
    default: return false;
    }
    return true;
}

API bool xl_mongo_modify_get(void *opaque, int field, void *destination)
{
    bson_t doc;
    if (!modify_read(opaque, field, &doc)) return false;
    bool ok = bson_concat(destination, &doc);
    bson_destroy(&doc);
    return ok;
}

API bool xl_mongo_modify_flags_set(void *opaque, int flags)
{
    ModifyOptions *state = opaque;
    return mongoc_find_and_modify_opts_set_flags(state->options, (mongoc_find_and_modify_flags_t)flags);
}

API int xl_mongo_modify_flags(void *opaque)
{
    ModifyOptions *state = opaque;
    return (int)mongoc_find_and_modify_opts_get_flags(state->options);
}

API bool xl_mongo_modify_bypass_set(void *opaque, bool bypass)
{
    ModifyOptions *state = opaque;
    return mongoc_find_and_modify_opts_set_bypass_document_validation(state->options, bypass);
}

API bool xl_mongo_modify_bypass(void *opaque)
{
    ModifyOptions *state = opaque;
    return mongoc_find_and_modify_opts_get_bypass_document_validation(state->options);
}

API bool xl_mongo_modify_time_set(void *opaque, unsigned int milliseconds)
{
    ModifyOptions *state = opaque;
    return mongoc_find_and_modify_opts_set_max_time_ms(state->options, milliseconds);
}

API unsigned int xl_mongo_modify_time(void *opaque)
{
    ModifyOptions *state = opaque;
    return mongoc_find_and_modify_opts_get_max_time_ms(state->options);
}

static bool modify_session(MongoConnection *c, ModifyOptions *from, ModifyOptions *to)
{
    if (!xl_mongo_modify_flags_set(to, xl_mongo_modify_flags(from)) ||
        !xl_mongo_modify_time_set(to, xl_mongo_modify_time(from)) ||
        !xl_mongo_modify_bypass_set(to, xl_mongo_modify_bypass(from))) return false;
    for (int field = 0; field < 3; ++field) {
        if (!(from->present & (1u << field))) continue;
        bson_t doc;
        if (!modify_read(from, field, &doc)) return false;
        bool ok = xl_mongo_modify_set(to, field, &doc);
        bson_destroy(&doc);
        if (!ok) return false;
    }
    bson_t extra;
    mongoc_find_and_modify_opts_get_extra(from->options, &extra);
    bool ok = mongoc_client_session_append(c->session, &extra, &c->error) &&
              mongoc_find_and_modify_opts_append(to->options, &extra);
    bson_destroy(&extra);
    return ok;
}

API void *xl_mongo_modify_with_opts(void *handle, void *query, void *opaque)
{
    MongoConnection *c = handle;
    ModifyOptions *state = opaque, *temporary = NULL;
    mongo_clear(c);
    if (c->session) {
        temporary = xl_mongo_modify_options();
        if (!temporary || !modify_session(c, state, temporary)) {
            if (!c->error.code) mongo_report(c, "Cannot prepare session findAndModify options");
            xl_mongo_modify_free(temporary);
            return NULL;
        }
        state = temporary;
    }
    bson_t reply;
    bool ok = mongoc_collection_find_and_modify_with_opts(c->collection, query, state->options, &reply, &c->error);
    xl_mongo_modify_free(temporary);
    void *json = mongo_result(c, ok, &reply);
    bson_destroy(&reply);
    return json;
}

API void *xl_mongo_modify(void *handle, void *query, void *sort, void *update, void *fields,
                          bool remove, bool upsert, bool return_new)
{
    MongoConnection *c = handle;
    mongo_clear(c);
    if (c->session) {
        mongo_report(c, "Use findAndModifyWithOptions for a MongoDB session");
        return NULL;
    }
    /* The driver asserts this precondition before constructing the request. */
    if (!update && !remove) {
        mongo_report(c, "findAndModify requires an update or remove");
        return NULL;
    }
    bson_t reply;
    bool ok = mongoc_collection_find_and_modify(c->collection, query, sort, update, fields, remove, upsert,
                                                return_new, &reply, &c->error);
    void *json = mongo_result(c, ok, &reply);
    bson_destroy(&reply);
    return json;
}

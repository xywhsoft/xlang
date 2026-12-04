#ifndef XLANG_PG_OBSERVERS_H
#define XLANG_PG_OBSERVERS_H

#include "pg_binding.h"

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} xl_pg_callback_owner;

typedef struct xl_pg_notice_view xl_pg_notice_view;
typedef struct xl_pg_event_view xl_pg_event_view;
typedef int (*xl_pg_notice_receiver)(const xl_pg_notice_view *, void *);
typedef int (*xl_pg_notice_processor)(void *, void *);
typedef int (*xl_pg_event_handler)(const xl_pg_event_view *, void *);

XL_PG_API int xl_pg_callback_active(void *connection, void *result);
XL_PG_API int xl_pg_set_notice_receiver(void *connection, xl_pg_notice_receiver handler,
                                        void *user, const xl_pg_callback_owner *owner);
XL_PG_API int xl_pg_set_notice_processor(void *connection, xl_pg_notice_processor handler,
                                         void *user, const xl_pg_callback_owner *owner);
XL_PG_API uint64_t xl_pg_callback_failures(void *connection);
XL_PG_API int xl_pg_notice_status(const xl_pg_notice_view *notice);
XL_PG_API xstrview xl_pg_notice_diagnostic(const xl_pg_notice_view *notice, int field);
XL_PG_API xstrview xl_pg_notice_message(const xl_pg_notice_view *notice);
XL_PG_API void *xl_pg_notice_verbose(const xl_pg_notice_view *notice, int verbosity, int context);
XL_PG_API const char *xl_pg_observer_message(void *text);

XL_PG_API int xl_pg_register_events(void *connection, const char *name, xl_pg_event_handler handler,
                                     void *user, const xl_pg_callback_owner *owner);
XL_PG_API int xl_pg_event_kind(const xl_pg_event_view *event);
XL_PG_API int xl_pg_event_result_status(const xl_pg_event_view *event);
XL_PG_API void *xl_pg_event_data(const xl_pg_event_view *event);
XL_PG_API int xl_pg_event_set_data(const xl_pg_event_view *event, void *data);
XL_PG_API void *xl_pg_event_connection_data(const xl_pg_event_view *event);
XL_PG_API void *xl_pg_event_source_data(const xl_pg_event_view *event);
XL_PG_API void *xl_pg_connection_event_data(void *connection);
XL_PG_API int xl_pg_connection_set_event_data(void *connection, void *data);
XL_PG_API void *xl_pg_result_event_data(void *result);
XL_PG_API int xl_pg_result_set_event_data(void *result, void *data);
XL_PG_API int xl_pg_fire_result_create(void *connection, void *result);
XL_PG_API int xl_pg_make_empty_result(void *connection, int status, void **result, void **pin);
XL_PG_API int xl_pg_copy_result(void *source, void *source_pin, int flags, void **result, void **pin);
XL_PG_API void xl_pg_release_observer_pin(void *pin);

typedef struct xl_pg_result_attribute {
    const char *name;
    unsigned int table_id;
    int column_id;
    int format;
    unsigned int type_id;
    int type_length;
    int type_modifier;
} xl_pg_result_attribute;

/* On -1, keep name storage alive until the partially initialized result is cleared. */
XL_PG_API int xl_pg_set_result_attrs(void *result, const xl_pg_result_attribute *attributes, int count);
XL_PG_API int xl_pg_set_result_cell(void *result, int row, int column,
                                    const char *value, size_t length, int present);
XL_PG_API xstrview xl_pg_ssl_name(void *names, size_t index);
XL_PG_API int xl_pg_register_native_event(void *connection, void *procedure, const char *name, void *passthrough);
XL_PG_API void *xl_pg_native_connection_event_data(void *connection, void *procedure);
XL_PG_API int xl_pg_native_connection_set_event_data(void *connection, void *procedure, void *data);
XL_PG_API void *xl_pg_native_result_event_data(void *result, void *procedure);
XL_PG_API int xl_pg_native_result_set_event_data(void *result, void *procedure, void *data);

#endif

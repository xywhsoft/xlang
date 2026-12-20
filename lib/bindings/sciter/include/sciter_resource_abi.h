#pragma once

#include "sciter_functor_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_sciter_resource_view xl_sciter_resource_view;
typedef int (*xl_sciter_resource_handler)(const xl_sciter_resource_view *, void *);

int xl_sciter_archive_open(void *, const char *, size_t, void **);
int xl_sciter_archive_item(void *, const char *, size_t, void **, size_t *);
int xl_sciter_archive_close(void *);

int xl_sciter_set_resource_handler(void *, xl_sciter_resource_handler, void *, const xl_sciter_functor_owner *);
int xl_sciter_clear_resource_handler(void *);
unsigned xl_sciter_resource_code(const xl_sciter_resource_view *);
unsigned xl_sciter_resource_type(const xl_sciter_resource_view *);
int xl_sciter_resource_status(const xl_sciter_resource_view *, unsigned *);
int xl_sciter_resource_uri(const xl_sciter_resource_view *, void **, size_t *);
int xl_sciter_resource_bytes(const xl_sciter_resource_view *, void **, size_t *, int *);
int xl_sciter_resource_element(const xl_sciter_resource_view *, int, void **);
int xl_sciter_resource_supply(const xl_sciter_resource_view *, const char *, size_t);
int xl_sciter_resource_discard(const xl_sciter_resource_view *);
int xl_sciter_resource_request(const xl_sciter_resource_view *, unsigned, void **);

void xl_sciter_request_close(void *);
int xl_sciter_request_read(void *, int, unsigned, void **, size_t *);
int xl_sciter_request_info(void *, int, unsigned *, unsigned *);
int xl_sciter_request_element(void *, void **);
int xl_sciter_request_header(void *, int, const char *, size_t, const char *, size_t);
int xl_sciter_request_set_type(void *, int, const char *, size_t);
int xl_sciter_request_write(void *, int, unsigned, const char *, size_t);

#ifdef __cplusplus
}
#endif

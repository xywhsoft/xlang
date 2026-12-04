#pragma once

#include "../include/sciter_binding_abi.h"

struct SciterOperations;

struct SciterValue {
    const SciterOperations *ops;
};

struct SciterOperations {
    void *(*open)(const char *, int, int);
    void (*close)(void *);
    int (*html)(void *, const char *);
    int (*eval)(void *, const char *, int *);
    void (*show)(void *);
    void (*run)(void *);
    int (*eval_value)(void *, const char *, size_t, SciterValue **);
    int (*new_value)(void *, SciterValue **);
    void (*value_close)(SciterValue *);
    int (*value_type)(SciterValue *, unsigned *, unsigned *);
    int (*value_int)(SciterValue *, int *);
    int (*value_int64)(SciterValue *, int64_t *);
    int (*value_float)(SciterValue *, double *);
    int (*value_text)(SciterValue *, void **, size_t *);
    int (*value_bytes)(SciterValue *, void **, size_t *);
    int (*value_set_bytes)(SciterValue *, const char *, size_t, unsigned);
    int (*value_count)(SciterValue *, int *);
    int (*value_item)(SciterValue *, int, SciterValue **);
    int (*value_key)(SciterValue *, int, SciterValue **);
    int (*value_isolate)(SciterValue *);
};

extern const SciterOperations legacy_sciter;
extern const SciterOperations standard_sciter;

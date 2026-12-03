#pragma once

struct SciterOperations {
    void *(*open)(const char *, int, int);
    void (*close)(void *);
    int (*html)(void *, const char *);
    int (*eval)(void *, const char *, int *);
    void (*show)(void *);
    void (*run)(void *);
};

extern const SciterOperations legacy_sciter;
extern const SciterOperations standard_sciter;

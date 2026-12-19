#pragma once

#include "../include/sciter_resource_abi.h"

// The legacy and standard request tables have incompatible method signatures.
// Only the translation unit compiled against the originating SDK calls them.
struct xl_sciter_resource_view {
    unsigned code;
    unsigned type;
    unsigned status;
    explicit xl_sciter_resource_view(unsigned c, unsigned t, unsigned s) : code(c), type(t), status(s) {}
    virtual int uri(void **, size_t *) const = 0;
    virtual int bytes(void **, size_t *, int *) const = 0;
    virtual int element(bool, void **) const = 0;
    virtual int supply(const char *, size_t) const = 0;
    virtual int discard() const = 0;
    virtual int request(unsigned, void **) const = 0;
};

struct SciterRequestHandle {
    virtual void close() = 0;
    virtual int read(int, unsigned, void **, size_t *) = 0;
    virtual int info(int, unsigned *, unsigned *) = 0;
    virtual int element(void **) = 0;
    virtual int header(bool, const char *, size_t, const char *, size_t) = 0;
    virtual int set_type(bool, const char *, size_t) = 0;
    virtual int write(int, unsigned, const char *, size_t) = 0;
};

#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_lmdb_env xl_lmdb_env;
typedef struct xl_lmdb_txn xl_lmdb_txn;

const char *xl_lmdb_error(int code);
int xl_lmdb_open(const char *directory, long long map_size, int readonly, xl_lmdb_env **out);
int xl_lmdb_open_named(const char *directory, long long map_size, int readonly, int create_missing,
                       const char *names, size_t length, xl_lmdb_env **out);
void xl_lmdb_close(xl_lmdb_env *env);
int xl_lmdb_sync(xl_lmdb_env *env);
int xl_lmdb_copy(xl_lmdb_env *env, const char *directory, int compact);
int xl_lmdb_begin(xl_lmdb_env *env, int write, xl_lmdb_txn **out);
int xl_lmdb_begin_in(xl_lmdb_env *env, int write, const char *name, xl_lmdb_txn **out);
int xl_lmdb_select(xl_lmdb_txn *txn, const char *name);
int xl_lmdb_end(xl_lmdb_txn *txn, int commit);
int xl_lmdb_stat(xl_lmdb_txn *txn, long long *entries, long long *page_size);
int xl_lmdb_get(xl_lmdb_txn *txn, const char *key, size_t length);
int xl_lmdb_put(xl_lmdb_txn *txn, const char *key, size_t klen,
                const char *value, size_t vlen, int overwrite);
int xl_lmdb_del(xl_lmdb_txn *txn, const char *key, size_t length);
int xl_lmdb_move(xl_lmdb_txn *txn, int operation, const char *key, size_t length);
xbytesview xl_lmdb_result(xl_lmdb_txn *txn, int key);

#ifdef __cplusplus
}
#endif

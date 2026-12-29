#include <lmdb.h>
#include <cerrno>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <mutex>
#include <new>
#include <set>

#include "xl_lmdb.h"

namespace fs = std::filesystem;

struct xl_lmdb_env {
    MDB_env *db = nullptr;
    MDB_dbi main = 0;
    std::map<std::string, MDB_dbi, std::less<>> databases;
    fs::path directory;
    bool readonly = false;
    bool writer = false;
    bool closed = false;
    size_t active = 0;

    ~xl_lmdb_env() { if (db) mdb_env_close(db); }
};

struct xl_lmdb_txn {
    xl_lmdb_env *env = nullptr;
    MDB_txn *txn = nullptr;
    MDB_dbi dbi = 0;
    MDB_cursor *cursor = nullptr;
    MDB_val key{}, value{};
    bool write = false;
    bool positioned = false;

    void reset_cursor() {
        if (cursor) mdb_cursor_close(cursor);
        cursor = nullptr;
        positioned = false;
    }
};

namespace {
// LMDB forbids opening the same environment twice in one process.
// Closing an environment defers unmapping until its last transaction ends.
std::mutex registry_lock;
// Serialize DBI publication without keeping the transaction registry locked
// while another process may hold the environment's writer lock.
std::mutex open_lock;
std::set<xl_lmdb_env *> environments;
constexpr int duplicate = -40001;
constexpr int writer_busy = -40002;
constexpr int readonly = -40003;
constexpr int unknown_database = -40004;
constexpr int nonempty_target = -40005;

int select_database(xl_lmdb_txn *txn, const char *name) {
    const auto &databases = txn->env->databases;
    MDB_dbi dest = txn->env->main;
    if (!name) return EINVAL;
    if (databases.empty()) {
        if (*name) return unknown_database;
    } else {
        auto found = databases.find(name);
        if (found == databases.end()) return unknown_database;
        dest = found->second;
    }
    if (dest != txn->dbi) txn->reset_cursor();
    txn->dbi = dest;
    return 0;
}

int open_database(MDB_txn *txn, const char *name, unsigned options, MDB_dbi *out) {
    unsigned flags = 0;
    int rc = mdb_dbi_open(txn, name, options, out);
    if (!rc) rc = mdb_dbi_flags(txn, *out, &flags);
    if (!rc && flags) return MDB_INCOMPATIBLE;
    return rc;
}

void release(xl_lmdb_env *env) {
    if (env->closed && env->active == 0) {
        environments.erase(env);
        delete env;
    }
}

void finished(xl_lmdb_txn *t) {
    std::lock_guard<std::mutex> guard(registry_lock);
    if (t->write) t->env->writer = false;
    --t->env->active;
    release(t->env);
    delete t;
}

MDB_val span(const char *data, size_t size) {
    static char empty = 0;
    return {size, size ? const_cast<char *>(data) : &empty};
}
} // namespace

const char *xl_lmdb_error(int code) {
    if (code == nonempty_target) return "Backup directory must be empty";
    if (code == unknown_database) return "Database was not opened in this environment";
    if (code == duplicate) return "Environment already open";
    if (code == writer_busy) return "Write transaction already active";
    if (code == readonly) return "Read-only environment or transaction";
    if (code >= MDB_KEYEXIST && code <= MDB_LAST_ERRCODE) return mdb_strerror(code);
    return "LMDB system error";
}

int xl_lmdb_open(const char *directory, long long map_size, int read_only, xl_lmdb_env **out) {
    return xl_lmdb_open_named(directory, map_size, read_only, 0, nullptr, 0, out);
}

int xl_lmdb_open_named(const char *directory, long long map_size, int read_only, int create_missing,
                       const char *names, size_t length, xl_lmdb_env **out) {
    *out = nullptr;
    if (!directory || !*directory || map_size < 0 || (length && !names) ||
        (create_missing && (!length || read_only))) return EINVAL;
    try {
        auto env = std::make_unique<xl_lmdb_env>();
        std::string_view rest(names ? names : "", length);
        while (!rest.empty()) {
            auto end = rest.find('\0');
            if (end == 0 || end > 511 || env->databases.size() >= 1024) return EINVAL;
            if (!env->databases.emplace(std::string(rest.substr(0, end)), 0).second) return EINVAL;
            rest.remove_prefix(end + 1);
        }
        env->directory = fs::canonical(fs::u8path(directory));
        if (!fs::is_directory(env->directory)) return ENOTDIR;
        env->readonly = read_only != 0;
        std::lock_guard<std::mutex> opening(open_lock);
        {
            std::lock_guard<std::mutex> guard(registry_lock);
            for (const auto *other : environments)
                if (fs::equivalent(env->directory, other->directory)) return duplicate;
        }
        int rc = mdb_env_create(&env->db);
        if (!rc && !env->databases.empty()) rc = mdb_env_set_maxdbs(env->db, unsigned(env->databases.size()));
        if (!rc && map_size) rc = mdb_env_set_mapsize(env->db, static_cast<size_t>(map_size));
        if (!rc) rc = mdb_env_open(env->db, env->directory.u8string().c_str(),
                                   MDB_NOTLS | (read_only ? MDB_RDONLY : 0), 0600);
        if (rc) return rc;

        // Commit every DBI before publishing the environment. Aborting this
        // transaction rolls back all creations, including on a flag mismatch.
        MDB_txn *txn = nullptr;
        rc = mdb_txn_begin(env->db, nullptr, create_missing ? 0 : MDB_RDONLY, &txn);
        if (rc) return rc;
        rc = open_database(txn, nullptr, 0, &env->main);
        for (auto &entry : env->databases) {
            if (rc) break;
            rc = open_database(txn, entry.first.c_str(), create_missing ? MDB_CREATE : 0, &entry.second);
        }
        if (rc) {
            mdb_txn_abort(txn);
            return rc;
        }
        rc = mdb_txn_commit(txn);
        if (rc) return rc;
        std::lock_guard<std::mutex> guard(registry_lock);
        environments.insert(env.get());
        *out = env.release();
        return 0;
    } catch (const fs::filesystem_error &error) {
        return error.code().value() ? error.code().value() : EIO;
    } catch (...) { return ENOMEM; }
}

void xl_lmdb_close(xl_lmdb_env *env) {
    if (!env) return;
    std::lock_guard<std::mutex> guard(registry_lock);
    env->closed = true;
    release(env);
}

int xl_lmdb_sync(xl_lmdb_env *env) {
    return env->readonly ? readonly : mdb_env_sync(env->db, 1);
}

int xl_lmdb_copy(xl_lmdb_env *env, const char *directory, int compact) {
    if (!directory || !*directory) return EINVAL;
    std::string target;
    try {
        const auto folder = fs::canonical(fs::u8path(directory));
        if (!fs::is_directory(folder)) return ENOTDIR;
        if (!fs::is_empty(folder)) return nonempty_target;
        target = folder.u8string();
    } catch (const fs::filesystem_error &error) {
        return error.code().value() ? error.code().value() : EIO;
    } catch (...) { return ENOMEM; }

    {
        std::lock_guard<std::mutex> guard(registry_lock);
        if (!env || !environments.count(env) || env->closed) return EINVAL;
        // A regular LMDB copy briefly acquires the writer lock. A writer on
        // this thread would otherwise wait on itself. Keep readers usable.
        if (env->writer) return writer_busy;
        env->writer = true;
        ++env->active;
    }
    // The source remains mapped without holding the registry lock during I/O.
    const int rc = mdb_env_copy2(env->db, target.c_str(), compact ? MDB_CP_COMPACT : 0);
    std::lock_guard<std::mutex> guard(registry_lock);
    env->writer = false;
    --env->active;
    release(env);
    return rc;
}

int xl_lmdb_begin(xl_lmdb_env *env, int write, xl_lmdb_txn **out) {
    return xl_lmdb_begin_in(env, write, "", out);
}

int xl_lmdb_begin_in(xl_lmdb_env *env, int write, const char *name, xl_lmdb_txn **out) {
    *out = nullptr;
    {
        std::lock_guard<std::mutex> guard(registry_lock);
        if (!env || !environments.count(env) || env->closed) return EINVAL;
        if (write && env->readonly) return readonly;
        if (write && env->writer) return writer_busy;
        auto *t = new (std::nothrow) xl_lmdb_txn();
        if (!t) return ENOMEM;
        t->env = env;
        int rc = select_database(t, name);
        if (rc) { delete t; return rc; }
        t->write = write != 0;
        if (write) env->writer = true;
        ++env->active;
        *out = t;
    }
    // Another process can hold the writer lock. Never wait under registry_lock.
    int rc = mdb_txn_begin(env->db, nullptr, write ? 0 : MDB_RDONLY, &(*out)->txn);
    if (rc) {
        finished(*out);
        *out = nullptr;
    }
    return rc;
}

int xl_lmdb_select(xl_lmdb_txn *txn, const char *name) {
    return select_database(txn, name);
}

int xl_lmdb_end(xl_lmdb_txn *t, int commit) {
    if (!t) return 0;
    t->reset_cursor();
    int rc = 0;
    if (commit) rc = mdb_txn_commit(t->txn);
    else mdb_txn_abort(t->txn);
    finished(t);
    return rc;
}

int xl_lmdb_stat(xl_lmdb_txn *t, long long *entries, long long *page_size) {
    MDB_stat stats{};
    int rc = mdb_stat(t->txn, t->dbi, &stats);
    *entries = static_cast<long long>(stats.ms_entries);
    *page_size = stats.ms_psize;
    return rc;
}

int xl_lmdb_get(xl_lmdb_txn *t, const char *key, size_t length) {
    auto k = span(key, length);
    return mdb_get(t->txn, t->dbi, &k, &t->value);
}

int xl_lmdb_put(xl_lmdb_txn *t, const char *key, size_t klen,
                const char *value, size_t vlen, int overwrite) {
    if (!t->write) return readonly;
    t->reset_cursor();
    auto k = span(key, klen);
    auto v = span(value, vlen);
    return mdb_put(t->txn, t->dbi, &k, &v, overwrite ? 0 : MDB_NOOVERWRITE);
}

int xl_lmdb_del(xl_lmdb_txn *t, const char *key, size_t length) {
    if (!t->write) return readonly;
    t->reset_cursor();
    auto k = span(key, length);
    return mdb_del(t->txn, t->dbi, &k, nullptr);
}

int xl_lmdb_move(xl_lmdb_txn *t, int operation, const char *key, size_t length) {
    MDB_cursor_op op;
    switch (operation) {
        case 0: op = MDB_FIRST; break;
        case 1: op = MDB_LAST; break;
        case 2: op = MDB_SET_RANGE; break;
        case 3: op = MDB_NEXT; break;
        case 4: op = MDB_PREV; break;
        default: return EINVAL;
    }
    if (operation >= 3 && !t->positioned) return MDB_NOTFOUND;
    if (!t->cursor) {
        int rc = mdb_cursor_open(t->txn, t->dbi, &t->cursor);
        if (rc) return rc;
    }
    t->key = span(key, length);
    int rc = mdb_cursor_get(t->cursor, &t->key, &t->value, op);
    t->positioned = rc == 0;
    return rc;
}

// xlang copies these views before the next call or the end of the transaction.
xbytesview xl_lmdb_result(xl_lmdb_txn *t, int key) {
    const auto &data = key ? t->key : t->value;
    return {static_cast<const unsigned char *>(data.mv_data), data.mv_size};
}

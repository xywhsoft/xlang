/* appdb and sqlite are siblings in the SDK and in a restored xlpm project.
   Always use the header shipped with the sqlite dependency. */
#include "../../sqlite/third_party/sqlite3.h"

static int appdb_authorize(void *context, int op, const char *first, const char *second,
                           const char *schema, const char *trigger)
{
    (void)context;
    (void)schema;
    (void)trigger;
    switch (op) {
    case SQLITE_TRANSACTION:
    case SQLITE_SAVEPOINT:
    case SQLITE_ATTACH:
    case SQLITE_DETACH:
        return SQLITE_DENY;
    case SQLITE_PRAGMA:
        if (second && sqlite3_stricmp(first, "table_info") != 0 &&
            sqlite3_stricmp(first, "foreign_key_list") != 0 &&
            sqlite3_stricmp(first, "index_list") != 0)
            return SQLITE_DENY;
        break;
    }
    return SQLITE_OK;
}

int xl_appdb_protect(void *db)
{
    return sqlite3_set_authorizer((sqlite3 *)db, appdb_authorize, 0);
}

int xl_appdb_active(void *db)
{
    return !sqlite3_get_autocommit((sqlite3 *)db);
}

// Only the package's private, fixed transaction and version commands use this path.
int xl_appdb_control(void *handle, const char *sql)
{
    sqlite3 *db = (sqlite3 *)handle;
    int rc = sqlite3_set_authorizer(db, 0, 0);
    if (rc != SQLITE_OK) return rc;
    rc = sqlite3_exec(db, sql, 0, 0, 0);
    int reset = xl_appdb_protect(db);
    return rc != SQLITE_OK ? rc : reset;
}

// No active statement may retain the old schema across a restore.
int xl_appdb_idle(void *handle)
{
    sqlite3 *db = (sqlite3 *)handle;
    return sqlite3_get_autocommit(db) && !sqlite3_next_stmt(db, 0);
}

void *xl_appdb_backup_begin(void *destination, void *source)
{
    return sqlite3_backup_init((sqlite3 *)destination, "main", (sqlite3 *)source, "main");
}

int xl_appdb_backup_step(void *copy)
{
    return sqlite3_backup_step((sqlite3_backup *)copy, 32);
}

int xl_appdb_backup_pages(void *copy)
{
    return sqlite3_backup_pagecount((sqlite3_backup *)copy);
}

int xl_appdb_backup_left(void *copy)
{
    return sqlite3_backup_remaining((sqlite3_backup *)copy);
}

int xl_appdb_backup_finish(void *copy)
{
    return sqlite3_backup_finish((sqlite3_backup *)copy);
}

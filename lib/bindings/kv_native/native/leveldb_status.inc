// The C and C++ adapters are independent shared libraries. Borrow the SDK
// handles only for the synchronous call, while xlang holds the owners.
void XL_KV(prepare_open)(void *handle, int sync, void **owner, void **target)
{
    const XlLevelOpenOptions *options = handle;
    *owner = NULL;
    *target = NULL;
    XlKvDatabase *db = allocate_database();
    if (!db) return;
    allocate_database_io(db, sync);
    if (!db->read_options || !db->write_options) {
        XL_KV(close)(db);
        return;
    }
    db->dependencies = options->dependencies;
    xl_level_dependencies_retain(&db->dependencies);
    db->open_target.destination = &db->database;
    *target = &db->open_target;
    *owner = db;
}

void XL_KV(read_handles)(void *handle, void *options, void **database, void **settings)
{
    XlKvDatabase *db = handle;
    XlLevelReadOptions *read = options;
    *database = db->database;
    *settings = read ? read->native : db->read_options;
}

void XL_KV(snapshot_handles)(void *handle, void **database, void **settings)
{
    XlLevelSnapshot *snapshot = handle;
    *database = snapshot->database->database;
    *settings = snapshot->options;
}

void XL_KV(write_handles)(void *handle, leveldb_writeoptions_t *options, void **database, void **settings)
{
    XlKvDatabase *db = handle;
    *database = db->database;
    *settings = options ? options : db->write_options;
}

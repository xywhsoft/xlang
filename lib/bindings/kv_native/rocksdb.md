
## Column families

`openColumnFamilies(path, names, ...)` returns the database and its column family handles in the supplied order. For a writable open, include `default` and every existing family. `openColumnFamiliesReadOnly(path, names, ...)` accepts `default` plus a subset. Use `listColumnFamilies(path)` to discover the names. `Database.createColumnFamily(name)` creates a family and `Database.defaultColumnFamily()` opens a handle to the default family.

Each `ColumnFamily` supports counted-byte reads, writes, deletes and half-open range deletes. `Database.snapshot()` captures a read view for the default and named families. Iterators retain their originating database, family and snapshot. Closing any of those public handles releases its own reference. The underlying database and its lock remain live until the last dependent handle closes.

`WriteBatch` applies mutations atomically across families of one database. Omit the optional family to address `default`. The first named-family operation associates the batch with its database until `clear()` or `close()`.

Run `examples/column_families.xl` with a fresh `XLANG_KV_PATH` to try a cross-family batch and read its contents through a snapshot.

## Recovery

Use a fresh temporary directory prefix for `XLANG_KV_PATH` and run
`examples/recovery.xl`. It backs up the first value, writes a second value,
and verifies both through separate databases. Use new destinations for
restores. RocksDB can replace existing database files during a restore.

- `db.checkpoint()` retains the database until the checkpoint closes. Call
  `save(directory, logSizeForFlush=0)` for a consistent copy at save time.
- `db.flush(wait=true, family=null)` flushes the default or supplied column.
  `flushWal(sync=true)` flushes the write-ahead log. `latestSequence()` and
  `liveFiles()` report the sequence number and a snapshot of live SST files.
- Open `BackupEngine(directory)` or `BackupEngine(BackupOptions(directory), source)`.
  `BackupOptions.setEnvironment(storage)` selects a backup storage environment.
  `Environment(true)` uses in-memory storage. An open engine keeps its source
  and storage environments alive when their public handles close. Changes
  to options affect subsequent opens. Rate limits are bytes per second.
  Enabling `setDestroyOldData(true)` removes previous backups on open.
- `db.backup(engine, flushBeforeBackup=false)` saves the database. Call
  `engine.backups()` to get independent records with ID, Unix timestamp in
  seconds, bytes and file count. `verify(id)` checks an existing backup and
  `purge(keep)` removes older copies. `restore(id, directory)` and
  `restoreLatest(directory)` also take an optional WAL directory and
  `keepLogFiles` flag. Close the destination database before restoring.

The Windows 11.1.1 C API also provides `ExportMetadata(checkpoint, family, directory)`.
Exported files and metadata can outlive the source database. Import them with
`destination.importColumnFamily(name, metadata, moveFiles=false)`. Set
`moveFiles` only when the exported files can be consumed. The comparator name
and files can be copied to a new `ExportMetadata()`. Exported SST counts can
be zero even when keys are present. The Linux 9.11.2 C API lacks this export
and import interface.

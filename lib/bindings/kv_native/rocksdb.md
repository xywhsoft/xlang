
## Column families

`openColumnFamilies(path, names, ...)` returns the database and its column family handles in the supplied order. For a writable open, include `default` and every existing family. `openColumnFamiliesReadOnly(path, names, ...)` accepts `default` plus a subset. Use `listColumnFamilies(path)` to discover the names. `Database.createColumnFamily(name)` creates a family and `Database.defaultColumnFamily()` opens a handle to the default family.

Each `ColumnFamily` supports counted-byte reads, writes, deletes and half-open range deletes. `Database.snapshot()` captures a read view for the default and named families. Iterators retain their originating database, family and snapshot. Closing any of those public handles releases its own reference. The underlying database and its lock remain live until the last dependent handle closes.

`WriteBatch` applies mutations atomically across families of one database. Omit the optional family to address `default`. The first named-family operation associates the batch with its database until `clear()` or `close()`.

Run `examples/column_families.xl` with a fresh `XLANG_KV_PATH` to try a cross-family batch and read its contents through a snapshot.

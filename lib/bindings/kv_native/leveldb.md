
## LevelDB batches, snapshots, and iterators

- Create a `WriteBatch` to queue `put` and `remove` calls. `Database.write(batch)` commits the
  entire batch atomically using the database's sync setting. The batch is reusable after
  a write, and `clear` resets it. `append` copies another batch's operations in order.
- `Database.snapshot(verifyChecksums=false, fillCache=true)` captures a stable read view.
  Use `Snapshot.get` and `Snapshot.iterator` to read it. A snapshot and an iterator each
  keep the native database open. Release them before reopening its path.
- `Database.iterator(verifyChecksums=false, fillCache=true)` captures the visible keys at
  creation. It starts unpositioned. Call `first`, `last`, or `seek` before reading.
  `seek` uses LevelDB's lower-bound ordering. Check `valid` after each move and
  `checkStatus` after traversal. Calling `next`, `previous`, `key`, or `value` without a
  current entry raises an error. Each returned key or value owns one copy of the native
  slice so it remains readable after a move or close.
- `close` is idempotent. Close each child when finished. Coordinate closing a child
  or database with calls that use that same object. Coordinate mutation of a shared
  write batch or iterator with other calls on it.

Run `xl run examples/snapshot.xl` with `XLANG_KV_PATH` set to a fresh directory,
as for the basic example. It verifies that a snapshot and its iterator still see
the original bytes after a batch replaces the current value. The example prints
`leveldb snapshot ok` and releases its handles before returning.

## Options and maintenance

- `OpenOptions()` starts with LevelDB's defaults, including `createIfMissing=false`.
  Configure creation, exclusive opening, paranoid checks, buffer and block sizes,
  the maximum number of open files, block restart interval, maximum file size
  and compression, then pass the options to `open(path, options)`.
- Pass `ReadOptions` to `get` or `iterator` to control checksum verification and
  cache population. `setSnapshot(snapshot)` retains that snapshot until it is
  replaced, cleared by `setSnapshot()` or released by `close()`. An attached
  snapshot can only be used with its original database. An iterator keeps its
  captured view after its options are changed or closed.
- Pass `WriteOptions` to `put`, `remove` or `write` to select synchronous writes
  for that call. Coordinate closing or changing shared options with other calls
  that use them.
- `property(name)` returns null for an unknown property such as
  `leveldb.no-such-property`. `compact(start, limit)` accepts nullable bounds;
  `null` leaves a bound open and empty bytes select an actual empty key.
  `approximateSizes(starts, limits)` returns the estimated on-disk byte count
  for each corresponding pair of keys. The arrays must have the same length.
- `repair(path, options?)` and `destroyDatabase(path, options?)` run the upstream
  directory operations. Release the database, snapshots, iterators and any
  read options holding snapshots before operating on a path.
- `WriteBatch.visit(visitor)` visits operations in order. The callback receives
  a borrowed key, a borrowed value and an integer that is 1 for puts or 0
  for deletes. A delete has an empty value view. Save the `copy` property to
  retain bytes. A nonzero return stops further callback delivery and becomes
  the traversal result. The visitor cannot mutate, close or commit that batch.

Run `xl run examples/maintenance.xl` with `XLANG_KV_PATH` set to a fresh directory.
It configures the database, writes data, compacts its files, and queries a range
estimate and statistics. It prints `leveldb maintenance ok`.

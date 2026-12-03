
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

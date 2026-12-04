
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

## Open-time dependencies and native providers

`Cache(capacity)`, `Environment()` and `FilterPolicy(bitsPerKey)` create a
shareable LRU cache, a default environment handle and a Bloom filter. An explicit
environment can report its upstream test directory with `testDirectory()`.
An `OpenOptions` instance retains each resource set on it. Every database keeps
its own references to the selected resources at open. Replacing an option or
closing the original handles and options leaves earlier databases usable.
The retained objects are released after the last database reference, including
references held by its iterators and snapshots.

`Comparator(ComparatorProvider)`, `FilterPolicy(FilterProvider)` and
`Logger(LoggerProvider)` accept native providers with the exact signatures in
`include/leveldb_dependencies_abi.h`. The provider descriptor is read during
construction. A successful construction takes ownership of its state, including
the obligation to call its destructor exactly once. Keep the provider's native
code loaded through that destructor. Comparators and filters must work on
LevelDB's background threads. The comparator name and ordering must match when
reopening the database. Filter output must be allocated with a C allocator
compatible with the linked LevelDB's `free`. The logger provider supplies a
valid `leveldb_logger_t*` from its matched native SDK. The LevelDB 1.23 C API
offers the logger setter and leaves logger construction to a native provider.
`setFilterPolicy()` and `setLogger()` clear those dependencies for future opens.
Coordinate mutation or closing of shared options with calls that use them.

Run `xl run examples/dependencies.xl` with `XLANG_KV_PATH` set to a fresh
directory. It closes the resource handles and the open options, then uses
the database and prints `leveldb dependencies ok`. Use
`tools/check_leveldb_providers.py --cli <xl> --package-root <packages> --sdk-headers <1.23/include>`
to build the matched C++ test provider and verify callback delivery and final
release in JIT and standalone AOT.

## Standalone tables and files

The LevelDB stage command accepts the matching SDK include directory with its
public C and C++ headers. A separate C++ module links to the same LevelDB
library. The pinned Windows build compiles this module for UCRT.

- `WritableFile(path, append=false)` opens a new or appendable file. Use its
  `append`, `flush`, `sync`, and `close` methods to inspect native status.
  `SequentialFile.read` and `RandomAccessFile.read` return a status and optional
  bytes. A successful read at EOF returns empty bytes. Sequential files also
  support `skip`.
- Use `tableOptions()` to initialize the native default table settings.
  `TableBuilder(file, options?)` writes entries in ascending binary key order.
  `add` rejects duplicate or out-of-order keys before writing. Inspect
  `numEntries`, `fileSize`, and `status` during a build. Use `finish` before
  closing the file, or `abandon` if discarding the result. Closing the builder
  while active implicitly abandons it. Decreasing the restart interval flushes
  the current block before the new setting takes effect.
- `Table(file, size, options?)` opens a standalone table through a
  `RandomAccessFile`. Use `fileSize(path)` to obtain the byte extent.
  `Table.iterator` supports checksum verification and cache population.
  An iterator pins its table, which pins the underlying file. Returned keys
  and values are independent copies. Use `approximateOffsetOf` for byte
  estimates and `dumpFile(path, destination)` for LevelDB's textual dump.
- `Status.code` provides the native category and `detail` preserves the exact
  bytes of the native status string, including embedded NULs. Constructor
  failures raise `RuntimeError`. `makeStatus` creates a native status snapshot
  with the corresponding LevelDB constructor.

Run `xl run examples/table.xl` with `XLANG_KV_PATH` set to a fresh
directory to write a table and read it back. The example prints
`leveldb table ok`. It creates files only inside that directory.

## Default environment

- `Environment.fileExists`, `children`, `createDir`, `removeDir`,
  `removeFile`, `renameFile`, and `fileSize` use LevelDB's default filesystem.
  `children(path)` returns a status and an array of independent relative name
  bytes. It keeps the engine's order and entries, including any dot entries.
  On Windows those bytes are UTF-8 converted from the native file code page.
  On Linux they are the original filename bytes.
- `writeFile(path, bytes)` and `readFile(path)` use the native whole-file
  helpers with explicit byte lengths. `readFile` returns a status and optional
  bytes. Empty files produce empty bytes. For incremental I/O, use
  `newSequentialFile`, `newRandomAccessFile`, `newWritableFile`, or
  `newAppendableFile`.
- `lockFile(path)` returns an owning `FileLock` or raises `RuntimeError`.
  Acquisition returns immediately when the file is already locked.
  `release()` returns the native status and retains the acquired lock after
  an unlock error so the operation can be retried. Repeated successful releases
  are safe. Destruction attempts to unlock any remaining lock. Coordinate
  concurrent releases of the same object. Locking can create a file, and
  releasing the lock leaves that file in place.
- `newLogger(path)` returns an owning `FileLogger`. `writeLine(message)`
  passes literal text to `Logger::Logv`. The native method supplies its normal
  formatting and has no I/O status. `close()` releases the logger. Coordinate
  close with any concurrent writes. Database logger injection through
  `OpenOptions.setLogger` continues to use the separate `LoggerProvider` API.
- `nowMicros()` reads the engine clock in microseconds.
  `sleepForMicroseconds(n)` delays the calling thread.

Set `XLANG_KV_PATH` to a fresh directory path and run
`xl run examples/environment.xl` for a binary read/write, lock, and log
example. It prints `leveldb environment ok`.

## Batch copies and iterator cleanup

- `WriteBatch(source)` copies the buffered operations into a fresh native
  batch using LevelDB's append. The batches can be modified and closed
  independently. Use `Database.write(copy)` to commit the copied operations.
- `emptyIterator()` returns an unpositioned `NativeIterator` with OK status.
  `errorIterator(code, first, second=b"")` returns an unpositioned iterator
  carrying the specified native status. Inspect `status()` for the category
  and exact message bytes. Position-dependent methods raise on an
  unpositioned iterator.
- Database, snapshot, table, and standalone iterators accept
  `registerCleanup(callback, first=null, second=null)`. The callback receives
  the two pointer values when the iterator closes. Keep any referents alive
  through that call. LevelDB controls the cleanup order. Multiple
  registrations remain independent. Closing again does not invoke them
  again. Use explicit `close()` when a callback captures its own iterator.
- Standalone and table iterators register with their C++ iterator directly.
  Database and snapshot iterators use an auxiliary native iterator created
  on the first registration. It runs user cleanup after the C iterator has
  been destroyed and before releasing the database reference. An exception
  from a cleanup callback propagates through explicit `close()` after the
  registered callbacks have run.

Set `XLANG_KV_PATH` to a fresh directory path and run
`xl run examples/iterators.xl`. The example prints `leveldb iterators ok`.
For staging outside the repository runtime layout, pass `--runtime-include`
with the target xlang SDK's include directory so the callback ABI matches.

## Background work

- `Environment.schedule(work, argument=null)` queues a callback in LevelDB's
  default environment. `startThread(work, argument=null)` starts a detached
  native thread. The callback receives the pointer argument once. Coordinate
  shared data with the usual concurrency primitives and keep any pointer
  referent alive through the callback.
- A submission retains the closure until the callback returns. Closing
  the `Environment` handle leaves already submitted work active. A background
  callback error reaches xlang's pending callback error channel and can be
  delivered at a later checked call. Use an event or another synchronization
  primitive to observe completion of application work.
- The first submission to LevelDB makes its native adapter and dependencies
  resident until process exit. LevelDB 1.23 keeps the default scheduler thread
  alive. If its native scheduler throws while allocating a queue entry or
  starting its worker, the binding releases the rejected callback. The pinned
  implementation may leave the scheduler mutex locked after that failure.
- `testDirectoryStatus()` returns the native status and optional directory
  bytes. On Windows those bytes are UTF-8 from the active file code page.
  On Linux they are the original directory bytes.

Set `XLANG_KV_PATH` to a fresh directory path and run
`xl run examples/background.xl`. It waits for the scheduled file write and
prints `leveldb background ok`. Run
`python tools/check_leveldb_background_loader.py --package-root <packages>`
to verify native callback retention and residency across a loader close.

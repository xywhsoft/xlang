# MongoDB

This package uses the official MongoDB C Driver and libbson 2.5.10. Run
`xl run examples/query.xl` with `XLANG_MONGODB_URI` set to a reachable server.
`examples/aggregate.xl` groups an orders collection by category.
`examples/bson.xl` works offline.

## Documents

`Document()` creates an empty BSON document. Pass Extended JSON to
`Document(json)` or validated wire bytes to `Document.fromBytes(data)`.
`toBytes()` returns an independent copy. `toJson()` returns canonical
Extended JSON and `toJson(true)` returns relaxed Extended JSON.

Use the typed append methods for the exact BSON representation. In particular,
`appendDecimal128` accepts decimal text and `appendInt64` preserves integers
above 2⁵³. Omit the ObjectId value to generate a new one. A BSON array uses
consecutive keys starting at "0". `Document("[1,2]")` creates those keys.
`appendArray` validates them before copying. Text values may contain NUL
bytes. Field names and C string arguments may not.

`fields()` takes a BSON snapshot. It works after the original is closed or
modified. Call `next()` before reading a key, kind or typed value. A mismatched
type raises `ValueError`. Nested values, strings and binary payloads returned to
xlang are independent copies. `appendField` copies the current value, retaining
its type, under the supplied key. See `test/bson.xl` for all BSON value types.

## Commands and collections

`connect(uri)` creates a synchronous client. Server selection starts at
the first operation. Use URI options such as `serverSelectionTimeoutMS` to
control selection. Use a connection and its child objects from one thread.
Raw handles are borrowed for native interoperation and must never be freed
by callers. Do not use a handle after closing its owner.

- `command`, `insertOne`, `insertMany`, `updateOne`, `updateMany`,
  `replaceOne`, `deleteOne`, `deleteMany`, `countDocuments` and
  `estimatedDocumentCount` accept optional Extended JSON options.
  `insertMany` validates a nonempty array before sending any writes.
- `findOne` returns a single `Reply`. `find` and `aggregate` return a cursor.
  Use options for projection, sort, skip, limit and batch size where supported.
  A returned cursor retains its client even after the parent is closed.
- `insertDocument`, `findDocuments` and `cursor.readInto(target)` pass BSON
  without JSON conversion. Reading copies one row into reusable storage.
  `Reply.count` is 1 for a document, 0 for an empty batch and -1 for an error.
  An empty batch leaves the target unchanged.
- Check `Reply.ok()` first. A successful read with no result has a null
  `document`. Counts are signed 64-bit values in `count`. Failures preserve
  the driver domain, code, message and any returned error document, including
  partial results for unordered writes. Replies outlive the client.
  Invalid object state and failed handle creation raise exceptions.
  Inspect each cursor result for errors since the driver can defer a query.

## Pool, sessions and streams

`Pool(uri).tryAcquire()` returns a client or null if the pool is exhausted.
Set `pool.maxSize(n)` before acquiring clients. The wrapper is single-threaded.
An acquired client returns to the driver pool after it and all dependent
sessions, buckets and cursors are released. Closing a pool prevents further
checkout and leaves active clients usable.

`client.startSession()` returns a session-bound connection. Issue operations on
that object, including `startTransaction()`, `commitTransaction()` and
`abortTransaction()`. A parent client does not implicitly join the session.
The driver aborts an unfinished transaction when the session is released.
Use a replica set or compatible cluster. Retry decisions belong to the caller.

`watch(database, collection, pipeline, options)` returns a change stream.
A successful null batch can be temporary. Set `maxAwaitTimeMS` to bound an
individual poll. `resumeToken()` returns the current token as Extended JSON.
See `test/changes.xl` for the `resumeAfter` option.

## GridFS

Use `Bucket(client, database, options)` with an ordinary client. An upload
accepts byte chunks through `write`. Check both the status and byte count.
Call `finish()` explicitly to save the file and obtain a document containing
its generated `_id`. Closing an unfinished upload attempts to abort it.
Call `abort()` explicitly to check cancellation errors. Server errors during
a final write can leave orphaned chunks under the upstream GridFS rules.

`bucket.find()` returns a metadata cursor. Pass a document containing `_id`
to `download` or `deleteFile`. Downloads return up to the requested size as
bytes. Empty bytes indicate end of file. Streams retain their bucket.
See `test/gridfs.xl` for chunk boundaries, cancellation and cleanup.

## Verification

Use a fresh writable database for integration testing. Set
`XLANG_MONGODB_URI`, `XLANG_MONGODB_TEST_DB` and, for manually run tests,
`XLANG_MONGODB_TEST_COLLECTION` to a new alphanumeric collection name.
Tests create and drop their own collections. The repository checker assigns
a unique collection. Set `XLANG_MONGODB_REPLICA_SET=1` to include the session
and change stream tests on a replica set.

The bridge stays resident to preserve libmongoc's process-wide lifetime.
The shipped driver uses Schannel on Windows and system OpenSSL on Linux.
SASL, client-side encryption and Snappy, Zstandard and zlib compression
are disabled in the pinned build.

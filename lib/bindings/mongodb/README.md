# MongoDB

`mongodb` uses the official MongoDB C Driver and libbson. `connect(uri)`
creates a synchronous client and server selection starts with the first
operation. Set `serverSelectionTimeoutMS` and other driver options in the URI.

`command`, `insertOne` and `findOne` accept Extended JSON. `Reply.document`
contains canonical Extended JSON after a successful operation. A successful
lookup with no matching document returns a null document. Check `Reply.ok()`
to distinguish this from a driver error. Driver failures preserve the native
error domain, code and message. A reply remains usable after closing the
connection. Use each connection from one thread at a time.

The native provider stays loaded once initialized, which preserves libmongoc's
required process-wide lifetime when an embedded xlang context is released.

Run `xl run examples/query.xl` with `XLANG_MONGODB_URI` set to a reachable
instance. For `test/integration.xl` set `XLANG_MONGODB_TEST_DB` to a dedicated,
empty writable test database. The test creates and drops its own collection.

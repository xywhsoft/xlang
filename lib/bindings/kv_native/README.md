# @ENGINE@

This package uses the upstream @ENGINE@ C API. The upstream engine is built as a native library for the target platform.

- `@ENGINE@.open(path, createIfMissing=true, exclusive=false, syncWrite=false)` opens one local database directory.
- `Database.put(key, value)`, `get(key)` and `remove(key)` take counted `bytes`. A missing key returns `null`. Embedded NULs and empty values remain data.
- `close()` is idempotent. Values already returned from `get()` retain their own storage after the database closes. Calls on a closed database raise `RuntimeError`.

The bridge reuses the native options for the lifetime of a database. A read allocates a small status carrier. The native value buffer is transferred to xlang rather than cloned at that boundary. The database directory is owned by the caller. Coordinate calls that close an instance with any concurrent users of that instance.

On Windows the upstream storage engine uses the active Win32 file code page. The bridge converts xlang paths to that encoding and rejects paths that cannot be represented exactly. On Linux paths are passed to the engine as UTF-8.

## Example

Build the package with `tools/stage_kv_extlib.py` and put its parent directory in `XLANG_PACKAGE_PATH`. Set `XLANG_KV_PATH` to an unused directory under the caller's temporary directory, then run `examples/basic.xl` with `xl run`. The example reopens the database and prints `@ENGINE@ persistence ok`. The caller may remove the test directory after the process exits.

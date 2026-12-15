# webview

Standalone browser windows powered by upstream webview 0.12.0. Import
`webview` to open a native top-level window with its own event loop. XUI
continues to provide and maintain its separate embedded `xui.WebView`.
The package depends on the system WebView2 runtime on Windows and GTK 3 with
WebKitGTK 4.1 on Linux.

`Window` provides title, sizing, navigation, inline HTML, initialization and
evaluation of JavaScript, and a blocking event loop. Use `bind` and `unbind`
to manage named JavaScript functions individually, or `runWith` to register
one for the duration of the event loop. Each handler receives an opaque
request ID and a JSON array of arguments. `reply` returns a JSON value, and
`replyStatus` accepts the integer status defined by the upstream API. Calling
`stop` ends the loop.

`bindSync(name, handler)` takes a function from the JSON argument array to
a JSON result string. The binding replies automatically with status zero,
as in the upstream C++ synchronous overload. An empty result yields JavaScript
`undefined`. Use `bind` for a delayed reply or to reject a promise. A callback
exception stops the loop and propagates to the xlang caller of `run` or
`runWith`. A callback can unbind itself and register a new function under
the same name. The new binding survives the end of `runWith`.

Use `Window.tryCreate()` to get `null` when the platform backend cannot
create a window. It accepts the same debug and host arguments as `Window`.
`titleStatus`, `sizeStatus`, `navigateStatus`, `htmlStatus`, `initStatus`,
`evalStatus`, `bindStatus`, `bindSyncStatus`, `unbindStatus`, `dispatchStatus`, `runStatus`,
`stopStatus`, `closeStatus`, and `returnStatus` expose the operation's
`c_int` status. `returnStatus` takes a separate JavaScript promise status.
An empty reply resolves or rejects with `undefined`. The default reply
is JSON `null`.

`bindStatus` and `unbindStatus` accept an empty JavaScript property name
(`window[""]`). Duplicate binding and missing unbinding return
`WEBVIEW_ERROR_DUPLICATE` and `WEBVIEW_ERROR_NOT_FOUND` respectively.
Both satisfy `succeeded` as defined by upstream. The status methods
return `WEBVIEW_ERROR_INVALID_STATE` for a closed window or an attempt
to run again or close during an active loop. Embedded NUL characters and
invalid size hints return `WEBVIEW_ERROR_INVALID_ARGUMENT`.

Use `Window(host=...)` to embed the browser in an existing HWND or GtkWindow.
The application owns the host and its GUI loop. On Windows initialize the
host thread as a COM single-threaded apartment before creating the browser.
`nativeWindow` and `nativeHandle` return borrowed, platform-specific handles.
`tryNativeHandle(kind)` returns null for an unknown kind or closed window.
Use `version()` to query the linked library and the six `WEBVIEW_VERSION_*`
constants to inspect the SDK version used for the binding.

Create, use and close the window on the application's main GUI thread.
`dispatch` schedules an action on that thread. Workers may call `stop`.
On Win32 a stop outside a GUI callback queues a cancellable termination
on the window thread. Its status describes submission. Producers must finish
submitting actions before the window is closed. Closing releases pending
actions, and unbinding releases the registered closure after any invocation
already in progress. Keep the window alive through its GUI loop and close it
explicitly when callbacks capture the window. Register a binding only on
content you trust to call the native handler.

Run `examples/window.xl` for a complete window and `test/integration.xl` to
verify multiple bindings, dispatch, a JavaScript promise round-trip and
callback retirement. `test/embedding.c` uses a caller-owned native window
to check that closing the browser preserves the host and retires pending
dispatch. It also checks callback ownership after retention fails, a
duplicate binding is refused, and the original binding is removed.
The native fixture links the package bridge and the platform
GUI libraries (`ole32` on Windows and `gtk+-3.0` on Linux). A native display
or Xvfb is required for these tests on Linux. `test/status.xl` exercises
native status codes, invalid arguments, and JavaScript promise results.
Run `examples/synchronous.xl` for a JSON round trip with automatic replies.
`test/worker.xl`, `test/callback_errors.xl`, and `test/binding_scope.xl` cover
worker dispatch and stop, exception propagation and binding replacement.

From the repository root use the following commands with the staged package
parent directory, the release CLI and the webview 0.12.0 SDK include root.

```sh
python tools/check_native_extlib.py webview --cli "$CLI" --package-root "$PACKAGES"
python tools/check_webview_host.py --cli "$CLI" --package-root "$PACKAGES" --headers "$HEADERS"
```

The second command builds a temporary test-only host for `test/hosted.xl`
and `test/unavailable.xl`. It runs a caller-owned GUI loop and separately
induces creation failure using COM MTA on Windows or no display on Linux.
It also compiles `test/embedding.c` against the staged bridge and
`test/slot_lifetime.c` against the binding source. The latter injects
allocation, callback retention and unbind failures and delayed delivery.
Use GCC and the platform GUI development libraries for these native tests.

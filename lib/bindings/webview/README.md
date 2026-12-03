# webview

Standalone browser windows powered by upstream webview 0.12.0. Import
`webview` to open a native top-level window with its own event loop. XUI
continues to provide and maintain its separate embedded `xui.WebView`.
The package depends on the system WebView2 runtime on Windows and GTK 3 with
WebKitGTK 4.1 on Linux.

`Window` provides title, sizing, navigation, inline HTML, initialization and
evaluation of JavaScript, and a blocking event loop. `runWith` installs one
named JavaScript function for the lifetime of that loop. The handler receives
an opaque request ID and a JSON array of arguments. Reply with a JSON value
through `reply`. Calling `stop` ends the loop. Create, use and close the window
on the application's main GUI thread. Register a binding only on content you
trust to call the native handler.

Run `examples/window.xl` for a complete window and `test/integration.xl` to
verify a JavaScript promise round-trip. A native display or Xvfb is required
for these tests on Linux.

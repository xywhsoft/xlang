# sciter

Two windowed Sciter engines are supported by this binding. Use
`Window(enginePath, true)` for the classic TIScript SDK with ABI 9 or
`Window(enginePath)` for the modern JavaScript SDK with ABI 10. Supply
the absolute path to the correct engine from the SDK for your platform.
Each bridge translation unit uses its matching SDK headers and validates
the API table version before making calls.

Create and use windows on the main GUI thread. Use `html` to load a page
and `evalInteger` to retrieve an integer script result. Call `run` to
show the native window and enter that engine's event loop until it closes.
The classic Linux engine uses GTK 3 and the modern Linux engine supplies
its own windowing layer.

The qualification examples use `sciter-legacy.engine` and
`sciter-standard.engine` in the directory given by `XLANG_SCITER_ENGINES`.
Copy the matching original SDK engine bytes to those names for local tests.
Follow the respective Sciter SDK license and attribution terms when
distributing an application.

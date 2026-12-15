# imgui

The package embeds Dear ImGui 1.92.5 and Dear Bindings 0.29. It produces CPU
draw data. The host supplies the platform and renderer. Use a single GUI
thread and keep the same allocator throughout each context's lifetime.

Run `xl run examples/frame.xl` for the minimal frame or
`xl run examples/widgets.xl` for plots, checkboxes, sliders and color editing.
Both examples work without a display. Widgets return the new value. Save it
for the next frame. Use `imgui.ImGui_IsItemEdited()` immediately after the
widget to query edits.

## Context and frames

Create a `Context` and submit `mousePosition`, `mouseButton`, `mouseWheel`,
`focus`, `key` and UTF-8 `addText` events before `newFrame`. Use ImGui key
constants such as `ImGuiKey_A` and `ImGuiMod_Ctrl`. Native scancodes and
mouse aliases are invalid here. Context methods select their own context.
Call `makeCurrent()` before mixing in native calls after a context switch.

Pair every `beginWindow` with `endWindow` even when the window is hidden.
Use `cancelFrame()` to unwind windows opened by the managed API and discard
the frame after an exception. Balance raw scopes yourself first. Use
`render()` to finish a balanced frame. Never call the raw frame, end-window
or destroy functions to manage an object owned by `Context`.

`plotLines` and `histogram` accept synchronous xlang functions of type
`Sample`. They can request an index more than once. Keep sampling pure.
An exception propagates after the native call returns. Closing or reentering
the same managed context from a sampler raises `RuntimeError`.

## Generated API

`src/binding.xl` lists the active C functions, constants, scalar aliases and
types generated from the pinned SDK. Names match `include/dcimgui.h`.
Use `vec2` and `vec4` to construct vectors. Pass promoted C arguments such as
`c_int` and `c_double` to formatted functions. The V variants build a local
`va_list` from the supplied arguments. Use `text` for untrusted plain text.

The default string declarations accept xlang strings and copy returned
C strings. Text ranges use one string with its byte length. Combo lists
need a NUL after each item, including the last. An unterminated list returns
false. Append `Raw` to a function with C string arguments or results to use
borrowed `CString?` pointers, including nullable and explicit end pointers.
Use stable native storage for any retained string. Keep callback code,
callback data and retained input buffers alive for the documented C lifetime.
Native callback types accept matching function pointers. Only the managed
plot helpers adapt xlang closures.

A native handle only borrows its address. Use the matching native release
function for allocations you own. Never free an IO, style, font, vector or
draw object obtained as a borrowed view. `io()` is valid up to context close.
`drawView()` and `drawData()` return typed and raw views of the rendered
frame. They and all nested views expire at the next frame or context close.
Only the counters from `render()` are independent snapshots. A vector's
`_At` helper returns null out of bounds. Data may move when a vector changes.
The pointer read/write helpers require valid typed storage and a valid index.
The raw API obeys upstream assertions and does not validate stale pointers.

See `test/abi.xl` for styles, settings, IDs, tables and storage, `test/draw.xl`
for vertices, indices and draw commands, `test/input.xl` for input across
frames, and `test/lifetime.xl` for error recovery and callback lifetimes.

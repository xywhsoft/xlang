# sciter

Two windowed Sciter engines are supported by this binding. Use
`Window(enginePath, true)` for the classic TIScript SDK with ABI 9 or
`Window(enginePath)` for the modern JavaScript SDK with ABI 10. Supply
the absolute path to the correct engine from the SDK for your platform.
Each bridge translation unit uses its matching SDK headers and validates
the API table version before making calls.

Create and use windows and their values on the main GUI thread. Use `html` to
load a page and `evalInteger` to retrieve an integer script result. Call `run` to
show the native window and enter that engine's event loop until it closes.
The classic Linux engine uses GTK 3 and the modern Linux engine supplies
its own windowing layer.

`Window.loadFile(path)` takes an absolute path or a URL accepted by the
selected engine. `loadHtml(content, baseUrl?)` accepts a string or bytes
and passes the byte length directly. Use a base URL to resolve relative
resources and `setHomeUrl(url)` to set the engine's `sciter:` resource base.
For Windows drive paths, the classic engine accepts local URLs in the form
`file://C:/path/page.htm`.

Call `setMediaType` before loading the document. `setCss(css, baseUrl?, media?)`
replaces the current document stylesheet. `setMediaVars(value)` accepts a
map built by the same window. `setOption(option, value, engineWide?)` passes
the SDK's pointer-width option operand. Select `engineWide=true` when the
SDK requires a null window handle. Pointer-valued options follow the selected
SDK's argument and lifetime requirements.

`ppi`, `minWidth`, `minHeight`, and `engineVersion` return the SDK's display
metrics, layout measurements, and version components. `state`, `setState`,
`activate`, `placement`, and `setPlacement` use the standard engine's
window control API and return `UNSUPPORTED` with the classic engine.
Placement coordinates and sizes are in physical pixels. Pass
`PLACEMENT_POSITION` or `PLACEMENT_SIZE` to change either independently.
Window methods return `REJECTED` when the upstream boolean operation returns
false. Standard window commands keep the SDK's signed native result beside
the binding status.

`Window.rootElement()`, `focusElement()`, `elementAt(x, y)`, and
`elementByUid(uid)` return an SDK DOM status and an optional `Element`.
Element indexes count child elements. `Element.asNode()` gives access to
`DomNode` traversal, where child and sibling operations include text and
comment nodes. The binding preserves the SDK's status for a missing node
or an incompatible cast. Text setters take UTF-8, including supplementary
characters, and text getters handle a successful empty value.

Each returned handle holds its own SDK reference. Release it with `close()`
or let xlang release it when the object is destroyed. Starting an explicit
document load through `html`, `loadHtml`, or `loadFile` releases the old
handles for that window. Closing the window also releases its handles.
Operations on retired wrappers return `CLOSED`. Use the GUI thread for DOM
access and destruction.

`Element.attribute`, `attributeName`, and `attributeValue` return the SDK
status and optional text. An empty attribute returns an empty string, and a
missing name returns the SDK status with null. Set an attribute to `null`
to remove it. `clearAttributes()` removes all attributes. `style` and
`setStyle` map the SDK's CSS property access.

`Element.html(outer?)` returns the SDK serializer's UTF-8 bytes.
`setHtml(content, where?)` accepts UTF-8 strings or source bytes and maps
all six SDK placement modes. The default replaces the element's contents.
An empty input to `setHtml` returns the SDK's invalid parameter status.
Use `setText("")` to empty an element. Previously retained children keep
their own SDK references when a subtree is replaced.

`Element.select(selector, visitor)` uses the SDK's wide selector entry for
`string` and its narrow entry for `bytes`. Return zero from the visitor to
continue or a nonzero value to stop. The SDK element reference stays live
during the callback. `ElementView` expires when that callback returns, and
`Element.retain(view)` acquires an independent element reference.
Use `viewElementTag`, `viewElementText`, or `viewElementAttribute` to read
the borrowed element. `selectParent(selector, depth?)` includes the starting
element and uses a depth of zero to search through the root.

`Window.newElement`, `newTextNode`, and `newCommentNode` create detached
DOM objects. `Element.clone()` makes a detached deep copy. `insertInto()`
accepts an element parent and optionally an index. Out-of-range indexes
append, using the positive index range supported by the SDK. `detach()`
removes the element from its parent. `deleteElement()` also finalizes its
behaviors. Existing owned references remain usable as the SDK permits.

`DomNode.insert(where, child)` maps the four `NIT_*` positions.
`remove(finalize?)` defaults to finalizing the node. The native insert
status still applies to a node detached with `remove(false)`. A successful
move between windows of the same engine transfers owned references to
the destination document, including references to nodes in the moved
subtree. Handles from different engines return `WRONG_ENGINE`.
Insertion that would create a cycle returns `SCDOM_INVALID_PARAMETER`.

`Element.state()` returns the full SDK state mask. `setState(setBits,
clearBits, updateView?)` applies masks, and `visible()` and `enabled()`
query the SDK's visibility and enabled state. `location(area?)` returns
signed rectangle edges in the requested coordinate space. Combine the box
and reference flags, then add `AS_PPX` to request physical pixels from the
standard engine. The classic engine reports `UNSUPPORTED` for that flag.
`intrinsicWidths()` and `intrinsicHeight(width)` return the SDK layout
measurements.

`scrollInfo()` returns the scroll position, viewport and content size.
`setScrollPosition()` sets coordinates and `scrollToView()` uses native
scroll flags. `update(true)` can apply a pending scroll before measuring.
`refresh(area)` requests repaint of a rectangle, and `setCapture()` pairs
with `releaseCapture()`. `nativeWindow(rootWindow?)` returns a borrowed
platform handle. Pass an element from the same window to
`Window.setHighlightedElement()` to highlight it. Omit the element to
clear the highlight.

`Window.subscribe(handler, mask?)` and `Element.subscribe(handler, mask?)`
register persistent DOM listeners. Keep the returned `EventSubscription`
to query its state or detach it with `close()`. Element listeners follow a
subtree moved to a different window of the same engine. Window listeners
survive document reload. Closing the window releases its listeners and
their captured xlang values.
If the initialization callback fails, the owning subscription is released
while the error is propagated to the caller.

`EventView` is only valid during the callback. Its typed readers cover
initialization, behavior, timer, mouse, key, focus, scroll, gesture and drag
exchange events. The standard SDK's gesture record contains coordinates.
`legacyGesture()` reads the extra flags, time, displacement and scale or
angle available in the classic SDK. Use `*_KEY_PRESSED` with the classic
engine and `KEYBOARD_STATE_*` with the standard engine.
`Element.fromEventListener`, `fromEventTarget`, `fromEventSource` and
`fromEventDragging` retain independent element references.
`Value.copyFromEvent` copies the behavior or drag payload, and `eventName`
returns the SDK name when available.
Return zero to leave normal event propagation enabled or a nonzero
value to mark a behavior event as handled.

`sendEvent` dispatches synchronously and returns whether a handler
consumed it. `postEvent` queues delivery. `fireEvent` additionally accepts
a name and an SDK value from the same window. Use `CUSTOM` for a named
event and pass `post=true` to queue it. The engine retains the queued name
and value, so callers may release them after a successful post. During
synchronous delivery the value stays pinned and attempts to mutate it
report `BUSY`. When the source is omitted it defaults to the receiver.
An explicit null source preserves the native behavior. The classic engine
accepts that record without delivering an event, while the standard engine
delivers it with an empty source.

`traverseMouse` and `traverseKey` use the SDK's sink and bubble traversal.
The callback can use `setMouseCursor`, `setFocusCancel` or
`setExchangeMode` to update the corresponding native event fields.

`setTimer(milliseconds, timerId)`
uses the pointer-width timer ID. Pass zero milliseconds to cancel it.
For timer callbacks, return zero to stop the timer.

`Window.evalValue(source)` returns the status and an owned `Value`.
`Value.typeInfo()` returns the SDK type and unit tags. `integer`, `integer64`,
`floating`, `text`, and `binary` use the matching SDK getters and return their
status. The type tag 7 describes classic currency or modern JavaScript BigInt.
`count`, `item`, and `key` use the SDK's container accessors. Call `isolate`
to request the engine's conversion of a script object to an SDK map or array.
`Window.newValue()` creates a native undefined value. `setBinary` copies a
length-bearing byte sequence into the SDK.

`setInteger`, `setInteger64`, `setFloating`, and `setText` write through the
SDK and accept its type and unit tags. `reset` clears the current value.
`clone` uses the SDK's copy semantics and `compare` returns `HV_OK_TRUE` for
an equal pair. `setItem`, `setKey`, and `lookup` work with live values from
the same window, so a collection keeps its script objects in one owner.
Mixing engine ABIs returns `WRONG_ENGINE`. Using another window on the same
ABI returns `HV_BAD_PARAMETER`.

`toString` changes the value in place. `fromString` keeps the backend's
unsigned remainder in a signed 64-bit result and uses negative values for
binding errors. Parsing behavior can differ by engine. For example, the
pinned classic SDK reports four unparsed UTF-16 code units for `[1,2` in
JSON literal mode, and the pinned standard SDK returns zero for that input.

`Value.invoke(arguments, receiver, url)` calls a script function. Omit
`arguments` for a zero-argument call, or pass a Sciter array built with
`setItem` or returned by a script. The optional `receiver` supplies `this`.
The optional `url` supplies a script name for diagnostics and supports Unicode.
The binding obtains each argument by index into the contiguous array required
by the SDK. Up to eight argument records fit in local storage.

Invocation returns the SDK status and its owned return value. Inspect both
when handling script errors. When a function throws a string, the pinned
classic engine returns `HV_OK` with an ordinary string, and the pinned standard
engine returns `HV_OK` with a string tagged `UT_STRING_ERROR`.

`Value.enumerate(visitor)` calls the visitor synchronously in the order
provided by the engine. Return zero to stop or a nonzero value to continue.
A missing key or item is passed as null. Read a borrowed `ValueView` during
its callback. Its numeric and type queries use the SDK accessors.
`viewText` and `viewBinary` return independent xlang data.
Use `Value.copyFromView` to retain a native value beyond the callback.

An active enumeration retains the source value until the SDK returns.
Closing its window from a visitor stops delivery, invalidates the window's
values, and reports `CLOSED`. The bridge finishes native window teardown
after the SDK iterator returns. On the same GUI thread, `Window.run` raises
if called from a visitor or native function because the event loop can destroy
the window while the engine is still using its values.

`Value.setFunctor(callback, onRelease)` registers an xlang closure as a Sciter function
that can be called from either engine's script. The SDK retains the callback
through copies and script references. Closing one xlang value releases that
reference. When the SDK releases the last reference to the function, the
bridge releases the callback and its captures.

The optional `onRelease` closure runs once on the original GUI thread when the
SDK releases a successfully installed function. It can run during replacement,
reset, script collection, or window shutdown. Replacement publishes the new
function before retiring the old one. A value whose SDK slot is still being
modified returns `BUSY` to reentrant access from the release callback.
The SDK release hook has no result channel, so an exception in `onRelease`
is caught at the binding boundary.

Use `NativeCall.count()` and `argument(index)` to read the callback's arguments.
The call and its derived views expire on return. Write a primitive with the
result setters, or call `Value.writeResult(call)` to return an existing Sciter
value from the same window. Return `HV_OK` to accept the result. An xlang
exception becomes a Sciter error string carrying the original message.

Callbacks run on the original GUI thread. If a callback closes its window,
the current engine call finishes first. A callback invoked from the event
loop schedules native teardown after the callback returns.

Value status codes `HV_OK`, `HV_OK_TRUE`, `HV_BAD_PARAMETER`, and
`HV_INCOMPATIBLE_TYPE` follow the SDK. The bridge reports `BAD_INPUT` for an
invalid encoding or unrepresentable length and `NO_MEMORY` for its own
allocation failures. `EVAL_FAILED` can carry a diagnostic value, including an
error string with units `UT_STRING_ERROR`. Inspect that value while the window
is live.

Closing a value releases its SDK storage. Closing its window also releases
that storage and subsequent value operations report `CLOSED`. Child values
remain usable after their parent value is closed while their window is live.
Strings and bytes extracted into xlang retain their own storage, including
embedded NUL bytes, after both objects are closed.

The qualification examples use `sciter-legacy.engine` and
`sciter-standard.engine` in the directory given by `XLANG_SCITER_ENGINES`.
Copy the matching original SDK engine bytes to those names for local tests.
Follow the respective Sciter SDK license and attribution terms when
distributing an application.

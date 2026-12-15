# glad

The package uses GLAD 2.0.8 with OpenGL 3.3 core and a separate dispatch
table for each context. The pinned MX configuration provides 344 typed
commands and 830 constants. No optional extensions were selected.

## Draw with a GLFW window

```xl
import glad

func main(...)
    auto window = glad.Context(64, 64, "OpenGL", false)
    auto gl = window.api()
    gl.glClearColor(1, 0, 0, 1)
    gl.glClear(glad.GL_COLOR_BUFFER_BIT)
    assert window.pixel(0, 0) == 16711680
    window.present()
    window.close()
end
```

Create, use and close GLFW windows on the main GUI thread. Call
`glad.pollEvents()` in the event loop. Pass another live window as
`shared` to the Context constructor to share GL objects. Window state
and dispatch tables remain separate. `window.api()` keeps the context
alive and selects it before commands. Closing a GL view releases just
that view. Explicitly closing the window invalidates all its views.
The last managed window terminates GLFW. Use an external loader when
the host owns GLFW initialization and shutdown.

`gl.version()` reports the driver version. Use `glad.makeVersion`,
`glad.versionMajor` and `glad.versionMinor` for the GLAD version encoding.
`gl.hasVersion(major, minor)` reads the generated feature flags through
3.3. `gl.hasExtension(name)` checks exact driver extension names. Use
`window.procedure(name)` for a raw address with a separately declared ABI.
Keep that window alive and current while using the address.

## Use a host context

Make the host context current before loading and before every use.
`glad.loadGL(resolver)` calls an xlang `func(string) as point` synchronously.
The resolver must return a matching procedure address or null and leave
the host context current and alive. Callback exceptions propagate.
`glad.loadGLNative(address)` accepts GLADloadfunc and
`glad.loadGLUserPtr(address, user)` accepts GLADuserptrloadfunc.
The loader retains the resolved function pointers. It releases callback
state when loading returns. A missing core entry rejects the whole table.
Closing an external table leaves the host context untouched. The separate
`setUserPtr` and `userPtr` methods store a borrowed pointer in GladGLContext.

## Data and ownership

Commands use the C argument order and scalar widths from `include/glad/gl.h`.
Pointer parameters and results use `point`. The caller controls buffer size,
packing, alignment and lifetime. `glad.Memory(n)` owns zeroed CPU storage.
Offsets are in bytes. Its read and write methods check ranges, including
unaligned values. A pointer returned by `pointer(offset)` expires on close.
Keep the allocation alive whenever GL may refer to it. For GL parameters
interpreted relative to a bound buffer, use `glad.bufferOffset(byteOffset)`.
Mapped buffers, GLsync handles, shader objects and other driver resources
follow the OpenGL unmap or deletion rules.

`gl.shaderSource(id, text)` supplies a counted shader string.
`getString` and `getStringi` return nullable string copies. The raw
`glGetString` and `glGetStringi` methods return borrowed pointers.
Check `glGetError()` and the relevant info log after driver errors.

## Build and verify

Generate GLAD from the pinned archive with
`python -m glad --reproducible --api=gl:core=3.3 --extensions="" --out-path <sdk> c --mx`.
Run `tools/stage_service_extlib.py glad` with the generated include root,
the GLFW headers, `--source <sdk>/src/gl.c`, one GLFW library and both
license notices. The staging tool verifies the generated SDK hashes and
derives the methods and constants from the same table as the C compiler.

Run `examples/context.xl` and `examples/triangle.xl` with an OpenGL 3.3
display. The latter compiles and links shaders and checks rendered pixels.
`tools/check_native_extlib.py glad` exercises the examples and tests.
Linux can use Mesa with `xvfb-run -a`.
`tools/check_glad_api.py --cli <xl> --package-root <root> --receipt <json>`
checks every command against typed test functions in a temporary library.
The test library is kept out of the delivered package.

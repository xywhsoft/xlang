# glad

GLAD 2 loads an OpenGL 3.3 core dispatch table for each GLFW-built window.
Create and use windows on the main GUI thread. `Context` provides the
renderer name, clear color, pixel readback, buffer swap and raw procedure
lookup for typed FFI consumers. `pollEvents()` updates GLFW's native
windows. `version()` encodes major * 10000 + minor. Keep the owning context
alive and current when using a raw procedure.

Run `examples/context.xl` and `test/integration.xl` on a display with an
OpenGL 3.3 implementation. Mesa and Xvfb can provide a Linux test display.

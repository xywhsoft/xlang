# imgui

Dear ImGui through its generated Dear Bindings C interface. Create a
`Context`, submit mouse input and a frame, declare windows, add text and
buttons, and call `render()`. Pair every `beginWindow()` with
`endWindow()`, including windows where `beginWindow()` returns false.
The returned draw counters are independent of the frame. `drawData()`
provides a borrowed C `ImDrawData*` for a renderer using a matching
Dear ImGui ABI. Its lifetime ends at the next frame or context close.

The package builds Dear ImGui frame data. Displaying it requires a platform
and graphics renderer integration. Use ImGui contexts on the GUI thread.
Run `examples/frame.xl` and `test/integration.xl` to exercise CPU-side
draw data generation.

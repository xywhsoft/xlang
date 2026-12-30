# imgui

The package embeds Dear ImGui 1.92.5 and Dear Bindings 0.29. It produces CPU
draw data. The core build uses a host-supplied platform and renderer.
The desktop build also bundles the upstream GLFW and OpenGL3 backends.
Use the main GUI thread and keep the allocator fixed throughout the lifetime
of the context.

Run `xl run examples/frame.xl` for the minimal frame or
`xl run examples/widgets.xl` for plots, checkboxes, sliders and color editing.
Both examples work without a display. Widgets return the new value. Save it
for the next frame. Use `imgui.ImGui_IsItemEdited()` immediately after the
widget to query edits.

## 指定表格列的排序方向

[配货优先级](examples/backlog_order.xl)把缺件数较多的订单排在前面，缺件数相同时按发车时间从早到晚排列。
订单号只作标识，不参与排序。示例保留原始数据，用排序回调重新排列行索引。

```xlang
auto columns = [imgui.TableColumn("Order", 1, noSort=true),
                imgui.TableColumn("Missing parts", 2, defaultSort=true, noSortAscending=true),
                imgui.TableColumn("Departure", 3, defaultSort=true, noSortDescending=true)]
ui.table("queue", columns, count, drawCell, sortRows, multiple=true)
```

- `noSort` 禁用表头排序。单独设置 `noSortAscending` 时只允许降序，
  单独设置 `noSortDescending` 时只允许升序。两者均为真等同于禁用排序。
  禁用排序的列不能设置 `defaultSort=true`。传入的排序选项在表格开始前检查。
- 只有一个允许方向时，首帧也采用该方向，优先于 `descending`。
  开启 `tristate` 后再次点击可取消该排序条件。只有一个方向的列不会切换到禁用的方向。
- 排序回调接收独立的 `SortKey` 列表。抛错时请求保留，下一帧可以重试。
  同一张表沿用 ImGui 记录的列状态。若更换列的业务含义或禁用已有的排序列，
  用新的表格 ID 初始化排序状态。

## 切换装车表格的列

[装车看板](examples/dispatch_columns.xl)先显示订单和箱数。分拣完成后，在同一位置显示装车口。
示例保留订单列，按原始列索引读取数据，不依赖当前屏幕位置。3 个订单共 20 箱。

```xlang
auto columns = [imgui.TableColumn("Order", noHide=true, noReorder=true),
                imgui.TableColumn("Cartons"), imgui.TableColumn("Bay", defaultHidden=true)]
ui.table("loads", columns, rows, drawCell, hideable=true, reorderable=true,
    layout=func(array<imgui.TableCellInfo> state, int hovered)
        if switchToLoading then
            state[1].enabled = false
            state[2].enabled = true
        end
    end)
```

- `hideable` 启用原生列菜单，`reorderable` 允许拖动表头。两者默认关闭。
  `noHide` 阻止隐藏该列，`noReorder` 阻止拖动该列及跨过该列。回调按声明顺序编号。
  `defaultHidden` 是初始值，保留的用户布局可以覆盖它。使用时需开启 `hideable`，且不能同时设置 `noHide`。
- 表头提交后，`layout` 会收到所有列的快照，包括已隐藏的列。空表也能设置列。
  快照的 `row` 为 -1。`hovered` 为指针下的原始列号，-1 表示没有悬停，列数表示最右侧的空白处。
  `enabled` 表示是否启用，`visible` 还考虑裁剪。回调只处理列状态，在单元格回调中绘制控件。
- 在 `layout` 中修改 `enabled` 即可请求下一次布局的状态。不要改变数组长度或列索引。
  必须保留至少一列，且不能绕过原生列的隐藏限制。没有修改时保留用户在原生菜单中的选择。
  有修改时提交整组显示状态。排序和单元格回调成功后才提交。回调抛错时放弃本轮请求。
  保存的快照可以继续读取，回调结束后再修改不会改变表格。
- [表头拖动测试](test/table_reorder.xl)回放一次拖动及一次锁定后的拖动。
  [桌面测试](test/desktop_column_layout.xl)从真实帧缓冲取样，确认发出请求的这一帧仍为红色，下一帧转为绿色。

## Highlight a short delivery

Run [receiving_grid.xl](examples/receiving_grid.xl) with `xl run examples/receiving_grid.xl`.
The receiving clerk ordered 30 units of K-08 and counted 26. The table
marks the whole row in amber and the received quantity in red. The example
computes the shortage before drawing because ImGui can skip offscreen rows.

Inside the cell callback passed to `ui.table` you can use these methods.

- `cellInfo()` copies the zero-based data row, column, column count, label
  and native column flags into a `TableCellInfo`. The copy survives closing
  the context. The `enabled`, `visible`, `sorted` and `hovered` properties
  describe the column. To check hover over an individual item, use
  `lastItem()` after drawing it.
- `rowBackground(color)` replaces the alternating row fill. Pass `true`
  as the second argument to draw over that fill. `cellBackground(color)`
  draws above both row layers in the current column. The last color set on
  a given layer wins. Colors are RGBA vectors with values from zero to one.
  ImGui applies the current style alpha when packing the color.
- All three methods require a data cell. Calls from the sorting callback or
  after the table has closed raise `RuntimeError`. A failed callback releases
  the current cell and restores the original context.

## Choose a card width for a handling note

Run [handling_note.xl](examples/handling_note.xl) with `xl run examples/handling_note.xl`.
The loading bay has two sizes of card. The example measures a note against
three lines of text before choosing the wider card for B-74.

```xlang
auto size = ui.measureWrappedText(note, 180)
if size.y <= 3 * ui.textLineHeight() then
    ui.wrappedText(note, 180)
end
```

- Call these methods inside a window. `measureText(text)` uses explicit line
  breaks. `measureLabel(label)` also hides the widget ID suffix starting at
  `##`. Ordinary text displays that suffix and percent signs literally.
- `measureWrappedText(text, width=0)` and `wrappedText(text, width=0)` use
  the same font and wrap width. Positive widths are relative to the current
  cursor. Zero uses the remaining width, including after `sameLine()`.
  ImGui treats a positive width below one as one. Use `-1` for no automatic
  wrapping. The largest explicit width is 1048576. Text cannot contain NUL.
- For several paragraphs use `withTextWrap(width, body)`. The callback uses
  a common right edge calculated at entry. Indenting later paragraphs reduces
  their available width. The original setting is restored on return or error,
  even after drawing in a different context.
- `textLineHeight()` returns the current line height. Pass `true` to include
  spacing between items. Wrapping controls line breaks. ImGui may report a
  slightly wider bound after rounding, and a single glyph may exceed a narrow
  column. Check the measured size when the card must fit a strict boundary.

## Repeated labels in a packing form

Run [packing_rows.xl](examples/packing_rows.xl) with `xl run examples/packing_rows.xl`.
All three rows have a quantity slider and a button labeled Pack. A press and
release on the second row prints `PK-42 packed 9 units`. Each order number
remains a stable key even if the rows change order.

```xlang
ui.withId(orderNumber, func()
    ui.group(func()
        ui.text(orderNumber)
        ui.withItemWidth(136, func()
            units = ui.sliderInt("Units", units, 1, 24)
        end)
    end)
    ui.sameLine()
    if ui.button("Pack") then packed += int(units) end
end)
```

- Use `withId(key, body)` inside a window. Use a nonempty string without NUL
  or a signed 32-bit integer. Keys follow Dear ImGui string hashing rules,
  including the special `###` label suffix. Choose distinct sibling keys.
  `itemId(label)` and `itemId(number)` query the current ID stack without
  submitting a widget. Compare with `lastItem().id` after a button.
- `group(body)` submits the bounds of its contents as one layout item.
  A group alone does not give its contents a new ID. Use `lastItem()` or
  `sameLine()` after the group to operate on the whole row.
- `withItemWidth(width, body)` changes the width used by sliders and editors.
  Positive values are pixels, zero selects the window default and negative
  values reserve space at the right. Widths must be finite and within ±1048576.
  `itemWidth()` returns the effective width. `contentAvailable()` returns
  the remaining width and height at the cursor.
- These callbacks can nest. Keep the enclosing window open. On return or
  exception the helper selects the original context and ends its own scope.
  Direct use of raw push and pop functions requires separately balanced calls.

## Temporary colors and spacing

Run [cold_storage.xl](examples/cold_storage.xl) with `xl run examples/cold_storage.xl`.
Five bins are checked against the 2 to 8 °C storage range. Only the two exceptions
use the orange text color. The example prints `3 bins ready, 2 on temperature hold`.

```xlang
ui.withStyleColor(imgui.ImGuiCol_Text, imgui.vec4(1, 0.45, 0.2, 1), func()
    ui.withStyleVarY(imgui.ImGuiStyleVar_ItemSpacing, 8, func()
        ui.text("Check the refrigeration unit")
    end)
end)
```

- Call these methods during an active frame. A callback may cover a whole window
  or some of its widgets. Finish each window inside the callback that opens it.
  The wrapper ends any window left open by the callback, pops its own style and
  reports the imbalance. Exceptions propagate after restoration. Do not mix raw
  stack operations with these callbacks.
- `withStyleColor` accepts an ImVec4 or a packed ImU32. `styleColor(slot)` returns
  the packed color with the current global alpha applied. Passing that result
  back as an override at reduced alpha would apply the multiplier again.
- Use `withStyleVar` for scalar or ImVec2 values. `withStyleVarX` and
  `withStyleVarY` change only the named axis of a vector. The methods validate
  the 39 variable shapes and 60 color indices before calling Dear ImGui.
- Use finite values, opacity and alignment in [0, 1], nonnegative dimensions,
  window minimums of at least one pixel and table header angles in radians
  within ±50 degrees. Nested callbacks restore the enclosing value and context.
  Closing the context, finishing the frame or closing a caller's window inside
  the callback raises a runtime error.

## Adjust a light with horizontal sliders

[Set the inspection light](examples/light_panel.xl) raises the green channel
of an RGB preset, checks the total drive against a limit and keeps the preset
available for the next job. It runs without a display.

```xlang
array<imgui.ImU8> rgb = [160, 120, 80]
c_float yaw = 0
// Inside the window, on each frame
rgb = ui.sliderUInt8N("RGB", rgb, 0, 255, imgui.ImGuiSliderFlags_AlwaysClamp)
yaw = ui.sliderAngle("Yaw", yaw, -90, 90)
```

- Choose `sliderInt8`, `sliderUInt8`, `sliderInt16`, `sliderUInt16`, `sliderInt32`,
  `sliderUInt32`, `sliderInt64`, `sliderUInt64`, `sliderFloat` or `sliderDouble`.
  Pass a label, the current value, the lower and upper bounds, and optional
  flags. `sliderInt` still takes a C integer. Save the return value every frame.
- Append `N` to the typed name to edit a nonempty array with the same bounds
  for each component. The result has the same element type and length.
  The source is unchanged. Native scratch storage is freed even on failure.
- `sliderAngle` reads and returns radians. Its bounds and displayed values
  are in degrees, with a default range of −360 to 360. An untouched slider
  preserves the original radians without a round trip through degrees.
- Set `ImGuiSliderFlags_ClampOnInput` to constrain manual entry or
  `ImGuiSliderFlags_NoInput` to disable it. Logarithmic scaling, rounding
  control and keyboard speed options use the SDK flags. The slider rejects
  `WrapAround`, reversed bounds, nonfinite numbers and unsafe conversions.
  For types of 32 bits or more, endpoints must stay within half the native
  range. For example, a signed 32-bit slider accepts −1073741824 to 1073741823.

## Drag quantities and limits

[Check carton weights](examples/weight_window.xl) moves the lower threshold
from 460 to 480 grams. Three cartons stay within the 480–530 gram interval.

```xlang
auto changed, first, last = ui.dragIntRange("Grams", low, high, 1, 400, 600, imgui.ImGuiSliderFlags_AlwaysClamp)
if changed then
    low = first
    high = last
end
```

Call these methods inside a window. Keep the returned values for the next
frame. Use distinct labels or hidden IDs such as `"Weight##line2"`.

- `dragInt8`, `dragUInt8`, `dragInt16`, `dragUInt16`, `dragInt32`, `dragUInt32`,
  `dragInt64`, `dragUInt64`, `dragFloat` and `dragDouble` take a label and value,
  then optional speed, lower bound, upper bound and flags. The default speed
  is one unit per pixel. Zero asks ImGui to derive a speed from the interval.
  A pair of zero bounds leaves the drag unrestricted unless you specify
  `ImGuiSliderFlags_ClampZeroRange`. Manual entry can exceed the bounds by
  default. Use `ImGuiSliderFlags_ClampOnInput` for manual entry too.
- Append `N` to edit a nonempty array. The result is a separate array in the
  original native type. Changes never write into the caller's array. The
  native copy is freed after the result has been read, including on failure.
- `dragIntRange` and `dragFloatRange` edit both endpoints and report a change
  flag plus both values. Each handle accounts for the other endpoint.
  Equal outer bounds select the SDK's unrestricted range mode for these pairs.
- The methods forward public slider flags, including logarithmic motion,
  wrapping, format rounding and speed controls. The SDK selects its standard
  display formats. Invalid flags, reversed bounds, nonfinite input and
  signed spans too wide for the SDK's speed, logarithm or wrap arithmetic
  raise `ValueError`. Use an explicit speed for unbounded integer pairs.

## Edit a station marker

Run `xl run examples/station_colors.xl` without a display. A click on the
green preset changes B03 from busy to ready and keeps its opacity at 75%.
Use `colorButton(label, color, flags, width, height)` to offer a preset.
Set each dimension to zero for the native default or to 1..65535 pixels.
The button returns true on activation. Use `ImGuiColorEditFlags_AlphaOpaque`
for a fully opaque preview, even with a zero input alpha.

Keep the returned `ImVec4` from `editColor(label, color, flags)` or
`pickColor(label, color, flags)` for the next frame. The default input is
RGBA in 0..1. Use `ImGuiColorEditFlags_InputHSV` for HSVA.
`pickColorFrom(label, color, original, flags)` also shows an Original
swatch unless the side preview is hidden. Clicking it copies the original
channels back. With `ImGuiColorEditFlags_NoAlpha`, all three widgets leave
the fourth component unchanged. Neither input is retained by the wrapper.

Call `setColorEditOptions(flags)` on a context to change its defaults.
Calling it without arguments resets them. Select at most one input format,
numeric format and picker style. Only pickers can show multiple display
formats at once. The wrappers reject unsupported flags, non-finite values
and components outside ±8388607 before the native integer conversion.

## Plot a rolling history

Run `xl run examples/dock_history.xl` without a display. The last four
five-minute readings cover 112 cartons, including four damaged in transit.
Each new reading replaces the oldest row. The example keeps two graphs in
sync and prints `Last 20 min 108 accepted, 4 damaged`.

```xl
array<c_float> pairs = [18, 0, 24, 1, 30, 0, 22, 3]
auto graph = imgui.PlotOptions(240, 70, 2, "Damaged", 0, 5)
ui.histogram("##claims", pairs, graph, 2, 1)
```

Pass a nonempty `array<c_float>` to `ui.plotLines` or `ui.histogram`.
The last two arguments give the number of floats per row and a zero-based
column, defaulting to 1 and 0. Supply whole rows. The example plots the
second column starting at row 2, so the bar heights are 0, 3, 0, 1.
`ui.plotLines(label, sample, count, graph)` takes a synchronous callback
with the same display options. Do not depend on a fixed number of calls.
Hover, clipping, graph width and automatic scaling can change which rows
Dear ImGui requests. A callback can change the options for a later plot.

The options specify width, height, starting row, overlay, lower bound and
upper bound, in that order. The starting row defaults to zero and must be
inside the series. A zero dimension uses the current layout. Explicit widths
must be at least two pixels, and explicit heights must be positive.
Omit either limit or pass `imgui.PLOT_AUTO` to compute it from the data.
Explicit limits must be ordered. Only finite samples are accepted. For
custom spacing in bytes or a native buffer, the raw Ex functions retain the
SDK calling convention.

## Choose a load on a vertical slider

Run `xl run examples/dock_load.xl` without a display. A replayed click fills
the eight free spaces at Dock 3. The other four pallets stay at Dock 4.
The example prints `Dock 3 8 pallets 144 trays`.

Use `ui.vSliderUInt16("Dock 3", imgui.vec2(90, 168), pallets, 0, 8)` in a
window and keep the returned value for the next frame. The other suffixes
are Int8, UInt8, Int16, Int32, UInt32, Int64, UInt64, Float and Double.
Each call passes local storage of the selected type to VSliderScalar.
Use a positive size and ordered bounds. For 32-bit and 64-bit integers and
floating types Dear ImGui requires each bound to fit in half the native range.
The optional flags accept Logarithmic, NoRoundToFormat and NoSpeedTweaks.
The slider uses the upstream numeric display format. Use the typed input
widgets for exact entry when many distinct values share a screen pixel.

## Edit several values in one row

Run `xl run examples/carton.xl` to edit the width in a set of three carton
dimensions. The example uses `ImGui_SetKeyboardFocusHereEx(1)` to select
the second field. Its updated volume is 18,000 cubic centimetres.

```xl
array<imgui.ImS32> sides = [40, 20, 15]
sides = ui.inputInt32N("L W H (cm)", sides)
```

All ten numeric methods support the `N` suffix. Give each method a nonempty
array of the matching scalar type. Each returns a new array of the same length.
The optional step, fast step and flags apply to each component. Keep the
returned values between frames. Use separate labels for separate groups.
The wrapper copies the array for editing and releases that storage before
returning, also when a floating-point edit overflows. The input array stays
unchanged. Sizes are checked against the signed 32-bit temporary byte limit
using the widest supported component. These widgets are intended for short
rows of related values.

## Edit a quantity or measurement

Run `xl run examples/recount.xl` to change a count from 18 to 25. The first
digit updates only the draft. Pressing Enter applies the adjustment of 7 once.

```xl
draft = ui.inputInt64("A17 counted", draft)
if imgui.ImGui_IsItemDeactivatedAfterEdit() then
    if draft >= 0 and draft <= 100000 then stock = draft end
    draft = stock
end
weight = ui.inputDouble("kg", weight, 0.25, 5)
```

Use `inputInt8/16/32/64`, `inputUInt8/16/32/64`, `inputFloat` or `inputDouble`
inside an open window. Keep the returned value for the next frame. A positive
third argument adds minus and plus buttons. Hold Ctrl to use the optional
fourth argument for larger steps. Steps must be nonnegative. Use zero for
both to omit the buttons. The last argument takes ImGui input flags such as
`ImGuiInputTextFlags_ReadOnly` or `ImGuiInputTextFlags_ParseEmptyRefVal`.
Query edit status before submitting another widget. Text callbacks, word
wrapping, hexadecimal mode and `EnterReturnsTrue` raise `ValueError`.

These editors use ImGui's numeric parser. Check application limits before
committing. For strict validation of every character, including signs and
out-of-range decimal strings, use a text field and validate the complete
string. Float and double fields accept scientific notation by default.
Nonfinite values raise `ValueError`. While editing, correct an overflowing
number or press Escape to restore the initial text.

## Edit UTF-8 text

Run `xl run examples/command.xl` to replay a command box without a display.
Use its `CommandBox.draw(ui)` inside an open window in your own frame loop.
Tab completes a prefix, Up recalls the previous command, Down restores the
draft and Enter submits it.

```xl
auto edit = ui.inputText("Name", name, 80, "Display name")
name = edit.value
notes = ui.inputTextMultiline("Notes", notes, 2048, 0, 100).value
```

Always retain the returned value for the next frame. `accepted` is the native
widget result. It reports changes by default and submission when using
`ImGuiInputTextFlags_EnterReturnsTrue`. Keep the same byte limit while editing.
The limit excludes the trailing NUL. The default limits are 256 and 4096 bytes.
The input must fit and contain no embedded NUL. Each call uses a private buffer
and copies out the result.

When a business limit is unnecessary, use the growing editors. The methods
own the resize callback. Do not supply the CallbackResize flag. The label,
hint, filter and handler work like their fixed-size counterparts.

```xl
title = ui.inputTextDynamic("Title", title, "New item").value
notes = ui.inputTextMultilineDynamic("Notes", notes, 380, 125).value
```

In `examples/work_note.xl`, typing `ship` and pressing Tab expands a Chinese
packing checklist. `TextEvent.resizable` identifies a growing editor.
`maxBytes` reports the limit for an initial or replacement string, 536870910
bytes, to leave room for the SDK's signed size calculations. The adapter
allocates space for the current value and grows it on request. An allocation
failure raises a RuntimeError. Keep the previous value if that happens.
The native fixture `test/text_storage.cpp` tests adapter allocations with the
pinned `dcimgui.h`. Failures in Dear ImGui's internal allocator are separate.

Pass a `TextFilter` to map each input character to a replacement or return zero
to discard it. This SDK uses 16-bit ImWchar. Values outside 1..65535 and isolated
surrogates are rejected. Pass a `TextHandler` with one or more of the CallbackEdit,
CallbackAlways, CallbackCompletion or CallbackHistory flags. The last two require
Tab and arrow keys respectively, so completion conflicts with AllowTabInput and
history is unavailable for multiline fields. A filter enables CallbackCharFilter
automatically.

The handler receives a `TextEvent` snapshot. Inspect `kind`, `key` and `maxBytes`.
Use `replace(text)` to move the caret and both selection endpoints to the end,
or set `value`, `cursor`, `selectionStart` and `selectionEnd` directly. Offsets
are zero-based UTF-8 byte boundaries. Changes apply only on successful return.
Read-only fields reject text replacement. Later changes to a retained snapshot
have no effect. Callbacks may switch to another context. Do not reenter or close
the active context from a callback. Exceptions propagate to the caller.

## 右键菜单和发货确认

[确认发货](examples/confirm_dispatch.xl) 用同一张订单演示取消和确认。首轮点击取消后库存保持 30，
第二轮确认后剩 18。范例在 CPU 帧内回放指针，接入桌面时保留按钮和弹窗逻辑，删除模拟订单请求
及指针输入，使用平台提供的事件。

- 触发操作时调用一次 `openPopup(name)`。`NoReopen` 保留同名弹窗，
  `NoOpenOverExistingPopup` 避免替换当前层级的弹窗。两者可以组合。
- 在同一窗口、同一 ID 层级每帧提交 `popup(name, body)` 或 `modal(title, body)`。
  `isPopupOpen(name)` 和 `anyPopupOpen()` 查询当前层级，`anyPopupOpen(true)` 查询所有层级。
  前两者在回调内查的是下一层。弹窗回调执行后返回 `true`，已在回调中关闭时也一样。
- 普通弹窗可点击外部关闭。模态框阻止点击底下的按钮，使用回调内的确认或取消按钮调用
  `closeCurrentPopup()`。受管模态框不显示标题栏关闭按钮。需要原生可写的打开状态时使用
  底层 `ImGui_BeginPopupModal` 及对应的 `ImGui_EndPopup`。
- `itemPopup(name, body)` 跟在目标控件后。也可先调用 `openPopupOnItemClick(name)`，
  再在同一层级的后续代码中绘制。`windowPopup` 处理当前窗口，
  `backgroundPopup` 处理所有窗口之外的空白区域。默认在右键释放时触发，按钮编号取 0 到 4。
  `windowPopup` 的 `skipItems=true` 按上游的悬停 ID 检查，普通文本没有可交互 ID。
- 名称必须非空且无 NUL。模态框和普通窗口不能在同一帧复用窗口 ID，包括 `###` 别名。
  允许在弹窗内绘制子弹窗。关闭后应结束该层回调，继续打开子弹窗会被拒绝。
  上游恢复焦点时可能一并关闭刚在同一帧打开的父弹窗。
- 绑定在回调抛错或切换上下文后恢复原上下文并配对结束弹窗。回调内不能切换本上下文的
  普通窗口、取消帧或销毁上下文。不要在回调中直接调用底层 `EndPopup`。

## 封签齐备后放行

[出库台](examples/release_load.xl)演示两次点击。还差一个封签时，鼠标移到按钮上会显示原因，
点击不会放行。补扫后再次点击，只发送一次放行通知。程序用 CPU 帧重放输入，无需桌面。

- 在窗口内调用 `ui.disabled(condition, body)`。即使禁用，回调也会执行，以便绘制控件。
  内层传 `false` 仍继承外层禁用状态。异常会恢复上下文和样式。
  回调内不能关闭窗口、切换顶层窗口、取消帧或销毁上下文。
- 提交控件后立即调用 `ui.lastItem(button=0, allowDisabled=false)`。返回值保存当时的
  ID、屏幕坐标矩形、可见性、悬停、激活、焦点、编辑及结束编辑等状态。鼠标键范围为 0 到 4。
  `clicked` 表示在控件上按下鼠标，按钮动作仍应使用 `button()` 的返回值。
  `allowDisabled` 只改变悬停判断，不能让禁用控件响应点击。
- `ui.itemTooltip(message, allowDisabled=false, immediate=false)` 使用当前样式的提示延时，
  返回是否显示了提示。传 `true` 给最后一个参数可直接按悬停判断。消息按普通文本显示，
  包含百分号也无需转义。请先取状态再绘制提示或下一个控件。

## 滚动到待复核的货箱

[到货复核](examples/locate_carton.xl)把 60 箱货物放在独立的滚动区域里。
扫描枪选中第 37 箱后，程序只发出一次居中请求，并在后续帧确认该行进入视区。
标题和底部提示留在父窗口，CPU 包和桌面包均可离线运行。

- 在当前窗口或标签页正文内调用 `ui.childWindow(id, width, height, body, flags=0, windowFlags=0)`。
  每个区域使用稳定、非空的 ID。正数指定像素大小，零默认占用剩余空间，
  负数从可用空间扣除指定大小。自动尺寸轴按内容计算。
  第一个标志位参数使用 `ImGuiChildFlags_*`，第二个使用 `ImGuiWindowFlags_*`。
  水平滚动可以通过 `ImGuiWindowFlags_HorizontalScrollbar` 启用。
- 返回值表示本帧是否执行了 `body`。即使区域被裁掉或回调抛错，封装仍会结束子窗口，
  并恢复父窗口和所属上下文。可以嵌套子窗口，回调中不要手动结束窗口或切换帧。
- `scrollPosition()` 和 `scrollMaximum()` 返回当前窗口的横纵滚动值和上限。
  `setScrollX/Y(position)` 设置对应轴的目标，`scrollHereX/Y(center=0.5)` 定位最近提交的项目，
  `scrollFromX/Y(position, center=0.5)` 使用当前窗口的局部坐标。
  每个轴各有一个方法，例如 `ui.scrollHereY(0)` 请求将当前行放在视区顶部。
  对齐比例从 0 到 1。通常在下一帧进入同一个窗口时就能读取限制在有效范围内的新位置。
- `test/child_layout.xl`、`test/child_scroll.xl` 和 `test/child_errors.xl` 检查
  嵌套、裁剪、两轴定位、同帧窗口名冲突、参数错误与异常恢复。

## 标签页与关闭请求

[装车工作台](examples/load_pages.xl)先显示到货清单，随后选中 N12 车辆页，
汇总需送至 6 号门的三箱货物，合计 17 kg。CPU 包和桌面包都可以离线运行。

- 在窗口中使用 `ui.tabBar(id, body, flags=0)`。返回值表示是否进入标签栏。
  在 `body` 里逐项调用 `ui.tabItem(label, body, flags=0, closable=false)`。
  只有可见页会执行内容回调。可在页内嵌套另一组标签。两个回调都是同步的，
  抛出异常也会恢复当前上下文，并为每个成功的 Begin 调用对应的 End。
- `tabItem` 返回两个布尔值，分别表示内容可见和用户请求关闭。第二个值为真时
  由应用决定是否移除该页。传入 `closable=true` 显示关闭按钮。未保存的页可用
  `ImGuiTabItemFlags_UnsavedDocument` 在移除前确认。程序从外部移除标签时，
  可在标签栏内、提交任何标签或按钮前调用 `ui.setTabItemClosed(label)`。
- 同一组内请使用唯一 ID，例如 `清单##A` 与 `清单##B`。选中某页时只在触发帧
  传 `ImGuiTabItemFlags_SetSelected`，选择通常在下一帧布局时生效。
  `ui.tabItemButton(label, flags=0)` 返回是否点击，可用于新增页或打开菜单。
  按钮不能成为选中页。左右固定位置互斥，标签宽度策略也只能选一种。
- `test/tab_input.xl` 用鼠标事件验证按钮、禁止中键关闭和关闭请求。
  `test/tab_state.xl` 验证跨帧选择、嵌套、ID 作用域和外部关闭通知。
  `test/tab_errors.xl` 验证非法参数和异常恢复。回调中请勿手动调用底层 End、
  结束窗口或销毁上下文。

## 树形列表和折叠标题

[分车装箱清单](examples/shipment_tree.xl)在两辆车下使用相同的箱组名称。首帧只展开 N12 的箱组，统计可见的两箱货物，共 12 kg。CPU 和桌面包都可以离线运行。

- 在窗口中调用 `ui.treeNode(label, body, flags=0, condition=0, expanded=true)`。返回的两个布尔值分别表示本次是否展开、当前控件是否触发了开合切换。控件展开时才同步调用 `body`。即使子项覆盖了最后一个控件的状态，也能读取父节点的切换结果。
- 默认由 ImGui 记忆开合状态。设置 `ImGuiTreeNodeFlags_DefaultOpen` 可默认展开。明确指定 `ImGuiCond_Once` 可用 `expanded` 初始化，`ImGuiCond_Always` 会逐帧覆盖用户的选择。设置值本身不产生点击事件。
- 子节点继承父节点的 ID 作用域。相同层级的同名节点可用 `箱组##A` 和 `箱组##B` 区分。`ui.collapsingHeader` 参数与返回值相同，但内容没有额外的缩进和 ID 作用域。`NoTreePushOnOpen` 也会取消节点的自动入栈。
- 回调可以嵌套，常规节点最多入栈 32 层。回调抛出异常时仍会恢复当前上下文并弹出已压入的节点。请勿在回调内切换窗口、结束帧、关闭同一个上下文或手动调用 `TreePop`。
- `test/tree_input.xl` 通过 ImGuiIO 注入鼠标移动和按键，检查节点与标题的交互。`test/tree_state.xl` 与 `test/tree_errors.xl` 检查跨帧状态、同名子项隔离以及错误恢复。

## 菜单和快捷键

[调度计划](examples/dispatch_menu.xl)把“保存”菜单和 Ctrl+S 连到同一次操作。范例将草稿保存到
内存中，保存后禁用菜单项。CPU 演示向 ImGuiIO 注入一次按键。桌面程序由后端提供输入，
可去掉示例中的 `focus`、`key` 调用，用自己的持久化代码替换赋值。

- 帧开始后，在窗口外调用 `mainMenuBar(body)` 绘制主菜单。窗口内的菜单栏需要
  `beginMenuWindow(name, width, height)` 和 `menuBar(body)`。和普通窗口一样，即使
  `beginMenuWindow` 返回 `false` 也要调用一次 `endWindow()`。
- 菜单栏和 `menu(label, body, enabled)` 仅在上游允许绘制时执行回调并返回 `true`。
  普通窗口缺少菜单栏时 `menuBar` 返回 `false`。子菜单可嵌套。回调抛错或切换上下文时，
  绑定会切回原上下文并结束对应菜单。回调中不能重复打开菜单栏、切换窗口或关闭当前帧和上下文。
- `menuItem(label, hint, selected, enabled)` 返回是否激活。勾选状态由调用方保存，
  快捷键文字只作提示。把 `shortcut(chord, flags)` 放在每帧执行的窗口代码中，避免菜单
  合上后失效。默认按焦点路由，路由通常在下一帧生效。若使用全局路由，同一个组合键只注册一次。
- `shortcutButton(label, chord, flags)` 把按键直接绑定到按钮，可加 `ImGuiInputFlags_Tooltip`。
  `keyChordPressed(chord)` 查询当前帧原始组合键按下事件，不申请路由。组合键由一个公开命名键
  和修饰键按位或组成，也可单独传一个修饰键。路由策略互斥，只有全局路由支持
  `RouteOverFocused` 和 `RouteUnlessBgFocused`。重复响应需显式传 `ImGuiInputFlags_Repeat`。

## 保存项目的窗口布局

[装箱台布局](examples/packing_layout.xl)把窗口布局存进项目自己的字符串，在新的上下文中恢复到
坐标 (48, 70)，尺寸 360 × 220。CPU 和桌面包都能运行，默认不会创建 `imgui.ini` 文件。

- 在第一次开始帧前调用 `ui.restoreLayout(text)`。使用本程序保存的可信 ImGui INI 文本。
  空串会跳过恢复，内嵌零字节会触发 `ValueError`。重复加载遵循上游合并规则。
  窗口名和 ID 需稳定。布局仅包含上游写出的窗口、表格等设置，业务数据另存。
- 两帧之间用 `ui.layoutSaveRequested()` 查询是否有待保存的变化。ImGui 在计时到期后设置请求，
  间隔由 `ui.io().IniSavingRate` 决定。若需关闭前立即保存，传 `force = true`。
- `ui.saveLayout(writer)` 只在有请求时调用写入函数。回调获得独立字符串，成功写入后返回
  `true` 才会清除请求。跳过或写入函数返回 `false` 时，方法返回 `false`。
  写入失败或抛出异常会保留请求，可在下一帧后重试。回调期间不能重入或关闭当前上下文。
  原始 API 的指针和当前上下文由调用者自行管理。

## 临时剪贴板

运行 `examples/paste_order.xl`，即可回放扫码器粘贴中文订单号的操作。示例将数据送给获得焦点的输入框，读取处理后的回执，不访问系统剪贴板。

```xl
auto ui = imgui.Context()
try
    string result = ui.withLocalClipboard("订单-2048", func()
        auto code = imgui.ImGui_GetClipboardText() ?? ""
        imgui.ImGui_SetClipboardText("Received " + code)
    end)
    println(result)
finally
    ui.close()
end
```

`withLocalClipboard` 只替换指定上下文的 ImGui 文本读写回调。每层独立保存文本，同步执行结束时返回最终内容。
无论正常结束还是抛出异常，都会恢复上一层回调并重新选中此上下文。初始化文本不能包含零字节。
写入分配失败时保留原内容，回调正常结束时报告错误。此范围内禁止关闭上下文、初始化桌面后端或改写原生平台回调。

创建 GLFW 窗口时，先调用 `openDesktop`，再包围需要局部剪贴板的帧。所有操作须在同一 GUI 线程。
其他上下文、原生系统剪贴板函数和后端自行处理的操作不受影响。复制结果使用 xlang 字符串，不要在下次写入或退出范围后使用原生借用指针。

## 从桌面帧缓冲截取质检样本

[质检取样](examples/inspection_sample.xl)把前一帧的矩形截取为 RGBA 数据，
关闭原纹理，再用新纹理显示样本，检查上方绿色和下方红色是否保持不变。
需要带 GLFW 和 OpenGL 3 后端的桌面包。

- 在 `drawDesktop()` 后、`presentDesktop()` 前调用
  `ui.desktopPixels(x, y, width, height)`。参数使用左上角为原点的帧缓冲像素，
  可以用 `ui.drawSnapshot()` 中的 `scaleX`、`scaleY` 换算界面坐标。
- 返回独立的 `bytes`，每行从左到右，最上一行在前。每个像素为 RGBA8，
  无行尾填充，关闭窗口后仍可读取。可直接交给 `DesktopImage`。
  宽高需要为正，矩形必须完全落在帧内，单次最多 64 MiB。范围错误抛出 `ValueError`。
- 读回会同步等待 GPU。单点查询仍可用 `desktopPixel()`。两种调用会恢复原来的
  读取目标、行距、对齐和起始偏移。请先解除外部像素打包缓冲区及自定义读帧缓冲区的绑定，
  否则矩形读回抛出 `RuntimeError`。

## Run the desktop example

Use a desktop package and a display with OpenGL 3.3 core. Run
`xl run examples/desktop.xl` to render two hidden frames. For the interactive
color editor set `XLANG_IMGUI_DEMO=1` before launching. The editor lets you
change the background, restore its initial color and request window closure.

Call `openDesktop(width, height, title, visible)` before the first frame.
### 从一张图集取多个图标

[装箱单翻页](examples/icon_strip.xl) 把前后翻页的两个箭头放进一张 6 × 3 的纹理。
桌面包运行 `xl run examples/icon_strip.xl` 会用隐藏窗口绘制一帧。
设置 `XLANG_IMGUI_DEMO=1` 后可点击两个箭头，在第 1 至第 8 页间切换。

- 用 `DesktopRegion(image, x, y, width, height, flipX=false, flipY=false)` 选择矩形。
  坐标从原图左上角开始，单位为像素，右边和下边不计入范围。区域必须完全在图片内。
  `image.pixelWidth()` 和 `image.pixelHeight()` 返回原图尺寸。翻转在选取区域后执行。
- 在窗口内使用 `ui.imageRegion(region, width, height)` 或
  `ui.imageRegionButton(id, region, width, height)`。后续可选参数 `tint` 和
  `background` 分别控制乘色和底色。颜色使用 Dear ImGui 默认的 `0xAABBGGRR`，
  例如 `0xff0000ff` 是不透明红色。默认乘白色，底色透明。
- 在桌面帧内使用 `ui.overlayRegion(region, x, y, width, height, tint=0xffffffff, rounding=0)`。
  显示位置、尺寸和圆角半径均为界面坐标，读回像素时按帧缓冲缩放系数换算。
- 区域保留图像引用，共用同一张纹理。`image.replace` 后区域显示新像素。
  显式关闭图像或关闭所属窗口后，旧区域不能再提交。已经提交的图像仍可完成本帧绘制。
  CPU 包不包含这些桌面接口。

### RGBA 图像与图像按钮

在桌面包的图形线程中运行 [分拣口热力图](examples/route_heatmap.xl)。默认隐藏窗口绘制早晚两班。设置环境变量 `XLANG_IMGUI_DEMO=1` 后可点击热力图切换班次。每个色块对应一个分拣口的等待件数，红色表示积压至少十件。

- 打开窗口后在两帧之间构造 `imgui.DesktopImage(ui, width, height, pixels)`。从左上角开始逐行放入 RGBA8，每像素四字节，直通 Alpha，行尾无填充。调用返回后即可释放原始数据。`image.replace(ui, pixels)` 更新同尺寸图像。
- `ui.image(image, width, height)` 与 `ui.imageButton(id, image, width, height)` 用于窗口内。按钮需要非空且不含 NUL 的 ID。`ui.overlayImage(image, x, y, width, height)` 可在帧内直接指定前景矩形。显示尺寸使用逻辑坐标，放大时保留像素边界。
- 提交后可以立即 `close()`，已提交的绘制命令仍可使用纹理。下一帧、下一次创建图像或关闭窗口时释放对应的 OpenGL 资源。窗口关闭后旧图像不能交给新的上下文。此接口不接管外部纹理，也不负责解码图像文件。

The desktop backend owns GLFW from initialization to shutdown. Use one
desktop context per process and keep other GLFW owners, including managed
GLAD windows, out of this lifetime. Other CPU contexts can coexist.
The renderer manages dynamic font atlas textures. A context that has started
a CPU frame, including a cancelled frame, cannot switch to desktop rendering.

1. Loop while `desktopFrame()` returns true. It polls events and starts a
   frame with the current window size, input and frame interval.
2. Submit balanced widgets, then call `drawDesktop(red, green, blue)`.
   This ends the frame, clears the framebuffer and draws the UI.
3. Before `presentDesktop()` swaps buffers, `desktopPixel(x, y)` returns
   24-bit RGB at a framebuffer coordinate measured from the top left.
4. Call `requestClose()` to exit at the next iteration. Always close the
   context in a `finally` block. Closing it cancels unfinished managed scopes
   and releases the GPU objects before destroying the window.

To build, append `--imgui-desktop --headers <glfw-include> --library <glfw-runtime>
--notice <glfw-LICENSE>` to the core staging command, keeping the ImGui include
directory first and its original `backends/` directory intact. Use the pinned
`glfw3.dll` or `libglfw.so.3`. Linux builds require the X11, XRandR and OpenGL
development headers. The desktop tests can run under Xvfb with Mesa.
The original seven core cases remain display-independent.

## 自动选择价签字号

[价签示例](examples/price_fit.xl) 在启动时准备四种字号，每帧从大到小测量价格，选择第一个能放进标签的字号。如果最小字号仍然放不下，就显示到收银台询价的提示。

```xl
ctx.prepareFont(26)
ctx.newFrame(480, 320)
if ctx.beginWindow("Price", 270, 160) then
    ctx.withFont(26, func()
        if ctx.measureText("$12.00").x <= 156 then ctx.text("$12.00") end
    end)
    ctx.text("SKU 40281")
end
ctx.endWindow()
ctx.render()
```

- 在帧外调用 `prepareFont(pixels)`，按当前上下文缓存内置 ProggyClean 字体，字号范围为 8 至 64 的整数。相同字号可重复准备。新增字体可能改变图集，先处理上一帧的绘制数据。CPU 模式在下一帧开始前重建图集，桌面模式由 OpenGL 后端上传纹理。
- 在已打开的窗口中调用 `withFont` 和 `measureText`。测量值是当前样式缩放后的布局尺寸。字号作用域允许嵌套，回调抛错或切换上下文都会恢复原上下文和字号。请在回调结束后再开关窗口、取消帧或关闭上下文。
- 字体由当前上下文的图集持有。底层接口移除字体后，请重新准备相应字号。请勿在回调中直接改动底层字体栈或销毁图集。内置字体适合拉丁字母和数字，需要其他字符时可加载包含相应字形的可信字体。

## 为货架编号补齐缺字

[货架编号](examples/bin_label.xl)在同一行使用多份字体。将 `XLANG_IMGUI_PRIMARY` 指向
包内的 `test/fixtures/metadata_cid.otf`，将 `XLANG_IMGUI_FONT` 指向
`test/fixtures/metrics_fixture.ttf`，然后运行 `xl run examples/bin_label.xl`。
第一份字体含 A，第二份补 B 和 C，内置字体补 D、连字符和数字。
范例检查所需字形，再生成 A-17 到 D-17 四行标签的绘制数据。

- 在帧外调用 `ctx.loadTrustedFontStack(name, sources, pixels, includeDefault=false)`。
  `sources` 是按优先级排列的非空字节串数组，只能传入可信字体。字号范围为 8 到 64 像素。
  设置 `includeDefault=true` 后会把内置字体排在最后。
- 合并后只有一个图集条目。同一字符存在于多个来源时，使用第一个能提供它的来源。
  用 `fontHasGlyph` 检查覆盖范围，`withNamedFont` 选择该条目。未覆盖的字符仍可能显示占位符。
- 字节由图集复制。任一后备字体加载失败时，会移除本次新建的条目，原有条目保持可用。
  `removeFont(name)` 一次释放整组。需要调整顺序时，在帧之间移除并重新加载。
- 需要从集合中选择字体或调整部分字符的来源时，用下面的 `loadTrustedFaces`。

## 只让指定字形使用标牌字体

[通道标牌](examples/aisle_sign.xl)用两种字体显示 `A-12   B-06   C-21`。
将 `XLANG_IMGUI_FONT` 指向 `test/fixtures/metrics_fixture.ttf`，运行 `xl run examples/aisle_sign.xl`。
示例字体虽然包含 B，程序只选择 A 和 C，B 和数字交给内置字体。

- `GlyphRanges()` 持有上游 `ImFontGlyphRangesBuilder`。`add(codepoint)`、`addRange(first, last)`
  和 `addText(text)` 合并字符。`contains(codepoint)` 查询单个码点，`clear()` 清空集合。
  数值参数只接受 1 至 65535 的非代理码点，闭区间不能跨越代理区。
  文本不能包含 NUL。当前 16 位 ImWchar 构建将补充平面字符读成 U+FFFD。
- `build()` 返回排好序的独立数组。每两个数表示一个闭区间，相邻区间会合并。
  空集合返回空数组，不附加 C 的结束标记。使用结束应调用 `close()`。
- 在 `loadTrustedFaces` 之前调用 `source.keepOnly(selection)`。
  ImGui 1.92 的动态字形加载使用排除列表，这里用选中区间的补集替换原列表。
  超过上游的 32 对排除区间限制会抛出 `ValueError` 并保留旧配置。
  修改或关闭构建器不会改变已生成的配置。用 `fontGlyphSource` 核对实际字体来源。

## 从字体集合制作分区标牌

[分区标牌](examples/zone_sign.xl)使用包内两个测试字体组成的 `test/fixtures/labels.ttc`。
将 `XLANG_IMGUI_COLLECTION` 指向它的绝对路径，运行 `xl run examples/zone_sign.xl`。
标牌用三角形区分 A 区，B 和 C 沿用常规字体，数字由内置字体补齐。测试字体使用简化轮廓。

```xl
auto regular = imgui.FontSource(data, 1)
regular.exclude(65, 65)
auto mark = imgui.FontSource(data, 0)
ctx.loadTrustedFaces("signs", [regular, mark], 32, true)
assert ctx.fontGlyphSource("signs", 65) == 1
```

- 只接受可信的字体数据。集合索引从 0 开始，独立 TTF 或 OTF 只能使用索引 0。
  先检查所选字体的表目录，底层 stb_truetype 仍要求字形等内部结构有效。
- `exclude(first, last)` 让当前来源跳过闭区间，最多 32 段。端点为 1 到 65535，
  区间不能包含代理码点。0 是上游的终止符。请在加载前设置，加载后更改不会影响已有图集。
- 在帧之间调用 `loadTrustedFaces(name, sources, pixels, includeDefault=false)`。
  每个来源各复制一份字体数据，同一集合中的多个来源也会分别占用内存。加载失败时撤销整个新条目。
- `fontGlyphSource(name, codepoint)` 返回排除后首个可提供该字形的来源下标，
  内置后备字体排在数组末尾，找不到时返回 -1。它不计缺字占位符、自动合成的省略号和栅格化失败。
  `fontHasGlyph` 保留上游的原始覆盖查询，即使某个字符被排除也可能返回 true。
- 当前使用 16 位 ImWchar。此功能不提供可变轴调节、复杂文字排版或彩色字形合成。

## 检查标签字体的字形

[货区标签](examples/zone_font.xl) 读取包中由 FreeType 测试生成器创建的微型字体。将环境变量 `XLANG_IMGUI_FONT` 指向包内 `test/fixtures/metrics_fixture.ttf`。A、B、C 使用货区字体，缺少的 D 单独用默认字体提示。业务代码可传入自己的可信字体文件。

```xl
ctx.loadTrustedFont("zone", file.readBytes(fontPath), 28)
bool available = ctx.fontHasGlyph("zone", 65)
```

- 在帧外加载单个 TTF 或 OpenType 字体。只使用可信来源。绑定检查文件头和表目录的范围，底层 stb_truetype 不校验所有字形数据。字体集合、可变轴选择和合并字形不在此接口内。
- 名称在同一上下文中唯一。字号为 8 到 64 的整数。ImGui 在调用中复制字节，调用方之后可以释放原数据。先消费上一帧的绘制数据，再增删字体。
- `fontHasGlyph(name, codepoint)` 查询原始字形覆盖。这个构建使用 16 位 ImWchar，拒绝代理码点和基本多文种平面以外的码点。CPU 后端默认预烘焙范围与字体自身的覆盖范围可能不同。
- 在已打开的窗口里用 `ctx.withNamedFont("zone", func() ... end)` 绘制。嵌套作用域和异常处理与内置字号相同。
- 在帧外调用 `ctx.removeFont("zone")`。成功移除时返回 true。名称不存在或字体已被底层接口移除时返回 false，并清理失效的登记。其他上下文中的同名字体不受影响。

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

## 手柄输入与导航

[控制器读数](examples/controller_monitor.xl)把一帧录制值送入 ImGuiIO。左摇杆向右偏转 0.625，扣除 0.25 的死区后得到 50% 的转向量，右扳机为 75%。范例无需接入设备。`test/gamepad_focus.xl` 用方向键移动焦点，分别用默认按钮和交换后的按钮确认发货，检查每次操作恰好触发一次。

- `setNavigation(keyboard, gamepad, swapButtons=false)` 在帧外设置键盘和手柄导航，保留其他配置位。`swapButtons` 对调确认与取消键。
- GLFW 桌面后端负责发现设备并在 `desktopFrame()` 中更新手柄状态。可在帧中读取 `gamepadConnected()` 和 `gamepadValue(key)`。手动管理连接或注入模拟量会抛出 `RuntimeError`。
- 自有输入后端可在帧外调用 `setGamepadConnected(true)`，然后在 `newFrame` 前提交当前状态。`gamepadAnalog(key, value)` 接受 0 到 1 之间的强度，与 GLFW 相同，超过 0.10 记为按下。`gamepadStick(right, x, y, deadZone=0.25)` 的第一个参数选择右或左摇杆。每轴范围为 −1 到 1，向右、向下为正。每轴独立去除死区并把剩余行程映射到 0 到 1。
- 断开时调用 `setGamepadConnected(false)`。ImGui 在下一帧清空手柄按键和模拟量。读取的是当前帧处理后的值，不能用事件刚入队时的数值推断控件响应。同帧多次按下和释放可能由 ImGui 分帧处理。

## 窗口尺寸约束

`beginConstrainedWindow(name, minimum, maximum, resize, width=280, height=160)` 与
`beginWindow` 一样，需要在返回后调用 `endWindow()`，包括返回 false 的情况。
宽高同时传 0 时保留调用方设置的初始尺寸。每个方向可分别指定非负的最小值和最大值，
同一方向同时传 -1 则沿用当前大小。使用 `vec2` 创建尺寸向量。

`WindowSizer` 依次接收限制后的期望大小、当前大小和窗口位置。三个 `ImVec2` 都按值传递。
回调返回新的大小，允许超出初始区间，ImGui 再截去小数并应用样式最小值。
返回值须非负、有限且小于 2 的 31 次方。在一次 Begin 中可能多次求值，应只计算尺寸。
不能在回调中重入同一个托管上下文。回调返回时恢复调用前的上下文，回调抛错时先结束
本次窗口再传播异常，此时不要再为它调用 `endWindow()`。原生接口的延迟回调仍由调用方管理。

- [视频预览尺寸](examples/preview_size.xl) 将窗口宽高对齐到 16 × 9 的整数倍，纯 CPU 包也能运行。
- 桌面包另带 `examples/palette.xl`。设置 `XLANG_IMGUI_DEMO=1` 后运行，拖动窗口右下角让色块按整列排列，单击色块预览背景色。不设置时自动验证三、四、五列和背景像素。

## 按需读取的组合框和列表框

[商品选择](examples/product_picker.xl) 用一个组合框切换商品分类，列表框按需生成一万个货号中的少量标签。这个范例可在纯 CPU 包运行，输出 `Lighting-10042`。

桌面包还提供[配送排班](examples/dispatch.xl)。设置 `XLANG_IMGUI_DEMO=1` 可选择配送区域和发车时间，切换区域后班次回到首项。不设置时程序隐藏窗口，自动检查三个区域的班次数和背景像素。

- `Context.combo(label, current, count, item, rows=-1)` 和 `listBox` 返回本帧选中的索引。索引从零开始，`-1` 表示未选择。空列表只能使用 `-1`。把返回值保留到下一帧，过滤数据后请同步重置过期索引。
- `rows` 控制下拉框最大行数或列表框高度，传正数或默认值 `-1`。`ItemLabel` 接受 `c_int` 行号并返回不含零字节的字符串。临时字符串按调用复制，当前控件结束即释放缓存。ImGui 可能请求预览、可见行、选中行或重复请求同一行。避免在回调里依赖调用顺序或进行耗时操作。
- 回调中禁止重入同一托管上下文。切换其他上下文后，绑定会恢复原上下文。异常发生后不再请求后续标签，控件结束时重新抛出异常。

## 在控件之间拖放数据

桌面包中的[包裹分配](examples/dispatch_board.xl)支持把包裹拖到发车班次上。设置 `XLANG_IMGUI_DEMO=1` 可交互操作。默认隐藏窗口并检查三帧的绘制结果。`test/drag_input.xl` 通过 ImGuiIO 发送鼠标事件，两个包都能运行。

- 在有 ID 的按钮之后调用 `ui.dragSource(tag, data, preview)`。类型名按 UTF-8 计 1 到 32 字节，不可含零字节或以下划线开头。`data` 为原始字节，允许空内容和内嵌零。预览文字可省略。返回 true 表示本帧拖动处于活动状态。
- 在接收控件之后调用 `ui.dropTarget(tag)`。默认只返回已经交付的数据，类型不匹配或没有交付时返回 null。传入第二个参数 true 可提前检查候选数据。刚进入时 `preview` 和 `delivery` 可能同时为 false。
- 只在 `delivery` 为 true 时更新业务数据。`preview` 表示上一帧确认了该目标。结果保存 `sourceId` 和独立的 `data` 副本，下一帧和关闭上下文后都可读取。
- 这两个方法负责配对 ImGui 的 Begin 和 End 调用。不要在手写的原生拖放作用域内嵌套调用。这里的拖放只在同一个 ImGui 上下文内生效。

## 高分屏上的绘制命令和裁剪范围

[标签裁剪](examples/label_clip.xl)在 320 × 200 的逻辑画布上模拟双倍像素密度。逻辑坐标 (12, 20) 到 (172, 65) 的标签转换成像素坐标 (24, 40) 和 320 × 90 的裁剪范围。CPU 模式下在 `newFrame` 前设置 `ctx.io().DisplayFramebufferScale`，桌面模式由 GLFW 提供实际比例。

- 调用 `render()` 或 `drawDesktop()` 后用 `ctx.drawSnapshot()` 复制本帧尺寸、横纵缩放和命令列表。下一帧或关闭上下文后副本仍可读。每个命令的 `firstIndex` 和 `baseVertex` 相对于 `listIndex` 指定的绘制列表，单位分别是索引和顶点。
- 裁剪框先减去视口原点，按两轴比例缩放，再向外取整并限制到帧缓冲区。原点在左上角，`right`、`bottom` 不含边界。使用左下原点时可把纵坐标换成 `pixelHeight - bottom`。驱动实际裁剪的分数像素取整策略可能不同。
- `drawable()` 排除空裁剪框、零索引和带回调的命令。`hasCallback` 只标记回调存在，读取快照不会执行回调。快照用于检查绘制批次和裁剪，不保留纹理、顶点和索引内容。需要渲染时在当前帧内使用 `drawView()`，并遵守上游回调协议。

## 窗口关闭后回放点击

[运输线路命中测试](examples/lane_pick.xl) 先绘制两条重叠的线路，再关闭上下文。
回放时先按帧缓冲区像素检查裁剪框，再把点击坐标换回逻辑坐标，
按三角形的绘制顺序选择最上层线路。范例用纯色不透明矩形表示线路，
没有模拟纹理、透明度或抗锯齿。

- `ctx.drawMesh()` 在渲染完成后调用。`mesh.snapshot` 包含命令和缩放，
  `displayX`、`displayY` 是逻辑坐标原点。每个列表的顶点和索引都复制到独立字节串。
- 对非回调命令，令 `data = mesh.lists[cmd.listIndex]`。
  第 `i` 个顶点读取位置是 `cmd.baseVertex + data.indexAt(cmd.firstIndex + i)`，
  其中 `0 <= i < cmd.elementCount`。`vertexAt` 返回位置、UV 和原始颜色。
- 当前 x64 SDK 的 `vertices` 每项 20 字节，依次为四个单精度值和一个无符号颜色字。
  `indices` 每项 2 字节。两者均沿用本机字节序。读取时检查位置和长度。
- 复制成本随顶点和索引数量增长。纹理、原生回调及其数据不在副本中。
  如需完整绘制，请在原帧内使用渲染后端。

## 在绘制过程中检查图层

[装箱单绘制统计](examples/draw_timeline.xl)在标题和明细之间插入分界，
关闭上下文后根据快照分别统计两段的索引数。无需图形后端。
[通道封闭检查](examples/zone_capture.xl)在隐藏的 GLFW 窗口中先画绿色通道，
再覆盖红色作业区。它在两次绘制之间和覆盖后读取同一像素，需要 OpenGL 3.3。

- 在可见窗口内调用 `ui.drawMarker(id)`，也可以在 `canvas` 回调中调用。
  编号为 1 到 2147483647 的整数，可以重复。每次调用生成一条单独的绘制命令。
  SDK 复制编号，绘制列表不保存 xlang 闭包。标记会打断批处理，适合放在图层边界。
- `render()` 后，`visitDrawMarkers(func(int id) ... end)` 按最终绘制列表顺序
  访问标记并返回次数。可重复访问，下一帧开始或关闭上下文后上帧数据失效。
  这项操作跳过其他原生回调。快照中的 `DrawCommand.markerId` 为标记编号，
  其他命令为 0。标记命令的 `hasCallback` 为真，`drawable()` 为假。
- 桌面帧可用 `drawDesktopWithMarkers(visit, red, green, blue)` 绘制，
  三个背景色分量可省略。OpenGL 执行到标记时同步调用 `visit`。
  在此回调中，`desktopMarkerPixel(x, y)` 读取当前后缓冲区的 RGB 值。
  坐标以帧缓冲区左上角为原点，逻辑位置需乘 `ui.io().DisplayFramebufferScale`。
  请在绘制前保存缩放比例。像素回读可能导致 GPU 同步等待。
- 回调期间不能关闭或重入当前上下文。回调抛错时跳过后续标记通知，
  恢复上下文后向调用方传递异常。已发出的绘制命令不会回滚。
  出错的桌面帧不能提交，请重新开始一帧。`drawDesktop()` 无需提供回调，
  仍可正常绘制带标记的帧。

## 在月台平面图上规划路线

[月台路线](examples/loading_bay.xl)在 CPU 上生成网格。红色的 L 形货区旁有
一条由四段折线和箭头组成的通道。程序检查裁剪区域，不需要窗口。
使用桌面包可运行 [安全间距预览](examples/bay_preview.xl)。把
`XLANG_IMGUI_DEMO` 设为 `1` 后拖动滑块。图中每个逻辑像素代表一分米。
安全间距小于 24 分米时可直行 32 米，达到 24 分米时改走南侧通道，
全程 44 米。默认在隐藏窗口分别绘制这两种情况。

- 在 `beginWindow` 返回可见后调用 `ui.canvas(width, height, paint)`。
  宽高为大于 0 且不超过 1048576 的逻辑像素。画布占一个布局项，
  完全不可见时返回 `false` 并跳过回调。画布左上角是局部原点，
  横轴向右、纵轴向下。画布范围与上级裁剪范围取交集。
- 在回调内用 `ui.polyline(points, color, thickness=1, closed=false)`
  或 `ui.fillPolygon(points, color)`。点为 `array<imgui.ImVec2>`，
  颜色为 `imgui.vec4(r,g,b,a)`，各通道通常取 0 到 1。坐标转成屏幕空间后
  必须在正负 1048576 范围内。折线接受 2 到 1024 个点，闭合至少 3 个点，
  线宽大于 0 且不超过 4096。相邻点不可重合。闭合时无需重复首点。
- 填充接受 3 到 512 个点组成的单一简单多边形。引擎使用顺时针轮廓，
  绑定在临时副本中调整方向，自动选择凸形或凹形绘制。拒绝自交、
  非相邻边接触、连续三点共线及带重复首点的轮廓。没有内孔参数。
  输入错误抛出 `ValueError`。不支持顶点偏移的渲染器在本次绘制可能
  溢出 16 位索引时抛出 `RuntimeError`。
- 回调结束后不再借用点数组。回调里不能关闭当前上下文或提交普通控件。
  回调抛错也会恢复当前上下文和裁剪栈，再向调用者传递异常。
  已提交的图元仍保留在本帧中，需要放弃整帧时可调用 `cancelFrame()`。

## 关闭界面后检查标签字形

[装箱标签校样](examples/packing_proof.xl)用默认字体绘制 `N12-0042`，关闭上下文后，
按每个四边形的 UV 在字体图集中检查是否存在非零透明度的像素。运行
`xl run examples/packing_proof.xl`，预期得到 8 个有墨迹的字形。此例只检查
这组可打印 ASCII 字符是否有像素，不检查字形是否正确或被遮挡。

- `ctx.drawTexturedMesh(maxTextureBytes=16777216)` 在渲染完成后复制几何和命令实际引用的 CPU 纹理。
  `mesh.texturesCaptured` 为真。普通 `drawMesh()` 保持原有复制范围，该字段为假。
- 遍历 `mesh.snapshot.commands` 时跳过回调和空命令。若 `cmd.textureIndex >= 0`，
  用 `mesh.textures[cmd.textureIndex]` 取纹理。相同图集只复制一次，上传前编号可以为零。
  `slot` 是原帧纹理表中的位置，不跨帧标识资源。像素按行紧密排列，`channels` 为 1 表示 Alpha8，
  为 4 表示 RGBA32。两者的透明度都在像素最后一个字节。
- 应用传入的外部纹理只保存 64 位 `cmd.textureId`，`textureIndex` 为 -1。
  快照不读取 GPU 像素，不延长纹理寿命，不执行用户回调。关闭窗口后编号可能失效或被重用。
- `maxTextureBytes` 范围为 0 至 2147483647，只限制所有去重后纹理的像素总字节数。
  参数非法或超过预算抛出 `ValueError`。纹理不在当前帧的列表中、缺失像素、格式不符、
  已销毁或复制分配失败时抛出 `RuntimeError`。失败后仍可在同一帧重试。

## 批量选择和运单打印

[运单打印](examples/shipping_labels.xl)预选连续三张订单，去掉一张，再补选一张。按包裹数汇总后输出 `3 orders, 6 labels`。范例只绘制预览，不访问打印机。桌面循环应在帧外创建一次 `Selection`，各帧传入同一对象。

- `Selection(n)` 以从 0 开始的行号存储选择。`size()` 返回总行数，`count()` 返回已选数，`contains(i)` 查询行。`set(i)`、`setRange(first, last)` 均默认选中，传入末尾参数 `false` 可取消。区间包含两个端点。越界和逆序在写入前抛出 `ValueError`。`setAll(false)` 清空选择。
- 在窗口内调用 `ui.multiSelect(label, state, item, height=140)`。普通点击、Ctrl 加选、Shift 连选、Ctrl+A 和 Esc 由 Dear ImGui 处理。控件在绘制前后各消费一次原生请求，调用返回后即可读取选择。回调出错时会还原上下文并结束列表，已应用的输入不会回滚。
- 行高固定，`item` 只需按行号提供单行标签，可能收到可见区域之外的连选起点。请勿在回调中修改选择、重入当前上下文或调用原生绘制接口。标签可重复，不能包含换行或 NUL。排序或筛选后须按业务主键重建行号映射和选择，并改用新控件 ID，以免沿用旧的连选起点。

## 可排序的长表格

桌面包的 `examples/replenishment.xl` 展示 2,000 个商品的补货清单。默认按缺货量降序，
正数表示需要补货。设置 `XLANG_IMGUI_DEMO=1` 可滚动表格，单击表头排序，
按住 Shift 再单击其他列可添加次要排序条件。不设置时自动绘制三帧并核对数据。

`beginWindow(name, width=280, height=160)` 只在首次使用时设置窗口大小。
宽高同时传 0 时保留应用通过 `ImGui_SetNextWindowSize` 指定的尺寸。
在窗口内调用 `table(name, columns, count, cell, sort=null, height=180,
includeRow=-1, multiple=false, tristate=false, hideable=false, reorderable=false, layout=null)`。表格不可见时返回 false。
每个 `TableColumn(label, id=0, defaultSort=false, descending=false, defaultHidden=false, noHide=false, noReorder=false, noSort=false, noSortAscending=false, noSortDescending=false)` 声明一列。
原生排序要求变化时，`sort(keys)` 接收有序的 `SortKey` 快照，包括列 ID、原始列索引、
排序优先级和方向。启用三态排序时空数组表示取消排序。回调成功后才清除排序请求。
排序回调只更新数据，在 `cell(row, column)` 中提交控件。行列索引从 0 开始。

每个单元格可放一行文字或一个普通高度的控件。行裁剪依赖等高行。
`includeRow` 可额外提交指定行，便于定位选中项，不会自动滚动。
托管表格会为每个单元格压入行列 ID，并在成功或抛错时恢复上下文和释放裁剪器。
回调期间不要结束窗口、切换帧、关闭当前上下文或嵌套托管表格。
自行打开的原生作用域须在回调返回前配对结束。变高行和自定义表头请使用原生 API。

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
Native callback types accept matching function pointers. Managed plots, text edits and tables support xlang closures.

A native handle only borrows its address. Use the matching native release
function for allocations you own. Never free an IO, style, font, vector or
draw object obtained as a borrowed view. `io()` is valid up to context close.
`drawView()` and `drawData()` return typed and raw views of the rendered
frame. They and all nested views expire at the next frame or context close.
Use `render()` for counters, `drawSnapshot()` for commands and `drawMesh()` for copied geometry. A vector's
`_At` helper returns null out of bounds. Data may move when a vector changes.
The pointer read/write helpers require valid typed storage and a valid index.
The raw API obeys upstream assertions and does not validate stale pointers.

See `test/abi.xl` for styles, settings, IDs, tables and storage, `test/draw.xl`
for vertices, indices and draw commands, `test/input.xl` for input across
frames, and `test/lifetime.xl` for error recovery and callback lifetimes.

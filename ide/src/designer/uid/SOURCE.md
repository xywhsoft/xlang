# UIDesign component source

The C files and headers in this directory come from the XGE repository at
commit 3ee979d35f80171dc34df63151626238219ad87e, under
apps/UIDesign/component/src and apps/UIDesign/component/include. The files are
compiled with the IDE's qualified SDK, which supplies the XUI and XRT imports.

The IDE keeps the canvas input overlay attached across preview refreshes so it
can retain pointer capture during design gestures. The embedded component uses
native Panel and Window clients, SplitLayout panes, DockPanel window clients,
Tabs pages, Accordion clients, ScrollFrame viewports, and ScrollView content widgets for
nested controls. It stores ListView items, TreeView nodes, TableView and TableGrid
columns, rows and spans, DockPanel windows, SplitLayout panes, and container
pages and sections as structured records. The IDE supplies the property editors
and generates the corresponding xlang modules.

Right-click a ListView row on the canvas to set or toggle its initial selection.
Alt+click selects the row, Ctrl+Alt+click toggles it, and Shift+Alt+click
extends the selection in range mode. Double-click a row to open its item
settings. Ctrl+double-click opens the default event handler. In TableView or
TableGrid, use Alt+click to set the initial row or cell in the current
selection mode. Ctrl+Alt+click on the current selection clears it. Both actions
are available from the cell's context menu. On TreeView,
Alt+click sets the initial node and Ctrl+Alt+click on it clears the selection.
Both actions are available from the node's context menu. Double-click a visible
node to edit its caption and properties. Ctrl+double-click opens the TreeView's
default event handler. Hold Alt while dragging a node to
move its subtree to another level. The outline around the target row indicates
a drop into that node. A line at the row's top or bottom indicates insertion
before or after it. Dropping into a node expands it. With the matched TreeView
SDK, clicking a disclosure arrow or checkbox edits the node's initial state.
Collapsing a branch that hides the initial selection clears that selection in
the same history entry. Double-click a
DockPanel tab or docked caption to select that window in the window editor.
When removing a dock window that contains controls, choose a destination window
from the draft. Apply the window list to move the controls and remove the old
window in one undoable edit. A destination can be a window added in the same
draft.

SplitLayout, Tabs, Accordion and Carousel also let you choose a destination
when deleting an occupied pane, page or group. Choose any remaining or newly
added item in the destination list, then click Delete. Apply moves the child
controls and removes the old item in one undo step. Child IDs, relative
positions and nested descendants are preserved. If a draft destination is
also deleted, its new destination receives the staged children. The native
fixture exercises Cancel, chained moves, undo and redo, reopening, and F5
runtime placement. [Verification record](F:/CodexBuilds/xide-container-slot-removal-20261206/r1/verification.json)

Use **编辑事件** in a control's canvas context menu to choose a declared event.
Bound entries show the handler name and open its existing code. Choosing an
unbound event generates its typed handler. The Properties and Events tabs
preserve the selected column, pane or other outline item. Events belong to the
owning control. The registry audit matches all 65 declared events to code
generation routes. The native fixture creates a validation handler, reopens a
bound handler, checks subitem selection and runs the generated callbacks.
[Verification record](F:/CodexBuilds/xide-canvas-events-20261206/r2/verification.json)

## Migration coverage

The standalone XGE designer registry in `apps/UIDesign/src/ui_design_registry.c`
defines 62 controls and their design properties. The IDE registers all 62
controls and its own form root. An entry on the toolbox establishes control
availability. Control-specific property coverage and shared widget layout,
typography, assets, and events are tracked independently.

The compiled registry inventory covers all 1,627 control-specific entries in
the current standalone registry. It finds 1,603 exact property keys and 24
alternate keys with registered destinations and legacy conversion paths. All
62 controls register 49 layout fields and 32 common widget fields. The 44
controls that support authored fonts register four font fields. The inventory
and alias map are recorded under
`F:/CodexBuilds/xlang-ide-ui-layout-overflow-01a22adb/inventory/`.
The December 5 recheck used the current XGE working tree and the compiled IDE
registry. It found the same property declarations and confirmed registration
for all 88 XGE complex properties.
See the [current XGE schema recheck](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/current-xge-designer-schema-recheck-20261205.json).

The December 7 [registry and behavior recheck](F:/CodexBuilds/xide-migration-audit-1796636799/grid-asset-rebase-delivery.json)
matches the same registry declarations against the live XGE sources. It also
matches all 88 XGE complex properties to editors opened by the native fixture.
The toolbox fixture places, saves and reopens all 62 controls, and F5 runs their
generated form.

The December 8 fixture opens 493 property routes, including all 88 specialized
routes in the current XGE registry. It verifies unchanged Apply on 492 form
snapshots and edits, undoes, redoes and reopens the long Markdown fixture.
The toolbox fixture places all 62 controls and runs the saved form.
[Toolbox and inspector verification](F:/CodexBuilds/xide-dock-drop-20261208/gallery-delivery.json)

The December 9 audit matches the current standalone XGE registry and
inspector files to the earlier audited sources. The compiled IDE registry
includes custom editors for eight content-size and offset properties on
ScrollFrame and ScrollView.
[Registry recheck](F:/CodexBuilds/xide-table-full-text-runtime-20261209/registry-recheck/result.json)

The design toolbar opens **预览窗体** as a separate native window using a
snapshot of the current design. It requests the authored dimensions and
arranges the same preview instance when its client size changes. Relative
assets resolve from the original form directory. The command-line preview
accepts `--preview-form PATH --size WIDTH HEIGHT` for a saved design, with each
dimension between 8 and 4096. The F5 command builds and runs the generated
xlang modules and business handlers.
[Resizable preview verification](F:/CodexBuilds/xide-form-preview-20261208/delivery.json)

Open **预览尺寸…** for the 480 × 600 and 1280 × 720 presets. Each preset
opens a preview directly. The width and height fields start at the current
form dimensions. Use **按此尺寸预览** to open a custom size from those fields.
[Size dialog verification](F:/CodexBuilds/xide-preview-sizes-20261208/delivery.json)

When a selection has different values for a shared scalar property, click
**多个值…** to open the batch editor. Boolean and enum fields use a dropdown.
The enum list contains values supported by every selected control. Color
fields use the native RGBA picker. Numeric fields keep the model's precision,
including values outside the exact range of the native float spinner. Apply
validates every selected control and records the edit in one undo step. The
fixture imports a Button and a Label from XGE, tests Cancel, invalid input,
history and reopening, and runs the generated form through F5.
[Verification record](F:/CodexBuilds/xide-batch-properties-20261206/r2/verification.json)

The TableGrid and TableView merge verification also checked the latest local
registry and inspector sources against the compiled IDE. It found all 1,627
control-specific and all eligible shared property mappings.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-canvas-merge-result.json)

The Windows toolbox fixture places all 62 registered controls on one form
using the native toolbox buttons and canvas pointer events. It verifies each
control's parent and geometry, undoes and redoes the first placement, and
compares the complete form before saving and after reopening. F5 compiles the
generated xlang sources and checks that every control has its native context
after layout. The same candidate opens all 483 custom inspector routes and
compiles and runs a native button callback in the event-editing fixture.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-toolbox-gallery-result.json)

The December 6 Windows build of the complete IDE verifies the current XGE
registry against the compiled candidate. In one session, the business-code
and return-to-design toolbar buttons switch the docks and their toolbar
commands. Each mode restores its own dock state. The native regression
places, saves, reopens, compiles and runs all 62 toolbox controls, opens
485 custom property editors, and executes a generated event callback. The GUI
also generates and runs the Popup project from the workbench. The candidate
uses a matched XGE SDK, compiler, and language server in a separate directory
because the previous SDK lacked the CodeEdit scoped-find API.
[Verification record](F:/CodexBuilds/xide-designer-live-entry-20261206/workbench-entry-result.json)

The default vendored SDK now includes the CodeEdit scoped-find API and XRT
revision d93ac3ac. A build using the default SDK compiled and opened both form
and source views. The CodeEdit test sets a UTF-8 find range on the
canvas, checks undo and redo, reopens the design, imports legacy offsets, and
runs the generated form with the same scoped search. Native C and xlang editor
input, IME, and find and replace passed with the same SDK. The ordinary
publication build stops at the command catalog's compiler binding, and the
installed form package still has the older header.
[Verification record](F:/CodexBuilds/xide-designer-default-sdk-20261206/default-sdk-result.json)

The installed compiler still runs the existing XGE headless example. The
new generated CodeEdit form requires the scoped-find declaration from the
updated package. The installed compiler rejects a checked output declaration
in the updated XGE package, so upgrading the package also requires its
matching compiler. The matching pair builds and runs the form with default
package discovery. A replacement package also needs the 3D features and
dynamic linkage provided by the installed runtime.
[Verification record](F:/CodexBuilds/xide-designer-package-matrix-20261206/package-compatibility-result.json)

The staged hosted and static package variants each retain the 98 features
of the installed packages and include XGE3D. The matching compiler runs the
generated CodeEdit form through JIT, static compilation and dynamic
compilation. The dynamic executable runs with its verified xge3_host.dll
beside it. The 3D camera and matrix example passes through the hosted and
static variants.
[Verification record](F:/CodexBuilds/xide-designer-package-matrix-20261206/native-package-pair-result.json)

With both variants present, the IDE's normal Run task discovers the packages
beside its compiler, selects the static archive, regenerates the CodeEdit
sources, and runs the form. This check starts from the authored project files
and confirms they retain their original bytes.
[Verification record](F:/CodexBuilds/xide-designer-package-matrix-20261206/full-package-workbench/result.json)

The isolated Windows workbench builds with ordinary command catalog validation.
The catalog binds 23,575 entries to the exact compiler used by the Run task.
The GUI opens C and xlang source and runs the CodeEdit form from authored
project files. The current XGE registry and the matched IDE agree on 62
controls, 1,627 control-specific properties, all eligible shared properties,
and editor coverage for 88 XGE complex properties. Native tests place and run
all 62 controls, exercise 485 IDE property routes, and cover legacy import,
history, reopening, generated callbacks and deterministic source generation.
The ListView generation test checks the native layout before restoring scroll.
The staged build reuses the verified language server because the current
frontend profile fails its rebuild gate. Its record includes the Windows
standalone embedding failure and the earlier source editor caret failure.
[Verification record](F:/CodexBuilds/xide-designer-package-matrix-20261206/catalog-qualified-designer-result.json)

The current Windows workbench and language server were rebuilt through the
normal Release entry point in a separate runtime directory. Its command catalog
matches the compiler binaries and source revision. The launched workbench
opened the authored table project, generated its layout and event files and
ran the form with the compiler found in that runtime. Tests linked against the
same build place and run all 62 toolbox controls, open 485 inspector routes,
import a standalone UIDesign project and execute a generated event callback.
The rebuilt language server resolves generated event bindings and business
handlers. The installed compiler and catalog still have different bindings.
Both compiler versions reproduce the Windows TLS error in the standalone
embedded-xlang test.
[Verification record](F:/CodexBuilds/xide-designer-release-pair-1796640638368/designer-normal-release-delivery.json)

CodeEdit redo places the caret at the end of the final replayed edit. The
current IDE SDK carries this native fix. The workbench test verifies that the
source editor advances its caret after redo and that the form's code content
dialog can redo UTF-8 text before applying, saving and reopening the design.
An authored CodeEdit form runs through the actual IDE's F5 entry point and
checks the caret in its generated program. Static, dynamic and JIT runs use
the updated native packages. The standalone document fixture still reproduces
the same dirty-state assertion with both SDKs.
[Verification record](F:/CodexBuilds/xide-codeedit-redo-20261206/codeedit-redo-delivery.json)

The paired Windows Release build now compiles xlang-ls from the exact audited
currency frontend and verifies the refreshed command catalog against the
updated XGE packages. The rebuilt service resolves a generated callback to
its authored handler, refreshes the position after an unsaved edit, and
provides the typed hover and outlines for the business, layout and event
sources. Native C and xlang workbench checks and real designer F5 execution
pass with that pair. The active compiler working tree differs in 35 pinned
frontend inputs. The Release candidate uses the audited frontend snapshot.
[Verification record](F:/CodexBuilds/xide-source-lsp-20261206/designer-source-lsp-delivery.json)

ColorPicker, DatePicker, Cascader and ComboBox apply their authored startup
popup state after form layout and floating-window placement. Both the native
preview and generated form check the effective visibility and enabled state
through the native parent chain. The F5 regression opens a ComboBox below a
sibling in a column with an authored gap. It checks the arranged position
before an extra layout pass and checks that disabled or hidden branches keep
their pickers closed.
[Verification record](F:/CodexBuilds/xide-picker-startup-20261207/startup-delivery.json)

The current XGE registry and inspector were preprocessed and compared against
the compiled IDE registry. All 62 XGE controls, 1,627 control-specific property
keys and 88 specialized editor registrations have IDE counterparts. The
comparison also covers shared layout, widget and font registrations.
[Registry comparison](F:/CodexBuilds/xide-picker-startup-20261207/schema/results.json)

When a legacy UIDesign v1 container configures a single table track in its
native client and omits the target index, the importer records track 0. Generic
widget layout still defaults to the widget's outer table cell. The nested
Widget and Panel fixture checks both rules, the collection tracks, and the
child's rectangle in the preview, after reopening, and in the generated form.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-legacy-client-layout-tracks-result.json)

The XGE import command accepts standalone UIDesign v1 JSON, component JSON,
and `UIDSHELL1` project files. Shell imports retain the original C business
source byte for byte in a sibling `.legacy.c` file. The editable form gets a
business `.xl` file with typed event stubs for porting the handlers. Names that conflict with
xlang or need separate signatures get distinct names in the generated code,
with the original names recorded above the stubs. The fixture uses the Shell's saved
`exercise.uidproj` and the standalone `sdk_preview.json`. It checks source
preservation, file collisions, a truncated project, native preview, reopening
the named event, and F5 execution of the generated forms.
[Verification record](F:/CodexBuilds/xide-uidesign-project-import-20261206/r3/verification.json)

Save As carries the C archive to the new form and updates its filename in the
business source file. The regression compares the archives byte for byte,
including a UTF-8 BOM and CRLF variant, and preserves an existing archive
when the destination conflicts. F5 runs the xlang handler in the original
and copied forms.
[Verification record](F:/CodexBuilds/xide-shell-copy-archive-20261207/shell-archive-delivery.json)

The IDE reserves one form root in addition to the 512 controls supported by
the standalone UIDesign model. The standalone XGE reader and writer verify
the full-capacity fixture, and the IDE imports the resulting file with its
nested child intact. The capacity check rejects a 513th authored control
before creating the destination. Native editing checks cover the last child,
undo, redo and reopening the saved form. F5 counts 511 top-level widgets and
checks the remaining widget in its Panel client with the edited caption.
[Verification record](F:/CodexBuilds/xide-legacy-capacity-20261206/r2/verification.json)

Legacy UIDesign v1 import accepts the standalone 16 MiB source limit.
Converted forms have a 32 MiB document limit to accommodate editable fields
and their preserved source data. An exact-limit source with 512 controls
produces a larger component file. The regression edits its nested label,
undoes and redoes the change, saves and reopens the form, and runs the
generated xlang with F5. It also checks two large files saved by XGE itself,
rejects the first byte above the v1 limit before creating output, and
verifies file monitoring and dirty session recovery on the larger form.
[Verification record](F:/CodexBuilds/xide-legacy-document-boundary-20261207/legacy-document-delivery.json)

Imported source records allow up to 1 MiB per control. The standalone XGE
reader and writer verify a control with 128 properties whose escaped JSON
exceeds 512 KiB. The IDE preserves all source values when the imported form
is edited, saved and reopened. Editable collections retain their 512 KiB
limit. Undo stores the changed span and a current document checkpoint. The
large-form test undoes and redoes two consecutive edits. A model test covers
JSON normalization, cancellation and making a new edit after undo. The
packaged desktop candidate renders the 512-control design. Its model and
xlang modules match the fixtures that ran through F5 byte for byte.
[Verification record](F:/CodexBuilds/xide-large-form-history-20261207/form-migration-delivery.json)

For legacy UIDesign v1 forms, the importer converts fractional margins, padding
and tooltip anchor rectangles to pixels as the standalone XGE designer did.
Tooltip offsets and delay keep their fractional values. The layout fixture
checks the native child rectangle and tooltip settings in the preview, after
reopening, and in the generated program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-legacy-pixel-properties-result.json)

The design canvas applies the authored startup visibility when XUI arranges
the form. A hidden branch stays selectable in the control tree and its
properties remain editable. To display hidden controls on the canvas, check
**显示启动时隐藏的控件** in the canvas context menu. The check belongs to
the open design view. Opening the form restores the startup layout.
The fixture imports a hidden container with a child, toggles the view, and
checks the surrounding layout after property edits, undo and reopening.
F5 confirms the generated form collapses the hidden branch's space.
[Verification record](F:/CodexBuilds/xide-startup-visibility-1796647050028/startup-visibility-delivery.json)

The canvas also uses the authored startup enabled state. A disabled container
passes that state to its descendants through XUI. Select and edit their
properties on the canvas or in the control tree. Check **临时启用画布控件** in
the canvas context menu to use native gestures on startup-disabled controls.
This setting belongs to the open design view. A migrated form verifies canvas
selection and slider editing with undo, redo and reopening. F5 runs the
generated form and verifies that it starts with the edited slider value and the
authored disabled state.
[Verification record](F:/CodexBuilds/xide-startup-enabled-1796648118081/startup-enabled-delivery.json)

A startup-hidden Window stays closed in both the native preview and the
generated program. Calling `setOpen(1)` opens it on demand. The generated
Popup open method checks the availability of the authored anchor and of any
explicit placement owner. A popup inside a disabled panel opens after the
panel is enabled and the chosen owner is available. F5 verifies both paths,
including a Window marked topmost and Popup settings imported from UIDesign.
[Verification record](F:/CodexBuilds/xide-overlay-startup-1796648642174/overlay-startup-delivery.json)

The IDE test suite exercises Window and the display controls consecutively in
one offscreen XGE workbench. It verifies the Window icon after reopening and
the QrCode center icon, crop, and size in the encoding form. With a compiler
configured, the same workbench builds and runs both generated forms through F5.
The broad form test also uses the native graphics backend for its image and
font checks.
[Verification record](F:/CodexBuilds/xide-qr-workspace-1796649288865/native-artwork-tests-delivery.json)

The Content Layout group exposes all four padding sides for controls such as
Button and Label. The inspector shows the native inset when no value has been
authored. Select a padding row, then hold Alt and drag the guide on the canvas.
Reset restores the native default for every selected control in one undo
step. Imported UIDesign v1 buttons, checkboxes, radio buttons and toggles
retain zero padding on any side that the old form omitted.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-leaf-padding-result.json)

Select one of a child control's margin properties, hold Alt, and drag an
edge toward the control to increase its margin. Purple guides show the
four edges and the current margin bands. The parent arranges its children
while the pointer moves. Release commits one property edit. Escape or
pointer capture loss restores the previous layout. The fixture imports a
legacy horizontal layout, edits all four margins including at 110 percent
zoom, reopens it, and checks the native sibling positions under F5.
[Verification record](F:/CodexBuilds/xide-canvas-margins-1796644766935/canvas-margins-delivery.json)

The table layout forms let users restore a selected row or column to its
native default. They preview the change before Apply and save it in one undo
entry. Editing another track preserves any old single-track setting, including
its precedence beneath the authored collection. Restoring a track removes its
own settings and any old setting that would reappear at the same position.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-track-reset-result.json)

The row and column forms have a resize handle on each visible track. Drag the
dashed edge to adjust the size. An automatic track takes its displayed size as
the starting point and becomes fixed after the drag. The draft keeps the
track's size bounds. Escape or lost pointer capture restores the state at the
start of that drag. Apply records the whole draft in one undo step. The native
fixture resizes both axes, checks the preview group stays stable while dragging
an edge track, and verifies the saved sizes and bounds in the F5 program.
[Verification record](F:/CodexBuilds/xide-table-track-resize-20261206/r4/verification.json)

The row and column previews scale down when fixed sizes or minimum sizes
would push resize handles outside the visible area. A drag uses the preview
scale at pointer-down to compute the change in form pixels. The regression
imports a UIDesign v1 table, drags both oversized tracks to their maximums,
and checks Escape, undo, redo and reopening. F5 verifies the authored values
and bounds through the native table API.
[Verification record](F:/CodexBuilds/xide-track-preview-fit-20261207/track-preview-delivery.json)

Select a table container and hold Alt on the design canvas. Handles at the
top of column boundaries and the left of row boundaries resize the tracks
through the native layout. The readout uses form pixels at any canvas zoom.
Shared tracks update all table panes of the selected container. Release the
pointer to create one undo step. Escape and lost pointer capture restore the
authored layout. The native test covers both axes, size limits, zoom, resizing
from the second SplitLayout pane, undo and redo, saving and reopening. F5
checks the generated track sizes and native child rectangles.
[Verification record](F:/CodexBuilds/xide-table-canvas-20261206/r2/verification.json)

Double-click a visible track handle while holding Alt to open that row or
column in the layout form. The track list shows the controls occupying each
track. Move a track with the directional buttons to move its sizing settings
and the children's cell indices together. A move that would split a span
keeps the draft and names the affected control. The native table places children
by their cells in every flow mode, so reordering retains the stored mode while
moving the cell. Apply records both the tracks and placements in one undo step.
F5 checks the reordered tracks, the native child rectangles, both spans and
the behavior of a legacy flow setting against a generated reference form.
[Verification record](F:/CodexBuilds/xide-table-track-order-1796638161/table-track-order-delivery.json)

The row and column forms also list automatic tracks created by child cells and
spans. Select one and click **配置此行** or **配置此列** to enable its size fields.
The canvas shows handles where the automatic tracks have a visible size.
Alt+double-click opens the corresponding track. Alt+drag previews and saves a
fixed size with the required track count in the same undo step. Opening the
form and applying it unchanged preserves the authored count. Saving a new
count activates any previously authored sizes within that count.
[Verification record](F:/CodexBuilds/xide-automatic-table-tracks-1796639892065/automatic-table-tracks-delivery.json)

Use the row or column form to insert before or after the selected track.
Inserting inside a span extends it across the new track. Deleting a track
shortens any span that crosses it. When a control occupies only the deleted
track, select its destination in the same list or preview and confirm the
move. Cancel the destination selection to keep the other pending edits.
Apply saves the track settings, child cells and spans in one undo step.
[Verification record](F:/CodexBuilds/xide-table-track-structure-1796641804436/table-track-structure-delivery.json)

For ScrollFrame and ScrollView, choose **编辑内容与初始视口** on the canvas or
open a content-size or initial-offset property. The blue rectangle shows the
startup viewport. Drag it, click a point in the content map, or enter exact
dimensions and offsets. The form measures the viewport with XUI's scrollbar
mode, sizing and policies. ScrollFrame exposes the scroll model to custom
drawing. ScrollView uses its scroll model to position the content widget.
The form shows the effective offset when the saved
offset is beyond the current scroll range. Applying only a content-size change
preserves the authored offset. Apply records changed fields in one undo step.
Escape during a drag restores the draft at the start of the drag.
[Verification record](F:/CodexBuilds/xide-scroll-viewport-1796643016516/scroll-viewport-delivery.json)

The ScrollView map outlines visible direct content controls and names those
with room for a label. Click a control outside the blue rectangle to center
the startup viewport on it within the scrollable range. The map arranges a
detached copy of the branch through XUI, so changing the draft content size
reflows managed placements before the form is applied. The fixture resizes
an overlay containing a right-aligned control, finds it at its new location,
and verifies the selected control's startup rectangle in the F5 program.
[Verification record](F:/CodexBuilds/xide-scroll-view-controls-1796644229641/scroll-view-controls-delivery.json)

The ScrollFrame map shows fixed children inside the blue viewport rectangle.
Moving the rectangle preserves their positions relative to the viewport. The
detached native frame clips the markers and rearranges its children as the
draft content size changes which scrollbars are visible. The fixture reads
the rendered pixels before and during a drag, after Escape and after an edge
control becomes visible. F5 and the dynamically linked build both verify
that a child retains its native bounds when the runtime scroll offset changes.
[Verification record](F:/CodexBuilds/xide-scroll-frame-map-20261209/delivery.json)

Drawing from the toolbox and moving a control between hosts now apply the
layout at the canvas drop point. Table drops use the native track extents,
including unequal track sizes. An empty axis divides its available space for
hit testing until it has native track extents. Dock drops use the nearest edge
or the central fill region. Overlay drops preserve the free position. The
fixture verifies undo, reopen, and the matching generated program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-managed-layout-drop-result.json)

Canvas paste also uses the destination's table, dock or overlay layout. Each
copied root uses its own offset when choosing a cell, edge or free position.
The pasted subtree keeps its internal container slots, and its assets are
rebased when the destination is in another directory. Undo and redo apply to
the whole paste. The fixture verifies the resulting placement after reopen
and in the generated program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-managed-paste-result.json)

Drawing from the toolbox highlights the table cell or dock region at the
starting point. Moving between hosts previews the destination under the
pointer. Both use the same table or dock placement rules as the saved form.
Empty tracks show logical hit areas until native track extents are available.
The fixture samples the canvas before release, verifies Escape, and checks
the saved form, undo and F5.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-managed-drop-preview-result.json)

A control already in a Dock layout can be dragged to another edge or to the
center of its current host. Fixed-size edge docks have an inner-edge handle
that previews the new thickness through the native layout. It changes width
for left and right docks, and height for top and bottom docks. If the
control already has a preferred size on that axis, resizing updates that
property. The fixture checks cancel, undo and redo, saving, reopening, and
the rendered dimensions of the F5-generated form.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-dock-child-editing-result.json)

A selected child in a row, column, flow, grid, table, or aligned overlay
shows an edge handle for each axis with fixed sizing. Drag the right edge
to change its preferred width or the bottom edge to change its preferred
height. The native layout previews the requested size within the authored
minimum and maximum and shows the resulting size under the pointer.
Release adds one history entry. Escape or pointer capture loss discards the
preview. In a table, the separate corner handle edits the cell span.
The fixture verifies sibling reflow, both bounds, zoom, reopening, and the
layout of the F5-generated form.
[Verification record](F:/CodexBuilds/xide-managed-child-sizing-1796645506698/managed-child-sizing-delivery.json)

The **前移一位** and **后移一位** commands move a selected control past the
adjacent sibling authored as visible in the same drawing layer. For managed layouts,
the commands use Z values, so the container still arranges its children in
their original sequence. At integer limits the commands adjust the values
of the affected siblings together in one undo step. The fixture tests
overlapping controls in a table cell and separately checks sibling positions
in a row, including a hidden control and a control on a different layer.
The F5 program checks the native hit target and sibling order.
[Verification record](F:/CodexBuilds/xide-managed-stacking-1796646110996/managed-stacking-delivery.json)

Flow layout uses the native wrapped lines to show where a control will be
inserted. Dragging a participating control reorders it within the flow or
places it relative to controls in a different host. Toolbox drawing and
group paste use that same insertion point. Pasted roots retain their order,
and each group can be undone in one step. Absolute children retain their
free coordinates. The fixture verifies the rendered guide, cancellation,
saved order, reopening, and layout in the generated program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-flow-placement-result.json)

Row, column and grid layouts use a native sibling's rendered bounds to show
the insertion edge when drawing from the toolbox or dragging from another
container. Pasting a group uses one insertion point and retains the copied
order. The fixture samples the guide before release, cancels a drag, undoes
and redoes the move and paste, and reopens the form. F5 checks the caption
sequence of the native siblings in all three hosts.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-ordered-placement-result.json)

Dragging into a nested client uses its own insertion guide and saves the new
parent and order together. The edges of a nested container in a row, column,
grid or table remain available for placing controls in its outer layout.
Drawing or pasting on a panel title uses the nearest enclosing client under
the pointer. The Windows fixture checks both levels, cancellation, history,
reopening and the order of native children in the generated program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-nested-placement-result.json)

Drawing, moving and pasting into a floating DockPanel window use the visible
client of the frontmost frame at the pointer, including the part of the client
that extends past the DockPanel. Floating chrome blocks drops onto the
covered client. A preview rebuild preserves canvas and context menu focus
when native layout tries to focus a preview child. The fixture verifies
Ctrl+C, pointer paste, Escape, window slots after undo and redo, reopening,
and all three native client contents through F5. The Windows gate also runs
the DockPanel authoring and legacy snapshot fixtures and the toolbox gallery.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-floating-dock-placement-result.json)

Double-click a floating title, docked caption, tab or auto-hide side tab to
open its window editor. The **编辑此窗口** context command also works on the
expanded auto-hide caption. It retains the stable window selection when the
temporary expansion closes. The Windows fixture verifies floating title and
width edits through undo, redo, reopening and F5. The legacy snapshot fixture
verifies the collapsed and expanded entries with the authored state intact.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-dock-window-entry-result.json)

The canvas context menu opens the exact Tabs page, Accordion section or
Carousel page at its header or indicator. The control tree groups Carousel
children by page. Selecting a page reveals it temporarily and allows pasting
into its native host. Cancel preserves the authored startup page. Clicking
a Carousel indicator sets the startup page, including after a temporary
preview. The Windows fixture verifies stable child hosts after renaming and
reordering, history, reopening, legacy navigation import and F5.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-section-entry-result.json)

The Tabs and Accordion property forms include clickable native previews.
Click a tab to select its editing row. The strip follows the authored
placement and shows draft titles, icons, enabled states and dirty markers.
Click an Accordion header to edit the group and stage its expansion. The
preview scrolls for longer lists and follows the authored expansion mode.
The form keeps these changes local until Apply. Windows verification covers
invalid input, Cancel, reordering, history, reopening and native F5 execution.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-section-live-preview-result.json)

The Tabs preview shows the authored close buttons. Closing a tab stages its
removal and keeps any other page's draft selected. For a page with children,
choose its destination in the same form before removing it. **自动选择初始页**
lets the native control choose the first enabled tab at startup. Unrelated
edits preserve automatic selection, and briefly disabling a pinned tab in
the form preserves that startup choice when the tab is re-enabled.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-tab-startup-close-result.json)

Hold Alt and drag a Tabs or Accordion header on the design canvas. The
insertion line shows whether the page or section will move before or after
the target. The mouse wheel can scroll the tab strip during the gesture.
Escape or loss of pointer capture cancels the move. A completed move is
one undo step. The authored startup page follows its stable ID, and child
controls and expanded sections retain their original owners. Native tests
cover all four tab strip placements. Windows F5 verification checks the new
order and each generated child's native host.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-header-drag-result.json)

Hold Alt and drag a Carousel indicator to reorder the pages on the canvas.
The startup page follows its stable ID. When moving a child control, hover
over an indicator to reveal that page, then release inside the page to move
the child. Releasing over the indicator cancels the move. Indicator hit
testing uses the native bounds, including authored style overrides. Windows
verification covers undo and redo, saving and reopening, legacy import, the
generated layout, and F5 execution with the transferred child on its new
native page.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-carousel-indicators-result.json)

Right-click a TableView or TableGrid body cell to edit its sample data, cell
style or row style. The form selects and reveals the clicked position. A
covered area in a merged cell opens its owner, and hidden columns preserve
the native logical column mapping. A test opens all three editors on row 24
and verifies that the destination is in view. Windows verification covers draft
cancellation, undo and redo, saving and reopening, and F5 checks for the
edited text, tooltip and row height on the generated controls.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-cell-target-result.json)

On a TableGrid cell, **配置此单元格编辑器** opens the rule editor and selects
the last applicable rule scoped to that cell. **添加单元格规则** starts a
draft with the stable row and column IDs and the cell's effective type,
including any override in its style. Windows verification covers cancellation,
undo and redo, and reopening the saved form. F5 confirms that the integer
editor uses its authored range while a neighboring cell keeps the table-wide
range.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-cell-rules-result.json)

Right-click a TableView or TableGrid cell and choose **编辑合并区域**. An
existing merge opens on its owner and displays its bounds and enabled state.
An ordinary cell starts a new selection, so choosing the opposite corner and
**合并到此** creates the draft merge. Apply records the change in one undo
step. Native verification covers cancellation, toggling, undo and redo,
reopening, and the merged bounds of the generated controls.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-canvas-merge-result.json)

The canvas context menu can show and edit Tab order for the current focus
scope. Click the controls in order, or use Tab to highlight one and Space
to assign its position. Enter applies the order in one undo step and Esc
discards it. The inspector displays each control's native focus and Tab
defaults for values the form leaves implicit. A form's order includes controls
in its attached nested scopes, as native Tab can enter them from outside.
Select a control inside a nested scope to edit that scope. Floating Window
and Popup branches use the runtime overlay, so their controls stay out of the
form's order. The F5 fixture sends forward and reverse Tab and checks that
focus enters the nested Panel from the form and wraps inside it.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-tab-order-result.json)
[Nested scope regression](F:/CodexBuilds/xide-tab-scope-20261207/delivery.json)

NumericInput and TagInput use their native entry for focusability, Tab
eligibility, order and IME mode. The property inspector reads the entry's
defaults and canvas Tab badges remain on the authored controls. The regression
orders the entries on the canvas, checks undo and redo, reopens the form, and
sends Tab and Shift+Tab to the generated runtime. It also checks that an
excluded TagInput stays out of the focus cycle.
[Compound input regression](F:/CodexBuilds/xide-inner-input-focus-20261207/delivery.json)

Editable ComboBox uses the same native entry for focus properties. Select-only
ComboBox uses the control itself. The matched XGE SDK preserves authored
focusability and Tab eligibility when a ComboBox is enabled, shown, hidden,
or opened. The IDE regression edits and saves the Tab order and verifies
forward and reverse navigation around an excluded editable ComboBox after
enabling it. The generated form also runs with the matched static and hosted
native packages.
[ComboBox focus verification](F:/CodexBuilds/xide-combo-focus-20261208/delivery.json)

TableGrid and PropertyGrid use the native TableView for focusability, Tab
eligibility, order and IME mode. The form inspector reads the native
defaults. Canvas ordering is undoable and persists when the form reopens.
The IDE recognizes untouched designer files emitted before this focus
mapping and checks the complete file before regeneration.
[Table focus verification](F:/CodexBuilds/xide-table-focus-20261209/delivery.json)

Clicking overlapping Tab badges selects the topmost painted badge. The
Windows fixture orders overlapping TableGrid and PropertyGrid controls by
keyboard and mouse, checks undo, redo and reopening, and verifies the saved
form's forward and reverse Tab sequence through F5.
[Tab badge verification](F:/CodexBuilds/xide-tab-pointer-20261209/delivery.json)

SplitLayout exposes one canvas Tab-order badge for its dividers. Each divider
receives the authored Tab eligibility, order and IME mode. Dividers with the
same order are visited in native order. The regression verifies a three-pane
split and a second split excluded from Tab navigation, including keyboard
resizing through F5.
[SplitLayout focus verification](F:/CodexBuilds/xide-split-focus-20261209/delivery.json)

The focusability setting applies to the dividers. Clearing it removes their
keyboard focus and their accessibility focus action. Users can resize those
dividers by dragging or with accessibility actions. The Windows fixtures
verify separate focusability and Tab eligibility settings, preview and F5,
upgrading older generated source, and preserving externally edited source. The matched SDK
carries XGE change `f579ee00`.
[SplitLayout focus and drag verification](F:/CodexBuilds/xide-split-focusable-20261209/delivery.json)

RadioGroup appears once in canvas Tab ordering. Its explicit order is used
for each option, including Radio and CheckCard children, so the selected
option carries the same Tab position after arrow-key navigation or a change
in availability. The fixture covers both option sources, undo and redo,
reopening, upgrading older generated source and running the saved form through
F5. Member-specific orders apply when the group has no explicit order.
[RadioGroup Tab verification](F:/CodexBuilds/xide-radio-group-order-20261209/delivery.json)

Turning off Tab navigation for a RadioGroup removes its entry from the canvas
order and the running form. An individual Radio or CheckCard can also opt
out. XGE preserves that option's setting when selection or availability
changes and uses an eligible option for the group entry. Mouse and arrow-key
selection still work. The matched SDK carries XGE change `4c881e77`.
[RadioGroup Tab eligibility verification](F:/CodexBuilds/xide-radio-tab-policy-20261209/delivery.json)

The current Windows gallery opens 483 specialized routes through the native
inspector, including all 88 complex routes in the standalone registry. It
checks 482 unchanged Apply operations, edits long Markdown, and saves and
reopens the form. Both the inspector and toolbox galleries build and create
all 62 registered controls through F5. The record links the standalone
inventory and the exact emitted source inputs.

Workflow list items can be selected individually, moved up or down, and
removed. The selected item stays visible when the property form refreshes.
The fixture removes a middle option, reorders the remaining options, and
checks Cancel, undo and redo, reopening, and use in the generated workflow.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-current-gallery-workflow-lists-result.json)

Editing a Workflow input or output ID in the node type form updates its
matching port definition and the affected connection endpoints. The port
keeps its title and data type. The form rejects empty IDs and repeated IDs
within the node type, and assigns a distinct name to each new port.
Removing a shortcut keeps the port and its connections when a detailed
definition still supplies that port.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-workflow-port-reference-result.json)

The Workflow port forms use a single ID namespace for the inputs and
outputs of each node type. Moving an unconnected detailed port to a
different direction or type carries its matching shortcut. An existing
connection must be removed before moving the port. Cancel and undo
restore both the detailed record and its shortcut.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-workflow-port-location-result.json)

The individual joystick axis properties open the native joystick form.
Typing an axis value switches the draft to axis input. Dragging the
preview leaves it at the sampled position when released. Switching back
to directional channels restores their draft values. Cancel discards
both modes' edits. Saving, reopening and F5 use the authored axes.
Generated source checks found eight effects with alternate samples and
eighteen with the associated settings enabled. The terminal baseline
probe recorded horizontal offsets clamped to zero before the native fix.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-joystick-axis-and-property-audit-result.json)

Terminal saves the initial viewport on both axes. Horizontal wheel input
moves a clipped grid without changing its authored columns. Text selection
and caret placement follow the offset. The generated form applies both
offsets with the matching native SDK. Legacy imports retain the horizontal
offset, and the vertical scroll methods preserve it.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-terminal-horizontal-scroll-result.json)

The complete Windows XGE static archive passed F5 for Terminal and both
galleries. The galleries exercised all 62 controls and opened 485
property forms, including all 88 forms required by standalone UIDesign.
TinyCC uses its embedded XRT implementation headers for generated
artifacts so an older installed SDK cannot hide the selected formatter.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-full-static-xrt-resolution-result.json)

FlowGraph and Workflow show the effective default route in the edge form.
Their fixtures switch between an explicit route and the graph default,
check the draft preview before Apply or Cancel, and verify undo, redo,
reload, and legacy import. F5 reads the resulting route from the native
graph. The same isolated Windows toolchain also ran Terminal and both
galleries with the rebuilt 149-member XGE archive, its matched XRT,
and the managed bindings from the source capture.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-edge-route-and-matched-static-result.json)

On a FlowGraph or Workflow canvas, the context menu opens the form for the
clicked node, port or connection. Workflow nodes can also open their type.
Ports with detailed definitions open the matching port row. Ports declared
only in a Workflow type's input or output list open the exact list entry in
that type. Opening a form leaves the authored startup selection intact.
Windows fixtures cover Cancel, undo and redo, save and reopen, legacy import,
and native F5 checks for the edited titles and connection text.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-graph-canvas-properties-result.json)

The following table tracks behavior exercised by the individual fixtures.

The font editor fixture ties the saved font asset and form to the native preview,
relative asset path after Save As, and the generated program's typography and
layout assertions. [Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-live-font-preview-result.json)

Select **初始选区** on a single-line Input to select text or place the
caret in the native read-only preview. The preview follows the authored
password setting. Applying a selection writes both existing UTF-8 offsets
in one history entry. Reset clears both authored offsets together so the
control uses its native starting caret. Existing forms retain their offsets.
The Windows qualification and current five-control property inventory are in
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-basic-controls-input-selection-result.json`.

TextEdit's Find Settings form lets the author select a range in the read-only
text preview, pick the search origin, or search from a position to the end.
The native Find and Replace window retains the configured scope when the
caret moves. Applying the form saves the existing UTF-8 start and range fields
in one history entry, including the legacy end-of-document value.
The native, combined and F5 checks are recorded in
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-textedit-find-range-result.json`.

CodeEdit's Find Settings form uses the native read-only code preview to pick a
search origin, drag out a search range, or search from the caret to the end.
Applying commits the query, options and UTF-8 offsets in one history entry.
The native Find and Replace window recomputes its results when the supplied
query or scope changes. The saved form and generated program preserve the
selected scope. The native, IDE and F5 checks are recorded in
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-codeedit-find-range-result.json`.

Select a ComboBox or Cascader and open its dropdown with the arrow on the
canvas. A choice in the native dropdown sets the initial selection in one
history entry. The same entry includes the displayed text for an editable
ComboBox. Cascader keeps the authored path while browsing branches and updates
it when a selectable node is chosen. The dropdown follows its authored startup
visibility when the canvas is refreshed.

The ComboBox option form keeps the configured initial index and value when
their target is temporarily unavailable. Enabling the target resolves the
selection in the draft preview. The fixture covers mode switching, disabling
and re-enabling the selected item, explicit Clear, Cancel, undo and redo,
legacy import, reopening, and the selection read by the F5 program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-combo-pending-selection-result.json)

Importing a standalone ComboBox with implicit options preserves the three
enabled sample items and their values 0, 1 and 2. An explicitly empty list
imports as empty. Plain option fields follow the standalone whitespace rules.
The fixture reopens both kinds of imported list and runs them through F5.
[Legacy ComboBox default verification](F:/CodexBuilds/xide-default-fidelity-20261208/delivery.json)

Typing in the ComboBox option form refreshes the native dropdown and option
list while preserving the active field and caret. The list labels the
initial option. The preview keeps the last valid draft while a signed number
is incomplete. Cancel discards the draft.
The fixture types into the native fields, checks that the canvas retains the
saved options until Apply, then saves and reopens the edited form. It also
imports a UIDesign v1 option list. F5 verifies the authored Unicode caption,
signed value, icon field and native selection and text events.
[Verification record](F:/CodexBuilds/xide-combo-live-options-20261207/combo-live-options-delivery.json)

The ListView, RadioGroup and StepBar forms update their ordered lists while
users type. The StepBar preview and its list show the same caption. The list
and radio option forms label the initial selection. The TreeView and Cascader
forms update the outline without replacing the active
text field. The Cascader preview follows edits to the selected path by stable
node ID. A duplicate sibling value keeps the last valid path in the preview
and blocks Apply. Native tests verify draft isolation, selection, undo and
redo, saved forms and legacy import. F5 exercises all five control types.
[Verification record](F:/CodexBuilds/xide-live-collection-previews-20261207/collection-preview-delivery.json)

MenuBar and Menu update their outline and native draft menus as the user
edits an entry. The menu bar appears when its editor opens, and its dropdowns
can be opened on demand. Editing a caption keeps the native submenu attached
and preserves the outline navigation. Toolbar and StatusBar keep their item
lists and native previews in sync while users type. Apply saves the draft as
one history entry. The native and F5 fixtures cover nested menu captions and
command values, toolbar artwork and status progress, legacy import, and
saved and reopened forms.
[Verification record](F:/CodexBuilds/xide-live-menu-bars-20261207/menu-bar-preview-delivery.json)

The DockPanel region form uses native splitter dragging and updates the
corresponding size field in its selected unit. Dragging in default proportion
mode updates the underlying percentage while keeping the mode. Cancel restores
the saved sizes. The SplitLayout form preserves the last valid preview while a
range is incomplete, accepts a new range above the previous limit, and blocks
Apply for invalid numeric text. The native fixture covers cancellation, undo,
redo and reopening a legacy form with stable child hosts. F5 checks the exact
region proportions captured by the fixture from the native preview.
[Verification record](F:/CodexBuilds/xide-dock-region-preview-1796630584/container-preview-delivery.json)

File and image cells in the TableView and TableGrid sample rows open a
dedicated path form from the canvas or the sample grid. The browser uses the
matching TableGrid action caption and filter. The image form loads a native
preview and supports clearing the cell. Browser selections store absolute
paths. Typed paths retain their spelling, and the preview resolves relative
paths from the form directory. The inner confirmation changes the table draft.
The outer Apply records one history step. The native fixture imports a legacy
file cell and verifies both levels of cancellation, undo and redo, and reopening.
F5 reads the selected Unicode CSV and decodes the PNG from the generated cells.
[Verification record](F:/CodexBuilds/xide-table-assets-1796631819/table-assets-delivery.json)

TableGrid and PropertyGrid editor rules open file filters as named groups
with one format per row. Users can reorder groups, choose common formats or
edit an individual glob. The inner dialog stages changes and the outer Apply
commits the rule. Confirming an unchanged legacy rule preserves its original
text and the document history. Native tests cover cancellation, validation,
undo and redo, and reopening. The file chooser displays the authored groups
in order. F5 checks the filter passed to the generated TableGrid editor
callback, and the PropertyGrid generator writes the saved custom formats.
[Verification record](F:/CodexBuilds/xide-table-filter-rules-1796633273/file-filter-delivery.json)

PropertyGrid canvas rows open their exact definitions through the context menu.
File and image rows open the resource editor immediately. The native preview
and definition editor share the TableGrid resource dialog and show image
previews from paths resolved against the form directory. The initial value and
reset default can be edited independently. The native fixture verifies both
levels of cancellation, undo and redo, and saving and reopening. F5 checks
the generated paths and invokes the authored file and image action callbacks.
[Verification record](F:/CodexBuilds/xide-property-grid-assets-1796636006/property-grid-assets-delivery.json)

Save As, clipboard paste and legacy import rebase relative file and image
values that resolve to local files from the original form directory. Table
cells use their effective type, including per-cell overrides. PropertyGrid
rebases both initial values and reset defaults. The copied form resolves the
same resources from its new directory. The native fixture also verifies the
authored text and application identifiers, uncreated paths, image previews
after reopening, and undo after paste. F5 reads the original text and decodes
the referenced images from the generated copy.
[Verification record](F:/CodexBuilds/xide-migration-audit-1796636799/grid-asset-rebase-delivery.json)

| Control or feature | Accepted coverage | Remaining coverage |
| --- | --- | --- |
| Separator, ScrollBar, Slider, RangeSlider | Native canvas, all 57 control-specific fields, enum dropdowns, typed constructors, save/reload and F5. Alt-drag on the canvas sets the initial Slider or ScrollBar value or a RangeSlider endpoint. The ScrollBar arrows and track use their configured steps. Each completed edit has one undo entry. ScrollBar and Slider expose `valueChanged`. The RangeSlider `valueChanged` signature carries both ends. | Shared layout properties. |
| Hyperlink | All 11 control-specific fields, text, font size and `click`. The font editor previews the authored caption and updates the sample as its font size, format or registered font changes. The shared layout and font fixture verifies fill sizing, padding and margins, the registered and file font selection, undo and redo, reopening, Save As asset rebasing and F5. Legacy import, deterministic reload and the generated click handler were verified. | Other shared layout combinations. |
| Widget, ScrollFrame, ScrollView | Widget fill and border, and all 25 control-specific fields for each scroll container. Children use the appropriate native host. Placing children on the canvas, viewport clipping, zoom, and undoable wheel scrolling are verified. Old project import, save/reopen and creation or reopening of the two-argument scroll event handler are covered. F5 verifies native child placement, initial scroll offsets, rendering, and the ScrollView callback. | Remaining shared container layout options. |
| SplitLayout | Add, remove, reorder and name up to 16 panes. Edit proportional and fixed sizes, constraints, orientation and divider appearance. Drag the divider on the canvas and retain child ownership across reordering. Two-pane form compatibility, old project import, undo/redo, reopen and F5 are covered. `dividerChanged` supplies the divider index. | Shared widget properties. |
| Panel, Label, Input, Button, CheckBox | All 111 control-specific registry keys match the IDE value types. The forms edit cropped Panel title artwork, Input decorations and startup selection, Button state patches and badge artwork, and both CheckBox indicator crops. Native preview and F5 check Panel client layout, Label multiline typography, Input colors and UTF-8 selection, and Button and CheckBox artwork and events. | Per-property visual behavior across themes and shared widget settings. |
| ListView | All 23 ListView-specific properties, including single, multiple and range selection, repeat-selection notifications, startup scroll, metrics, and row and scrollbar palettes. The list item editor presents text, enabled state and initial selection together. The canvas supports undoable initial selection, row reordering and scrolling. Reordering retains selection with the item. Old item records and legacy XGE collections load, and an existing form with no authored ListView styling regenerates byte-identical layout and event modules. F5 verifies all three authored selection modes, items, palette, scroll and the typed selection callback. | Shared widget properties. |
| DockPanel | The window list and dedicated window settings form cover named tab groups, directional splits and proportions, close and dock flags, startup states, floating bounds, and sample text. The form previews the staged windows using a native DockPanel. Sample text appears in slots without authored children. Child controls keep their stable window IDs. The region form previews all four edges and edits fixed pixels, custom proportions or the default proportions. The canvas supports dragging outer and nested dividers in both directions, moving floating windows by their titles, and resizing floating frames by their edges. Drag guides use the native pane extents and respect minimum sizes. Drag edits support undo and redo and survive saving and reopening. Floating frame dimensions scale with canvas zoom. Menu names and tooltip text have dedicated forms. All 15 native metrics and 24 palette fields are wired through preview and code generation. Legacy import covers full window records and region settings, and older forms retain byte-identical generated layout and events. F5 verifies the canvas-edited pane sizes and floating rectangle, the native tab group, active window, dock lock, hidden and auto-hide states, example label, and child host. | Shared widget properties. |
| TableView, TableGrid | Native controls with all 27 TableView and 28 TableGrid inline fields, including selection, metrics and palettes. The canvas sets or clears the initial row or cell, using the logical column and the merge owner. The shared column form supports 14 cell types, keys, visibility, alignment, width limits, resizing and colors. Sample rows use stable column identifiers and dedicated file and image forms with a native file browser and image preview. The merge form supports dragging a rectangle or selecting its corners, splitting and toggling existing regions. Separate row and cell style forms edit height, state, color, tooltip, cell type and span. Styles follow stable row and column IDs. TableGrid has ordered editor rules scoped by row, column and type, with forms for numeric values, option records, palettes, date/time and action settings. Column limits, precision and nullable settings take precedence. Legacy import, undo/redo, save/reopen and deterministic generation are covered. F5 verifies native sample data and resources, merges, column keys and styles, header and row heights, cell tooltips and effective limits and step on the live numeric editor. Existing forms without editor rules regenerate byte-identical layout and event modules. | Shared widget properties. In the running generated form, application callbacks handle file, image and custom actions using the authored action text and filters. |
| TreeView | All 25 control-specific properties. The node editor supports adding, deleting and moving subtrees, editing captions and initial node states, and choosing the initial selection. The canvas sets or clears the initial selection by stable node ID. Double-clicking a visible node opens its editor. Clicking its disclosure arrow or checkbox edits the initial state with the matched SDK. Dragging reorders siblings. Alt-dragging moves whole subtrees between hierarchy levels with an insertion line or a highlighted parent row. Legacy import preserves explicit and indented hierarchy records. Native interaction, undo/redo, reopen and deterministic generation are covered. F5 verifies the authored caption and subtree structure, initial selection, viewport offset, metrics, decoration color, node state and the typed `selectionChanged` callback. | Shared widget properties. |
| Tabs, Accordion | All 18 Tabs and 14 Accordion control-specific properties. Dedicated forms edit page order and startup selection, tab icons with a crop preview, and section order, expansion and runtime IDs. Stable slot IDs preserve child ownership across moves and index changes. The canvas can select tabs, scroll the strip, expand sections, and place controls into native hosts, with undo and redo. Legacy index-based placement, save/reopen, and relative icon paths on Save As are covered. F5 verifies the authored strip placement and scroll, tab image and close button, native child hosts, section state, and both typed callbacks. | Shared widget properties. |
| Window | All 38 Window-specific design properties, including startup state, title and chrome, colors, and title icon. The resize-edge picker uses a diagram, and the icon form provides a file chooser and crop preview. The canvas supports child placement, title dragging, edge resizing, collapse, maximize, restore and close, with undo and redo. A maximized design preview fills its parent content slot. Generated windows use the native floating layer. Legacy import, save/reopen and relative assets on Save As are covered. F5 verifies nested offsets, icon cropping, closed startup states, restoration and the native typed close event. | Shared widget properties. |
| Progress, StepBar, QrCode | All 33 Progress, 14 StepBar and 12 QrCode registry properties have model, native preview, import and xlang generation mappings. Progress track and fill images have separate forms for file selection, cropping, nine-patch edges, tint and stretch or tile, with native previews. Right-clicking a StepBar marker or title opens its exact row in the steps editor. The interactive StepBar preview uses the authored style, metrics and colors and shows draft titles, order and current step before applying. Reordering tracks the current step, and deleting it chooses the following step or the previous one at the end. A left click on the canvas sets the authored current step with undo support. The QrCode context menu opens either the encoding form or the center icon form. The encoding form edits the payload and both version bounds together and reports used UTF-8 bytes, capacity, native version and module count. Its preview includes the authored icon. Tests cover editing, undo/redo, saving and reopening, importing older projects and keeping relative artwork resolvable after Save As. F5 runs the generated form and checks live textures and slices, progress values and text, step order and style, and QR content, version limits and icon crop. | Shared widget properties. |
| Image | All 13 registry properties. The image form provides file selection, a native preview, source crop, six display modes, alignment, tint and a custom destination rectangle. It opens from the canvas context menu. Alt-dragging the visible image moves its destination, and Alt-dragging a destination edge resizes it. The first move of a fitted image starts from its native drawn bounds. An authored style keeps control of the effective mode. Save As rebases relative image paths. Native tests cover zoomed movement, edge resizing, Escape, undo/redo, reopening and legacy import. F5 checks the loaded surface, crop, destination, alignment, mode and tint. | Shared widget properties. |
| Canvas | All 31 registry properties, including the ordered drawing commands. The dedicated form supports twelve command types with matching geometry fields, file selection, crop and image options, multiline text and alignment, stroke width and a color picker. Right-clicking visible artwork opens its drawing command, and clicking the draft preview selects objects in paint order. Scroll offsets are included in hit testing. The preview places a command as one object, preserving the spacing between its vertices at coordinate limits. Command order, relative assets, undo/redo, reopen and legacy compact and structured commands are covered. F5 runs the generated canvas and verifies settings, draw calls and sampled pixels. The form stores up to 256 commands per canvas, with authored canvas dimensions up to 8192 pixels per side. | Shared widget properties. |
| Chart | All 36 registry properties, plus the shared title and font size. Dedicated forms cover series order, type, visibility, colors, line fill, smoothing, dash lengths, symbol, scatter radius/color mapping, and ordered points with labels, coordinates, values and color. Points retain their series ID when series move. Click in the native form preview to set a point on a numeric axis. Alt-drag a point or bar directly on the canvas to edit its numeric coordinates while keeping the drag's starting scale. Saving, reopening, undo/redo and importing old CSV and escaped collections are verified. F5 checks series order, line styles, hidden markers, scatter radius, viewport and brush ranges, and native hits at the dragged point and bar. | Shared widget properties. |
| Toolbar, StatusBar | All 26 Toolbar and 22 StatusBar registry properties. The dedicated forms edit ordered items with a native preview and use the rendered bounds to select entries, including disabled and non-clickable items. Toolbar supports normal buttons, toggles, separators, groups, command values, tooltips, icon selection and source cropping. StatusBar supports text, progress and spacer items in the left, center and right regions, including fixed widths and flexible weights. Right-click a rendered item to open its settings. The overflow button's context menu opens the list at the first overflowed item. The canvas supports undoable toggle edits and initial highlights. Reordering retains the highlighted item. Both bars use the authored colors and metrics in the themed designer. Legacy import, relative icons on Save As, undo/redo and save/reopen are covered. F5 verifies authored data, colors, metrics, overflow, icon crop and real `itemSelected(index, value)` callbacks from both controls. | Shared widget properties. |
| MenuBar, Menu | All 19 MenuBar and 26 Menu registry properties. The menu form edits titles, commands and submenus in a tree and previews them with the authored font. Stable IDs keep submenus attached when titles change or siblings move. The canvas can expand a menu-bar dropdown and highlight a popup command. Generated menu branches use the authored font. Standalone branches also inherit the root menu's metrics and palette. The legacy importer resolves labels, indices, command values and nested paths. Tests cover grouped reset, undo/redo, save and reopen, escaped legacy text, and actual F5 execution of both typed callbacks. | Shared widget properties. The expanded menu bar and popup preview are design states. The generated form opens each standalone menu through its member named after the control, such as `open_menu1()`. |
| Popup | All 36 Popup registry properties. The canvas uses a native Popup panel and scroll viewport with custom panel and scrollbar colors. Clicking or right-clicking a visible fallback label opens its exact row, including the upper label where two overlap. Alt-drag moves the label with one undoable edit. The label form reveals selected labels through its native preview scrollbar and edits text, geometry, color, alignment and stacking order. Dropped controls use the native content host. When authored children occupy it, the panel context menu still opens the fallback label editor. Tests cover cancellation, undo/redo, reopening, legacy imports, runtime placement, outside dismissal, and the typed `openChanged` callback. | Shared widget properties. The preview stays embedded at its authored canvas position. The generated `open_<control>(owner, focus)` method applies the configured native placement and focus policy. Both arguments are optional. |
| MsgTip | All 22 MsgTip registry properties. The canvas embeds the native tip, with wrapped text, the authored palette and the custom icon. The image form edits the icon path and crop. Relative paths are rebased on Save As. Legacy import and reopening preserve the configuration. The generated `show_<control>()` method uses the saved message, icon, duration and placement offset. F5 verifies the cropped image, styling, expiry and typed `dismissed` callback. | Shared widget properties. |
| Toast | All 31 Toast registry properties. The queue form edits type, title, multiline message, duration, click action and preview progress. A canvas card opens its exact queue row, and selecting a waiting row brings it into the form preview. A fallback card opens the empty queue or the default text fields from its context menu. Untouched numeric values retain their precision and inherited fields stay inherited. With the matched XGE SDK, previews resolve type styles on the native `toast-item` type. Canvas close buttons remove a preview entry with undo support. Legacy import preserves escaped text, type aliases and preview progress. Generated forms use native Toast slots and promote authored waiting cards. An explicit no-cache policy keeps cards visible on the canvas and in the generated program. | The saved progress fraction controls the design sample. At runtime XUI displays its duration-based countdown and applies its native dismissal rules. |
| MsgBox | All 36 MsgBox registry properties. The canvas embeds the native window and uses its button, message and icon bounds to open the corresponding editor. The button form selects the exact preset caption or custom row, with a live preview, integer results and normal, primary or danger semantics. When the custom list is empty, the native fallback button leaves Add available. The body editor uses the same live preview, and one Apply command is undoable as a unit. Tests cover staging and cancelling edits, reordering, undo/redo, saving and reopening, legacy caption aliases and escaped text. F5 checks styling, the cropped image, modal and modeless behavior, and typed callbacks from custom and preset buttons. | Shared widget properties. The canvas's open flag controls the design sample. The generated `show_<control>()` method opens the native dialog at runtime. |
| FileDialog | All 41 FileDialog registry properties. Four dedicated editors cover file filters, sample places, sample entries and dialog captions. Canvas and preview hits follow the painted bounds. A label or button opens its caption row, and the path and name fields open their startup values. Left-click selects an enabled sample row. Right-click edits the exact sample row, including disabled rows. Filters retain the startup choice when reordered. Tests cover undo/redo, saving and reopening, old projects with escaped collection text, and multiple dialogs with hidden previews. F5 verifies real directory filtering, relative path navigation, authored startup values and layout, a hidden sidebar, all three dialog modes, and typed selection and cancellation callbacks. | Shared widget properties. Sample places, sample entries and preview hover belong to design data. Generated dialogs list the runtime filesystem and place the configured initial filter first. |
| TagInput | All 23 registry properties. Clicking a canvas or preview chip identifies the corresponding authored row, including after wrapping and when earlier rows were hidden by native tag rules. The chip close button deletes that row with undo and redo. The canvas input area opens the initial text property. The tag form retains every authored label in order, and the menu form names each input command. F5 verifies native tag limits, the independent initial text, menu caption, dimensions and the typed tag-count callback. | Shared widget properties. Preview and generated startup apply native trimming and grapheme boundaries, counting only visible tags toward the limit. |
| NumericInput | All 33 registry properties. The numeric form stages the initial value, minimum, maximum, step, precision and integer mode together. The preview and canvas support the native spinner, and canvas edits support undo and redo. F5 verifies the authored range, value, step, precision and typed number callback. | Shared widget properties. |
| TextEdit | All 44 registry keys and value types. The native body and find forms edit multiline text, search origin, selected range, replacement and matching options. The canvas displays line numbers and find highlights and stores wheel offsets. F5 verifies that the authored range and the native replace window exclude earlier matches, and exercises the typed text-change callback. | Shared widget properties. Open the chosen native window at runtime through the generated showFind method. TextEdit find navigation follows the matched SDK, which wraps its native next and previous commands. |
| Page | All 24 registry properties. The canvas uses native pager buttons to set the initial page with undo and redo. Both explicit page counts and totals computed from item count and page size are supported. F5 verifies the authored total, current page, button caption, page width and typed old/new page callback. | Shared widget properties. |
| Carousel | All 19 registry properties. The page form supports naming, insertion, deletion, reordering and choosing the initial page with a native preview. Stable page IDs retain child ownership. Removing an occupied page moves its children to the destination chosen in the form. The canvas supports adding children to the active page and using arrows or indicators to choose the initial page. The inspector lets a child move to a named page while retaining its page-relative coordinates. The canvas reveals the destination, and the move supports undo and redo. F5 verifies page count and order, child position, autoplay interval and the typed old/new page callback. | Shared widget properties. The design canvas pauses autoplay and keeps available arrows visible for editing. |
| Breadcrumb | All 17 registry properties. The path form edits ordered labels, clickability and command values with a native preview. Canvas hits open the corresponding row, including disabled items. The full path list also exposes entries clipped by the control's width. Selecting a visible separator opens a form for its text, image, crop and size. Paths are rebased on Save As. F5 verifies the path order, disabled item, separator appearance and typed index/value callback from a native click. | Shared widget properties. |
| ColorPicker | All 33 registry properties. The palette form supports adding, deleting and ordering colors, editing RGBA through a native picker, and choosing an initial color. The canvas opens the palette form from the swatch and opens the native color picker from its arrow. Clicking a palette color, releasing a color drag, or confirming a color field sets the initial color. The saved palette is typed color data. F5 verifies the canvas-authored color and palette order, popup size, and the typed RGBA callback. | Shared widget properties. The matched SDK's minimum popup dimensions apply at preview and runtime. Authored values are retained. |
| DatePicker | All 42 registry properties. A dedicated value and limits form uses native calendar or clock pickers and a separate duration unit selector. It handles single values and ranges in all six modes. The canvas opens the calendar or clock using the authored popup settings and saves a confirmed selection or cleared value. F5 verifies the canvas-authored range, limits, duration, a native range edit and the typed start/end/mode callback. Legacy clock-only datetime values capture the date at import so reopening can regenerate stable code. | Shared widget properties. The matched SDK's mode-specific minimum popup dimensions apply at preview and runtime. Authored values are retained. |
| Cascader | All 41 registry properties. The option tree supports adding, deleting, nesting and ordering nodes, editing labels and integer values, and assigning the initial path by selecting a node or using a native preview. Reordering preserves the initial path. The canvas opens the path form, chooses an initial path from the native popup and clears the initial selection. Legacy import accepts paths, explicit node records, empty options and zero metrics that use native defaults. F5 verifies nested data, the canvas-authored path, popup metrics, an empty control with native defaults, and the typed selection callback from a native popup click. | Shared widget properties. |
| ComboBox | All 37 registry properties. The option form edits ordered text, item values, icons, disabled options and separator rows, and uses a native dropdown to choose the initial item by index or value. The editable input menu has a separate caption form and live preview. The canvas dropdown sets the initial item and the editable text while previewing below property dialogs. Native verification covers reordering, clearing the initial item, undo and redo, reopening, and importing plain and explicit options. F5 verifies the canvas-authored initial values, actual mouse selection and keyboard text callbacks on the same editable ComboBox. | Shared widget properties. |
| Radio and Toggle | All 19 Radio and 27 Toggle registry properties. Their indicator forms preview the unchecked and checked states independently and save both crops against a shared image. The canvas changes the initial state through the indicator or track. F5 verifies cropped assets, authored labels and metrics, native default sizing for a zero thumb size, and both checked-state callbacks. | Shared widget properties. |
| CheckCard | All 22 registry properties, with a native content host, editable padding and minimum size, and authored corner and state colors. It can join a RadioGroup and still host its own children. F5 verifies the child content, card click callback, and mutual exclusion with a sibling Radio. | Shared widget properties. |
| RadioGroup | All 23 registry properties. Its option form edits labels, order, enabled states and the initial selection. The canvas also selects a native option directly. A group with authored children uses the native Radio and CheckCard membership APIs, the selected orientation and gap, and each child's authored size. The option list remains available when there are no authored children. Native tests cover legacy options, reorder, history and reload. F5 verifies both group modes and the typed selected-widget/index event. | Shared widget properties. |
| MessageList | All 32 registry properties. The message form edits ordered rows, sender, time, multiline body, type, ID, and fold flags with a native bubble preview. Initial selection follows a reordered row. The canvas sets the initial message and scroll offset through native hit testing and scrolling. Right-click a structured message to edit its exact row. Right-click a text or file message to locate it in the source preview. Save As rebases relative file references. F5 verifies all three sources, including a Unicode filename, authored appearance and metrics, and the typed callback from a message click. | Shared widget properties. |
| TimeLineView | All 48 registry properties. The graphical forms edit layers, frames, spans, selection ranges, and native context menu captions. Reordering or renaming a layer retains its associated frames, spans, and selection endpoints. The canvas supports playhead dragging, range selection, visibility and lock toggles, and wheel scrolling. F5 verifies native data, appearance, viewport offset, and typed playhead, selection, and frame-click events. | Shared widget properties. |
| PropertyGrid | All 33 registry property mappings. The dedicated editor organizes properties by category and edits their types, values, defaults, flags and order. It provides a native preview and matching forms for numeric bounds, enum options, color palettes, date bounds and actions. The canvas stores the selected property, category expansion and scroll position with undo and redo. Legacy import accepts simple entries and full editor records. F5 exercises the native enum, color, date and numeric editors and both typed property callbacks. The date range SDK candidate is qualified below. | Shared widget properties. Application-specific file, image and custom actions use the native action callback. |
| Terminal | All 27 registry property mappings. Dedicated forms edit the numbered ANSI palette, initial text selection, context-menu captions, and multiline content with a native preview. Alt+drag selects terminal text on the canvas, and wheel scrolling sets the initial viewport on both axes. Native tests cover both palette ranges, authored rows and columns after layout, undo and redo, save and reopen, and legacy import. F5 verifies the fixed grid, explicit resize after relayout, palette, selection, search, scroll, context-menu caption, and typed resize and title events. | Shared widget properties. Authored horizontal scrolling uses the matched XGE SDK. |
| DocumentView, DocumentEditor | All 3 DocumentView and 4 DocumentEditor registry properties. The Markdown form provides a multiline source editor and native preview, with visual, source and live Markdown modes, document zoom and the editor's runtime read-only option. Normal wheel input scrolls the native document. Alt+wheel changes the saved document zoom with undo and redo. Tests cover UTF-8 edits, preview mode changes, undo/redo, save/reopen and legacy import. F5 verifies the modes, independent zoom, editable document ownership and the typed link activation callback. | Shared widget properties. |
| CodeEdit | All 71 registry keys and value types. A native code editor handles the source text. The find form edits query, replacement, options, preview mode, and search origin and range using the native preview. Nine collection forms edit line markers, indicator spans, diagnostics, gutters, selections, folds, menu captions, styles and token mappings. Indicator, diagnostic and selection forms can take the range from the preview. Alt+drag on the canvas sets the initial selection, and wheel scrolling sets the initial viewport. Native tests cover editing, undo/redo, save/reopen and legacy import. F5 verifies default and custom gutters, line-number layout, annotations, scoped search, folds, selection, theme mapping, menu text and the typed document-change callback. | Shared widget properties. |
| VirtualJoystick, InventoryGrid | All 39 joystick and 53 inventory property mappings. The joystick form edits axis values and directional channels against a native preview and provides image selection and cropping for five artwork states. The inventory forms edit items, slot state, icons, initial selection, and stack splitting against a native grid. Right-click a slot to edit its item or initial selection, or double-click to open the item form. The canvas retains the inventory viewport across refreshes. Alt-drag sets the joystick axes or moves inventory items between slots. Native tests cover these gestures, undo/redo, save/reopen and legacy import. F5 verifies the authored images and crops, inventory sizing and typography, and typed joystick, selection and activation callbacks. | Shared widget properties. |
| FlowGraph | All 20 registry property mappings. The node, port, configuration, connection and diagnostic forms share a native graph preview. Node and port renames update connections, and node renames carry configuration and diagnostics forward. Alt-drag moves nodes, connects ports or pans the graph. Alt-wheel zooms around the pointer. Native tests verify preview selection, graph edits, history, save/reopen and legacy import. F5 verifies the exported graph, port types, routing, configuration values, viewport and diagnostics. | Shared widget properties. |
| Workflow | All 22 registry property mappings. Eight forms cover node types, type ports, configuration fields, node instances, instance values, connections, variables and diagnostics. Lists and configuration choices use native editors. Renaming a type, port or configuration field updates its associated records. The canvas supports node positioning, connections, panning, zoom and selection. Native tests cover schema list edits, history, save/reopen and legacy import. F5 verifies authored types and ports, schema defaults and numeric bounds, instance values, variables, diagnostics and both authored and default graph initialization. | Shared widget properties. |

`ide/tests/form_codegen_test.c` checks deterministic source output after saving
and reloading. `ide/tests/form_view_test.c` exercises the native form editor,
old-project import, history, and builds and runs an offscreen form through F5
when given the repository's Windows compiler. The Release GUI build receipt
identifies the matched XGE runtime and the source inputs used by the tests.
TreeView qualification logs and test input hashes are in
`E:/CodexBuilds/xlang-ide-ui-tree-20c92c70ee1f/verified/`. The corresponding
desktop candidate and its build receipt are in that run's `desktop/` directory.
The canvas node editor verification record is in
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-treeview-canvas-node-result.json`.
The cross-level drag checks exercise all three drop positions, cycle rejection,
pointer capture, cancellation, undo and redo, reopening, and the actual F5
hierarchy. The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-treeview-canvas-reparent-result.json`.
The disclosure and checkbox checks use the same native hit zones as TreeView.
The Windows candidate was rebuilt with the matched SDK, rendered an authored
form, and ran the saved checked and collapsed states through F5. The
verification record is in
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-treeview-canvas-decoration-result.json`.
The initial-selection fixture covers disabled nodes, the select and clear
menu commands, modifier clicks, and the distinction between clicking and moving
a branch. It saves a stable node ID, reopens the form, and verifies both the
startup selection and a typed native selection callback in the F5 program.
See the [TreeView canvas selection verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-tree-canvas-selection-result.json).
Tabs and Accordion qualification logs, build input hashes, and the desktop
candidate are in `E:/CodexBuilds/xlang-ide-ui-sections-9ad40ec13cf1/recheck/`.
Window qualification logs, build input hashes, and the desktop candidate are
in `E:/CodexBuilds/xlang-ide-ui-window-9810823f0d90/release-check/`. The exact
generated form and F5 run log are in that run's `accepted/compiled-window/`
directory. The desktop candidate produced byte-identical form, layout,
and event files.
ListView qualification logs, matched build inputs, the desktop candidate and
F5 run are in `E:/CodexBuilds/xlang-ide-ui-list-79847271cd54/recheck/`.
The C preview check also covers initial scroll and selection in a hidden tab
page and a control set invisible at startup.
The canvas selection fixture covers the row menu, clearing a single selection,
toggling selected items, and expanding or shrinking a range around an anchor.
It verifies disabled rows, release outside the list, undo and redo, and
saved selections in the generated F5 project.
See the [ListView canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-list-canvas-selection-result.json).
The item form retains a disabled initial choice when switching between the
fallback index and individual item settings. It shows the requested choice
while the item is disabled and previews it immediately when it is enabled.
Tests cover Cancel, invalid input, undo and redo, reopening, older ListView
collections, and the initial state in the generated Windows program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-list-pending-selection-result.json)
DockPanel panel settings were qualified in
`E:/CodexBuilds/xlang-ide-ui-dock-33d0bec827ac-validation/accepted/`, including
the desktop candidate, build receipt and F5 project.
DockPanel window settings were qualified in
`E:/CodexBuilds/xlang-ide-ui-dock-windows-ee675526a2e4/check/`. `verify.out`
records the native regressions and older-source comparisons. The successful
F5 project and its run log are under `compiled-form-graphics/`. It uses the
XGE game loop in offscreen mode so vertical auto-hide captions can allocate
their native textures during layout.
DockPanel canvas drag qualification is in
`E:/CodexBuilds/xlang-ide-ui-dock-canvas-229f2becfdd4/accepted/`. It covers
nested divider ownership, dragging in both axes, an undersized dock that
cannot resize its panes, floating title and corner drags, 60% zoom, undo and
redo, and saving and reopening. `f5-evidence.json` identifies the matching
form and generated files used by the F5 project.

Dragging a control over a DockPanel tab or auto-hide strip temporarily reveals
the destination. Drop inside the revealed client to move the control by its
stable window ID. Releasing over the header cancels the drag. The native
fixture checks manual and managed source layouts, undo, redo and reopening.
F5 checks both child hosts and the authored startup tab and collapsed strip.
[DockPanel drop verification](F:/CodexBuilds/xide-dock-drop-20261208/delivery.json)

ListView row and DockPanel caption and tab editing are qualified in
`F:/CodexBuilds/xlang-ide-ui-canvas-members-247442cd4/candidate/canvas-member-evidence.json`.
The native and F5 fixtures verify the edited multiline list text, the window
title and stable window ID, and the ListView default event. The regression run
opened 403 property editors and regenerated 41 archived forms byte-for-byte.
DockPanel child migration is qualified in
`F:/CodexBuilds/xlang-ide-ui-dock-move-8d74d0e23/candidate/dock-child-migration-evidence.json`.
The model test verifies rollback for an incomplete migration. The native and F5
fixtures start from a legacy dock snapshot and verify migration into a newly
added destination, nested child ownership, and the surviving window layout.
The regression run opened 403 property editor routes and verified 43 archived
forms against their existing generated source files.
Progress, StepBar and QrCode qualification is in
`E:/CodexBuilds/xlang-ide-ui-display-57841429497d/qualified/`.
`property-coverage.json` compares each standalone property ID with the saved
form. `f5-evidence.json` identifies the matching source files, image and
successful native run. The desktop candidate and its canvas screenshot are
in the same run directory.
Image and Canvas qualification is in
`E:/CodexBuilds/xlang-ide-ui-canvas-cec4954a752f/verified/`.
`property-coverage.json` compares both registries. `f5-evidence.json` identifies
the matching form, generated source, image resource, compiler and run log.
The same directory contains the desktop candidate and its canvas screenshot.
Chart qualification is in
`E:/CodexBuilds/xlang-ide-ui-chart-0c4545ea1d92/verified/`.
The property coverage file records the 36 registry IDs and the candidate hash.
The F5 evidence identifies the saved form, generated sources and native run
log. The series form supports up to 16 series and 2048 points per chart.
Choose 不显示符号 in the series editor to hide scatter or line point markers.
The native preview and generated program preserve the line stroke, point data,
and configured marker size. Existing IDE forms with symbol value 0 still use
the native default. When importing a standalone design, `none`, `hidden`, and
numeric 0 become the explicit hidden choice. Native rendering tests check
both line and scatter markers, including restoration of the original size.
The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-chart-symbols-result.json`.

On a Chart canvas, double-click a data point or choose **编辑此数据点** to
open its row in the point editor. The legend opens the corresponding series
through **编辑此系列**. Inside the point form, click a plotted point to select
its row and series. **在图表中放置** still changes the selected point's
coordinates. Native verification covers series reordering, cancellation,
undo and redo, reopening, legacy symbols, and the edited point's position
in the generated chart.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-chart-canvas-points-result.json)

Toolbar and StatusBar qualification is in
`E:/CodexBuilds/xlang-ide-ui-bars-9745cdb88eb5/verified/`.
Its property coverage compares the standalone and IDE registries. The F5
evidence identifies the saved form, both generated modules, the business
source and the image used in the native run. The desktop screenshot also
verifies the authored progress fill in the themed designer.

The [bar canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-bar-canvas-items-result.json)
covers the toolbar separator and overflow button, the status spacer and
progress bar, and a disabled item imported into a vertical toolbar. Opening an
item retains its authored startup highlight. The canvas-authored progress
value survives undo, redo and reopening and runs in the generated form.

MenuBar and Menu qualification is in
`E:/CodexBuilds/xlang-ide-ui-menus-316760f1e053/verified-final/`.
The property coverage compares the standalone and IDE registries. The desktop
screenshot and its pixel samples verify the saved colors. The F5 evidence
identifies the saved form, generated sources, business handler and native run
that exercised nested commands in both widgets.

The [submenu appearance verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-submenu-appearance-result.json)
covers a form-relative font in the menu editor and generated dropdowns. F5
checks row height, padding and palette in a two-level standalone submenu,
then invokes its typed callback. The imported UIDesign v1 menu reopens and
runs with its authored typeface, padding, row height and palette.

The [menu bar dropdown verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-menubar-dropdown-result.json)
covers shared padding, border, hover, text, disabled text and focus colors
throughout the menu hierarchy. Editing padding in the inspector updates the
canvas, the menu editor preview and generated dropdowns. The native checks
exercise undo, redo and reopening. F5 opens both modern and imported
dropdowns and verifies their actual geometry, colors and command callbacks.
Sparse UIDesign v1 files retain the separate bar and dropdown defaults for
omitted fields.

Popup qualification is in `E:/CodexBuilds/xlang-ide-ui-popup-c207c8109/verified-final/`.
The native designer checks and registry comparison use the final candidate.
Its screenshot samples the saved body and scrollbar colors. The F5 evidence
identifies the earlier candidate used for runtime verification and checks the
form and all generated and business sources against the final candidate's
byte-identical outputs.

The [Popup label canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-popup-labels-result.json)
covers overlapping labels, automatic reveal in the draft preview, and a direct
canvas move with Escape, undo and redo. The content editor stays reachable on a
popup with native child controls or imported fallback labels. F5 verifies the
canvas-authored coordinates and runs the placement and open/close event tests.

The [Popup content layout verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-popup-content-layout-result.json)
checks label coordinates and content padding in the native preview and
generated program. The saved layout and table tracks take effect when the
Popup contains authored child controls. Undo restores the positioned labels,
and redo restores the table and its child. F5 also verifies the coordinates
of labels imported from UIDesign v1.

The [overlay layout verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-overlay-layout-anchors-result.json)
checks a Popup and two standalone menus inside a flowing row. The Popup anchor
retains its sibling position, preferred width and margins, and the Popup
content retains its own padding. A hidden Menu takes no space in the generated
row. A disabled Menu retains its layout slot, and the generated open method
observes the effective visibility and enabled state. The saved form opens and
closes the native Popup through both runtime paths.

The [StepBar canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-step-canvas-result.json)
covers exact row selection, the native draft preview, editing an empty StepBar,
current step tracking, undo and redo, and import of escaped legacy titles.
The isolated Windows run compiled and executed the generated form, then
rechecked the toolbox gallery and custom property routes.

The [Progress canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-progress-canvas-result.json)
covers Alt-dragging on the padded native track in all four fill directions,
including a direction set by an inline style. Releasing the pointer saves one
initial value. Escape and lost capture discard the preview. The context menu
opens the track or fill artwork form directly. F5 verifies the saved values,
styled fill geometry, text and live patch textures.

The [Canvas command verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-canvas-commands-result.json)
covers hollow strokes, overlapping drawing commands, scroll-aware targeting,
precision on unchanged Apply and rigid placement at coordinate limits.
The generated form paints the moved outline and passes pixel sampling
alongside the existing draw and asset checks.

The [Image destination verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-image-destination-result.json)
covers the artwork menu, a move at 90 percent zoom, both diagonal resize
corners, Escape and history. It records the loaded crop, destination and
style precedence across old-form import, reopening and generated execution.

The [QrCode encoding verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-qr-encoding-result.json)
covers both canvas menu entries, multibyte capacity, native version selection,
icon preview and a single history entry for payload and bounds. Legacy zero
versions reopen as defaults. F5 verifies a generated range from version 3 to
version 4 and rejection of a payload beyond version 4.

The [scalar canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-scalar-canvas-result.json)
covers continuous slider positions, vertical range limits, scrollbar button
and page steps, Escape, lost capture, undo/redo and reopening. Editing a
legacy range preserves the unmodified endpoint's authored precision. F5
checks all three generated startup values and drives the RangeSlider to
verify both event arguments reach the business handler.

The [Chart point drag verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-chart-point-drag-result.json)
covers native hit targeting in reordered series, zoomed dragging, fixed and
automatic chart scales, cancellation, undo/redo and reopening. The legacy
horizontal bar retains its category, label, custom color and explicit data
value. The generated form runs with the moved line point and bar length.

MsgTip and Toast qualification is in
`E:/CodexBuilds/xlang-ide-ui-msgtip-cb7294b9a/accepted/`.
The registry comparison identifies 53 property IDs. The screenshot samples
the two palettes and the authored Toast progress bar. The F5 evidence ties
the successful native run to the final candidate, form, generated modules,
business handlers and icon image.

The [Toast canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-toast-canvas-result.json)
covers exact queue rows, rendered preview of a waiting card, empty-queue default
text, numeric precision, untouched Apply, deletion undo/redo and escaped legacy
titles. F5 runs the saved native queue, promotes its waiting card and verifies
its typed click and dismissal handlers. The default card also runs from an
empty authored queue.

MsgBox qualification is in `E:/CodexBuilds/xlang-ide-ui-msgbox-60f8eef76/qualified/`.
The registry comparison records 36 property IDs. The screenshot shows the
authored backdrop, border, client color, button roles and cropped icon. The
F5 evidence links the candidate and matching form, generated modules, business
handlers and image to the native run that pressed the two buttons.

The [MsgBox canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-msgbox-canvas-result.json)
covers native button targeting, including Yes/No/Cancel title order, and direct
entry to the multiline message and icon crop editors. The custom fallback case
keeps the list empty and Add available. The fixture also covers unchanged Apply,
cancelled edits, history, reopen and legacy escaped captions. F5 executes the
generated modal and modeless dialogs with both typed result handlers.

FileDialog qualification is in `E:/CodexBuilds/xlang-ide-ui-filedialog-132ce6acc/runtime-accepted/`.
The registry comparison identifies 41 property IDs. The candidate screenshot
shows the authored sample rows and appearance. The F5 evidence identifies the
matching form, generated modules, business handler, real file fixtures and run
log. The acceptance run used a 16-minute test wait for the three-dialog fixture.

The [FileDialog canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-file-dialog-canvas-result.json)
covers exact button and label captions, the displayed filter, visible sample
rows and the independent directory and filename controls. The sample preview
ignores an unpainted partial row and can open a disabled legacy location for
editing. F5 verifies the canvas-authored startup values and refresh caption,
all three native dialog modes and the typed result handler.

The [FileDialog filter verification record](F:/CodexBuilds/xide-file-dialog-formats-1796635192/file-dialog-formats-delivery.json)
covers individual pattern rows, the presets shared with TableGrid and
PropertyGrid, single-pattern validation, removal, the initial filter and group
order. Applying an unchanged legacy import preserves its original filter text.
The native fixture also verifies cancellation, undo, redo and reopen. F5
compiles the generated xlang and checks the visible files in a real directory
using the authored extension preset and custom glob. The inspector regression
suite opens 485 property editors and preserves 484 unchanged form snapshots.

TagInput, NumericInput and TextEdit qualification is in
`E:/CodexBuilds/xlang-ide-ui-input-efc4fe42c/qualified/`. The registry comparison
records 100 property IDs. The native test covers tag ordering, chip deletion and
spinner steps, undo/redo, opening the native find window, saving, reopening and
legacy import. The matching IDE build, form data, generated modules and business
handlers are linked to the F5 runtime log.

The [TagInput canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-tag-canvas-result.json)
covers wrapped chip targeting, preview and context-menu row selection, cancellation,
undo and redo, independent initial input, and legacy escaped labels. The saved
form preserves labels hidden by native trimming, grapheme limits or the maximum
tag count. F5 exercises the generated form, including capped initialization and
the tag-count callback. The same candidate places all 62 controls from the
current XGE registry through the IDE toolbox and opens all 485 custom property
routes. The all-control fixture preserves 484 form snapshots on unchanged Apply
and exercises long Markdown editing and reopening.

Page, Carousel and Breadcrumb qualification is in
`E:/CodexBuilds/xlang-ide-ui-navigation-8b39950bd/accepted/`.
The registry comparison records 60 property IDs. The native tests exercise
canvas navigation, page and breadcrumb forms, undo and redo, saving, reopening
and importing old page indexes and escaped path labels. The F5 evidence ties
the matching IDE candidate, generated source, business handlers and separator
image to the successful runtime log.

The [breadcrumb canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-breadcrumb-canvas-result.json)
covers direct selection of visible and disabled items, the cropped separator
image in the path preview, and selection of a clipped legacy item through the
full path list. The separator form previews text changes and saves the text and
image settings together. The generated form retains the authored values and
dispatches the native path callback.

ColorPicker, DatePicker and the Carousel child-page selector are qualified in
`E:/CodexBuilds/xlang-ide-ui-picker-267d6411d/delivery/accepted/`.
The registry comparison checks 75 picker IDs. Native tests cover staged
palette and date edits, popup preview, child-page reassignment, history,
reopening, and legacy import. The F5 evidence identifies the matching form,
generated code and business handlers used in the native selection callbacks.
The canvas picker fixture changes colors through native swatches, drag and
hexadecimal input. It checks cancellation after capture loss and confirms
that a completed drag uses one history entry. The calendar fixture cancels
a draft, confirms both ends of a range, clears the value, and restores it
with undo. The saved values are reopened and verified in generated code via F5.
See the [canvas picker verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-color-date-canvas-selection-result.json).

Cascader qualification is in
`E:/CodexBuilds/xlang-ide-ui-cascader-72756e5c1/zero-defaults/accepted/`.
The native fixture covers staged option edits and reordering, popup preview,
clearing the path, undo and redo, reopening and both legacy data formats.
The F5 evidence identifies matching form, generated layout, generated event
module and business handler inputs, including an empty Cascader authored
with native size defaults.

ComboBox qualification is in
`E:/CodexBuilds/xlang-ide-ui-combo-634d7e1fe/refined-r3/verified/`.
The native fixture covers the option and editable menu forms, popup layering,
option reordering, undo and redo, save and reload, and legacy import. The F5
receipt identifies the same form, generated layout and event modules, and
business handlers used to exercise the typed selection and text events.
Five previously qualified forms generated byte-identical layout and event files.
The canvas dropdown verification record covers native option selection, undo
and redo, saved initial values, legacy import, and both F5 entry points.
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-dropdown-canvas-selection-result.json`.

Radio, Toggle, CheckCard and RadioGroup qualification is in
`E:/CodexBuilds/xlang-ide-ui-selection-b087b3b69/final/gated/accepted/`.
The property comparison checks 91 registry keys. The native fixture verifies
the indicator and option forms, canvas selection, authored group geometry,
undo and redo, save and reload, and legacy import. F5 runs the generated
modules with the matched asset and verifies the original control callbacks.
Seven previously qualified forms generated byte-identical layout and event files.

MessageList qualification is in
`E:/CodexBuilds/xlang-ide-ui-message-69d0f5fdf/unicode/accepted/`.
The property comparison checks all 32 registry keys. The native fixture
covers the graphical form, row order, appearance, scroll and selection history,
save and reload, relative path rebasing, and legacy import. The screenshot
confirms the authored bubble color under the IDE theme. F5 uses the same
form, generated modules, event handler, and message file as the native
fixture. Eight previously qualified forms generated byte-identical layout
and event files.

The [message canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-message-canvas-rows-result.json)
covers an exact row on a scrolled canvas, text and file source previews,
and an imported legacy row. The file preview follows the message ID when the
source changes order. Editing a row retains the startup selection and scroll
position. The edited multiline message survives undo, redo and reopening,
and runs in the generated form.

TimeLineView qualification is in
`E:/CodexBuilds/xlang-ide-ui-timeline-ff1315571/f5/accepted/`.
The property comparison checks all 48 registry keys. The native fixture
covers the five property forms, stable layer references, playhead and range
gestures, the lock icon, horizontal scrolling, undo and redo, save and
reload, and both combined and split legacy timeline records. The screenshot
confirms the authored playhead color. F5 compiles and runs the same form and
confirms all three event bindings from native pointer input.
Nine previously qualified forms generated byte-identical layout and event files.

On a TimeLineView canvas, right-click a layer, frame cell or span to open
its property form. A frame cell without a stored frame opens a draft at
that layer and frame number. Overlapping spans open the visibly hit span,
even if some authored spans belong to layers that are absent. In the form,
click a visible record in the preview to switch to it. The native fixture
checks cancellation, undo and redo, save and reopen, and the authored layer,
frames and span in the generated program.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-timeline-canvas-records-result.json)

PropertyGrid qualification is in
`E:/CodexBuilds/xlang-ide-ui-property-grid-9ea86ef54/verified/accepted/`.
It includes the 33-property comparison, the desktop candidate, a canvas
screenshot, native tests for the category and property forms, canvas history,
save and reopen, and both legacy record formats. F5 builds and runs the
saved form and its generated modules with the repository compiler.
`property-grid-final-evidence.json` identifies the final run, including exact
enum captions, native date limit flags and the stored range text. The
`property-grid-values-f5/` fixture reproduces the SDK date range reopening
issue. Ten previously qualified forms generated byte-identical layout and
event files.

TableGrid and PropertyGrid date range editing is qualified in
`F:/CodexBuilds/xlang-ide-ui-range-4a0fabc1e/date-range-evidence.json`.
The isolated IDE SDK and static package candidate restore both endpoints when
reopening a date, time, or date-and-time range. Native checks cover custom
and empty separators, nullable cells, and one-sided limits. The PropertyGrid
fixture verifies committing and reopening the authored range in the design
preview and through F5. The installed Windows static package also passed the
F5 test with no package path override. Its build-input receipt identifies the
archive in the normal release tree and verifies its hash. The installation
and F5 results are recorded in
`F:/CodexBuilds/xlang-ide-ui-range-4a0fabc1e/default-f5-locked/result.json`.

The Windows IDE, private XGE DLL and default SDK were verified together in
`F:/CodexBuilds/xlang-ide-ui-range-4a0fabc1e/current-runtime/installation/result.json`.
The DLL retains the installed XGE's public export names and ordinals. The
installation directory includes screenshots of the same project in design
and code mode. The native form suite passed with this DLL. The inspector
opened all 403 property editor routes in the fixture, and long Markdown
survived undo, redo, save and reopen. This run is recorded in
`F:/CodexBuilds/xlang-ide-ui-range-4a0fabc1e/current-runtime/validation/property-routing-installed.log`.
The source-editor
fixture reported the same redo caret column on the original DLL and on the
date-range build. A separate run using that column verified the remaining
editing assertions on both libraries.

Authored `layout.overflow` now applies to the native content hosts of Tabs,
DockPanel, Window, ScrollView and Popup, as well as their outer widgets. Panel
clients and ScrollFrame viewports retain their native clipping rules. The
native designer and default F5 fixture verify the hosted policies, editing,
history, reload and the legacy layout import. A regression run regenerated 43
archived forms byte-for-byte and opened 403 property editor routes. The
verified local Windows installation is recorded in
`F:/CodexBuilds/xlang-ide-ui-layout-overflow-01a22adb/installed/result.json`.

The inspector uses the names of split panes, tab pages, accordion sections,
dock windows and carousel pages for the selected control's parent slot. The
property grid displays a dropdown for up to 32 destinations. Larger DockPanels
use a scrollable chooser that supports all 64 windows. Choices use stable slot
IDs, and the legacy ordinal properties still resolve through the model.
The native fixture verifies duplicate titles, moving a child with its local
coordinates intact, cancel, undo and redo, and saving and reopening after a
tab reorder. Default F5 verifies the generated child's actual parent for all
five container types. The Windows installation, 43 byte-identical archived
forms, 403 property editor routes and the chooser capture are recorded in
`F:/CodexBuilds/xlang-ide-ui-named-slots-01a22adb/installed/result.json`.

Toast applies common widget settings to the native slots that display cards.
The native test inspects all slots before any notifications are shown. The
default F5 test verifies that a queued notification inherits the authored
settings when it appears. Editing only cache flags keeps the Toast's native
cache policy. The build and test receipts are in
`F:/CodexBuilds/xlang-ide-ui-toast-slots-01a22adb/verified/result.json`.

Toast previews in the artboard and queue editor resolve their card colors
from the authored style. Pixel tests cover the background, progress bar and
icon background on both surfaces. Setting a native card slot to ignore
pointer input survives relayout and promotion. The bounds and keyboard
tests cover pointer passthrough, countdown and the existing action flow.
The Windows static runtime rebuild changes the Toast object and retains
the other 166 archive members. The candidate passed the IDE's default F5
build and run without a package-path override. The candidate and its
qualification are recorded in
`F:/CodexBuilds/xlang-ide-ui-toast-preview-01a22adb/verified/result.json`.

The Toast canvas and queue dialog use the native `toast-item` type for
style resolution. XUI can create a regular preview widget of this type
without starting a notification manager. Native tests verify that its style
matches the live card and remains available after the manager is destroyed.
IDE pixel tests verify the same type color in both preview surfaces.
The canvas overlay keeps the current viewport when it gains keyboard focus,
so the control under the pointer stays in place when an Alt drag begins.
The matched Windows build passed the native designer suite and default F5.
The local installation and its test receipts are recorded in
`F:/CodexBuilds/xlang-ide-ui-toast-type-01a22adb/verified/result.json`.

The Toast inspector uses the native cache defaults. Selecting no cache
records an explicit policy and enables frame-only painting in the preview
and generated layout. XUI releases the active state's drawing surface
after composition. The native tests cover clipped and translucent
painting, state changes, recovery after a failed painter, and returning
to retained caching. The designer test checks authored pixels before and
after reopening the form and verifies undo and redo of the policy.
Default F5 verifies rendered pixels and the native queue callbacks. The local Windows installation
and its matched build receipts are recorded in
`F:/CodexBuilds/xlang-ide-ui-uncached-01a22adb/verified/result.json`.

The inspector displays native cache values for unassigned policy fields. The
preview and generated layout apply each authored field to the native policy.
A flag-only edit preserves the cache strategy and other flags. An explicit
false value clears its flag. Tests cover the Label and Button, undo and
redo, reopening, and a legacy Button with only a pinned flag. Both the
common-property and Toast fixtures pass default F5 builds and runs. The
cache registry, build and installation evidence are recorded in
`F:/CodexBuilds/xlang-ide-ui-cache-override-01a22adb/verified/result.json`.

The cache byte limit bounds retained RGBA8 surfaces for each widget.
XUI gives the active state priority and evicts excess states even when
their cache is pinned. An automatic painter whose current state exceeds
the limit uses a temporary drawing surface for the frame. A manual
oversize cache request returns XUI_ERROR_LIMIT_EXCEEDED.

The inspector test edits only the byte limit, then checks undo, redo
and reopening the form. The generated Widget renders its authored color
under a 64-byte limit and exposes no retained surface after F5 rendering.
Native tests also cover a state change and layout across the limit.
The tiled subtree policy remains reserved. Tile dimensions are stored
and can be reopened with the form.
The local Windows runtime and its verification are recorded in
`F:/CodexBuilds/xlang-ide-ui-cache-budget-01a22adb/final/verified/result.json`.

The cache state editor starts with the widget's native slot count and IDs.
A blank or zero count keeps the native count. An explicit count resizes
the table, and authored IDs override only their selected slots. If an
authored ID collides with an inherited one, the inherited slot receives
an unused ID. Legacy rows for the same slot use the last stored value.
The native and generated form tests exercise partial edits, swaps, the
largest unsigned ID, undo and redo, reopening, and legacy import.
The Windows build and F5 evidence are recorded in
`F:/CodexBuilds/xlang-ide-ui-cache-states-01a22adb/verified/result.json`.

The common collection editor accepts 128 rows, matching the standalone
UIDesign inspector. The legacy fixtures check 64, 65, 128 and 129 state
rows. All 128 cache states, style classes and inline styles survive import
and can be opened in the native property forms. The cache test changes the
last row, undoes and redoes the change, then saves and reopens the form.
The F5 fixture verifies the full state table and the final class and inline
style entries. The previous common fixture regenerates byte-identical
form, layout and event files. Build and runtime evidence is recorded in
`F:/CodexBuilds/xlang-ide-ui-common-rows-01a22adb/verified/result.json`.

The shared tooltip property opens a draft editor for multiline text, direction,
delay, cursor following, offsets and the custom anchor rectangle. Hovering over
the sample shows the native XUI tooltip. With a custom anchor enabled, clicking
the sample sets its position in the draft. A single Apply records the changed
fields. Tests cover native placement, cancel, clear, undo and redo, no-op Apply,
reopening, legacy import and F5 from the saved form. The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-tooltip-editor-result.json`.

The tooltip editor also lets users draw the custom anchor in the native
preview, in either direction. The preview outlines the rectangle while the
pointer is held. Releasing it fills the four coordinate fields. Esc or loss
of capture discards the gesture, and Apply records the completed edit as one
history entry. Coordinates use the sample control's origin, including
negative offsets when drawing outside it. The native and F5 fixtures verify
saved geometry and preview placement.
[Verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-tooltip-anchor-drag-result.json)

Inline style strings and tokens use the multiline editor at the 4,096-byte
form limit. Switching rows and applying without edits preserve the exact
value. The legacy decoder measures the style record separately from its
value, allowing a full value with its name, type and flags. Tests verify
byte-for-byte text and tokens after editing, undo and redo, reopening and F5,
plus a full-length value imported from an old UIDesign form.
The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-inline-style-full-text-result.json`.

The cache property accepts the native signed integer count and checks
that each zero-based slot index permits an effective count. The editor
keeps a small snapshot for new rows. XUI initializes additional slots in
one pass over the occupied IDs, with a bitmap to keep the lowest unused
ID order. A failed bitmap allocation preserves the retained state table.
The migration fixture imports 1025 slots, edits slot 8192, verifies
undo and redo, and reopens the saved form. The native transition test
checks ordered growth to 32769 slots and recovery after a failed allocation.
The Windows build and runtime evidence is recorded in
`F:/CodexBuilds/xlang-ide-ui-cache-large-slots-01a22adb/final/verified/result.json`.

Shared integer properties use integer validation in the form model. The
inspector uses the native number editor for ranges it can represent exactly
and a decimal input for wider ranges. The inline style editor displays
full signed integers. The main inspector and inline style color pickers
retain the alpha channel and reject malformed hexadecimal color strings.

The migration fixture imports the legacy values, edits signed and unsigned
limits and both colors, exercises undo and redo, and reopens the form.
The generated form verifies those values using the native Widget API.
The Windows build and runtime evidence is recorded in
`F:/CodexBuilds/xlang-ide-ui-property-precision-01a22adb/final/verified/result.json`.

The specialized CodeEdit, InventoryGrid and table forms preserve full
RGBA values in the native picker and exact integer IDs in the record editor.
Table columns, sample cells, cell styles and rule palettes retain their
authored colors. The generated table rule applies its explicit alpha setting
and retains the values in its palette. Enum choices and the default enum
value keep their signed integer values.

The native fixtures edit and reopen all three forms. The Windows F5 fixtures
verify CodeEdit styles and gutter IDs, inventory colors and item IDs, and
the native table column, palette and combo-box values. The matching sources,
forms and runtime records are in
`F:/CodexBuilds/xlang-ide-ui-specialized-precision-01a22adb/verified/result.json`.

Terminal qualification is in
`E:/CodexBuilds/xlang-ide-ui-terminal-cc06f3a81/retained-grid/accepted/`.
It includes the desktop candidate, the rendered canvas and its authored
background color, built-in registration, native form tests, and matched
build inputs. `terminal-state/viewport.log` records the authored grid size,
selection, search result and scroll offsets after layout. `f5-evidence.json`
identifies the final F5 run and the four form files shared with the native
fixture. The final run log is in the sibling `f5-final/` directory. Eleven
previously qualified forms generated byte-identical layout and event files.

The managed table fixture verifies PropertyGrid selection and scroll plus
Terminal's fixed grid, search match and vertical offset in a 240 × 104 cell.
It covers the canvas, save and reopen, native preview, and F5, including first
layout after revealing a hidden panel. The native Terminal test also verifies
an explicit zero offset and stable resize callbacks when only the viewport
changes. The matched build and runtime evidence is in
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-property-terminal-startup-viewports-result.json`.

The same fixture verifies both axes and the selected row in TableView and
TableGrid after managed layout and first reveal. A saved TableGrid without
table-specific styling retains the native palette when applying its layout,
scroll position, selection and edit mode. Existing palette settings continue
to apply through the table style path. The table editor suite covers the
column, row and merge forms, undo and redo, legacy imports and generated
editors. The Windows build and run receipts are in
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-grid-inherited-style-result.json`.

Legacy TableView and TableGrid import sizes the parsing buffer for the
whole record, including column settings and cell style metadata. The form
model still validates each field. The regression fixture checks a 4,096-byte
column title, two 4,096-byte cells in one row and a 4,096-byte cell tooltip.
It compares the exact UTF-8 text, line breaks and escaped characters in the
native canvas, the reopened form and the running F5 build. The verification
record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-legacy-table-full-records-result.json`.

TableGrid editor rule imports accept several full-length option labels in
one record and preserve their signed values, enabled states and default
selection. The rule form opens its multiline editor for long or multiline
text. The Edit Full Text button also opens it for short options and rule text
fields. The regression fixture edits an imported 4,096-byte label, verifies
undo, redo and reopening, and rejects an individual 4,097-byte label. F5
verifies both full labels in the native ComboBox, commits a choice by its
integer value and applies the numeric rule on the next legacy record. The
verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-legacy-table-rule-options-result.json`.

The IDE's UIDesign v1 importer accepts numeric control type IDs when the
type name is absent, empty or non-text. It reads integer-valued JSON numbers
for IDs and rectangles, and interprets numeric visibility, enabled and checked
flags as zero or nonzero. The regression compares 186 representations across
all 62 controls against the standalone reader and checks nine rejected inputs.
The 7,272 existing property cases produce byte-identical converted forms.
The native canvas fixture edits an imported nested CheckBox and verifies
undo, redo and reopening. F5 checks the edited caption and the original flags
in the generated form with both XGE runtime configurations. The verification
record is
`F:/CodexBuilds/xide-legacy-v1-types-20261209/delivery.json`.

A UIDesign v1 property row without a `value` field is imported as an empty
string. A missing property row still uses the control's defaults. The
differential covers 1,627 registered properties across 62 controls and
matches an omitted value against an explicit empty value using the standalone
reader. A separate 7,272-case corpus generated byte-identical converted forms.
The graphical Tabs editor adds a page to the imported empty collection and
exercises undo and redo. The saved form and both F5 fixtures verify empty
Tabs and Accordion collections, an empty table, and a rowless table with its
default columns.
[Verification record](F:/CodexBuilds/xide-legacy-empty-values-20261209/delivery.json)

UIDesign v1 imports start with the standalone 900 × 600 artboard and expand
to include larger top-level extents within the form size limit. Control
rectangles permit a one-pixel width or height for import, native preview and
canvas resizing. The importer resolves missing padding sides and gaps on
Panel clients, Window clients and Tabs pages to zero, as the standalone
designer does. Authored spacing values remain in effect.

The differential matches the standalone reader on 248 thin rectangle cases
across all 62 controls. The 7,272 existing import cases differ only in the
artboard dimensions and inherited client spacing. The canvas fixture resizes
a one-pixel separator, verifies undo and redo, and reopens the form. F5 checks
both thin axes, the generated default viewport and the three content hosts
with embedded and hosted XGE packages.
[Verification record](F:/CodexBuilds/xide-legacy-artboard-20261209/delivery.json)

UIDesign v1 imports with top-level Fill properties select the IDE's
fixed-position layout with axial filling. A filled axis follows the current
viewport from its requested coordinate. The original fixed dimensions remain
available when editing either size mode. The native layout also lets the IDE
preview and the generated application use the same placement rules. Forms
using this layout require an XGE runtime with `XUI_LAYOUT_MANUAL_FILL`.

The import matrix covers four axis combinations for all 62 control types.
The native layout test checks signed offsets, margins, mixed axes, fixed
siblings and viewport sizes below a child's origin. The IDE fixture moves
the filled control on the canvas, edits its fixed axis, exercises history, and
reopens the form before testing three viewports through F5.
[Verification record](F:/CodexBuilds/xide-legacy-fill-20261209/delivery.json)

The TableGrid rule form places the rule operations and the option, palette
and text editors above the rule details. If the current edit removes a row
or column, the same undoable edit removes the rules scoped to that item.
Rules targeting an ID already missing from an older form remain available
for reassignment. New rows and columns skip these reserved IDs so adding
unrelated data cannot activate a dormant rule. The native table fixture
verifies these IDs and option values after reopening, and the F5 fixture
exercises the generated table and its typed editor events. The verification
record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-combined-table-rule-result.json`.

In the TableGrid and PropertyGrid option forms, click the **默认** checkbox
on a row to make it the configured default. Click it again to clear the
configured default for the current matching mode. The form keeps the chosen
matching mode and stores either the option index or its integer value.
Disabled options cannot be chosen. Value matching uses the first enabled
row with that value, as the native ComboBox does. The fixtures exercise
both matching modes, duplicate values, history and reopening. The generated
forms verify the option selected by the native editor in both link modes.
[Verification record](F:/CodexBuilds/xide-enum-default-20261209/delivery.json)

In the PropertyGrid editor, changing an option's label or integer value
updates the initial value and reset default that refer to that option in the
current matching mode. When another option still has the original label
or value, the saved reference continues to use it. The updates belong to
the property draft and apply or undo with the option edits. The fixture
imports both matching modes from UIDesign, exercises inline and full-text
editing, and reopens the saved values. The generated form opens the actual
dropdowns at the updated options, and the compiled source contains both
updated reset defaults.
[Verification record](F:/CodexBuilds/xide-property-option-references-20261209/delivery.json)

The PropertyGrid definition form and its live preview retain an oversized
draft so it can be corrected or cancelled. The form shows the UTF-8 byte
limit for the initial value, reset default and description. The generated
PropertyGrid rejects a draft above its value capacity before a write or
change event. The fixture repairs a rejected draft at the 1,023-byte limit
and verifies independent initial and default values through history, reload
and code generation. F5 exercises the rejected and accepted edits on the
running form.
[Verification record](F:/CodexBuilds/xide-property-grid-draft-limits-20261209/delivery.json)

When TableGrid stores the option label, the native editor matches the entire
cell text against the options and submits the complete label to validation
and change callbacks. The fixture uses two 4,096-byte labels that differ near
the end. It verifies borrowed and owned cell data, confirmation without a
change, validation rejection and retry, and opening the committed value again.
The generated form runs both label-based and integer-value rules through F5.
The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-enum-text-result.json`.

When TableGrid stores integer option values, reopening a cell selects its
saved enabled option. The rule default applies when the saved value is empty,
invalid, disabled, or absent from the list. The native test checks an enabled
override and the signed integer limits. The IDE fixture edits and reopens an
imported sample cell with a value different from the rule default. Generated
programs confirm that an unchanged edit retains the value and that a committed
option reopens correctly.
[Verification record](F:/CodexBuilds/xide-table-value-reopen-20261209/delivery.json)

The TableGrid sample editor resolves the option list for each cell. If no
rule supplies choices or every matching choice is disabled, use the text
field for the sample value. A long or multiline value opens the full-text
editor. The generated enum column uses the authored editor rules.
The legacy fixture edits a 4,096-byte sample and an exact
signed integer, exercises cancellation and history, and reopens both values.
The generated form checks the text, integer and column type.
[Verification record](F:/CodexBuilds/xide-table-draft-enum-20261209/delivery.json)

In the generated TableGrid, confirming an open dropdown with no selection
preserves the existing cell value. If the cell has no configured choices and
no custom picker handles it, long or multiline values open in the native text
area. Native tests cover validation, cancellation, and editing the entire
value with borrowed and owned cell data. The generated form opens the
4,096-byte value, confirms it unchanged, then commits a longer replacement.
It also confirms an unselected integer enum and reads the original signed
value back from the table.
[Verification record](F:/CodexBuilds/xide-table-runtime-empty-enum-20261209/delivery.json)

TableGrid opens single-line text in its inline input. Multiline text and
explicit TextArea cells use the native text area. Both editors open and
commit the full value for borrowed and owned cell data. The IDE fixture
saves and reopens 4,096-byte multiline samples. F5 verifies cancellation
and commit on imported multiline text, edits an explicit TextArea value,
and expands a short inline value before reopening it. It also checks the
disabled sample and the tooltip on the edited legacy cell.
[Verification record](F:/CodexBuilds/xide-table-full-text-runtime-20261209/delivery.json)

The canvas selection fixture verifies merge anchors, hidden columns,
disabled targets, release outside the table, undo and redo, and reopening.
F5 reads the authored cell on TableView and the authored row on TableGrid
from the native controls initialized by the generated form.
See the [table canvas selection verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-canvas-selection-result.json).

TableView exposes selection changes with row, column and selection mode.
TableGrid exposes the same selection event and a committed-cell event with
row, column, text and cell type. Its selection handler receives the authored
TableGrid as its sender. Ctrl+double-click on the canvas opens the default
handler. In the Events inspector, selecting a row and clicking Open Event
opens that handler. Binding names remain editable in the value column.
The fixture creates typed handlers through both entry points, exercises
undo, redo and reopening, and runs the generated form through F5 with
native selection and a 4,096-byte commit payload. Existing unbound table
fixtures regenerate byte-identical layout and event modules. The verification
record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-events-result.json`.

The TableView and TableGrid event panels also expose header sort requests
and column width changes. The sort handler receives the zero-based column
index and descending flag. The resize handler receives the width applied
after the column limits, as a floating-point value. The generated TableGrid
events share one native TableView reference and pass the authored grid to
the handlers. The F5 fixture clicks both headers in ascending and descending
order and drags both dividers, verifying a width of 157.5 and a width clamped
to 245. The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-table-header-events-result.json`.

Select TableGrid's `cellValidating` or PropertyGrid's `valueValidating` in the
Events inspector and click Open Event to edit the validation handler. The
generated `c_int` handler starts by returning 1 to accept an edit. Returning
0 keeps the original value and leaves the editor open for another attempt.
The change handler runs after an accepted change. The native fixture verifies
that both bindings survive saving and reopening. F5 checks rejection and retry
for both controls, including a 4,096-byte TableGrid value, and requires clean
shutdown. The matched XGE build lets widget ownership retire the date and
color picker popups and their pointer capture during destruction.
The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-grid-validation-result.json`.

TableGrid's `editorRequested` handler receives the zero-based row and column,
the current cell, and the resolved editor configuration, including the action
caption and file filter. PropertyGrid's `actionRequested` handler receives
the property index, stable ID, and cell bounds in the UI context. Open either
handler from the Events inspector. Both start with a return value of 0, which
leaves the action to the native control. Return 1 after handling the request,
including when a dialog is cancelled. To write a chosen value into the form's
own table rows, call the generated `update_<control>_cell` method. For a
PropertyGrid, call its `setValue` method. These programmatic writes refresh
the native controls. The validation and change events apply to inline edits.
The F5 fixture exercises the native action path for file, image and custom
cells, including Unicode values and cancellation. The verification record is
`F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-grid-actions-result.json`.

Save As updates business imports that resolve relative to the original source
directory and points generated imports to the new form. It keeps explicit
aliases, preserves a single-name implicit namespace when a path changes,
and keeps imports resolved through the compiler working directory. When a
move changes a multipart implicit namespace, give the import an explicit
alias before copying. The TableGrid fixture reopens the copied event and uses
F5 to run it with Unicode filenames and three forms of local import. The
compiler receipt identifies the original modules and the working-directory
dependency used by the copied handler.
[Verification record](F:/CodexBuilds/xide-form-copy-imports-20261207/form-copy-imports-delivery.json)

Form filenames support UTF-8 and spaces. Generated layout, event and business
files use the same filename stem in quoted imports. Standalone version 1
imports use that stem as the caption while keeping a valid model identifier.
The native fixtures save and reopen a copied TableGrid with a bound handler,
import a ComboBox form, and compile and run both using their Unicode filenames.
[Form filename verification](F:/CodexBuilds/xide-unicode-form-paths-20261209/delivery.json)

DocumentView and DocumentEditor qualification is in
`E:/CodexBuilds/xlang-ide-ui-markdown-9dced51c7/candidate/verified-final/`.
`property-coverage.json` identifies the matched registry and the seven
control-specific property mappings. `demo/canvas.png` shows both native
controls in the IDE. `f5-evidence.json` identifies the compiler, run log, and
the four form files shared with the native fixture. Twelve previously
qualified forms generated byte-identical layout and event files.

CodeEdit qualification is in
`E:/CodexBuilds/xlang-ide-ui-codeedit-2c550b6ef/verified-sdk/accepted/`.
`property-coverage.json` compares the 71 keys against the standalone registry,
`demo/canvas.png` shows default and custom gutters, and `f5-evidence.json`
identifies the runtime log and the four input files shared with the native test.
The installed IDE SDK uses the native gutter render callback for line-number
layout. Generated programs use the managed line-number layout API. Thirteen
previously qualified forms generated byte-identical layout and event files.

VirtualJoystick and InventoryGrid qualification is in
`E:/CodexBuilds/xlang-ide-ui-game-105c4cfdd/release-candidate/accepted/`.
`property-coverage.json` compares the 92 keys against the standalone registry.
`demo/canvas.png` shows both native controls with the authored image. The
F5 evidence matches the native fixture's model, generated layout and events,
business module, and asset hashes. Fourteen previously qualified forms
generated byte-identical layout and event files.

The [inventory canvas verification record](F:/CodexBuilds/xlang-ide-ui-all-controls-01a22adb/verified/designer-inventory-canvas-slots-result.json)
covers occupied, locked and scrolled empty slots, unchanged Apply and Cancel,
undo, redo and reopening. The generated form runs under F5 with the newly authored
item and selected slot while keeping the original startup current slot.

FlowGraph qualification is in
`E:/CodexBuilds/xlang-ide-ui-flow-0fbee87d0/release-candidate/accepted/`.
`property-coverage.json` verifies the 20 keys against the standalone registry.
`demo/canvas.png` shows the moved node, port connection, diagnostic badge and
authored background. The F5 evidence identifies the model and both generated
modules shared with the native fixture. Fifteen previously qualified forms
generated byte-identical layout and event files.

Workflow qualification is in
`E:/CodexBuilds/xlang-ide-ui-workflow-5c36c68cb/verified/accepted/`.
`property-coverage.json` verifies 22 Workflow property IDs against the
standalone registry. `control-coverage.json` matches all 62 control
identities. `shared-property-inventory.json` lists the standalone layout,
common widget and font fields for the remaining mapping and behavior audit.
The F5 receipt matches the model, generated layout and generated events used
by the native fixture. Sixteen previously qualified forms generated
byte-identical layout and event files.

Design-time artwork and MessageList file paths are relative to the form file.
Generated forms that load these assets accept an optional `assetDirectory`
argument at construction and through `buildForm`. Its default is the process
working directory.
The embedded C callback metadata uses API version 2 for multiple arguments.
Stored form bindings and the generated signatures of existing zero-argument and
single-argument handlers use their original format.

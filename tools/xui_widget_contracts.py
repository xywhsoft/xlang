"""Reviewed XUI 3 factory, callback and value projections for the form controls."""

import hashlib
import re


# Generic inference cannot infer descriptor defaults, owned callback lifetimes,
# nested arrays, or which borrowed strings must be copied before the next edit.
CALLBACKS = """export extern "char*" class HotKeyReason @header("xge3_runtime.h") @lifetime("callback")
 native point handle
end

export extern "const xui_curve_edit_t*" class CallbackCurveEdit @header("xge3_runtime.h") @lifetime("callback")
 native point handle
 extern "iPhase" @c_field get phase() as c_int
 extern "before" @c_field get previousKey() as CurveKey
 extern "after" @c_field get currentKey() as CurveKey
end

export typedef HotKeyValidator = func(Widget,HotKeyValue,HotKeyValue,HotKeyReason,c_size) as c_int
export typedef HotKeyChangeProc = func(Widget,HotKeyValue)
export typedef CurveEditProc = func(Widget,CallbackCurveEdit)
export typedef TreeGridEventProc = func(Widget,c_int,c_int,c_int,c_int)
export typedef ChoiceChangeProc = func(Widget)"""

# These are the exceptions to the ordinary scalar declaration rules.
OVERRIDES = {
    'xuiCascaderSetRadius': ('Cascader', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiCheckCardSetRadius': ('CheckCard', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiCircularProgressCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackCircularProgress) @c_pack(2,"xui_circular_progress_desc_t",0,5) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"fMin",0,"value") @c_pack_field(2,"fMax",1,"value") @c_pack_field(2,"fValue",2,"value") @c_pack_field(2,"sText",3,"c_string") @c_pack_field(2,"pFont",4,"view_raw") func circularProgress(c_float minValue=0,c_float maxValue=100,c_float value=0,string? text=null,Font? font=null) as CircularProgress'),
    'xuiCircularProgressGetType': ('Context', '@c_result("owner_view",0) func circularProgressType() as WidgetType?'),
    'xuiCircularProgressSetCap': ('CircularProgress', '@c_result("status",0) func setCap(c_int argValue)'),
    'xuiCircularProgressSetClockwise': ('CircularProgress', '@c_result("status",0) func setClockwise(c_int argValue)'),
    'xuiCircularProgressSetColors': ('CircularProgress', '@c_result("status",0) func setColors(c_uint argTrack,c_uint argFill)'),
    'xuiCircularProgressSetFont': ('CircularProgress', '@c_result("status",0) func setFont(Font? argFont)'),
    'xuiCircularProgressSetMode': ('CircularProgress', '@c_result("status",0) func setMode(c_int argValue)'),
    'xuiCircularProgressSetRange': ('CircularProgress', '@c_result("status",0) func setRange(c_float argMin,c_float argMax)'),
    'xuiCircularProgressSetStartAngle': ('CircularProgress', '@c_result("status",0) func setStartAngle(c_float argValue)'),
    'xuiCircularProgressSetTextColor': ('CircularProgress', '@c_result("status",0) func setTextColor(c_uint argValue)'),
    'xuiCircularProgressSetTextTemplate': ('CircularProgress', '@c_cstr(0) @c_result("status",0) func setTextTemplate(string argText)'),
    'xuiCircularProgressSetThickness': ('CircularProgress', '@c_result("status",0) func setThickness(c_float argValue)'),
    'xuiCircularProgressSetValue': ('CircularProgress', '@c_result("status",0) func setValue(c_float argValue)'),
    'xuiColorPickerSetRadius': ('ColorPicker', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiCurveEditorAddKey': ('CurveEditor', '@c_ref(0) @c_output(2,0) func addKey(CurveKey key) as uint64'),
    'xuiCurveEditorCopyKeys': ('CurveEditor', '@c_span(0,"xui_curve_key_t*","int") @c_output(3,0) func copyKeys(Buffer? output=null) as c_int'),
    'xuiCurveEditorCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackCurveEditor) @c_pack(2,"xui_curve_editor_desc_t",0,3) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"iInterpolation",0,"value") @c_pack_field(2,"iPreset",1,"value") @c_pack_field(2,"pFont",2,"view_raw") func curveEditor(c_int interpolation=0,c_int preset=0,Font? font=null) as CurveEditor'),
    'xuiCurveEditorEvaluate': ('CurveEditor', 'func evaluate(c_float argTime,c_float argFallback) as c_float'),
    'xuiCurveEditorFitView': ('CurveEditor', '@c_result("status",0) func fitView()'),
    'xuiCurveEditorGetColors': ('CurveEditor', '@c_output(1,0) func getColors() as CurveColors'),
    'xuiCurveEditorGetKey': ('CurveEditor', '@c_output(2,0) func getKey(uint64 id) as CurveKey'),
    'xuiCurveEditorGetLimits': ('CurveEditor', '@c_output(1,0) func getLimits() as CurveLimits'),
    'xuiCurveEditorGetSnap': ('CurveEditor', '@c_outputs(1,2) @c_status(0) func getSnap() as (c_float,c_float)'),
    'xuiCurveEditorGetType': ('Context', '@c_result("owner_view",0) func curveEditorType() as WidgetType?'),
    'xuiCurveEditorGetView': ('CurveEditor', '@c_output(1,0) func getView() as CurveView'),
    'xuiCurveEditorRemoveKey': ('CurveEditor', '@c_result("status",0) func removeKey(uint64 argId)'),
    'xuiCurveEditorSetColors': ('CurveEditor', '@c_ref(0) @c_result("status",0) func setColors(CurveColors colors)'),
    'xuiCurveEditorSetCursorTime': ('CurveEditor', '@c_result("status",0) func setCursorTime(c_float argTime)'),
    'xuiCurveEditorSetCursorVisible': ('CurveEditor', '@c_result("status",0) func setCursorVisible(c_int argValue)'),
    'xuiCurveEditorSetFont': ('CurveEditor', '@c_result("status",0) func setFont(Font? argFont)'),
    'xuiCurveEditorSetInterpolation': ('CurveEditor', '@c_result("status",0) func setInterpolation(c_int argMode)'),
    'xuiCurveEditorSetKey': ('CurveEditor', '@c_ref(0) @c_result("status",0) func setKey(CurveKey key)'),
    'xuiCurveEditorSetKeys': ('CurveEditor', '@c_result("status",0) @c_array_group(1,0,1,"int",1) @c_array_input(1,0,"const xui_curve_key_t*","value") func setKeys(array<CurveKey> keys,int size=-1)'),
    'xuiCurveEditorSetLimits': ('CurveEditor', '@c_result("status",0) func setLimits(CurveLimits argLimits)'),
    'xuiCurveEditorSetLineWidth': ('CurveEditor', '@c_result("status",0) func setLineWidth(c_float argValue)'),
    'xuiCurveEditorSetLinkedTangents': ('CurveEditor', '@c_result("status",0) func setLinkedTangents(c_int argValue)'),
    'xuiCurveEditorSetPreset': ('CurveEditor', '@c_result("status",0) func setPreset(c_int argPreset)'),
    'xuiCurveEditorSetRadius': ('CurveEditor', '@c_result("status",0) func setRadius(c_float argValue)'),
    'xuiCurveEditorSetReadOnly': ('CurveEditor', '@c_result("status",0) func setReadOnly(c_int argReadOnly)'),
    'xuiCurveEditorSetSelectedKey': ('CurveEditor', '@c_result("status",0) func setSelectedKey(uint64 argId)'),
    'xuiCurveEditorSetSnap': ('CurveEditor', '@c_result("status",0) func setSnap(c_float argTimeStep,c_float argValueStep)'),
    'xuiCurveEditorSetView': ('CurveEditor', '@c_result("status",0) func setView(CurveView argView)'),
    'xuiDatePickerSetRadius': ('DatePicker', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiDiffViewCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackDiffView) @c_pack(2,"xui_diff_view_desc_t",0,5) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"sLeft",0,"c_string") @c_pack_field(2,"sRight",1,"c_string") @c_pack_field(2,"iMode",2,"value") @c_pack_field(2,"bIgnoreWhitespace",3,"value") @c_pack_field(2,"pFont",4,"view_raw") func diffView(string leftText="",string rightText="",c_int mode=0,c_int ignoreWhitespace=0,Font? font=null) as DiffView'),
    'xuiDiffViewGetHunk': ('DiffView', '@c_output(2,0) func getHunk(c_int index) as DiffHunk'),
    'xuiDiffViewGetListView': ('DiffView', '@c_result("owner_view",0) func getListView() as ListView?'),
    'xuiDiffViewGetRow': ('DiffView', '@c_output_record(2,"xui_diff_row_t","borrowed") @c_status(0) @c_output_field(0,"iKind") @c_output_field(1,"iLeftLine") @c_output_field(2,"iRightLine") @c_output_field(3,"iHunk") @c_output_field(4,"sLeft","cstring") @c_output_field(5,"sRight","cstring") @c_output_field(6,"iLeftStart") @c_output_field(7,"iLeftEnd") @c_output_field(8,"iRightStart") @c_output_field(9,"iRightEnd") func getRow(c_int row) as (c_int,c_int,c_int,c_int,string?,string?,c_int,c_int,c_int,c_int)'),
    'xuiDiffViewGetType': ('Context', '@c_result("owner_view",0) func diffViewType() as WidgetType?'),
    'xuiDiffViewGoToHunk': ('DiffView', '@c_result("status",0) func goToHunk(c_int iIndex)'),
    'xuiDiffViewNextHunk': ('DiffView', '@c_result("status",0) func nextHunk(c_int bPrevious)'),
    'xuiDiffViewSetIgnoreWhitespace': ('DiffView', '@c_result("status",0) func setIgnoreWhitespace(c_int bIgnore)'),
    'xuiDiffViewSetMode': ('DiffView', '@c_result("status",0) func setMode(c_int iMode)'),
    'xuiDiffViewSetOnChangeOwned': ('DiffView', '@c_owned_callback(0,0,"xui_callback_owner_t",0) @c_result("status",0) func setOnChange(ChoiceChangeProc? callback)'),
    'xuiDiffViewSetTexts': ('DiffView', '@c_cstr(0) @c_cstr(1) @c_result("status",0) func setTexts(string sLeft,string sRight)'),
    'xuiDockPanelSetRadius': ('DockPanel', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiFlowGraphWidgetSetNodeRadius': ('FlowGraphWidget', '@c_result("status",0) func setNodeRadius(c_float fRadius)'),
    'xuiHotKeyInputBeginCapture': ('HotKeyInput', '@c_result("status",0) func beginCapture()'),
    'xuiHotKeyInputCancelCapture': ('HotKeyInput', '@c_result("status",0) func cancelCapture()'),
    'xuiHotKeyInputClear': ('HotKeyInput', '@c_result("status",0) func clear()'),
    'xuiHotKeyInputCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackHotKeyInput) @c_pack(2,"xui_hotkey_input_desc_t",0,3) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"iDisplayMode",0,"value") @c_pack_field(2,"bRequireModifier",1,"value") @c_pack_field(2,"pFont",2,"view_raw") func hotKeyInput(c_int displayMode=0,c_int requireModifier=0,Font? font=null) as HotKeyInput'),
    'xuiHotKeyInputGetType': ('Context', '@c_result("owner_view",0) func hotKeyInputType() as WidgetType?'),
    'xuiHotKeyInputGetValue': ('HotKeyInput', 'func getValue() as HotKeyValue'),
    'xuiHotKeyInputSetAllowClear': ('HotKeyInput', '@c_result("status",0) func setAllowClear(c_int argValue)'),
    'xuiHotKeyInputSetDisplayMode': ('HotKeyInput', '@c_result("status",0) func setDisplayMode(c_int argValue)'),
    'xuiHotKeyInputSetFont': ('HotKeyInput', '@c_result("status",0) func setFont(Font? argFont)'),
    'xuiHotKeyInputSetOnChangedOwned': ('HotKeyInput', '@c_owned_callback(0,0,"xui_callback_owner_t",0) @c_result("status",0) func setOnChanged(HotKeyChangeProc? callback)'),
    'xuiHotKeyInputSetRadius': ('HotKeyInput', '@c_result("status",0) func setRadius(c_float argValue)'),
    'xuiHotKeyInputSetReadOnly': ('HotKeyInput', '@c_result("status",0) func setReadOnly(c_int argValue)'),
    'xuiHotKeyInputSetRequireModifier': ('HotKeyInput', '@c_result("status",0) func setRequireModifier(c_int argValue)'),
    'xuiHotKeyInputSetValidatorOwned': ('HotKeyInput', '@c_owned_callback(0,0,"xui_callback_owner_t",0) @c_result("status",0) func setValidator(HotKeyValidator? callback)'),
    'xuiHotKeyInputSetValue': ('HotKeyInput', '@c_result("status",0) func setValue(HotKeyValue argValue)'),
    'xuiLoadingCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackLoading) @c_pack(2,"xui_loading_desc_t",0,4) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"iMode",0,"value") @c_pack_field(2,"bPaused",1,"value") @c_pack_field(2,"fPeriod",2,"value") @c_pack_field(2,"fThickness",3,"value") func loading(c_int mode=0,c_int paused=0,c_float period=0,c_float thickness=0) as Loading'),
    'xuiLoadingGetType': ('Context', '@c_result("owner_view",0) func loadingType() as WidgetType?'),
    'xuiLoadingSetColors': ('Loading', '@c_result("status",0) func setColors(c_uint argTrack,c_uint argFill)'),
    'xuiLoadingSetMode': ('Loading', '@c_result("status",0) func setMode(c_int argValue)'),
    'xuiLoadingSetPeriod': ('Loading', '@c_result("status",0) func setPeriod(c_float argValue)'),
    'xuiLoadingSetRunning': ('Loading', '@c_result("status",0) func setRunning(c_int argValue)'),
    'xuiLoadingSetThickness': ('Loading', '@c_result("status",0) func setThickness(c_float argValue)'),
    'xuiMenuSetItemRadius': ('Menu', '@c_result("status",0) func setItemRadius(c_float fRadius)'),
    'xuiMenuSetRadius': ('Menu', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiMultiSelectClear': ('MultiSelect', '@c_result("status",0) func clear()'),
    'xuiMultiSelectCopySelectedIds': ('MultiSelect', '@c_span(0,"int*","int") func copySelectedIds(Buffer? output=null) as c_int'),
    'xuiMultiSelectCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackMultiSelect) @c_pack(2,"xui_multi_select_desc_t",0,4) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"sPlaceholder",0,"c_string") @c_pack_field(2,"bSearchable",1,"value") @c_pack_field(2,"iMaxSelected",2,"value") @c_pack_field(2,"pFont",3,"view_raw") func multiSelect(string? placeholder=null,c_int searchable=0,c_int maxSelected=0,Font? font=null) as MultiSelect'),
    'xuiMultiSelectGetListView': ('MultiSelect', '@c_result("owner_view",0) func getListView() as ListView?'),
    'xuiMultiSelectGetSearchInput': ('MultiSelect', '@c_result("owner_view",0) func getSearchInput() as Input?'),
    'xuiMultiSelectGetType': ('Context', '@c_result("owner_view",0) func multiSelectType() as WidgetType?'),
    'xuiMultiSelectSelectAllVisible': ('MultiSelect', '@c_result("status",0) func selectAllVisible(c_int bSelected)'),
    'xuiMultiSelectSetFilter': ('MultiSelect', '@c_cstr(0) @c_result("status",0) func setFilter(string sFilter)'),
    'xuiMultiSelectSetItems': ('MultiSelect', '@c_result("status",0) @c_array_group(1,0,4,"int",4) @c_array_record(1,"xui_choice_item_t") @c_array_field(1,"iId",0,"value") @c_array_field(1,"sText",1,"c_string") @c_array_field(1,"bDisabled",2,"value") @c_array_field(1,"bSelected",3,"value") func setItems(array<c_int> ids,array<string> texts,array<c_int> disabled,array<c_int> selected,int size=-1)'),
    'xuiMultiSelectSetOnChangeOwned': ('MultiSelect', '@c_owned_callback(0,0,"xui_callback_owner_t",0) @c_result("status",0) func setOnChange(ChoiceChangeProc? callback)'),
    'xuiMultiSelectSetOpen': ('MultiSelect', '@c_result("status",0) func setOpen(c_int bOpen)'),
    'xuiMultiSelectSetRadius': ('MultiSelect', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiMultiSelectSetSelected': ('MultiSelect', '@c_result("status",0) func setSelected(c_int iId,c_int bSelected)'),
    'xuiPanelSetRadius': ('Panel', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiPopupSetRadius': ('Popup', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiScrollBarSetButtonRadius': ('ScrollBar', '@c_result("status",0) func setButtonRadius(c_float fRadius)'),
    'xuiScrollBarSetThumbRadius': ('ScrollBar', '@c_result("status",0) func setThumbRadius(c_float fRadius)'),
    'xuiScrollBarSetTrackRadius': ('ScrollBar', '@c_result("status",0) func setTrackRadius(c_float fRadius)'),
    'xuiStatusBarSetItemRadius': ('StatusBar', '@c_result("status",0) func setItemRadius(c_float fRadius)'),
    'xuiTagInputSetRadius': ('TagInput', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiTagInputSetTagRadius': ('TagInput', '@c_result("status",0) func setTagRadius(c_float fRadius)'),
    'xuiToolbarSetItemRadius': ('Toolbar', '@c_result("status",0) func setItemRadius(c_float fRadius)'),
    'xuiTransferCopyTargetIds': ('Transfer', '@c_span(0,"int*","int") func copyTargetIds(Buffer? output=null) as c_int'),
    'xuiTransferCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackTransfer) @c_pack(2,"xui_transfer_desc_t",0,4) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"sSourceTitle",0,"c_string") @c_pack_field(2,"sTargetTitle",1,"c_string") @c_pack_field(2,"bSearchable",2,"value") @c_pack_field(2,"pFont",3,"view_raw") func transfer(string? sourceTitle=null,string? targetTitle=null,c_int searchable=0,Font? font=null) as Transfer'),
    'xuiTransferGetListView': ('Transfer', '@c_result("owner_view",0) func getListView(c_int bTarget) as ListView?'),
    'xuiTransferGetSearchInput': ('Transfer', '@c_result("owner_view",0) func getSearchInput(c_int bTarget) as Input?'),
    'xuiTransferGetType': ('Context', '@c_result("owner_view",0) func transferType() as WidgetType?'),
    'xuiTransferMove': ('Transfer', '@c_result("status",0) func move(c_int bToTarget,c_int bAllVisible)'),
    'xuiTransferSetFilter': ('Transfer', '@c_cstr(1) @c_result("status",0) func setFilter(c_int bTarget,string sFilter)'),
    'xuiTransferSetItems': ('Transfer', '@c_result("status",0) @c_array_group(1,0,4,"int",4) @c_array_record(1,"xui_choice_item_t") @c_array_field(1,"iId",0,"value") @c_array_field(1,"sText",1,"c_string") @c_array_field(1,"bDisabled",2,"value") @c_array_field(1,"bSelected",3,"value") func setItems(array<c_int> ids,array<string> texts,array<c_int> disabled,array<c_int> selected,int size=-1)'),
    'xuiTransferSetMarked': ('Transfer', '@c_result("status",0) func setMarked(c_int iId,c_int bMarked)'),
    'xuiTransferSetOnChangeOwned': ('Transfer', '@c_owned_callback(0,0,"xui_callback_owner_t",0) @c_result("status",0) func setOnChange(ChoiceChangeProc? callback)'),
    'xuiTransferSetRadius': ('Transfer', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiTransferSetTarget': ('Transfer', '@c_result("status",0) func setTarget(c_int iId,c_int bTarget)'),
    'xuiTreeGridAddNode': ('TreeGrid', '@c_result("status",0) @c_pack(1,"xui_tree_grid_node_t",0,5) @c_pack_field(1,"iId",0,"value") @c_pack_field(1,"iParent",1,"value") @c_pack_field(1,"bExpanded",2,"value") @c_pack_field(1,"bDisabled",3,"value") @c_pack_field(1,"bReadOnly",4,"value") func addNode(c_int id,c_int parentId=-1,c_int expanded=0,c_int disabled=0,c_int readOnly=0)'),
    'xuiTreeGridCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackTreeGrid) @c_pack(2,"xui_tree_grid_desc_t",0,3) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"bEditable",0,"value") @c_pack_field(2,"bCellSelection",1,"value") @c_pack_field(2,"pFont",2,"view_raw") func treeGrid(c_int editable=0,c_int cellSelection=0,Font? font=null) as TreeGrid'),
    'xuiTreeGridEnsureVisible': ('TreeGrid', '@c_result("status",0) func ensureVisible(c_int iNodeId)'),
    'xuiTreeGridGetCellRect': ('TreeGrid', '@c_output(3,0) func getCellRect(c_int nodeId,c_int column) as Rect'),
    'xuiTreeGridGetNodeState': ('TreeGrid', '@c_output(2,0) func getNodeState(c_int nodeId) as TreeNodeState'),
    'xuiTreeGridGetSelected': ('TreeGrid', '@c_outputs(-1,1) func getSelected() as (c_int,c_int)'),
    'xuiTreeGridGetTableGrid': ('TreeGrid', '@c_result("owner_view",0) func getTableGrid() as TableGrid?'),
    'xuiTreeGridGetTableView': ('TreeGrid', '@c_result("owner_view",0) func getTableView() as TableView?'),
    'xuiTreeGridGetType': ('Context', '@c_result("owner_view",0) func treeGridType() as WidgetType?'),
    'xuiTreeGridHitTest': ('TreeGrid', '@c_outputs(3,4,5) @c_status(0) func hitTest(c_float x,c_float y) as (c_int,c_int,c_int)'),
    'xuiTreeGridRemoveNode': ('TreeGrid', '@c_result("status",0) func removeNode(c_int iNodeId)'),
    'xuiTreeGridSetAllExpanded': ('TreeGrid', '@c_result("status",0) func setAllExpanded(c_int bExpanded)'),
    'xuiTreeGridSetCellText': ('TreeGrid', '@c_cstr(2) @c_result("status",0) func setCellText(c_int iNodeId,c_int iColumn,string sText)'),
    'xuiTreeGridSetColumns': ('TreeGrid', '@c_result("status",0) @c_array_group(1,0,2,"int",2) @c_array_record(1,"xui_table_view_column_t") @c_array_field(1,"sTitle",0,"c_string") @c_array_field(1,"fWidth",1,"value") func setColumns(array<string> titles,array<c_float> widths,int size=-1,c_int treeColumn=0)'),
    'xuiTreeGridSetExpanded': ('TreeGrid', '@c_result("status",0) func setExpanded(c_int iNodeId,c_int bExpanded)'),
    'xuiTreeGridSetIndent': ('TreeGrid', '@c_result("status",0) func setIndent(c_float fIndent)'),
    'xuiTreeGridSetNodes': ('TreeGrid', '@c_result("status",0) @c_array_group(1,0,5,"int",5) @c_array_record(1,"xui_tree_grid_node_t") @c_array_field(1,"iId",0,"value") @c_array_field(1,"iParent",1,"value") @c_array_field(1,"bExpanded",2,"value") @c_array_field(1,"bDisabled",3,"value") @c_array_field(1,"bReadOnly",4,"value") func setNodes(array<c_int> ids,array<c_int> parents,array<c_int> expanded,array<c_int> disabled,array<c_int> readOnly,int size=-1)'),
    'xuiTreeGridSetOnEventOwned': ('TreeGrid', '@c_owned_callback(0,0,"xui_callback_owner_t",0) @c_result("status",0) func setOnEvent(TreeGridEventProc? callback)'),
    'xuiTreeGridSetSelected': ('TreeGrid', '@c_result("status",0) func setSelected(c_int iNodeId,c_int iColumn)'),
    'xuiTreeGridSetSort': ('TreeGrid', '@c_result("status",0) func setSort(c_int iColumn,c_int bDescending)'),
    'xuiTreeSelectClear': ('TreeSelect', '@c_result("status",0) func clear()'),
    'xuiTreeSelectCreate': ('Context', '@c_result("owner_view",0) @factory(1,0,rollbackTreeSelect) @c_pack(2,"xui_tree_select_desc_t",0,5) @c_pack_size(2,"iSize","uint32_t") @c_pack_field(2,"sPlaceholder",0,"c_string") @c_pack_field(2,"bSearchable",1,"value") @c_pack_field(2,"bLeafOnly",2,"value") @c_pack_field(2,"bShowPath",3,"value") @c_pack_field(2,"pFont",4,"view_raw") func treeSelect(string? placeholder=null,c_int searchable=0,c_int leafOnly=0,c_int showPath=0,Font? font=null) as TreeSelect'),
    'xuiTreeSelectGetSearchInput': ('TreeSelect', '@c_result("owner_view",0) func getSearchInput() as Input?'),
    'xuiTreeSelectGetTreeView': ('TreeSelect', '@c_result("owner_view",0) func getTreeView() as TreeView?'),
    'xuiTreeSelectGetType': ('Context', '@c_result("owner_view",0) func treeSelectType() as WidgetType?'),
    'xuiTreeSelectSetNodes': ('TreeSelect', '@c_array_group(1,0,2,"int",2) @c_array_record(1,"xui_tree_node_desc_t") @c_array_field(1,"tState",0,"value") @c_array_field(1,"sText",1,"c_string") @c_result("status",0) func setNodes(array<TreeNodeState> states,array<string?> texts,int size=-1)'),
    'xuiTreeSelectSetOnChangeOwned': ('TreeSelect', '@c_owned_callback(0,0,"xui_callback_owner_t",0) @c_result("status",0) func setOnChange(ChoiceChangeProc? callback)'),
    'xuiTreeSelectSetOpen': ('TreeSelect', '@c_result("status",0) func setOpen(c_int bOpen)'),
    'xuiTreeSelectSetRadius': ('TreeSelect', '@c_result("status",0) func setRadius(c_float fRadius)'),
    'xuiTreeSelectSetSelected': ('TreeSelect', '@c_result("status",0) func setSelected(c_int iId)'),
}

RECORDS = re.compile(r"xui_(circular_progress|loading|hotkey|curve_|tree_grid|choice_|transfer_|multi_select|tree_select|diff_)")
WIDGETS = {name[3:-6] for name in OVERRIDES if name.endswith("Create")}


def signature_digest(header):
    functions = [row["declaration"] for row in header["functions"]
                 if row["name"] in OVERRIDES or row["name"][3:].startswith(tuple(WIDGETS))]
    records = [row["declaration"] for row in header["types"] if RECORDS.match(row["name"])]
    return hashlib.sha256("\n".join(sorted(functions + records)).encode()).hexdigest()


def apply(header, context, classes, raw, callbacks, mapped):
    if signature_digest(header) != "5656a175070c54175c7df6ba2bc15408e9416eb2909e34a750473460e295379c":
        raise ValueError("Review changed XUI control signatures before replaying their managed declarations")

    # Packed constructors replace the caller-owned native descriptor pointers.
    for key, name in list(raw.items()):
        # The generator spells HotKeyInput as HotkeyInput in raw pointer names.
        if any(name.casefold() == f"NativeConstXui{widget}DescTPointer".casefold()
               for widget in WIDGETS):
            del raw[key]
    callbacks[:] = [row for row in callbacks if not row.startswith((
        'export extern "const xui_curve_edit_t*" class ',
        'export typedef HotkeyInputChangeProc ', 'export typedef HotKeyInputChangeProc ',
        'export typedef CurveEditProc ', 'export typedef ChoiceChangeProc ',
        'export typedef TreeGridEventProc '))]
    callbacks.append(CALLBACKS)
    groups = dict(classes, Context=context)
    for group in groups.values():
        group[:] = [row for row in group if not (
            row.lstrip().startswith('extern "') and row.split('"')[1] in OVERRIDES)]
    for symbol, (owner, spec) in OVERRIDES.items():
        groups[owner].append(f' extern "{symbol}" @no_raise {spec}')
        member = spec.split("func ", 1)[1].split("(", 1)[0]
        mapped[symbol] = f"xui.{owner}.{member}"

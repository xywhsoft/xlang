#include "designer/form_types.h"
#include "designer/uid/uid_scalar_controls.h"
#include "designer/uid/uid_scroll_controls.h"
#include <string.h>

static const xide_form_event_argument tableSelection[]={
    {"c_int","row"},{"c_int","column"},{"c_int","mode"},{0}};
static const xide_form_event_argument tableCommit[]={
    {"c_int","row"},{"c_int","column"},{"xui.CString","value"},{"c_int","cellType"},{0}};
static const xide_form_event_argument propertyValue[]={
    {"c_int","index"},{"xui.CString","id"},{"xui.CString","value"},{"c_int","kind"},{0}};

const xide_form_control* xideFormControl(const char* id)
{
    static const xide_form_event_argument text[] = {{"xui.CString","value"},{0}};
    static const xide_form_event_argument integer[] = {{"c_int","value"},{0}};
    static const xide_form_event_argument number[] = {{"c_float","value"},{0}};
    static const xide_form_event_argument divider[] = {{"c_int","divider"},{0}};
    static const xide_form_event_argument treeNode[] = {{"c_int","nodeId"},{0}};
    static const xide_form_event_argument tab[] = {{"c_int","index"},{0}};
    static const xide_form_event_argument section[] = {{"c_int","index"},{"c_int","sectionId"},{0}};
    static const xide_form_event_argument range[] = {{"c_float","rangeStart"},{"c_float","rangeEnd"},{0}};
    static const xide_form_event_argument offsets[] = {{"c_float","offsetX"},{"c_float","offsetY"},{0}};
    static const xide_form_event_argument barItem[] = {{"c_int","index"},{"c_int","value"},{0}};
    static const xide_form_event_argument popupOpen[] = {{"c_int","isOpen"},{0}};
    static const xide_form_event_argument tipClosed[] = {{"c_int","expired"},{0}};
    static const xide_form_event_argument tagCount[] = {{"c_int","count"},{0}};
    static const xide_form_event_argument fileResult[] = {{"c_int","result"},{"xui.CString","path"},{0}};
    static const xide_form_event_argument msgboxResult[] = {{"c_int","result"},{0}};
    static const xide_form_event_argument toastClosed[] = {{"c_int","id"},{"c_int","reason"},{0}};
    static const xide_form_event_argument navigationPage[]={{"c_int","oldPage"},{"c_int","newPage"},{0}};
    static const xide_form_event_argument radioGroup[]={{"xui.Widget?","option"},{"c_int","index"},{0}};
    static const xide_form_event_argument pickerDate[]={{"time","start"},{"time","finish"},{"c_int","mode"},{0}};
    static const xide_form_event_argument playhead[]={{"c_int","oldFrame"},{"c_int","newFrame"},{0}};
    static const xide_form_event_argument terminalSize[]={{"c_int","columns"},{"c_int","rows"},{0}};
    static const xide_form_event_argument documentNode[]={{"uint64","node"},{"xui.CallbackDocumentText","resource"},{0}};
    static const xide_form_event_argument codeChange[]={{"c_int","start"},{"c_int","finish"},{"c_uint","version"},{0}};
    static const xide_form_event_argument joystickChange[]={{"c_float","x"},{"c_float","y"},{0}};
    static const xide_form_event_argument inventorySelection[]={{"c_int","slot"},{0}};
    static const xide_form_event_argument messageEvent[]={{"xui.CallbackConstMessageListEvent","event"},{0}};
    static const xide_form_event_argument cascaderPath[]={{"c_int","leafIndex"},{"xui.CallbackConstInt","path"},{"c_int","depth"},{0}};
    static const xide_form_event_argument pickerColor[]={{"c_uint","color"},{0}};
    static const xide_form_control controls[] = {
        {"xui.panel", "Panel", "panelNative", "setTitle", "setTitleColor", NULL, NULL, NULL, 1},
        {"xui.label", "Label", "labelNative", "setText", "setTextColor", NULL, NULL, NULL, 0},
        {"xui.input", "Input", "inputNative", "setText", NULL, "textChanged", "setChange", text, 0},
        {"xui.button", "Button", "buttonNative", "setText", "setTextColor", "click", "setClick", NULL, 0},
        {"xui.checkbox", "CheckBox", "checkBoxNative", "setText", "setTextColor", "checkedChanged", "setChange", integer, 0},
        {"xui.splitLayout", "SplitLayout", "splitLayout", NULL, NULL, "dividerChanged", "setChange", divider, 1},
        {"xui.listView", "ListView", "listViewNative", NULL, NULL, "selectionChanged", "setSelect", integer, 0},
        {"xui.treeView", "TreeView", "treeViewNative", NULL, NULL, "selectionChanged", "setSelect", treeNode, 0},
        {"xui.tabs", "Tabs", "tabsNative", NULL, NULL, "selectionChanged", "setSelect", tab, 1},
        {"xui.accordion", "Accordion", "accordionNative", NULL, NULL, "sectionChanged", "setSelect", section, 1},
        {"xui.window", "Window", "windowNative", NULL, NULL, "close", "setClose", NULL, 1},
        {"xui.tableGrid", "TableGrid", "tableGridNative", NULL, NULL, "cellChanged", "setChange", tableCommit, 0},
        {"xui.tableView", "TableView", "tableViewNative", NULL, NULL, "selectionChanged", "setSelect", tableSelection, 0},
        {"xui.dockPanel", "DockPanel", "dockPanelNative", NULL, NULL, NULL, NULL, NULL, 1},
        {"xui.hyperlink", "Hyperlink", "hyperlinkNative", "setText", NULL, "click", "setClick", NULL, 0},
#define CONTROL(TYPE, NAME, W, H, DESC, FIELDS, FONT) \
        {"xui." #NAME, #TYPE, #NAME, NULL, NULL, NULL, NULL, NULL, 0},
        UID_FACTORY_CONTROLS(CONTROL)
#undef CONTROL
        {"xui.progress", "Progress", "progressNative", NULL, NULL, NULL, NULL, NULL, 0},
        {"xui.stepBar", "StepBar", "stepBarNative", NULL, NULL, NULL, NULL, NULL, 0},
        {"xui.qrCode", "QrCode", "qrCodeNative", NULL, NULL, NULL, NULL, NULL, 0},
        {"xui.image", "Image", "imageNative", NULL, NULL, NULL, NULL, NULL, 0},
        {"xui.canvas", "Canvas", "canvas", NULL, NULL, NULL, NULL, NULL, 0},
        {"xui.chart", "Chart", "chartNative", "setTitle", NULL, NULL, NULL, NULL, 0},
        {"xui.toolbar", "Toolbar", "toolbarNative", NULL, NULL, "itemSelected", "setSelect", barItem, 0},
        {"xui.statusBar", "StatusBar", "statusBarNative", NULL, NULL, "itemSelected", "setSelect", barItem, 0},
        {"xui.menuBar", "MenuBar", "menuBarNative", NULL, NULL, "itemSelected", "setSelect", barItem, 0},
        {"xui.menu", "Menu", "menuNative", NULL, NULL, "itemSelected", "setSelect", barItem, 0},
        {"xui.popup", "Popup", "popupNative", NULL, NULL, "openChanged", "setChange", popupOpen, 1},
        {"xui.msgTip", "MsgTip", NULL, NULL, NULL, "dismissed", "setDismissed", tipClosed, 0},
        {"xui.datePicker","DatePicker","datePickerNative",NULL,NULL,"valueChanged","setChange",pickerDate,0},
        {"xui.radio","Radio","radioNative",NULL,NULL,"checkedChanged","setChange",integer,0},
        {"xui.toggle","Toggle","toggleNative",NULL,NULL,"checkedChanged","setChange",integer,0},
        {"xui.checkCard","CheckCard","checkCardNative",NULL,NULL,"checkedChanged","setChange",integer,1},
        {"xui.radioGroup","RadioGroup","radioGroup",NULL,NULL,"selectionChanged","setChange",radioGroup,1},
        {"xui.comboBox","ComboBox","comboBoxNative",NULL,NULL,"selectionChanged","setSelect",barItem,0},
        {"xui.propertyGrid","PropertyGrid","propertyGridNative",NULL,NULL,"valueChanged","setChange",propertyValue,0},
        {"xui.terminal","Terminal","terminalNative",NULL,NULL,"resized","setResizeCallback",terminalSize,0},
        {"xui.codeEdit","CodeEdit","codeEditNative",NULL,NULL,"textChanged","setDocumentChangeCallback",codeChange,0},
        {"xui.virtualJoystick","VirtualJoystick","virtualJoystickNative",NULL,NULL,"valueChanged","setChange",joystickChange,0},
        {"xui.inventoryGrid","InventoryGrid","inventoryGridNative",NULL,NULL,"selectionChanged","setSelectCallback",inventorySelection,0},
        {"xui.flowGraph","FlowGraphWidget","flowGraphWidget",NULL,NULL,NULL,NULL,NULL,0},
        {"xui.workflow","WorkflowWidget","workflowWidget",NULL,NULL,NULL,NULL,NULL,0},
        {"xui.documentView","DocumentView","createDocumentView",NULL,NULL,"activated","setActivate",documentNode,0},
        {"xui.documentEditor","DocumentEditor","createDocumentEditor",NULL,NULL,"activated","setActivate",documentNode,0},
        {"xui.timeLineView","TimeLineView","timeLineViewNative",NULL,NULL,"currentFrameChanged","setCurrentFrameCallbacks",playhead,0},
        {"xui.messageList","MessageList","messageListNative",NULL,NULL,"messageEvent","setEvent",messageEvent,0},
        {"xui.cascader","Cascader","cascaderNative",NULL,NULL,"selectionChanged","setChange",cascaderPath,0},
        {"xui.colorPicker","ColorPicker","colorPickerNative",NULL,NULL,"colorChanged","setChange",pickerColor,0},
        {"xui.page","Page","pageNative",NULL,NULL,"pageChanged","setChange",navigationPage,0},
        {"xui.carousel","Carousel","carouselNative",NULL,NULL,"pageChanged","setChange",navigationPage,1},
        {"xui.breadcrumb","Breadcrumb","breadcrumbNative",NULL,NULL,"itemClicked","setClick",barItem,0},
        {"xui.tagInput","TagInput","tagInputNative",NULL,NULL,"tagsChanged","setChange",tagCount,0},
        {"xui.numericInput","NumericInput","numericInputNative",NULL,NULL,"valueChanged","setChange",number,0},
        {"xui.textEdit","TextEdit","textEditNative",NULL,NULL,"textChanged","setChange",text,0},
        {"xui.fileDialog", "FileDialog", NULL, NULL, NULL, "result", "setResult", fileResult, 0},
        {"xui.msgBox", "MsgBox", NULL, NULL, NULL, "result", "setResult", msgboxResult, 0},
        {"xui.toast", "Toast", NULL, NULL, NULL, "dismissed", "setDismissed", toastClosed, 0},
        {"xui.widget", "Widget", "widget", NULL, NULL, NULL, NULL, NULL, 1},
#define CONTROL(TYPE, ID, LEGACY, NAME, DESC, CREATE, HOST, XL_HOST) \
        {ID, #TYPE, #NAME, NULL, NULL, "offsetChanged", "setChange", offsets, 1},
        UID_SCROLL_CONTROLS(CONTROL)
#undef CONTROL
#define CONTROL(TYPE, ID, LEGACY, LABEL, PREFIX, WIDTH, HEIGHT, XL_DESC, C_DESC, XL_CREATE, C_CREATE, FIELDS, CHANGE) \
        {ID, #TYPE, #XL_CREATE, NULL, NULL, CHANGE ? "valueChanged" : NULL, CHANGE ? "setChange" : NULL, \
            CHANGE == 2 ? range : CHANGE ? number : NULL, 0},
        UID_SCALAR_CONTROLS(CONTROL)
#undef CONTROL
    };
    for (size_t i = 0; i < sizeof(controls) / sizeof(*controls); ++i)
        if (!strcmp(id, controls[i].id)) return &controls[i];
    return NULL;
}

const xide_form_control* xideFormEventControl(const char* id,const char* event)
{
    static const xide_form_event_argument tableSort[]={{"c_int","column"},{"c_int","descending"},{0}};
    static const xide_form_event_argument tableResize[]={{"c_int","column"},{"c_float","width"},{0}};
    static const xide_form_event_argument tableEditor[]={
        {"c_int","row"},{"c_int","column"},{"xui.CallbackConstTableViewCellOutput","cell"},
        {"xui.CallbackConstTableGridEditorConfigOutput","editor"},{0}};
    static const xide_form_control tableEvents[]={
        {"xui.tableGrid","TableGrid","tableGridNative",NULL,NULL,"selectionChanged","setSelect",tableSelection,0},
        {"xui.tableGrid","TableGrid","tableGridNative",NULL,NULL,"sortChanged","setSort",tableSort,0},
        {"xui.tableGrid","TableGrid","tableGridNative",NULL,NULL,"columnResized","setColumnResize",tableResize,0},
        {"xui.tableGrid","TableGrid","tableGridNative",NULL,NULL,"cellValidating","setValidate",tableCommit,0},
        {"xui.tableGrid","TableGrid","tableGridNative",NULL,NULL,"editorRequested","setEditor",tableEditor,0},
        {"xui.tableView","TableView","tableViewNative",NULL,NULL,"sortChanged","setSort",tableSort,0},
        {"xui.tableView","TableView","tableViewNative",NULL,NULL,"columnResized","setColumnResize",tableResize,0}
    };
    for (size_t i=0;i<sizeof(tableEvents)/sizeof(*tableEvents);++i)
        if (!strcmp(id,tableEvents[i].id) && !strcmp(event,tableEvents[i].eventId)) return &tableEvents[i];
    static const xide_form_event_argument inventoryActivation[]={{"c_int","slot"},{"c_int","source"},{0}};
    static const xide_form_control inventory={"xui.inventoryGrid","InventoryGrid","inventoryGridNative",NULL,NULL,
        "activated","setActivateCallback",inventoryActivation,0};
    if (!strcmp(id,inventory.id) && !strcmp(event,inventory.eventId)) return &inventory;
    static const xide_form_event_argument comboText[]={{"xui.CString","value"},{0}};
    static const xide_form_control combo={"xui.comboBox","ComboBox","comboBoxNative",NULL,NULL,
        "textChanged","setTextChange",comboText,0};
    if (!strcmp(id,combo.id) && !strcmp(event,combo.eventId)) return &combo;
    static const xide_form_event_argument clicked[]={
        {"c_int","layer"},{"c_int","frame"},{"c_int","button"},{"c_int","modifiers"},{0}};
    static const xide_form_control timeline[]={
        {"xui.timeLineView","TimeLineView","timeLineViewNative",NULL,NULL,"frameClicked","setFrameClick",clicked,0},
        {"xui.timeLineView","TimeLineView","timeLineViewNative",NULL,NULL,"selectionChanged","setSelectionChange",NULL,0}
    };
    for (size_t i=0;i<sizeof(timeline)/sizeof(*timeline);++i)
        if (!strcmp(id,timeline[i].id) && !strcmp(event,timeline[i].eventId)) return &timeline[i];
    static const xide_form_event_argument propertySelection[]={{"c_int","index"},{"xui.CString","id"},{0}};
    static const xide_form_event_argument propertyAction[]={
        {"c_int","index"},{"xui.CString","id"},{"xui.Rect","bounds"},{0}};
    static const xide_form_control propertyEvents[]={
        {"xui.propertyGrid","PropertyGrid","propertyGridNative",NULL,NULL,"selectionChanged","setSelect",propertySelection,0},
        {"xui.propertyGrid","PropertyGrid","propertyGridNative",NULL,NULL,"valueValidating","setValidate",propertyValue,0},
        {"xui.propertyGrid","PropertyGrid","propertyGridNative",NULL,NULL,"actionRequested","setGlobalAction",propertyAction,0}
    };
    for (size_t i=0;i<sizeof(propertyEvents)/sizeof(*propertyEvents);++i)
        if (!strcmp(id,propertyEvents[i].id) && !strcmp(event,propertyEvents[i].eventId)) return &propertyEvents[i];
    static const xide_form_event_argument terminalTitle[]={{"xui.CString","title"},{0}};
    static const xide_form_event_argument terminalUrl[]={{"xui.CString","url"},{0}};
    static const xide_form_control terminalEvents[]={
        {"xui.terminal","Terminal","terminalNative",NULL,NULL,"titleChanged","setTitleCallback",terminalTitle,0},
        {"xui.terminal","Terminal","terminalNative",NULL,NULL,"linkClicked","setLinkCallback",terminalUrl,0}
    };
    for (size_t i=0;i<sizeof(terminalEvents)/sizeof(*terminalEvents);++i)
        if (!strcmp(id,terminalEvents[i].id) && !strcmp(event,terminalEvents[i].eventId)) return &terminalEvents[i];
    const xide_form_control *control=xideFormControl(id);
    return control && control->eventId && !strcmp(event,control->eventId) ? control : NULL;
}

const char* xideFormEventSender(const xide_form_control* control)
{
    if (!strcmp(control->id,"xui.msgTip")) return "CallbackMsgTip";
    if (!strcmp(control->id,"xui.fileDialog")) return "CallbackFileDialog";
    if (!strcmp(control->id,"xui.msgBox")) return "CallbackMsgBox";
    if (!strcmp(control->id,"xui.toast")) return "CallbackToast";
    if (!strcmp(control->id,"xui.codeEdit")) return "CodeEdit";
    return "Widget";
}

const char* xideFormEventDefaultReturn(const xide_form_control* control)
{
    if (!control || !control->eventSetter) return NULL;
    if (!strcmp(control->eventSetter,"setValidate")) return " return c_int(1)\n";
    if (!strcmp(control->eventSetter,"setEditor") || !strcmp(control->eventSetter,"setGlobalAction"))
        return " return c_int(0)\n";
    return NULL;
}

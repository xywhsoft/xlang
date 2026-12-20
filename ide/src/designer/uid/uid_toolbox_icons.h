#ifndef UID_TOOLBOX_ICONS_H
#define UID_TOOLBOX_ICONS_H

/* 16 DIP miniatures. Use registration keys, never localized captions or
 * registry positions. An empty key denotes the pointer tool. */
#define FRAME(d) "<path fill='#f6faff' stroke='#476589' d='" d "'/>"
#define LINE(d)  "<path stroke='#476589' d='" d "'/>"
#define BLUE(d)  "<path fill='#3589df' d='" d "'/>"
#define SKY(d)   "<path fill='#a4d7ff' d='" d "'/>"
#define GOLD(d)  "<path fill='#f4ac32' d='" d "'/>"
#define TEAL(d)  "<path fill='#19a586' d='" d "'/>"
#define RED(d)   "<path fill='#e35d50' d='" d "'/>"
#define INK(d)   "<path fill='#354f73' d='" d "'/>"
#define MARK(d)  "<path stroke='#2274c9' stroke-width='1.6' d='" d "'/>"
#define TICK     "<path stroke='#148761' stroke-width='1.9' d='M4 8L7 11L12 5'/>"
#define BOX      FRAME("M1.5 2.5H14.5V13.5H1.5Z")
#define SHEET    FRAME("M3.5 1.5H9.5L13.5 5.5V14.5H3.5Z") LINE("M9.5 1.5V5.5H13.5")

static const struct { const char *type, *svg; } uid_tool_icons[] = {
    {"", "<path fill='#344d70' stroke='#ffffff' d='M3 1L14 9L9 9.5L11.5 14L8.5 15.5L6 11L3 14Z'/>"},
    {"xui.panel", BOX BLUE("M2 3H14V6H2Z") SKY("M3 7H7V12H3Z") LINE("M9 8.5H12M9 10.5H11")},
    {"xui.label", MARK("M1.5 13L5.5 3L9.5 13M3 10H8")
        LINE("M11 8Q14.5 6.5 14.5 9V13M14.5 10Q10 9.5 10.5 12Q11 14 14.5 12")},
    {"xui.input", FRAME("M.5 3.5H15.5V12.5H.5Z") SKY("M3 6H8V10H3Z")
        MARK("M10.5 5.5V10.5M9.5 5.5H11.5M9.5 10.5H11.5")},
    {"xui.button", FRAME("M2.5 3.5H13.5Q15 3.5 15 5V11Q15 12.5 13.5 12.5H2.5Q1 12.5 1 11V5Q1 3.5 2.5 3.5Z")
        SKY("M2 5H14V11H2Z") INK("M5 7H11V9H5Z") BLUE("M2 11H14V12H2Z")},
    {"xui.checkbox", FRAME("M2.5 2.5H13.5V13.5H2.5Z") TICK},
    {"xui.splitLayout", BOX SKY("M2 3H6V13H2Z") INK("M7 2H9V14H7Z") GOLD("M7 6H9V10H7Z")},
    {"xui.listView", BOX BLUE("M3 4H5V6H3ZM3 7H5V9H3ZM3 10H5V12H3Z")
        LINE("M6.5 4.5H12M6.5 7.5H11M6.5 10.5H12")},
    {"xui.tableGrid", BOX SKY("M2 3H6V8H2Z") GOLD("M10 8H14V13H10Z") LINE("M6 3V13M10 3V13M2 8H14")},
    {"xui.dockPanel", BOX BLUE("M2 3H6V13H2Z") SKY("M7 3H14V5H7Z") GOLD("M7 10H14V13H7Z")
        LINE("M6.5 3V13M7 9.5H14")},
    {"xui.hyperlink", MARK("M7 5L9.5 2.5Q11.5 .5 13.5 2.5Q15.5 4.5 13.5 6.5L11 9M9 11L6.5 13.5Q4.5 15.5 2.5 13.5Q.5 11.5 2.5 9.5L5 7M5.5 10.5L10.5 5.5")},
    {"xui.tableView", BOX BLUE("M2 3H14V6H2Z") SKY("M2 9H14V12H2Z") LINE("M6.5 6V13M2 9H14")},
    {"xui.treeView", LINE("M3.5 5V12.5H8M3.5 8H8") BLUE("M1 1H6V5H1Z")
        GOLD("M7 6H14V10H7ZM7 11H14V15H7Z")},
    {"xui.tabs", FRAME("M1.5 2.5H7.5V5.5H14.5V13.5H1.5Z") BLUE("M2 3H7V6H2Z")
        SKY("M9 3H14V5H9Z") LINE("M4 8.5H12M4 10.5H9")},
    {"xui.accordion", BOX BLUE("M2 3H14V6H2Z") SKY("M2 10H14V13H2Z")
        INK("M3 4H6L4.5 5.5ZM3 10L5 11.5L3 13Z") LINE("M5 8H11")},
    {"xui.window", BOX BLUE("M2 3H14V6H2Z") RED("M11 3H14V6H11Z") LINE("M4 8.5H9")},
    {"xui.widget", FRAME("M2 5L8 1.5L14 5V11L8 14.5L2 11Z") SKY("M8 8L14 5V11L8 14Z")
        LINE("M2 5L8 8L14 5M8 8V14")},
    {"xui.scrollFrame", BOX SKY("M3 4H10V10H3Z") LINE("M11.5 3V13M2 10.5H11")
        BLUE("M12 5H14V9H12ZM4 11H9V13H4Z")},
    {"xui.scrollView", BOX LINE("M11.5 3V13M3.5 5.5H9M3.5 7.5H9M3.5 9.5H7")
        BLUE("M12 5H14V10H12Z")},
    {"xui.separator", LINE("M1 5.5H15M1 10.5H15") BLUE("M1 7H15V9H1Z")},
    {"xui.scrollBar", FRAME("M.5 5.5H15.5V10.5H.5Z") INK("M4 6L2 8L4 10ZM12 6L14 8L12 10Z")
        BLUE("M5 6H9V10H5Z")},
    {"xui.slider", LINE("M1 8H15M2 11V12M6 11V12M10 11V12M14 11V12")
        BLUE("M1 7H10V9H1ZM8 4H12V10L10 12L8 10Z")},
    {"xui.rangeSlider", LINE("M1 8H15") BLUE("M4 7H12V9H4Z")
        FRAME("M2.5 4.5H5.5V11.5H2.5ZM10.5 4.5H13.5V11.5H10.5Z")},
    {"xui.circularProgress", MARK("M8 2A6 6 0 1 1 2 8") TEAL("M7 5H9V9H7Z")},
    {"xui.loading", BLUE("M6 1H10V5H6Z") SKY("M11 6H15V10H11ZM6 11H10V15H6Z") TEAL("M1 6H5V10H1Z")},
    {"xui.hotKeyInput", BOX INK("M3 5H6V8H3ZM7 5H9V8H7ZM10 5H13V8H10ZM5 9H11V11H5Z")},
    {"xui.curveEditor", BOX MARK("M2 12C6 12 7 4 14 4") GOLD("M6 7H9V10H6Z")},
    {"xui.treeGrid", BOX LINE("M2 6H14M8 3V13M4 7V10H6") BLUE("M9 7H13V9H9Z")},
    {"xui.transfer", FRAME("M1 2H5V14H1ZM11 2H15V14H11Z") MARK("M4 6H10L8 4M12 10H6L8 12")},
    {"xui.multiSelect", BOX SKY("M3 5H7V11H3Z") TEAL("M8 5H11V11H8Z") INK("M11 7H14L12.5 9Z")},
    {"xui.treeSelect", BOX LINE("M4 4V10H7M4 6H7") BLUE("M7 5H10V7H7ZM7 9H10V11H7Z") INK("M11 6H14L12.5 8Z")},
    {"xui.diffView", BOX LINE("M8 3V13") RED("M2 5H7V8H2Z") TEAL("M9 8H14V11H9Z")},
    {"xui.progress", FRAME("M.5 4.5H15.5V11.5H.5Z") TEAL("M2 6H4V10H2ZM5 6H7V10H5ZM8 6H10V10H8Z")},
    {"xui.stepBar", LINE("M2 8H14") TEAL("M0 6H4V10H0Z") BLUE("M6 6H10V10H6Z") FRAME("M12 6H15.5V10H12Z")},
    {"xui.qrCode", FRAME("M.5 .5H15.5V15.5H.5Z") INK("M2 2H7V7H2ZM9 2H14V7H9ZM2 9H7V14H2ZM9 9H11V12H9ZM12 12H14V14H12ZM12 9H14V10H12Z")
        SKY("M3 3H6V6H3ZM10 3H13V6H10ZM3 10H6V13H3Z")},
    {"xui.image", BOX SKY("M2 3H14V13H2Z") GOLD("M10 4H13V7H10Z")
        TEAL("M2 13V10L6 6L10 11L12 9L14 11V13Z")},
    {"xui.canvas", BOX SKY("M2 3H14V6H2Z") GOLD("M5 10L12 3L14 5L7 12L4 13Z")
        LINE("M5 10L12 3L14 5L7 12L4 13Z")},
    {"xui.chart", BLUE("M3 8H6V13H3Z") TEAL("M7 3H10V13H7Z") GOLD("M11 6H14V13H11Z")
        LINE("M1.5 2V13.5H15")},
    {"xui.toolbar", FRAME("M.5 4.5H15.5V11.5H.5Z") BLUE("M2 6H5V10H2Z")
        TEAL("M6 6H9V10H6Z") INK("M10.5 7H14L12.25 9Z")},
    {"xui.statusBar", BOX SKY("M2 10H14V13H2Z") LINE("M2 9.5H14M9.5 10V13M12 12.5L14 10.5")
        TEAL("M3 11H7V12H3Z")},
    {"xui.menuBar", BOX SKY("M2 3H14V7H2Z") BLUE("M2 3H7V7H2Z") INK("M8 4H10V6H8ZM11 4H13V6H11Z")},
    {"xui.menu", FRAME("M2.5 2.5H13.5V13.5H2.5Z") SKY("M3 6H13V10H3Z") LINE("M5 4.5H10M5 8H9M5 11.5H11")
        INK("M11 6.5L13 8L11 9.5Z")},
    {"xui.popup", FRAME("M1.5 2.5H11.5V11.5H1.5Z") SKY("M2 3H11V6H2Z")
        FRAME("M5.5 6.5H14.5V14.5H5.5Z") BLUE("M6 7H14V9H6Z")},
    {"xui.msgTip", FRAME("M1.5 2.5H14.5V10.5H8L4 14V10.5H1.5Z") GOLD("M2 3H14V10H2Z")
        INK("M7 4H9V7H7ZM7 8H9V9H7Z")},
    {"xui.toast", BOX TEAL("M3 8H13V12H3Z") FRAME("M5 10H11")},
    {"xui.msgBox", BOX BLUE("M2 3H14V5H2Z") GOLD("M3 11L6 6L9 11Z") INK("M10 10H13V12H10Z")},
    {"xui.fileDialog", FRAME("M1.5 3.5H6L8 5.5H14V13H1.5Z") GOLD("M1 13L3 7H15L13 13Z")
        LINE("M1 13L3 7H15L13 13Z")},
    {"xui.datePicker", BOX RED("M2 3H14V6H2Z") LINE("M5 1V4M11 1V4M4 8.5H7M4 10.5H7")
        BLUE("M9 8H12V11H9Z")},
    {"xui.radio", "<circle cx='8' cy='8' r='6' stroke='#476589' fill='#f6faff'/>"
        "<circle cx='8' cy='8' r='3' fill='#3589df'/>"},
    {"xui.toggle", "<rect x='1' y='4' width='14' height='8' rx='4' fill='#19a586'/>"
        "<circle cx='11' cy='8' r='3' fill='#fff'/>"},
    {"xui.checkCard", BOX SKY("M2 3H5V13H2Z") MARK("M7 8L9 10L13 6")},
    {"xui.radioGroup", "<circle cx='4' cy='5' r='2.5' fill='#3589df'/>"
        "<circle cx='4' cy='12' r='2.2' stroke='#476589' fill='#f6faff'/>" LINE("M9 5H15M9 12H13")},
    {"xui.comboBox", FRAME("M.5 3.5H15.5V12.5H.5Z") SKY("M9 4H15V12H9Z")
        INK("M10 7H14L12 10Z") LINE("M2.5 8H7")},
    {"xui.propertyGrid", BOX SKY("M2 3H14V6H2ZM2 6H7V13H2Z") LINE("M7.5 6V13M2 6.5H14M2 9.5H14")
        TEAL("M9 7H13V9H9Z")},
    {"xui.terminal", BOX INK("M2 3H14V13H2Z") "<path stroke='#a4efb3' stroke-width='1.4' d='M4 5L7 8L4 11M8 11H12'/>"},
    {"xui.codeEdit", MARK("M5 5L1.5 8L5 11M11 5L14.5 8L11 11") TEAL("M9 2H11L7 14H5Z")},
    {"xui.virtualJoystick", FRAME("M2 10L8 8L14 10V13L8 15L2 13Z") INK("M7 5H9V11H7Z")
        "<circle cx='8' cy='4' r='3' fill='#e35d50'/>"},
    {"xui.inventoryGrid", BOX GOLD("M3 4H7V7H3ZM9 9H13V12H9Z") SKY("M9 4H13V7H9Z") LINE("M8 3V13M2 8H14")},
    {"xui.flowGraph", LINE("M4 8H8V4H12M8 8V12H12") BLUE("M1 6H6V10H1Z")
        TEAL("M10 2H15V6H10Z") GOLD("M10 10H15V14H10Z")},
    {"xui.workflow", LINE("M3 4L8 8L13 12") GOLD("M8 4L12 8L8 12L4 8Z")
        BLUE("M1 1H6V5H1Z") TEAL("M10 11H15V15H10Z")},
    {"xui.documentView", SHEET LINE("M5.5 8H11M5.5 10H11M5.5 12H9")},
    {"xui.documentEditor", SHEET LINE("M5.5 7H9M5.5 9H8") GOLD("M7 15L8 12L13 7L15 9L10 14Z")
        LINE("M7 15L8 12L13 7L15 9L10 14Z")},
    {"xui.timeLineView", LINE("M3.5 1V15M7 3H13M7 8H11M7 13H15")
        BLUE("M2 1.5H5V4.5H2ZM2 11.5H5V14.5H2Z") GOLD("M2 6.5H5V9.5H2Z")},
    {"xui.messageList", BLUE("M1 2H11V7H5L2 9V7H1Z") TEAL("M5 9H15V14H14V16L11 14H5Z")},
    {"xui.cascader", FRAME("M1 2H9V11H1Z") SKY("M2 4H9V7H2Z") FRAME("M7 5H15V14H7Z")
        BLUE("M8 8H14V11H8Z")},
    {"xui.colorPicker", RED("M2 2H8V8H2Z") GOLD("M8 2H14V8H8Z") BLUE("M2 8H8V14H2Z")
        TEAL("M8 8H14V14H8Z") LINE("M1.5 1.5H14.5V14.5H1.5Z")},
    {"xui.page", MARK("M4 5L1 8L4 11M12 5L15 8L12 11")
        FRAME("M6 3.5H10V12.5H6Z") BLUE("M7 5H9V11H7Z")},
    {"xui.carousel", SKY("M0 4H3V11H0ZM13 4H16V11H13Z") FRAME("M4.5 2.5H11.5V12H4.5Z")
        TEAL("M5 11L8 6L11 11Z") BLUE("M7 13H9V15H7Z")},
    {"xui.breadcrumb", BLUE("M0 5H4L6 8L4 11H0Z") SKY("M6 5H10L12 8L10 11H6L8 8Z")
        LINE("M13 5L15 8L13 11")},
    {"xui.tagInput", FRAME("M.5 3.5H15.5V12.5H.5Z") BLUE("M2 6H8L10 8L8 10H2Z")
        LINE("M12 6V10")},
    {"xui.numericInput", FRAME("M.5 3.5H15.5V12.5H.5Z") SKY("M10 4H15V12H10Z")
        INK("M10.5 7L12.5 5L14.5 7ZM10.5 9H14.5L12.5 11Z") LINE("M4 7L6 5.5V10.5M4.5 10.5H7.5")},
    {"xui.textEdit", BOX LINE("M3.5 5.5H9M3.5 7.5H11M3.5 9.5H7") BLUE("M12 4H14V12H12Z")},
    {NULL, FRAME("M2.5 2.5H13.5V13.5H2.5Z") MARK("M5 8H11M8 5V11")}
};
#undef FRAME
#undef LINE
#undef BLUE
#undef SKY
#undef GOLD
#undef TEAL
#undef RED
#undef INK
#undef MARK
#undef TICK
#undef BOX
#undef SHEET
#endif

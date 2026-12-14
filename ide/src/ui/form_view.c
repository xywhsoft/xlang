#include "designer/uid/uid_selection.h"
#include "ui/form_view.h"
#include "ui/form_preview.h"
#include "ui/dialog.h"
#include "ui/editor_view.h"
#include "ui/form_list_view.h"
#include "ui/form_table_view.h"
#include "ui/form_table_editors_view.h"
#include "designer/uid/uid_table_fields.h"
#include "ui/form_tree_view.h"
#include "ui/form_combo_view.h"
#include "ui/form_message_view.h"
#include "ui/form_timeline_view.h"
#include "ui/form_property_grid_view.h"
#include "ui/form_terminal_view.h"
#include "ui/form_markdown_view.h"
#include "ui/form_text_view.h"
#include "ui/form_batch_view.h"
#include "ui/form_code_edit_view.h"
#include "ui/form_game_view.h"
#include "ui/form_graph_view.h"
#include "ui/form_layout_view.h"
#include "ui/form_scroll_viewport.h"
#include "ui/form_common_view.h"
#include "designer/uid/uid_timeline.h"
#include "designer/uid/uid_message.h"
#include "ui/form_sections_view.h"
#include "ui/form_breadcrumb_view.h"
#include "ui/form_color_palette_view.h"
#include "ui/form_date_picker_view.h"
#include "ui/form_window_view.h"
#include "ui/form_dock_view.h"
#include "ui/form_split_view.h"
#include "ui/form_canvas_view.h"
#include "ui/form_chart_view.h"
#include "ui/form_bar_view.h"
#include "ui/form_menu_view.h"
#include "ui/form_popup_view.h"
#include "ui/form_toast_view.h"
#include "ui/form_msgbox_view.h"
#include "ui/form_file_dialog_view.h"
#include "ui/form_input_view.h"
#include "ui/form_input_decoration_view.h"
#include "designer/uid/uid_input_fields.h"
#include "designer/uid/uid_file_dialog.h"
#include "designer/uid/uid_bar.h"
#include "designer/uid/uid_menu.h"
#include "ui/workbench_windows.h"
#include "designer/form_events.h"
#include "designer/form_assets.h"
#include "designer/form_legacy.h"
#include "designer/form_outputs.h"
#include "designer/form_save_journal.h"
#include "designer/form_types.h"
#include "designer/uid/uidesign_xui.h"
#include "lang/languages.h"
#include "platform/path.h"
#include "services/tasks.h"
#include "services/ui_font.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Preview zoom is at most 2x and the model accepts legacy sizes up to 96. */
#define FORM_PREVIEW_MAX_FONT_SIZE 192

struct xide_form_view {
    uid_context* registry;
    uid_document* model;
    uid_editor* editor;
    xide_form_list_view *list, *steps;
    xide_form_table_editor* table;
    xide_form_table_view* dock;
    xide_form_split_view* split;
    xide_form_table_style_view* tableStyle;
    xide_form_table_selection_view* tableSelection;
    xide_form_table_editors_view* tableEditors;
    xide_form_tree_view *tree,*cascader;
    xide_form_combo_view *combo;
    xide_form_message_view *message[3];
    xide_form_timeline_view *timeline[UID_TIMELINE_PART_COUNT];
    xide_form_property_grid_view *propertyGrid;
    xide_form_terminal_view *terminal[XIDE_TERMINAL_FORMS];
    xide_form_markdown_view *markdown;
    xide_form_text_view *text;
    xide_form_batch_view *batch;
    xide_form_code_edit_view *codeEdit;
    xide_form_game_view *game;
    xide_form_graph_view *graph;
    xide_form_layout_view *layout;
    xide_form_scroll_viewport *scrollViewport;
    xide_form_slot_view *slot;
    xide_form_common_view *common;
    xide_form_list_view *radioOptions;
    xide_form_sections_view *tabs, *accordion, *carousel;
    xide_form_breadcrumb_view *breadcrumb;
    xide_form_color_palette_view *colorPalette;
    xide_form_date_picker_view *datePicker;
    xide_form_window_view* artwork[XIDE_FORM_ARTWORK_COUNT];
    xide_form_canvas_view* drawing;
    xide_form_chart_view* chart[XIDE_CHART_FORMS];
    xide_form_bar_view* bars[2];
    xide_form_menu_view* menus[2];
    xide_form_popup_view* popup;
    xide_form_toast_view* toast;
    xide_form_msgbox_view* msgbox;
    xide_form_file_dialog_view* fileDialogs[UID_FILE_PARTS];
    xide_form_input_view* inputs[XIDE_INPUT_FORMS];
    xide_form_input_decoration_view* inputDecorations;
    xide_form_dock_view* dockSettings[XIDE_DOCK_FORM_COUNT];
    xui_widget previewSizeDialog, previewDimensions[2];
    xui_widget parent;
    xui_widget source;
    xui_font previewFonts[FORM_PREVIEW_MAX_FONT_SIZE + 1];
    int mode;
    int canvasActive;
    float canvasX, canvasY;
    xide_app* app;
    xide_document* document;
    char* checkpointText;
    uint64_t modelRevision;
    uint64_t textRevision;
    uint64_t rejectedRevision;
    xide_document* business;
    uint64_t businessRevision;
    char handler[UID_ID_CAPACITY];
    const xide_form_control* pendingEvent;
    int bodyOffset;
    int appendHandler;
    int navigate;
};

int xideFormViewPath(const char* path)
{
    char stem[XIDE_FORM_STEM_CAPACITY];
    return xideFormStem(path, stem);
}

int xideFormImportAction(xide_app* app, int action)
{
    (void)action;
    char* source = xideMessageChoosePath(app, XUI_FILE_DIALOG_MODE_OPEN_FILE, "选择 XGE 界面或 Shell 项目",
        "UIDesign 界面或项目|*.uidproj;*.uidesign;*.json|所有文件|*.*", NULL, NULL, UINT64_C(8720), 0);
    if (!source) return 1;
    char* destination = xideMessageChoosePath(app, XUI_FILE_DIALOG_MODE_SAVE_FILE, "保存为新的窗体设计",
        "xlang 窗体设计|*.xform.json", source, "xform.json", UINT64_C(8721), 0);
    if (destination) {
        xide_model_error error = {0};
        if (!xideLegacyFormImport(&app->documents, source, destination, &error) ||
            !xideEditorOpen(app, destination, &error)) {
            xideMessageShow(app, "导入 XGE 旧界面", error.message, XUI_MSGBOX_ICON_ERROR);
        } else {
            xideMessageShow(app, "导入 XGE 旧界面",
                "已创建可编辑的窗体。Shell 项目的 C 业务源码随导入结果保存为 .legacy.c。",XUI_MSGBOX_ICON_INFO);
        }
    }
    free(source);
    free(destination);
    return 1;
}

static int arrange(xui_widget parent, xui_rect_t bounds, void* user)
{
    struct xide_form_view* view = user;
    xui_widget contents = view->mode ? view->source : view->editor ? uidEditorRoot(view->editor) : NULL;
    return contents ? xuiLayoutArrangeChild(parent, contents, bounds) : XUI_OK;
}

static void invalidate(void* user)
{
    (void)user;
    xgeRenderRequest();
}

static xui_font resolvePreviewFont(float size, void* user)
{
    struct xide_form_view* view = user;
    xide_app* app = view->app;
    if (!app->uiFont || !app->proxy.fontCreateSized || !app->proxy.fontDestroy || !isfinite(size)) return NULL;
    long pixels = lroundf(size);
    if (pixels < 1 || pixels > FORM_PREVIEW_MAX_FONT_SIZE) return NULL;
    xui_font* font = &view->previewFonts[pixels];
    if (!*font && app->proxy.fontCreateSized(&app->proxy, font, app->uiFont, (float)pixels) != XUI_OK) return NULL;
    return *font;
}

static int editProperty(uid_document* model, const uid_id* nodes, int count,
                        const uid_property_desc* property, xui_rect_t anchor, uid_value* out, void* user)
{
    (void)anchor;
    (void)out;
    struct xide_form_view* view = user;
    xui_widget focus = uidEditorPropertyGrid(view->editor);
    if (uidLayoutIsSlot(property->id))
        return count==1 ? xideFormSlotViewOpen(&view->slot,view->app,model,nodes[0],property,focus) : UID_UNSUPPORTED;
    if (count>1 && (property->initial.kind==UID_BOOL || property->initial.kind==UID_COLOR || property->initial.kind==UID_NUMBER))
        return xideFormBatchViewOpen(&view->batch,view->app,view->registry,model,view->editor,nodes,count,property,focus);
    if (!(property->flags & UID_CUSTOM_EDITOR) || (count>1 && !strcmp(property->id,"common.tooltipText")))
        return xideFormTextViewOpen(&view->text,view->app,model,nodes,count,property,focus);
    if (count != 1) return UID_UNSUPPORTED;
    int axis=uidLayoutAxis(property->id);
    if (axis>=0) return xideFormLayoutViewOpen(&view->layout,view->app,model,nodes[0],axis,focus,
        uidEditorLayoutTrackHint(view->editor));
    if (uidCommonRowsKind(property->id)>=0 || !strcmp(property->id,"font.path") || !strcmp(property->id,"common.tooltipText"))
        return xideFormCommonViewOpen(&view->common,view->app,model,nodes[0],property->id,view->document->path,focus,
            uidCommonRowsKind(property->id)==UID_COMMON_CACHE ? uidEditorNodeCacheWidget(view->editor,nodes[0]) : NULL);
    if (!strcmp(property->id, "items"))
        return xideFormListViewOpen(&view->list, view->app, model, nodes[0], focus, uidEditorListRowHint(view->editor));
    if (!strcmp(property->id,"data.steps"))
        return xideFormStepsViewOpen(&view->steps,view->app,model,nodes[0],focus,uidEditorStepHint(view->editor));
    if (!strcmp(property->id,"data.commands"))
        return xideFormCanvasViewOpen(&view->drawing,view->app,model,nodes[0],view->document->path,focus,
            uidEditorCanvasHint(view->editor));
    if (!strcmp(property->id,"data.seriesList") || !strcmp(property->id,"data.series")) {
        int mode=!strcmp(property->id,"data.series") ? XIDE_CHART_POINTS : XIDE_CHART_SERIES;
        return xideFormChartViewOpen(&view->chart[mode],view->app,model,nodes[0],mode,focus,uidEditorChartHint(view->editor));
    }
    if (!strncmp(property->id,"viewport.",9)) {
        int brush=!strncmp(property->id,"viewport.brush",14) || !strcmp(property->id,"viewport.useBrushRange");
        int mode=brush ? XIDE_CHART_BRUSH : XIDE_CHART_VIEWPORT;
        return xideFormChartViewOpen(&view->chart[mode],view->app,model,nodes[0],mode,focus,NULL);
    }
    if (!strcmp(property->id,"nodes"))
        return xideFormTreeViewOpen(&view->tree,view->app,model,nodes[0],focus,uidEditorTreeNodeHint(view->editor));
    if (!strcmp(property->id,"pages"))
        return xideFormSectionsViewOpen(&view->tabs,view->app,model,nodes[0],UID_SECTION_TABS,view->document->path,focus,
            uidEditorSectionHint(view->editor,UID_SECTION_TABS));
    if (!strcmp(property->id,"sections"))
        return xideFormSectionsViewOpen(&view->accordion,view->app,model,nodes[0],UID_SECTION_ACCORDION,view->document->path,focus,
            uidEditorSectionHint(view->editor,UID_SECTION_ACCORDION));
    uid_node_info node;
    if (uidNodeGet(model,nodes[0],&node)==UID_OK) {
        if (xideFormScrollViewportProperty(node.type,property->id))
            return xideFormScrollViewportOpen(&view->scrollViewport,view->app,model,nodes[0],view->editor,focus);
        if (!strcmp(node.type,"xui.treeView") && !strcmp(property->id,"data.selected"))
            return xideFormTreeViewOpen(&view->tree,view->app,model,nodes[0],focus,-1);
        if (!strcmp(node.type,"xui.carousel") &&
            (!strcmp(property->id,"data.carouselPages") || !strcmp(property->id,"data.pageCount")))
            return xideFormSectionsViewOpen(&view->carousel,view->app,model,nodes[0],UID_SECTION_CAROUSEL,
                view->document->path,focus,uidEditorSectionHint(view->editor,UID_SECTION_CAROUSEL));
        if (!strcmp(node.type,"xui.radioGroup") && !strcmp(property->id,"data.options"))
            return xideFormRadioOptionsOpen(&view->radioOptions,view->app,model,nodes[0],focus);
        if (!strcmp(node.type,"xui.propertyGrid") && !strcmp(property->id,"data.properties"))
            return xideFormPropertyGridViewOpen(&view->propertyGrid,view->app,model,nodes[0],view->document->path,focus,
                uidEditorPropertyGridHint(view->editor));
        int markdown=uidMarkdownKind(node.type);
        if (markdown && !strcmp(property->id,"data.markdown"))
            return xideFormMarkdownViewOpen(&view->markdown,view->app,model,nodes[0],markdown,focus);
        if (!strcmp(node.type,"xui.codeEdit")) {
            int part=uidCodePart(property->id);
            if (part>=0) return xideFormCodeEditViewOpen(&view->codeEdit,view->app,model,nodes[0],part,focus);
        }
        int game=-1;
        if (!strcmp(node.type,"xui.virtualJoystick") &&
            (!strcmp(property->id,"data.channels") || !strcmp(property->id,"value.x") || !strcmp(property->id,"value.y")))
            game=XIDE_GAME_JOYSTICK;
        if (!strcmp(node.type,"xui.inventoryGrid")) {
            if (!strcmp(property->id,"data.slots")) game=XIDE_GAME_SLOTS;
            if (!strcmp(property->id,"data.selectedSlots")) game=XIDE_GAME_SELECTION;
        }
        if (game>=0) return xideFormGameViewOpen(&view->game,view->app,model,nodes[0],game,view->document->path,focus,
                                                 uidEditorInventorySlotHint(view->editor));
        if (!strcmp(node.type,"xui.flowGraph") || uidGraphIsWorkflow(node.type)) {
            int part=uidGraphPartForKey(property->id);
            if (uidGraphHasPart(uidGraphIsWorkflow(node.type),part)) {
                const char *ownerId;
                const char *itemId=uidEditorGraphItemHint(view->editor,&ownerId);
                return xideFormGraphViewOpen(&view->graph,view->app,model,nodes[0],part,focus,itemId,ownerId);
            }
        }
        if (!strcmp(node.type,"xui.terminal")) {
            int part=0;
            while (part<UID_TERMINAL_PARTS && strcmp(property->id,uidTerminalKeys[part])) ++part;
            if (part<UID_TERMINAL_PARTS || !strcmp(property->id,"data.text"))
                return xideFormTerminalViewOpen(&view->terminal[part],view->app,model,nodes[0],part,focus);
        }
        if (!strcmp(node.type,"xui.timeLineView")) {
            for (int part=0;part<UID_TIMELINE_PART_COUNT;++part)
                if (!strcmp(property->id,uidTimelineKeys[part]))
                    return xideFormTimelineViewOpen(&view->timeline[part],view->app,model,nodes[0],part,focus,
                                                     uidEditorTimelineHint(view->editor));
        }
        if (!strcmp(node.type,"xui.messageList")) {
            for (int part=UID_MESSAGE_ROWS;part<=UID_MESSAGE_FILE;++part)
                if (!strcmp(property->id,uidMessageKeys[part]))
                    return xideFormMessageViewOpen(&view->message[part],view->app,model,nodes[0],part,view->document->path,focus,
                                                   uidEditorMessageHint(view->editor));
        }
        if (!strcmp(node.type,"xui.comboBox")) {
            if (!strcmp(property->id,"data.menuTitles"))
                return xideFormInputViewOpen(&view->inputs[XIDE_INPUT_MENU],view->app,model,nodes[0],UID_INPUT_COMBO,XIDE_INPUT_MENU,focus,-1);
            if (!strcmp(property->id,"data.items") || !strcmp(property->id,"data.selected") ||
                !strcmp(property->id,"data.selectedValue"))
                return xideFormComboViewOpen(&view->combo,view->app,model,nodes[0],focus);
        }
        if (!strcmp(node.type,"xui.cascader") && (!strcmp(property->id,"data.items") || !strcmp(property->id,"data.selectedPath")))
            return xideFormCascaderViewOpen(&view->cascader,view->app,model,nodes[0],focus);
        if (!strcmp(node.type,"xui.datePicker"))
            return xideFormDatePickerViewOpen(&view->datePicker,view->app,model,nodes[0],focus);
        if (!strcmp(node.type,"xui.colorPicker") && !strcmp(property->id,"data.palette"))
            return xideFormColorPaletteViewOpen(&view->colorPalette,view->app,model,nodes[0],focus);
        if (!strcmp(node.type,"xui.breadcrumb") && !strcmp(property->id,"data.items"))
            return xideFormBreadcrumbViewOpen(&view->breadcrumb,view->app,model,nodes[0],focus,
                uidEditorNodeWidget(view->editor,nodes[0]),uidEditorBreadcrumbItemHint(view->editor));
        int bar=uidBarKind(node.type);
        if (bar && !strcmp(property->id,"data.items"))
            return xideFormBarViewOpen(&view->bars[bar-1],view->app,model,nodes[0],bar,view->document->path,focus,
                                      uidEditorBarItemHint(view->editor));
        int menu=uidMenuKind(node.type);
        for (int part=0;menu && part<UID_MENU_PARTS;++part)
            if (!strcmp(property->id,uidMenuKeys[part]))
                return xideFormMenuViewOpen(&view->menus[menu-1],view->app,model,nodes[0],menu,part,
                                           view->document->path,focus,uidEditorMenuItemHint(view->editor));
        if (!strcmp(node.type,"xui.popup") && !strcmp(property->id,"data.content"))
            return xideFormPopupViewOpen(&view->popup,view->app,model,nodes[0],focus,uidEditorPopupLabelHint(view->editor));
        if (!strcmp(node.type,"xui.toast") && !strcmp(property->id,"data.toasts"))
            return xideFormToastViewOpen(&view->toast,view->app,model,nodes[0],focus,uidEditorToastHint(view->editor));
        int inputKind=uidInputKind(node.type);
        if (inputKind==UID_INPUT_SINGLE && !strcmp(property->id,"data.decorations"))
            return xideFormInputDecorationViewOpen(&view->inputDecorations,view->app,model,nodes[0],view->document->path,focus);
        if (inputKind) {
            int part=!strcmp(property->id,"data.menuTitles") ? XIDE_INPUT_MENU :
                inputKind==UID_INPUT_SINGLE && !strcmp(property->id,"value.selectionStart") ? XIDE_INPUT_SELECTION :
                inputKind==UID_INPUT_TAGS && !strcmp(property->id,"data.tags") ? XIDE_INPUT_TAGS :
                inputKind==UID_INPUT_NUMBER && !strcmp(property->id,"value.value") ? XIDE_INPUT_RANGE :
                inputKind==UID_INPUT_MULTILINE && !strcmp(property->id,"data.text") ? XIDE_INPUT_TEXT :
                inputKind==UID_INPUT_MULTILINE && !strcmp(property->id,"find.pattern") ? XIDE_INPUT_FIND : -1;
            if (part>=0)
                return xideFormInputViewOpen(&view->inputs[part],view->app,model,nodes[0],inputKind,part,focus,
                    uidEditorTagHint(view->editor));
        }
        if (!strcmp(node.type,"xui.fileDialog")) {
            for (int part=0;part<UID_FILE_PARTS;++part)
                if (!strcmp(property->id,uidFileDialogKeys[part]))
                    return xideFormFileDialogViewOpen(&view->fileDialogs[part],view->app,model,nodes[0],part,
                        uidEditorFileDialogHint(view->editor),view->document->path,focus);
        }
        if (!strcmp(node.type,"xui.msgBox")) {
            int requested=!strcmp(property->id,"data.buttonTitles") ? 0 :
                !strcmp(property->id,"data.customButtons") ? 1 : -1;
            if (requested>=0 || !strcmp(property->id,"text.message"))
                return xideFormMsgBoxViewOpen(&view->msgbox,view->app,model,nodes[0],requested,
                    uidEditorMsgBoxHint(view->editor),view->document->path,focus);
        }
        int kind=-1;
        int selection=uidSelectionKind(node.type);
        if (selection && selection!=UID_SELECTION_CARD && (!strcmp(property->id,"data.indicatorSource") ||
            !strncmp(property->id,"unchecked.",10) || !strncmp(property->id,"checked.",8))) {
            kind=selection==UID_SELECTION_CHECKBOX ? XIDE_FORM_CHECKBOX_INDICATOR :
                selection==UID_SELECTION_TOGGLE ? XIDE_FORM_TOGGLE_INDICATOR : XIDE_FORM_INDICATOR;
        } else if (!strcmp(node.type,"xui.window")) {
            if (!strcmp(property->id,"data.iconSource")) kind=XIDE_FORM_WINDOW_ICON;
            if (!strcmp(property->id,"behavior.resizeEdges")) kind=XIDE_FORM_WINDOW_EDGES;
        } else if (!strcmp(node.type,"xui.button")) {
            if (!strcmp(property->id,"data.iconSource")) kind=XIDE_FORM_BUTTON_ICON;
            if (!strcmp(property->id,"data.badgeSource")) kind=XIDE_FORM_BUTTON_BADGE;
            if (!strcmp(property->id,"data.statePatches")) kind=XIDE_FORM_BUTTON_PATCHES;
        } else if (!strcmp(node.type,"xui.panel")) {
            if (!strcmp(property->id,"data.iconSource") || !strncmp(property->id,"icon.",5)) kind=XIDE_FORM_PANEL_ICON;
        } else if (!strcmp(node.type,"xui.breadcrumb") &&
                   (!strcmp(property->id,"data.separatorIconSource") || !strcmp(property->id,"text.separator"))) {
            kind=XIDE_FORM_BREADCRUMB_ICON;
        } else if (!strcmp(node.type,"xui.qrCode")) {
            if (!strcmp(property->id,"data.iconSource")) kind=XIDE_FORM_QR_ICON;
            if (!strcmp(property->id,"data.value")) kind=XIDE_FORM_QR_VALUE;
        } else if (!strcmp(node.type,"xui.msgBox")) {
            if (!strcmp(property->id,"data.iconSource")) kind=XIDE_FORM_MSGBOX_ICON;
        } else if (!strcmp(node.type,"xui.msgTip")) {
            if (!strcmp(property->id,"data.iconSource")) kind=XIDE_FORM_MSGTIP_ICON;
        } else if (!strcmp(node.type,"xui.progress")) {
            if (!strcmp(property->id,"data.trackPatchSource")) kind=XIDE_FORM_PROGRESS_TRACK;
            if (!strcmp(property->id,"data.fillPatchSource")) kind=XIDE_FORM_PROGRESS_FILL;
        } else if (!strcmp(node.type,"xui.image") && !strcmp(property->id,"data.source")) {
            kind=XIDE_FORM_IMAGE;
        } else if (!strcmp(node.type,"xui.virtualJoystick")) {
            int asset=uidJoystickAsset(property->id);
            if (asset>=0) kind=XIDE_FORM_JOYSTICK_BASE+asset;
        }
        if (kind>=0) return xideFormWindowViewOpen(&view->artwork[kind],view->app,model,nodes[0],kind,view->document->path,focus);
    }
    if (!strcmp(property->id,"columns") || !strcmp(property->id,"rows") || !strcmp(property->id,"merges")) {
        int columnId;
        int row=uidEditorTableCellHint(view->editor,&columnId);
        if (row<0) columnId=uidEditorTableColumnHint(view->editor);
        return xideFormTableEditorOpen(&view->table,view->app,view->registry,model,nodes[0],property->id,
                                       view->document->path,focus,columnId,row);
    }
    if (!strcmp(property->id,"rowStyles") || !strcmp(property->id,"cellStyles")) {
        int columnId;
        int row=uidEditorTableCellHint(view->editor,&columnId);
        return xideFormTableStyleViewOpen(&view->tableStyle,view->app,model,nodes[0],focus,
                                          !strcmp(property->id,"cellStyles"),row,columnId);
    }
    if (!strcmp(property->id,"editorConfigs")) {
        int columnId;
        int row=uidEditorTableCellHint(view->editor,&columnId);
        return xideFormTableEditorsViewOpen(&view->tableEditors,view->app,model,nodes[0],focus,row,columnId);
    }
    if (uidTableSelectionProperty(property->id)) {
        uid_node_info node;
        if (uidNodeGet(model,nodes[0],&node)==UID_OK &&
            (!strcmp(node.type,"xui.tableView") || !strcmp(node.type,"xui.tableGrid")))
            return xideFormTableSelectionViewOpen(&view->tableSelection,view->app,view->registry,model,nodes[0],focus);
    }
    if (!strcmp(property->id, "windows"))
        return xideFormDockViewOpen(&view->dock, view->app, model, nodes[0], focus, uidEditorDockWindowHint(view->editor));
    static const char* const dockKeys[]={"data.regions","data.menuTitles","data.tooltips"};
    for (int i=0; i<XIDE_DOCK_FORM_COUNT; ++i)
        if (!strcmp(property->id,dockKeys[i]))
            return xideFormDockSettingsOpen(&view->dockSettings[i],view->app,model,nodes[0],i,focus);
    if (!strcmp(property->id, "panes"))
        return xideFormSplitViewOpen(&view->split, view->app, model, nodes[0], focus, uidEditorSplitPaneHint(view->editor));
    return UID_UNSUPPORTED;
}

static int propertyEditorOpen(const struct xide_form_view* view)
{
    if (xideDialogIsOpen(view->previewSizeDialog)) return 1;
    for (int i=0;i<UID_FILE_PARTS;++i)
        if (xideFormFileDialogViewIsOpen(view->fileDialogs[i])) return 1;
    for (int i=0;i<XIDE_INPUT_FORMS;++i)
        if (xideFormInputViewIsOpen(view->inputs[i])) return 1;
    if (xideFormInputDecorationViewIsOpen(view->inputDecorations)) return 1;
    for (int i=0; i<XIDE_DOCK_FORM_COUNT; ++i)
        if (xideFormDockSettingsIsOpen(view->dockSettings[i])) return 1;
    for (int i=0; i<XIDE_FORM_ARTWORK_COUNT; ++i)
        if (xideFormWindowViewIsOpen(view->artwork[i])) return 1;
    for (int part=UID_MESSAGE_ROWS;part<=UID_MESSAGE_FILE;++part)
        if (xideFormMessageViewIsOpen(view->message[part])) return 1;
    if (xideFormPropertyGridViewIsOpen(view->propertyGrid)) return 1;
    if (xideFormMarkdownViewIsOpen(view->markdown)) return 1;
    if (xideFormTextViewIsOpen(view->text)) return 1;
    if (xideFormBatchViewIsOpen(view->batch)) return 1;
    if (xideFormCodeEditViewIsOpen(view->codeEdit)) return 1;
    if (xideFormGameViewIsOpen(view->game)) return 1;
    if (xideFormGraphViewIsOpen(view->graph)) return 1;
    if (xideFormLayoutViewIsOpen(view->layout)) return 1;
    if (xideFormScrollViewportIsOpen(view->scrollViewport)) return 1;
    if (xideFormSlotViewIsOpen(view->slot)) return 1;
    if (xideFormCommonViewIsOpen(view->common)) return 1;
    for (int i=0;i<XIDE_TERMINAL_FORMS;++i)
        if (xideFormTerminalViewIsOpen(view->terminal[i])) return 1;
    for (int part=0;part<UID_TIMELINE_PART_COUNT;++part)
        if (xideFormTimelineViewIsOpen(view->timeline[part])) return 1;
    for (int i=0;i<XIDE_CHART_FORMS;++i)
        if (xideFormChartViewIsOpen(view->chart[i])) return 1;
    return xideFormListViewIsOpen(view->list) || xideFormListViewIsOpen(view->steps) || xideFormListViewIsOpen(view->radioOptions) ||
        xideFormCanvasViewIsOpen(view->drawing) ||
        xideFormBarViewIsOpen(view->bars[0]) || xideFormBarViewIsOpen(view->bars[1]) ||
        xideFormMenuViewIsOpen(view->menus[0]) || xideFormMenuViewIsOpen(view->menus[1]) ||
        xideFormPopupViewIsOpen(view->popup) ||
        xideFormToastViewIsOpen(view->toast) ||
        xideFormMsgBoxViewIsOpen(view->msgbox) ||
        xideFormTreeViewIsOpen(view->tree) || xideFormTreeViewIsOpen(view->cascader) || xideFormComboViewIsOpen(view->combo) || xideFormTableEditorIsOpen(view->table) ||
        xideFormDatePickerViewIsOpen(view->datePicker) || xideFormColorPaletteViewIsOpen(view->colorPalette) || xideFormSectionsViewIsOpen(view->carousel) || xideFormBreadcrumbViewIsOpen(view->breadcrumb) ||
        xideFormSectionsViewIsOpen(view->tabs) || xideFormSectionsViewIsOpen(view->accordion) ||
        xideFormTableViewIsOpen(view->dock) || xideFormSplitViewIsOpen(view->split) ||
        xideFormTableStyleViewIsOpen(view->tableStyle) || xideFormTableSelectionViewIsOpen(view->tableSelection) ||
        xideFormTableEditorsViewIsOpen(view->tableEditors);
}

static int formHasBindings(const uid_document* model)
{
    for (int i = 0; i < uidNodeCount(model); ++i) {
        uid_node_info node;
        if (uidNodeAt(model, i, &node) != UID_OK || node.binding_count) return 1;
    }
    return 0;
}

static xide_document* openEventBusiness(struct xide_form_view* view, const uid_document* model, const char* path)
{
    xide_document_store* store = &view->app->documents;
    xide_model_error error = {0};
    xide_document* business = xideDocumentOpen(store, path, &error);
    if (business || xidePathExists(path) || xideDocumentsSourcesHeld(store) || formHasBindings(model)) return business;

    char stem[XIDE_FORM_STEM_CAPACITY], source[XIDE_FORM_STEM_CAPACITY + 80];
    if (!xideFormStem(view->document->path, stem)) return NULL;
    snprintf(source, sizeof(source), "import xui\nfrom \"./%s.designer.xl\" import FormControls\n", stem);
    xide_form_output output = {0};
    if (xideFormOutputPrepare(&output, store, view->document->path, ".xl", NULL, source, &error) &&
        !output.existed && xideFormOutputWrite(&output, &error)) {
        business = xideDocumentOpen(store, path, &error);
        if (!business) (void)xideFormOutputRestore(&output);
        xideTasksInvalidateInput(view->app->tasks, path);
    } else if (xidePathExists(path)) {
        business = xideDocumentOpen(store, path, &error);
    }
    xideFormOutputClear(&output);
    return business;
}

static int ensureHandler(uid_document* model, uid_id id, const uid_event_desc* event, const char* existing,
                         char* out, size_t capacity, void* user)
{
    struct xide_form_view* view = user;
    view->navigate = 0;
    uid_node_info node;
    if (uidNodeGet(model, id, &node) != UID_OK) return UID_NOT_FOUND;
    const xide_form_control* control = xideFormEventControl(node.type,event->id);
    if (!control)
        return UID_UNSUPPORTED;
    view->pendingEvent = control;
    int written = *existing ? snprintf(view->handler, sizeof(view->handler), "%s", existing)
                            : snprintf(view->handler, sizeof(view->handler), "on_%s_%s", node.name, control->eventId);
    if (!*existing && written >= (int)sizeof(view->handler)) {
        char suffix[UID_ID_CAPACITY];
        int suffixLength = snprintf(suffix, sizeof(suffix), "_%s_%llu", control->eventId, (unsigned long long)id);
        int nameLength = (int)sizeof(view->handler) - (int)sizeof("on_") - suffixLength;
        if (suffixLength <= 0 || nameLength <= 0) return UID_LIMIT;
        written = snprintf(view->handler, sizeof(view->handler), "on_%.*s%s", nameLength, node.name, suffix);
    }
    if (written <= 0 || (size_t)written >= sizeof(view->handler) || (size_t)written >= capacity)
        return UID_LIMIT;
    char* path = xideFormSibling(view->document->path, ".xl");
    if (!path) return UID_ERROR;
    view->business = openEventBusiness(view, model, path);
    free(path);
    if (!view->business) {
        xideMessageShow(view->app, "窗体事件", "无法打开与此窗体配套的 xlang 业务文件。", XUI_MSGBOX_ICON_ERROR);
        return UID_NOT_FOUND;
    }
    int result = xideFormEventFind(view->business, view->handler, control, &view->bodyOffset);
    view->appendHandler = result == XUI_ERROR_NOT_FOUND && !*existing;
    if (result != XUI_OK && !view->appendHandler) {
        xideMessageShow(view->app, "窗体事件", "未找到匹配签名的事件函数。请检查业务文件中的函数名称和参数。", XUI_MSGBOX_ICON_ERROR);
        return UID_CONFLICT;
    }
    view->businessRevision = view->business->revision;
    memcpy(out, view->handler, (size_t)written + 1);
    return UID_OK;
}

static void showCode(const char* handler, void* user)
{
    struct xide_form_view* view = user;
    int result = XUI_ERROR_INVALID_STATE;
    if (view->business && view->business->open && view->business->revision == view->businessRevision &&
        !strcmp(view->handler, handler)) {
        char stem[XIDE_FORM_STEM_CAPACITY];
        if (!view->appendHandler) result = XUI_OK;
        else if (xideFormStem(view->document->path, stem))
            result = xideFormEventAppend(view->business, stem, handler, view->pendingEvent, &view->bodyOffset);
    }
    if (result != XUI_OK) {
        if (view->appendHandler) (void)uidUndo(view->model);
        xideMessageShow(view->app, "窗体事件", "事件函数未写入。请检查业务文件后重试。", XUI_MSGBOX_ICON_ERROR);
        return;
    }
    view->businessRevision = view->business->revision;
    view->navigate = 1;
    xgeRenderRequest();
}

static int selectView(struct xide_form_view* view, int mode)
{
    xide_model_error error = {0};
    if (!xideFormViewFlush(view->document, &error)) {
        xideMessageShow(view->app, "窗体编辑", error.message, XUI_MSGBOX_ICON_ERROR);
        return 0;
    }
    if (mode == 3) {
        char* path = xideFormSibling(view->document->path, ".xl");
        int opened = path && xideEditorOpen(view->app, path, &error);
        if (!opened)
            xideMessageShow(view->app, "窗体代码", "无法打开此窗体的业务文件。", XUI_MSGBOX_ICON_ERROR);
        free(path);
        return opened;
    }
    if (mode) {
        char stem[XIDE_FORM_STEM_CAPACITY];
        uid_snapshot* snapshot = NULL;
        xide_form_sources generated = {0};
        int result = UID_INVALID;
        if (xideFormStem(view->document->path, stem) &&
            uidSnapshotCreate(view->model, &snapshot) == UID_OK)
            result = xideFormGenerate(snapshot, stem, &generated);
        if (result == UID_OK)
            result = xuiCodeDocumentSetText(xuiCodeEditGetDocument(view->source), mode == 1 ? generated.designer : generated.events);
        xideFormSourcesClear(&generated);
        if (snapshot) uidSnapshotDestroy(snapshot);
        if (result != UID_OK) {
            xideMessageShow(view->app, "生成代码", "无法生成当前设计的源码。请检查窗体属性和控件。", XUI_MSGBOX_ICON_ERROR);
            return 0;
        }
    }
    view->mode = mode;
    (void)xuiWidgetSetVisible(view->source, mode != 0);
    (void)xuiWidgetSetVisible(uidEditorRoot(view->editor), mode == 0);
    (void)xuiWidgetInvalidate(view->parent, XUI_WIDGET_DIRTY_LAYOUT);
    int shown = xideEditorShow(view->app, view->document) == XUI_OK;
    xgeRenderRequest();
    return shown;
}

static int createSourceView(struct xide_form_view* view)
{
    xui_code_edit_desc_t source = {.iSize = sizeof(source), .pFont = view->app->codeFont,
        .bReadonly = 1, .bShowLineNumbers = 1, .iTabColumns = 4, .iIndentColumns = 4};
    int result = xuiCodeEditCreate(view->app->context, &view->source, &source);
    if (result == XUI_OK) result = xuiWidgetAddChild(view->parent, view->source);
    if (result == XUI_OK) result = xideRegisterLanguages(xuiCodeEditGetLanguageRegistry(view->source));
    if (result == XUI_OK) result = xideConfigureEditorLanguage(view->source, "xlang");
    if (result == XUI_OK) result = xuiWidgetSetVisible(view->source, 0);
    return result;
}

static char* resolveAssetPath(const char* source, void* user)
{
    struct xide_form_view* view=user;
    char* directory=xidePathDirectory(view->document->path);
    char* path=xidePathResolve(directory,source);
    free(directory);
    return path;
}

static const char* clipboardSource(void* user)
{
    struct xide_form_view* view = user;
    return view->document->path;
}

static int prepareClipboardPaste(uid_document* fragment, const char* source, int* keepBindings, void* user)
{
    struct xide_form_view* view = user;
    const char* target = view->document->path;
    *keepBindings = source && xidePathEqual(source, target);
    int changed;
    return xideFormRebaseAssets(fragment, source, target, &changed);
}

static int createContents(xide_app* app, xide_document* document, struct xide_form_view* view)
{
    xui_code_document textDocument = xuiCodeEditGetDocument(document->editor);
    const char* text = xuiCodeDocumentGetText(textDocument);
    uid_document* model = NULL;
    int result = text ? uidDocumentLoad(view->registry, text, strlen(text), &model) : UID_INVALID;
    if (result != UID_OK) return XUI_ERROR_INVALID_ARGUMENT;
    /* Keep the loaded spelling of the model checkpoint when it differs from
       the serializer, including whitespace in imported or recovered forms. */
    char* checkpoint = NULL;
    if (!uidDocumentMatchesSaved(model, text) && !(checkpoint = _strdup(text))) {
        uidDocumentDestroy(model);
        return XUI_ERROR_OUT_OF_MEMORY;
    }
    uid_editor_desc desc = {0};
    desc.size = sizeof(desc);
    desc.version = UID_API_VERSION;
    desc.xui = app->context;
    desc.parent = view->parent;
    desc.font_size = app->uiFontSize;
    desc.invalidate = invalidate;
    desc.ensure_handler = ensureHandler;
    desc.show_code = showCode;
    desc.edit_property = editProperty;
    desc.resolve_font = resolvePreviewFont;
    desc.separate_panels = 1;
    desc.asset_path = resolveAssetPath;
    desc.user = view;
    uid_editor* editor = NULL;
    result = uidEditorCreate(view->registry, model, &desc, &editor);
    if (result != UID_OK) {
        free(checkpoint);
        uidDocumentDestroy(model);
        return XUI_ERROR;
    }
    uidEditorSetClipboard(editor, &app->formClipboard, clipboardSource, prepareClipboardPaste);
    xideFormListViewDestroy(view->list);
    view->list = NULL;
    xideFormListViewDestroy(view->steps);
    view->steps=NULL;
    xideFormTableEditorDestroy(view->table);
    view->table = NULL;
    xideFormTableViewDestroy(view->dock);
    view->dock = NULL;
    for (int i=0; i<XIDE_DOCK_FORM_COUNT; ++i) {
        xideFormDockSettingsDestroy(view->dockSettings[i]);
        view->dockSettings[i]=NULL;
    }
    xideFormSplitViewDestroy(view->split);
    view->split = NULL;
    xideFormTableStyleViewDestroy(view->tableStyle);
    view->tableStyle = NULL;
    xideFormTableSelectionViewDestroy(view->tableSelection);
    view->tableSelection = NULL;
    xideFormTableEditorsViewDestroy(view->tableEditors);
    view->tableEditors = NULL;
    xideFormTreeViewDestroy(view->tree);
    xideFormTreeViewDestroy(view->cascader);
    view->cascader=NULL;
    for (int part=UID_MESSAGE_ROWS;part<=UID_MESSAGE_FILE;++part) {
        xideFormMessageViewDestroy(view->message[part]);
        view->message[part]=NULL;
    }
    for (int part=0;part<UID_TIMELINE_PART_COUNT;++part) {
        xideFormTimelineViewDestroy(view->timeline[part]);
        view->timeline[part]=NULL;
    }
    xideFormPropertyGridViewDestroy(view->propertyGrid);
    view->propertyGrid=NULL;
    xideFormMarkdownViewDestroy(view->markdown);
    view->markdown=NULL;
    xideFormTextViewDestroy(view->text);
    view->text=NULL;
    xideFormBatchViewDestroy(view->batch);
    view->batch=NULL;
    xideFormCodeEditViewDestroy(view->codeEdit);
    view->codeEdit=NULL;
    xideFormGameViewDestroy(view->game);
    view->game=NULL;
    xideFormGraphViewDestroy(view->graph);
    view->graph=NULL;
    xideFormLayoutViewDestroy(view->layout);
    view->layout=NULL;
    xideFormScrollViewportDestroy(view->scrollViewport);
    view->scrollViewport=NULL;
    xideFormSlotViewDestroy(view->slot);
    view->slot=NULL;
    xideFormCommonViewDestroy(view->common);
    view->common=NULL;
    for (int i=0;i<XIDE_TERMINAL_FORMS;++i) {
        xideFormTerminalViewDestroy(view->terminal[i]);
        view->terminal[i]=NULL;
    }
    xideFormComboViewDestroy(view->combo);
    view->combo=NULL;
    xideFormListViewDestroy(view->radioOptions);
    view->radioOptions=NULL;
    view->tree = NULL;
    xideFormSectionsViewDestroy(view->tabs);
    view->tabs=NULL;
    xideFormSectionsViewDestroy(view->carousel);
    view->carousel=NULL;
    xideFormDatePickerViewDestroy(view->datePicker);
    view->datePicker=NULL;
    xideFormColorPaletteViewDestroy(view->colorPalette);
    view->colorPalette=NULL;
    xideFormBreadcrumbViewDestroy(view->breadcrumb);
    view->breadcrumb=NULL;
    xideFormSectionsViewDestroy(view->accordion);
    view->accordion=NULL;
    for (int i=0; i<XIDE_FORM_ARTWORK_COUNT; ++i) {
        xideFormWindowViewDestroy(view->artwork[i]);
        view->artwork[i]=NULL;
    }
    xideFormCanvasViewDestroy(view->drawing);
    view->drawing=NULL;
    xideFormPopupViewDestroy(view->popup);
    view->popup=NULL;
    xideFormToastViewDestroy(view->toast);
    view->toast=NULL;
    xideFormMsgBoxViewDestroy(view->msgbox);
    view->msgbox=NULL;
    for (int i=0;i<UID_FILE_PARTS;++i) {
        xideFormFileDialogViewDestroy(view->fileDialogs[i]);
        view->fileDialogs[i]=NULL;
    }
    for (int i=0;i<XIDE_INPUT_FORMS;++i) {
        xideFormInputViewDestroy(view->inputs[i]);
        view->inputs[i]=NULL;
    }
    xideFormInputDecorationViewDestroy(view->inputDecorations);
    view->inputDecorations=NULL;
    for (int i=0;i<XIDE_CHART_FORMS;++i) {
        xideFormChartViewDestroy(view->chart[i]);
        view->chart[i]=NULL;
    }
    for (int i=0;i<2;++i) {
        xideFormBarViewDestroy(view->bars[i]);
        view->bars[i]=NULL;
        xideFormMenuViewDestroy(view->menus[i]);
        view->menus[i]=NULL;
    }
    if (view->editor) uidEditorDestroy(view->editor);
    if (view->model) uidDocumentDestroy(view->model);
    free(view->checkpointText);
    view->checkpointText = checkpoint;
    view->editor = editor;
    view->model = model;
    view->mode = 0;
    (void)xuiWidgetSetVisible(view->source, 0);
    view->modelRevision = uidDocumentRevision(model);
    view->textRevision = document->revision;
    view->rejectedRevision = 0;
    return XUI_OK;
}

static void destroy(struct xide_form_view* view)
{
    xideDialogDestroy(view->previewSizeDialog);
    xideFormListViewDestroy(view->list);
    xideFormListViewDestroy(view->steps);
    xideFormTableEditorDestroy(view->table);
    xideFormTableViewDestroy(view->dock);
    for (int i=0; i<XIDE_DOCK_FORM_COUNT; ++i) xideFormDockSettingsDestroy(view->dockSettings[i]);
    xideFormSplitViewDestroy(view->split);
    xideFormTableStyleViewDestroy(view->tableStyle);
    xideFormTableSelectionViewDestroy(view->tableSelection);
    xideFormTableEditorsViewDestroy(view->tableEditors);
    xideFormTreeViewDestroy(view->tree);
    xideFormTreeViewDestroy(view->cascader);
    view->cascader=NULL;
    for (int part=UID_MESSAGE_ROWS;part<=UID_MESSAGE_FILE;++part) {
        xideFormMessageViewDestroy(view->message[part]);
        view->message[part]=NULL;
    }
    for (int part=0;part<UID_TIMELINE_PART_COUNT;++part) {
        xideFormTimelineViewDestroy(view->timeline[part]);
        view->timeline[part]=NULL;
    }
    xideFormPropertyGridViewDestroy(view->propertyGrid);
    view->propertyGrid=NULL;
    xideFormMarkdownViewDestroy(view->markdown);
    view->markdown=NULL;
    xideFormTextViewDestroy(view->text);
    view->text=NULL;
    xideFormBatchViewDestroy(view->batch);
    view->batch=NULL;
    xideFormCodeEditViewDestroy(view->codeEdit);
    view->codeEdit=NULL;
    xideFormGameViewDestroy(view->game);
    view->game=NULL;
    xideFormGraphViewDestroy(view->graph);
    view->graph=NULL;
    xideFormLayoutViewDestroy(view->layout);
    view->layout=NULL;
    xideFormScrollViewportDestroy(view->scrollViewport);
    view->scrollViewport=NULL;
    xideFormSlotViewDestroy(view->slot);
    view->slot=NULL;
    xideFormCommonViewDestroy(view->common);
    view->common=NULL;
    for (int i=0;i<XIDE_TERMINAL_FORMS;++i) {
        xideFormTerminalViewDestroy(view->terminal[i]);
        view->terminal[i]=NULL;
    }
    xideFormComboViewDestroy(view->combo);
    view->combo=NULL;
    xideFormListViewDestroy(view->radioOptions);
    view->radioOptions=NULL;
    xideFormSectionsViewDestroy(view->tabs);
    xideFormSectionsViewDestroy(view->carousel);
    view->carousel=NULL;
    xideFormDatePickerViewDestroy(view->datePicker);
    view->datePicker=NULL;
    xideFormColorPaletteViewDestroy(view->colorPalette);
    view->colorPalette=NULL;
    xideFormBreadcrumbViewDestroy(view->breadcrumb);
    view->breadcrumb=NULL;
    xideFormSectionsViewDestroy(view->accordion);
    for (int i=0; i<XIDE_FORM_ARTWORK_COUNT; ++i) xideFormWindowViewDestroy(view->artwork[i]);
    xideFormCanvasViewDestroy(view->drawing);
    xideFormPopupViewDestroy(view->popup);
    xideFormToastViewDestroy(view->toast);
    xideFormMsgBoxViewDestroy(view->msgbox);
    for (int i=0;i<UID_FILE_PARTS;++i) xideFormFileDialogViewDestroy(view->fileDialogs[i]);
    for (int i=0;i<XIDE_INPUT_FORMS;++i) xideFormInputViewDestroy(view->inputs[i]);
    xideFormInputDecorationViewDestroy(view->inputDecorations);
    for (int i=0;i<XIDE_CHART_FORMS;++i) xideFormChartViewDestroy(view->chart[i]);
    for (int i=0;i<2;++i) {
        xideFormBarViewDestroy(view->bars[i]);
        xideFormMenuViewDestroy(view->menus[i]);
    }
    if (view->editor) uidEditorDestroy(view->editor);
    if (view->model) uidDocumentDestroy(view->model);
    if (view->parent) xuiWidgetDestroy(view->parent);
    for (int size = 1; size <= FORM_PREVIEW_MAX_FONT_SIZE; ++size)
        if (view->previewFonts[size]) view->app->proxy.fontDestroy(&view->app->proxy, view->previewFonts[size]);
    if (view->registry) uidContextDestroy(view->registry);
    free(view->checkpointText);
    free(view);
}

int xideFormViewShow(xide_app* app, xide_document* document)
{
    if (!xideFormViewPath(document->path) || document->formView) return XUI_OK;
    if (!xideDocumentsSourcesHeld(&app->documents) && xideFormSaveJournalPending(document->path)) {
        xide_model_error error = {0};
        xide_form_save_guard guard;
        if (!xideFormSaveGuardOpen(&guard, document->path, &error) ||
            !xideFormSaveJournalRecover(&guard, document->path, &app->documents, &error))
            xideMessageShow(app, "恢复窗体保存", error.message, XUI_MSGBOX_ICON_ERROR);
        xideFormSaveGuardClose(&guard);
    }
    struct xide_form_view* view = calloc(1, sizeof(*view));
    if (!view) return XUI_ERROR_OUT_OF_MEMORY;
    view->app = app;
    view->document = document;
    int result = XUI_ERROR;
    if (uidContextCreate(&view->registry) == UID_OK && uidXuiRegisterBuiltins(view->registry) == UID_OK) {
        result = xuiWidgetCreate(app->context, &view->parent);
        if (result == XUI_OK) result = xuiWidgetSetLayoutType(view->parent, XUI_LAYOUT_MANUAL);
        if (result == XUI_OK) result = createSourceView(view);
        if (result == XUI_OK) result = xuiWidgetSetLayoutChildrenCallback(view->parent, arrange, view);
        if (result == XUI_OK) result = createContents(app, document, view);
        if (result == XUI_OK) result = xuiDockPanelSetWindowClient(app->dock, document->window, view->parent);
    }
    if (result != XUI_OK) { destroy(view); return result; }
    document->formView = view;
    return XUI_OK;
}

xui_widget xideFormViewFocus(const xide_document* document)
{
    struct xide_form_view* view = document->formView;
    if (!view) return document->editor;
    return view->mode ? view->source : uidEditorCanvas(view->editor);
}

int xideFormViewIsDesign(const xide_document* document)
{
    return document && document->open && document->formView && !document->formView->mode;
}

void xideFormViewStatus(const xide_document* document, char* text, size_t capacity)
{
    uidEditorFormatStatus(xideFormViewIsDesign(document) ? document->formView->editor : NULL, text, capacity);
}

int xideFormViewCanLeave(xide_app* app, xide_document* next)
{
    xide_document* active = app->activeDocument;
    if (active == next || !xideFormViewIsDesign(active)) return 1;
    xide_model_error error = {0};
    if (xideFormViewFlush(active, &error)) return 1;
    if (!xideMessageBusy(app)) xideMessageShow(app, "窗体编辑", error.message, XUI_MSGBOX_ICON_ERROR);
    return 0;
}

static struct xide_form_view* relatedForm(xide_app* app)
{
    xide_document* active = app->activeDocument;
    if (!active || !active->open || !active->path) return NULL;
    if (active->formView) return active->formView;
    static const char* const suffixes[] = {".designer.xl", ".events.g.xl", ".xl"};
    for (size_t i = 0; i < app->documents.count; ++i) {
        xide_document* candidate = app->documents.items[i];
        if (!candidate->open || !candidate->formView) continue;
        for (size_t j = 0; j < sizeof(suffixes) / sizeof(*suffixes); ++j) {
            char* sibling = xideFormSibling(candidate->path, suffixes[j]);
            int match = sibling && xidePathEqual(sibling, active->path);
            free(sibling);
            if (match) return candidate->formView;
        }
    }
    return NULL;
}

static const char* relatedProjectForm(const xide_app* app)
{
    const xide_document* active = app->activeDocument;
    const char* source = active && active->open ? active->path : NULL;
    if (!source) return NULL;
    static const char* const suffixes[] = {".designer.xl", ".events.g.xl", ".xl"};
    size_t length = strlen(source), prefix = 0;
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(*suffixes); ++i) {
        size_t suffix = strlen(suffixes[i]);
        if (length > suffix && !_stricmp(source + length - suffix, suffixes[i])) {
            prefix = length - suffix;
            break;
        }
    }
    if (!prefix) return NULL;
    static const char extension[] = ".xform.json";
    for (size_t i = 0; i < app->workspaceModel.projectCount; ++i) {
        const xide_files* files = &app->workspaceModel.projects[i].files;
        for (size_t j = 0; j < files->count; ++j) {
            const char* path = files->items[j].path;
            if (path && strlen(path) == prefix + sizeof(extension) - 1 &&
                !strncmp(path, source, prefix) && !_stricmp(path + prefix, extension)) return path;
        }
    }
    return NULL;
}

int xideFormActionAvailable(xide_app* app, int action)
{
    if (action >= XIDE_ACTION_FORM_ARRANGE && action <= XIDE_ACTION_FORM_PREVIEW_SIZE)
        return xideFormViewIsDesign(app->activeDocument);
    if (action >= XIDE_ACTION_FORM_UNDO && action <= XIDE_ACTION_FORM_SEND_BACKWARD)
        return xideFormViewIsDesign(app->activeDocument) &&
            uidEditorCommandEnabled(app->activeDocument->formView->editor, action - XIDE_ACTION_FORM_UNDO);
    return relatedForm(app) != NULL || relatedProjectForm(app) != NULL;
}

int xideFormActionChecked(xide_app* app, int action)
{
    if (action == XIDE_ACTION_FORM_SNAP)
        return xideFormViewIsDesign(app->activeDocument) &&
            uidEditorCommandChecked(app->activeDocument->formView->editor, UID_EDIT_SNAP);
    return app->activeDocument && app->activeDocument->formView &&
        app->activeDocument->formView->mode == action - XIDE_ACTION_FORM_DESIGN;
}

static int startFormPreview(struct xide_form_view* view,int width,int height)
{
    if (uidEditorFlushPendingEdits(view->editor)!=UID_OK) return 0;
    char* directory=xidePathDirectory(view->document->path);
    int started=directory && xideFormPreviewLaunch(view->model,directory,width,height);
    free(directory);
    if (!started) xideMessageShow(view->app,"预览窗体","无法打开窗体预览。",XUI_MSGBOX_ICON_ERROR);
    return started;
}

static void cancelPreviewSize(xui_widget widget,void* user)
{
    struct xide_form_view* view=user;
    (void)widget;
    (void)xideDialogSetOpen(view->previewSizeDialog,0);
}

static void previewAtSize(struct xide_form_view* view,int width,int height)
{
    if (startFormPreview(view,width,height)) cancelPreviewSize(NULL,view);
}

static void previewNarrow(xui_widget widget,void* user)
{
    (void)widget;
    previewAtSize(user,480,600);
}

static void previewWide(xui_widget widget,void* user)
{
    (void)widget;
    previewAtSize(user,1280,720);
}

static void previewCustom(xui_widget widget,void* user)
{
    struct xide_form_view* view=user;
    (void)widget;
    int dimensions[2];
    for (size_t i=0;i<2;++i) {
        xui_widget field=view->previewDimensions[i];
        if (xuiNumericInputCommit(field)!=XUI_OK || xuiNumericInputGetError(field)) {
            (void)xuiSetFocusWidget(view->app->context,xuiNumericInputGetInputWidget(field));
            return;
        }
        dimensions[i]=(int)xuiNumericInputGetValue(field);
    }
    previewAtSize(view,dimensions[0],dimensions[1]);
}

static int createPreviewSizeDialog(struct xide_form_view* view)
{
    xide_app* app=view->app;
    xui_widget dialog=NULL, fields[2]={0}, buttons[4]={0};
    const char* labels[]={"宽度（像素）","高度（像素）"};
    const char* titles[]={"480 × 600","1280 × 720","取消","按此尺寸预览"};
    const xui_widget_action_proc handlers[]={previewNarrow,previewWide,cancelPreviewSize,previewCustom};
    const xui_numeric_input_desc_t number={.iSize=sizeof(number),.pFont=app->uiFont,.bInteger=1,
        .fMin=XIDE_FORM_PREVIEW_MIN_SIZE,.fMax=XIDE_FORM_PREVIEW_MAX_SIZE,.fStep=1};
    int result=xideDialogCreate(app,&dialog,"窗体预览尺寸",372,244,12);
    if (!result) result=xideDialogFormBegin(dialog,300,194);
    if (!result) result=xideDialogFormText(dialog,"预设预览");
    for (size_t i=0;!result && i<4;++i) {
        const xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sText=titles[i]};
        result=xuiButtonCreate(app->context,&buttons[i],&desc);
        if (!result) result=xuiButtonSetClick(buttons[i],handlers[i],view);
    }
    if (!result) result=xideDialogFormRow(dialog,buttons,2,30,0);
    for (size_t i=0;!result && i<2;++i) {
        result=xuiNumericInputCreate(app->context,&fields[i],&number);
        if (!result) result=xuiWidgetSetAccessibleName(xuiNumericInputGetInputWidget(fields[i]),labels[i]);
        if (!result) result=xideDialogFormField(dialog,labels[i],fields[i],NULL,NULL);
    }
    if (!result) result=xideDialogFormActions(dialog,buttons+2,2);
    if (!result) result=xuiWidgetSetDefaultAction(dialog,previewCustom,view);
    if (!result) result=xideDialogFormEnd(dialog);
    if (result) {
        for (size_t i=0;i<4;++i)
            if (buttons[i] && !xuiWidgetGetParent(buttons[i])) xuiWidgetDestroy(buttons[i]);
        for (size_t i=0;i<2;++i)
            if (fields[i] && !xuiWidgetGetParent(fields[i])) xuiWidgetDestroy(fields[i]);
        xideDialogDestroy(dialog);
        return result;
    }
    view->previewSizeDialog=dialog;
    memcpy(view->previewDimensions,fields,sizeof(fields));
    return XUI_OK;
}

static int openPreviewSize(struct xide_form_view* view)
{
    if (uidEditorFlushPendingEdits(view->editor)!=UID_OK) return 0;
    int result=view->previewSizeDialog ? XUI_OK : createPreviewSizeDialog(view);
    const char* keys[]={"width","height"};
    uid_id root=uidDocumentRoot(view->model);
    for (size_t i=0;!result && i<2;++i) {
        uid_value value;
        result=uidGetProperty(view->model,root,keys[i],&value);
        if (!result) result=xuiNumericInputSetValue(view->previewDimensions[i],(int)value.number);
    }
    if (!result) result=xideDialogSetFocusRestore(view->previewSizeDialog,xuiGetFocusWidget(view->app->context));
    if (!result) result=xideDialogSetOpen(view->previewSizeDialog,1);
    if (!result) {
        xui_widget width=xuiNumericInputGetInputWidget(view->previewDimensions[0]);
        (void)xuiSetFocusWidget(view->app->context,width);
        (void)xuiInputSetSelection(width,0,(int)strlen(xuiInputGetText(width)));
    } else xideMessageShow(view->app,"预览窗体","无法打开尺寸设置。",XUI_MSGBOX_ICON_ERROR);
    return result==XUI_OK;
}

int xideFormAction(xide_app* app, int action)
{
    if (action==XIDE_ACTION_FORM_PREVIEW || action==XIDE_ACTION_FORM_PREVIEW_SIZE) {
        if (!xideFormActionAvailable(app,action)) return 0;
        struct xide_form_view* view=app->activeDocument->formView;
        return action==XIDE_ACTION_FORM_PREVIEW_SIZE ? openPreviewSize(view) : startFormPreview(view,0,0);
    }
    if (action >= XIDE_ACTION_FORM_UNDO && action <= XIDE_ACTION_FORM_SEND_BACKWARD)
        return xideFormActionAvailable(app, action) &&
            uidEditorRunCommand(app->activeDocument->formView->editor, action - XIDE_ACTION_FORM_UNDO) == UID_OK;
    struct xide_form_view* view = relatedForm(app);
    if (!view) {
        const char* path = relatedProjectForm(app);
        if (!path) return 0;
        xide_model_error error = {0};
        if (!xideEditorOpen(app, path, &error)) {
            xideMessageShow(app, "打开窗体设计", error.message, XUI_MSGBOX_ICON_ERROR);
            return 0;
        }
        view = app->activeDocument->formView;
    }
    return view && selectView(view, action - XIDE_ACTION_FORM_DESIGN);
}

static int synchronize(xide_document* document, xide_model_error* error)
{
    struct xide_form_view* view = document->formView;
    uint64_t revision = uidDocumentRevision(view->model);
    if (revision == view->modelRevision) return 1;
    if (document->revision != view->textRevision) {
        if (error) {
            error->code = XIDE_MODEL_CONFLICT;
            snprintf(error->message, sizeof(error->message), "窗体文件已被修改，保留未保存的设计。");
        }
        return 0;
    }
    char* json = NULL;
    size_t length = 0;
    int result = uidDocumentSerialize(view->model, &json, &length);
    if (result == UID_OK) {
        xui_code_document core = xuiCodeEditGetDocument(document->editor);
        const char* text = json;
        if (view->checkpointText && uidDocumentMatchesSaved(view->model, json)) {
            text = view->checkpointText;
            length = strlen(text);
        }
        result = length <= INT_MAX ? xuiCodeDocumentReplace(core, 0, xuiCodeDocumentGetLength(core), text) : XUI_ERROR_BUFFER_TOO_SMALL;
    }
    uidFree(json);
    if (result != XUI_OK) {
        if (error) {
            error->code = XIDE_MODEL_INVALID;
            snprintf(error->message, sizeof(error->message), "无法同步窗体设计文档。");
        }
        return 0;
    }
    view->textRevision = document->revision;
    view->modelRevision = revision;
    return 1;
}

int xideFormViewFlush(xide_document* document, xide_model_error* error)
{
    if (!document->formView) return 1;
    if (propertyEditorOpen(document->formView)) {
        if (error) {
            error->code = XIDE_MODEL_CONFLICT;
            snprintf(error->message, sizeof(error->message), "请先应用或取消控件属性编辑。");
        }
        return 0;
    }
    if (uidEditorFlushPendingEdits(document->formView->editor) == UID_OK) return synchronize(document, error);
    if (error) {
        error->code = XIDE_MODEL_INVALID;
        snprintf(error->message, sizeof(error->message), "请完成或修正当前窗体属性。");
    }
    return 0;
}

int xideFormViewsHasModal(const xide_app* app)
{
    for (size_t i = 0; i < app->documents.count; ++i) {
        const struct xide_form_view* view = app->documents.items[i]->formView;
        if (view && propertyEditorOpen(view)) return 1;
    }
    return 0;
}

static int formError(xide_model_error* error, int code, const char* message)
{
    if (error) {
        error->code = code;
        snprintf(error->message, sizeof(error->message), "%s", message);
    }
    return 0;
}

static int guardFormSave(xide_app* app, xide_form_save_guard* guard, const char* path,
                         xide_model_error* error)
{
    return guard->lock || (xideFormSaveGuardOpen(guard, path, error) &&
        xideFormSaveJournalRecover(guard, path, &app->documents, error));
}

static int prepareDesignerOutput(xide_form_output* output,xide_app* app,const char* path,const char* stem,
                                const uid_snapshot* baseline,const char* previous,const char* next,
                                xide_model_error* error)
{
    xide_document_store* store=&app->documents;
    if (xideFormOutputPrepare(output,store,path,".designer.xl",previous,next,error)) return 1;
    if (!baseline || !output->changed || !output->original.text) return 0;

    if (!xideFormDesignerMatchesPrevious(baseline,stem,output->original.text)) return 0;
    /* Use the verified bytes as the baseline for the second read. */
    xide_form_output verified=*output;
    *output=(xide_form_output){0};
    int prepared=xideFormOutputPrepare(output,store,path,".designer.xl",verified.original.text,next,error);
    xideFormOutputClear(&verified);
    if (prepared && error) *error=(xide_model_error){0};
    return prepared;
}

static int saveFormView(xide_app* app, xide_document* document, xide_model_error* error)
{
    struct xide_form_view* view = document->formView;
    if (!view || !xideFormViewFlush(document, error)) return 0;
    if (xideDocumentsSourcesHeld(&app->documents))
        return formError(error, XIDE_MODEL_CONFLICT, "源码事务正在处理文件，暂时无法保存窗体。");
    if (document->revision != view->textRevision || xideDocumentCheckExternal(document))
        return formError(error, XIDE_MODEL_CONFLICT, "磁盘上的窗体已改变。请先检查差异并重新加载。");
    char stem[XIDE_FORM_STEM_CAPACITY];
    if (!xideFormStem(document->path, stem))
        return formError(error, XIDE_MODEL_INVALID, "无法确定窗体模块名称。");

    uid_document* saved = NULL;
    uid_snapshot *baseline = NULL, *next = NULL;
    xide_form_sources previous = {0}, current = {0};
    xide_form_output outputs[2] = {{0}};
    xide_form_save_guard guard = {0};
    int result = uidSnapshotCreate(view->model, &next);
    if (result == UID_OK) result = xideFormGenerate(next, stem, &current);
    int okay = 0;
    if (result != UID_OK) {
        formError(error, XIDE_MODEL_INVALID, "无法为当前窗体生成 xlang 源码。请检查控件类型和事件绑定。");
    } else {
        const char* text = document->baseline.text;
        if (text && uidDocumentLoad(view->registry, text, strlen(text), &saved) == UID_OK &&
            uidSnapshotCreate(saved, &baseline) == UID_OK)
            (void)xideFormGenerate(baseline, stem, &previous);
        int prepared = (!xideFormSaveJournalPending(document->path) || guardFormSave(app, &guard, document->path, error)) &&
            prepareDesignerOutput(&outputs[0],app,document->path,stem,baseline,previous.designer,current.designer,error) &&
            xideFormOutputPrepare(&outputs[1], &app->documents, document->path, ".events.g.xl", previous.events, current.events, error);
        if (prepared && (document->dirty || outputs[0].changed || outputs[1].changed))
            prepared = guardFormSave(app, &guard, document->path, error) &&
                xideFormSaveJournalPrepare(&guard, text, xuiCodeEditGetText(document->editor), outputs, error);
        if (prepared) {
            okay = xideFormOutputWrite(&outputs[0], error) && xideFormOutputWrite(&outputs[1], error) &&
                xideDocumentSave(document, NULL, 0, error);
            if (okay) {
                if (uidDocumentMarkSaved(view->model, next) == UID_OK && view->checkpointText &&
                    strcmp(view->checkpointText, document->baseline.text)) {
                    free(view->checkpointText);
                    view->checkpointText = NULL;
                }
                if (guard.lock) (void)xideFormSaveJournalClear(&guard);
            } else {
                int second = xideFormOutputRestore(&outputs[1]);
                int first = xideFormOutputRestore(&outputs[0]);
                if (!first || !second) formError(error, XIDE_MODEL_CONFLICT, "生成文件在保存期间发生变化。保留事务记录以供恢复。");
                else if (guard.lock) (void)xideFormSaveJournalClear(&guard);
            }
        }
    }
    xideFormSaveGuardClose(&guard);
    for (int i = 0; i < 2; ++i) {
        if (outputs[i].applied) xideTasksInvalidateInput(app->tasks, outputs[i].path);
        xideFormOutputClear(&outputs[i]);
    }
    xideFormSourcesClear(&previous);
    xideFormSourcesClear(&current);
    if (baseline) uidSnapshotDestroy(baseline);
    if (next) uidSnapshotDestroy(next);
    if (saved) uidDocumentDestroy(saved);
    return okay;
}

int xideFormViewSave(xide_app* app, xide_document* document, xide_model_error* error)
{
    xerror* previous = xrtTakeError();
    int result = saveFormView(app, document, error);
    xrtSetErrorTake(previous);
    return result;
}

int xideFormViewCopyAs(xide_app* app, xide_document* document, const char* destination, xide_model_error* error)
{
    if (!document->formView || !xideFormViewFlush(document, error)) return 0;
    if (xidePathEqual(document->path, destination)) return xideFormViewSave(app, document, error);
    char before[XIDE_FORM_STEM_CAPACITY], after[XIDE_FORM_STEM_CAPACITY];
    if (!xideFormStem(document->path, before) || !xideFormStem(destination, after))
        return formError(error, XIDE_MODEL_INVALID, "请选择有效的 .xform.json 文件名。");
    struct xide_form_view* view = document->formView;
    if (document->revision != view->textRevision)
        return formError(error, XIDE_MODEL_CONFLICT, "窗体正文有未合并的修改，请重新加载后再另存。");
    uid_snapshot* snapshot = NULL;
    xide_form_sources generated = {0};
    const char* formText=xuiCodeEditGetText(document->editor);
    uid_document* copy=NULL;
    char* copiedText=NULL;
    int changed=0;
    int okay=formText && uidDocumentLoad(view->registry,formText,strlen(formText),&copy)==UID_OK &&
        xideFormRebaseAssets(copy,document->path,destination,&changed)==UID_OK &&
        (!changed || uidDocumentSerialize(copy,&copiedText,NULL)==UID_OK) &&
        uidSnapshotCreate(copy,&snapshot)==UID_OK && xideFormGenerate(snapshot,after,&generated)==UID_OK;
    if (copy) uidDocumentDestroy(copy);
    if (!okay) formError(error, XIDE_MODEL_INVALID, "无法为新窗体生成源码。");
    xide_text_file archive={0};
    if (okay) okay=xideFormReadLegacyBusiness(document->path,&archive,error);
    char* businessPath = okay ? xideFormSibling(document->path, ".xl") : NULL;
    char* businessText = NULL;
    int opened = 0;
    xide_document* business = businessPath ? xideDocumentsFind(&app->documents, businessPath) : NULL;
    if (okay && !businessPath) okay = formError(error, XIDE_MODEL_MEMORY, "无法准备原窗体的业务文件路径。");
    if (okay && (!business || !business->open) && xidePathExists(businessPath)) {
        business = xideDocumentOpen(&app->documents, businessPath, error);
        opened = business != NULL;
        okay = opened;
    }
    const char* source = NULL;
    char blank[2*XIDE_FORM_STEM_CAPACITY+512];
    if (okay && business && business->open) {
        businessText = xideFormCopyBusiness(business, destination, before, after, archive.raw!=NULL, error);
        if (!businessText) okay = 0;
        source = businessText;
    } else if (okay) {
        if (formHasBindings(uidSnapshotDocument(snapshot)))
            okay = formError(error, XIDE_MODEL_CONFLICT, "窗体绑定了事件，但配套业务文件缺失。");
        char note[XIDE_FORM_STEM_CAPACITY+256]={0};
        if (okay && archive.raw && !xideFormLegacyNotice(after,note,sizeof(note)))
            okay=formError(error,XIDE_MODEL_INVALID,"无法生成原 C 业务源码的引用。");
        snprintf(blank,sizeof(blank),"import xui\nfrom \"./%s.designer.xl\" import FormControls\n%s%s%s",after,
                 *note ? "\n" : "",note,*note ? "\n" : "");
        source = blank;
    }
    if (okay)
        okay = xideFormPublishNew(&app->documents,destination,changed ? copiedText : xuiCodeEditGetText(document->editor),
                                  &generated,source,(const char*)archive.raw,error);
    if (opened) (void)xideDocumentClose(business, 0, NULL);
    free(businessPath);
    free(businessText);
    xideTextFileClear(&archive);
    uidFree(copiedText);
    xideFormSourcesClear(&generated);
    if (snapshot) uidSnapshotDestroy(snapshot);
    return okay && xideEditorOpen(app, destination, error);
}

static int checkProjectForm(xide_app* app, const char* path, xide_model_error* error)
{
    char stem[XIDE_FORM_STEM_CAPACITY];
    if (!xideFormStem(path, stem)) return 1;
    xide_document* document = xideDocumentsFind(&app->documents, path);
    if (document && document->open && document->formView) return 1;
    if (xideDocumentsSourcesHeld(&app->documents))
        return formError(error, XIDE_MODEL_CONFLICT, "源码事务正在处理文件，暂时无法准备窗体构建。");

    uid_context* registry = NULL;
    uid_document* model = NULL;
    uid_snapshot* snapshot = NULL;
    xide_form_save_guard guard = {0};
    xide_text_file text = {0};
    xide_file_snapshot baseline, current;
    xide_form_sources sources = {0};
    xide_form_output outputs[2] = {{0}};
    int okay = (!xideFormSaveJournalPending(path) || guardFormSave(app, &guard, path, error)) &&
        xideFileSnapshotInspect(path, &baseline, error) && xideTextFileRead(path, &text, error);
    if (okay && (uidContextCreate(&registry) != UID_OK || uidRegisterBuiltins(registry) != UID_OK ||
        uidDocumentLoad(registry, text.text, strlen(text.text), &model) != UID_OK ||
        uidSnapshotCreate(model, &snapshot) != UID_OK || xideFormGenerate(snapshot, stem, &sources) != UID_OK))
        okay = formError(error, XIDE_MODEL_INVALID, "项目窗体无效。请打开窗体检查后重新构建。");
    if (okay && (!xideFileSnapshotInspect(path, &current, error) || !xideFileSnapshotEqual(&baseline, &current)))
        okay = formError(error, XIDE_MODEL_CONFLICT, "项目窗体在构建准备期间发生变化，请重试。");
    int prepared = okay &&
        prepareDesignerOutput(&outputs[0],app,path,stem,snapshot,sources.designer,sources.designer,error) &&
        xideFormOutputPrepare(&outputs[1], &app->documents, path, ".events.g.xl", sources.events, sources.events, error);
    if (prepared && (outputs[0].changed || outputs[1].changed)) {
        prepared = guardFormSave(app, &guard, path, error);
        if (prepared && (!xideFileSnapshotInspect(path, &current, error) || !xideFileSnapshotEqual(&baseline, &current)))
            prepared = formError(error, XIDE_MODEL_CONFLICT, "项目窗体在生成阶段发生变化，请重试。");
        if (prepared) prepared = xideFormSaveJournalPrepare(&guard, text.text, text.text, outputs, error);
    }
    okay = prepared && xideFormOutputWrite(&outputs[0], error) && xideFormOutputWrite(&outputs[1], error);
    if (prepared && guard.lock) {
        if (okay) (void)xideFormSaveJournalClear(&guard);
        else {
            int second = xideFormOutputRestore(&outputs[1]);
            int first = xideFormOutputRestore(&outputs[0]);
            if (first && second) (void)xideFormSaveJournalClear(&guard);
        }
    }
    for (int i = 0; i < 2; ++i) {
        if (outputs[i].applied) xideTasksInvalidateInput(app->tasks, outputs[i].path);
        xideFormOutputClear(&outputs[i]);
    }
    xideFormSaveGuardClose(&guard);
    xideTextFileClear(&text);
    xideFormSourcesClear(&sources);
    if (snapshot) uidSnapshotDestroy(snapshot);
    if (model) uidDocumentDestroy(model);
    if (registry) uidContextDestroy(registry);
    return okay;
}

int xideFormCheckProjectFile(xide_app* app, const char* path, xide_model_error* error)
{
    xerror* previous = xrtTakeError();
    int result = checkProjectForm(app, path, error);
    xrtSetErrorTake(previous);
    return result;
}

int xideFormViewUndo(xide_document* document, int redo)
{
    struct xide_form_view* view = document->formView;
    if (!view) return 0;
    if (uidEditorFlushPendingEdits(view->editor) == UID_OK) {
        if (redo && uidCanRedo(view->model)) (void)uidRedo(view->model);
        if (!redo && uidCanUndo(view->model)) (void)uidUndo(view->model);
    }
    xgeRenderRequest();
    return 1;
}

void xideFormViewsPoll(xide_app* app)
{
    for (size_t i = 0; i < app->documents.count; ++i) {
        xide_document* document = app->documents.items[i];
        struct xide_form_view* view = document->formView;
        if (!view) continue;
        if (!document->open || !xideFormViewPath(document->path)) {
            xideFormViewClose(app, document);
            continue;
        }
        if (!propertyEditorOpen(view) && uidDocumentRevision(view->model) == view->modelRevision &&
            document->revision != view->textRevision && document->revision != view->rejectedRevision) {
            if (createContents(app, document, view) != XUI_OK) {
                view->rejectedRevision = document->revision;
                xideMessageShow(app, "重新加载窗体", "无法读取修改后的窗体。当前画布保留上次成功加载的设计。", XUI_MSGBOX_ICON_ERROR);
            }
        }
        (void)uidEditorUpdate(view->editor);
        (void)synchronize(document, NULL);
        if (view->navigate) {
            view->navigate = 0;
            if (view->business->open && view->business->revision == view->businessRevision &&
                xideEditorShow(app, view->business) == XUI_OK) {
                xui_widget editor = view->business->editor;
                (void)xuiCodeSelectionGotoOffset(xuiCodeEditGetSelection(editor), xuiCodeEditGetDocument(editor), view->bodyOffset, 0);
                (void)xuiCodeEditEnsureCaretVisible(editor);
            }
        }
    }
    uid_editor* active = xideFormViewIsDesign(app->activeDocument) ? app->activeDocument->formView->editor : NULL;
    xui_widget children[] = {uidEditorToolbox(active), uidEditorTree(active), uidEditorInspector(active)};
    for (int i = 0; i < 3; ++i) {
        xui_widget host = app->panels[XIDE_FORM_TOOLBOX + i];
        if (!host) continue;
        xui_widget old = xuiWidgetGetFirstChild(host);
        if (old == children[i]) continue;
        int result = old ? xuiWidgetRemoveFromParent(old) : XUI_OK;
        if (result == XUI_OK && children[i]) result = xuiWidgetAddChild(host, children[i]);
        if (result != XUI_OK) app->frameError = result;
        (void)xuiWidgetInvalidate(host, XUI_WIDGET_DIRTY_LAYOUT);
    }
    xideWorkbenchPollLayout(app);
}

void xideFormViewClose(xide_app* app, xide_document* document)
{
    struct xide_form_view* view = document->formView;
    if (!view) return;
    if (document->window >= 0) (void)xuiDockPanelSetWindowClient(app->dock, document->window, document->editor);
    document->formView = NULL;
    destroy(view);
}

int xideFormViewsRestoreStacking(xui_widget root, xui_rect_t content, void* user)
{
    xide_app* app = user;
    (void)root;
    (void)content;
    for (size_t i = 0; i < app->documents.count; ++i) {
        xide_document* document = app->documents.items[i];
        if (!xideFormViewIsDesign(document)) continue;
        const struct xide_form_view* view = document->formView;
        if (!xuiWidgetGetEffectiveVisible(view->parent)) continue;
        int result = uidEditorRestoreStacking(view->editor);
        if (result) return result;
    }
    return XUI_OK;
}

void xideFormViewsAfterLayout(xide_app* app)
{
    for (size_t i = 0; i < app->documents.count; ++i) {
        xide_document* document = app->documents.items[i];
        struct xide_form_view* view = document->formView;
        if (!view) continue;
        int active = document == app->activeDocument && xideFormViewIsDesign(document);
        if (active) {
            xui_widget scroll = uidEditorScrollView(view->editor);
            if (!view->canvasActive && (view->canvasX || view->canvasY))
                (void)xuiScrollViewSetOffset(scroll, view->canvasX, view->canvasY);
            uidEditorAfterLayout(view->editor);
            xideFormBreadcrumbViewAfterLayout(view->breadcrumb);
            xideFormInputViewAfterLayout(view->inputs[XIDE_INPUT_TAGS]);
            xideFormMsgBoxViewAfterLayout(view->msgbox);
            xideFormToastViewAfterLayout(view->toast);
            xideFormPopupViewAfterLayout(view->popup);
            for (int part=0;part<UID_FILE_PARTS;++part)
                xideFormFileDialogViewAfterLayout(view->fileDialogs[part]);
            for (int part=UID_MESSAGE_ROWS;part<=UID_MESSAGE_FILE;++part)
                xideFormMessageViewAfterLayout(view->message[part]);
            (void)xuiScrollViewGetOffset(scroll, &view->canvasX, &view->canvasY);
        }
        view->canvasActive = active;
    }
}

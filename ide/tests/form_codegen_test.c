#include "designer/form_codegen.h"
#include "designer/form_legacy.h"
#include "designer/uid/uid_chart.h"
#include "designer/uid/uid_workflow.h"
#include "designer/uid/uid_table_edit_xui.h"
#include "xrt.h"
#include <stdio.h>
#include <string.h>

static int writeSource(const char* directory, const char* basename, const char* code)
{
    char path[4096];
    int length = snprintf(path, sizeof(path), "%s/%s", directory, basename);
    if (length < 0 || (size_t)length >= sizeof(path)) return 0;
    FILE* file = fopen(path, "wb");
    if (!file) return 0;
    size_t size = strlen(code);
    int written = fwrite(code, 1, size, file) == size;
    return fclose(file) == 0 && written;
}

static int testWidgetFactories(uid_context* context, const char* output)
{
    static const char* const names[] = {
        "circularProgress", "loading", "hotKeyInput", "curveEditor", "treeGrid",
        "transfer", "multiSelect", "treeSelect", "diffView"
    };
    uid_document *model=NULL, *copy=NULL;
    uid_snapshot *snapshot=NULL;
    xide_form_sources generated={0};
    char *json=NULL;
    size_t length=0;
    int ok=uidDocumentCreate(context,"Controls",&model)==UID_OK;
    for (size_t i=0; ok && i<sizeof(names)/sizeof(*names); ++i) {
        char type[64];
        uid_id id;
        snprintf(type,sizeof(type),"xui.%s",names[i]);
        ok=uidAddNode(model,type,uidDocumentRoot(model),"content",&id)==UID_OK;
        if (ok && !strcmp(type,"xui.diffView"))
            ok=uidSetProperty(model,id,"text.left",uidString("旧行\n\"内容\""))==UID_OK;
        if (ok && !strcmp(type,"xui.treeGrid"))
            ok=uidSetProperty(model,id,"behavior.cellSelection",uidBool(1))==UID_OK;
    }
    ok=ok && uidDocumentSerialize(model,&json,&length)==UID_OK &&
       uidDocumentLoad(context,json,length,&copy)==UID_OK &&
       uidSnapshotCreate(copy,&snapshot)==UID_OK &&
       xideFormGenerate(snapshot,"Controls",&generated)==UID_OK;
    for (size_t i=0; ok && i<sizeof(names)/sizeof(*names); ++i) {
        char call[64];
        snprintf(call,sizeof(call),"=ui.%s(",names[i]);
        ok=strstr(generated.designer,call)!=NULL;
    }
    ok=ok && strstr(generated.designer,"ui.treeGrid(c_int(0),c_int(1))") &&
       strstr(generated.designer,"旧行") && strstr(generated.designer,"内容");
    if (ok && output)
        ok=writeSource(output,"Controls.designer.xl",generated.designer) &&
           writeSource(output,"Controls.events.g.xl",generated.events) &&
           writeSource(output,"Controls.xform.json",json);
    xideFormSourcesClear(&generated);
    uidFree(json);
    if (snapshot) uidSnapshotDestroy(snapshot);
    if (copy) uidDocumentDestroy(copy);
    if (model) uidDocumentDestroy(model);
    if (!ok) fputs("form_codegen_test: XUI widget factory round-trip failed\n",stderr);
    return ok;
}

static int testDockMoveTransaction(uid_context* context)
{
    uid_document* model=NULL;
    uid_id dock,first,second;
    uid_node_info child;
    char *before=NULL,*after=NULL;
    const char windows[]="[{\"id\":7,\"title\":\"Replacement\",\"region\":0,\"active\":true,\"closable\":false}]";
    const uid_dock_window_move moves[]={{1,7},{2,7}};
    int okay=uidDocumentCreate(context,"DockMoveTransaction",&model)==UID_OK &&
        uidAddNode(model,"xui.dockPanel",uidDocumentRoot(model),"content",&dock)==UID_OK &&
        uidAddNode(model,"xui.label",dock,"window_1",&first)==UID_OK &&
        uidAddNode(model,"xui.label",dock,"window_2",&second)==UID_OK &&
        uidDocumentSerialize(model,&before,NULL)==UID_OK;
    if (okay) {
        uint64_t revision=uidDocumentRevision(model);
        okay=uidDockApplyWindows(model,dock,windows,moves,1)==UID_CONFLICT &&
            uidDocumentRevision(model)==revision && uidDocumentSerialize(model,&after,NULL)==UID_OK && !strcmp(before,after);
    }
    if (okay) okay=uidDockApplyWindows(model,dock,windows,moves,2)==UID_OK &&
        uidNodeGet(model,first,&child)==UID_OK && !strcmp(child.slot,"window_7") &&
        uidNodeGet(model,second,&child)==UID_OK && !strcmp(child.slot,"window_7") &&
        uidUndo(model)==UID_OK && uidNodeGet(model,first,&child)==UID_OK && !strcmp(child.slot,"window_1") &&
        uidNodeGet(model,second,&child)==UID_OK && !strcmp(child.slot,"window_2") &&
        uidRedo(model)==UID_OK && uidNodeGet(model,first,&child)==UID_OK && !strcmp(child.slot,"window_7");
    uidFree(before);
    uidFree(after);
    if (model) uidDocumentDestroy(model);
    if (okay) puts("DockPanel model transaction: incomplete remap rolls back, two sources apply and undo together.");
    return okay;
}

static int testHistoryCheckpoints(uid_context* context)
{
    const char pretty[]="[ { \"id\" : 3, \"enabled\" : true, \"text\" : \"Row\" } ]";
    uid_document* model=NULL;
    uid_id list=0,label=0;
    uid_value value;
    int okay=uidDocumentCreate(context,"HistoryCheckpoints",&model)==UID_OK &&
        uidAddNode(model,"xui.listView",uidDocumentRoot(model),"content",&list)==UID_OK &&
        uidAddNode(model,"xui.label",uidDocumentRoot(model),"content",&label)==UID_OK &&
        uidSetProperty(model,label,"text",uidString("original"))==UID_OK &&
        uidSetProperty(model,list,"items",uidArray(pretty))==UID_OK &&
        uidSetProperty(model,label,"text",uidString("一"))==UID_OK &&
        uidSetProperty(model,label,"text",uidString("second edit"))==UID_OK &&
        uidUndo(model)==UID_OK && uidGetProperty(model,label,"text",&value)==UID_OK && !strcmp(value.text,"一") &&
        uidGetProperty(model,list,"items",&value)==UID_OK && strcmp(value.text,pretty) && strstr(value.text,"Row") &&
        uidUndo(model)==UID_OK && uidGetProperty(model,label,"text",&value)==UID_OK && !strcmp(value.text,"original") &&
        uidRedo(model)==UID_OK && uidBegin(model,"Cancelled branch")==UID_OK &&
        uidSetProperty(model,label,"text",uidString("cancelled"))==UID_OK && uidCancel(model)==UID_OK &&
        uidRedo(model)==UID_OK && uidGetProperty(model,label,"text",&value)==UID_OK && !strcmp(value.text,"second edit") &&
        uidUndo(model)==UID_OK && uidSetProperty(model,label,"text",uidString("new branch"))==UID_OK && !uidCanRedo(model) &&
        uidUndo(model)==UID_OK && uidUndo(model)==UID_OK && uidGetProperty(model,label,"text",&value)==UID_OK && !strcmp(value.text,"original") &&
        uidRedo(model)==UID_OK && uidRedo(model)==UID_OK && uidGetProperty(model,label,"text",&value)==UID_OK && !strcmp(value.text,"new branch");
    if (model) uidDocumentDestroy(model);
    if (okay) puts("Form history retained checkpoints through JSON normalization, rollback and a new branch.");
    return okay;
}

static int testLegacySiblingOrder(uid_context* context)
{
    static const char legacy[] =
        "{\"format\":\"xui.uidesign\",\"version\":1,\"model\":{\"nodes\":["
        "{\"id\":8,\"parentId\":20,\"type\":\"label\",\"rect\":{\"x\":10,\"y\":10,\"w\":100,\"h\":30},"
        "\"text\":\"lower-before-parent\"},"
        "{\"id\":20,\"parentId\":0,\"type\":\"panel\",\"rect\":{\"x\":6,\"y\":8,\"w\":240,\"h\":160}},"
        "{\"id\":4,\"parentId\":20,\"type\":\"label\",\"rect\":{\"x\":10,\"y\":10,\"w\":100,\"h\":30},"
        "\"text\":\"upper-after-parent\"}]}}";
    uid_document* form=NULL;
    xide_form_sources generated={0};
    xide_model_error error={0};
    char* json=NULL;
    uid_node_info panel,lower,upper;
    uid_value lower_text,upper_text;
    int okay=xideLegacyFormConvert(legacy,sizeof(legacy)-1,"LegacySiblingOrder",&json,&generated,&error) &&
        uidDocumentLoad(context,json,strlen(json),&form)==UID_OK &&
        uidNodeAt(form,1,&panel)==UID_OK && !strcmp(panel.type,"xui.panel") &&
        uidNodeAt(form,2,&lower)==UID_OK && uidNodeAt(form,3,&upper)==UID_OK &&
        lower.parent==panel.id && upper.parent==panel.id &&
        uidGetProperty(form,lower.id,"text",&lower_text)==UID_OK && !strcmp(lower_text.text,"lower-before-parent") &&
        uidGetProperty(form,upper.id,"text",&upper_text)==UID_OK && !strcmp(upper_text.text,"upper-after-parent");
    if (okay) {
        const char* first=strstr(generated.designer,"\"lower-before-parent\"");
        const char* second=strstr(generated.designer,"\"upper-after-parent\"");
        okay=first && second && first<second;
    }
    if (form) uidDocumentDestroy(form);
    uidFree(json);
    xideFormSourcesClear(&generated);
    if (okay) puts("Legacy sibling order preserved in the saved model and generated control creation.");
    else fprintf(stderr,"Legacy sibling order migration failed: %s\n",error.message);
    return okay;
}

static int testLegacyGraphCollections(uid_context* context)
{
    static const char legacy[] =
        "{\"format\":\"xui.uidesign\",\"version\":1,\"model\":{\"nodes\":["
        "{\"id\":1,\"parentId\":0,\"type\":\"flow_graph\",\"rect\":{\"x\":0,\"y\":0,\"w\":240,\"h\":160}},"
        "{\"id\":2,\"parentId\":0,\"type\":\"workflow\",\"rect\":{\"x\":245,\"y\":0,\"w\":240,\"h\":160},"
        "\"properties\":[{\"id\":\"data.nodeTypes\",\"value\":\"\"}]},"
        "{\"id\":3,\"parentId\":0,\"type\":\"workflow\",\"rect\":{\"x\":0,\"y\":165,\"w\":240,\"h\":160},"
        "\"properties\":["
        "{\"id\":\"data.nodeTypes\",\"value\":\"custom|Custom type|Flow||out|1|User type\"},"
        "{\"id\":\"data.nodes\",\"value\":\"custom|custom_entry|Custom entry|30|40|150|86\"},"
        "{\"id\":\"data.variables\",\"value\":\"customer|Customer|string|workflow|Ada\"}]},"
        "{\"id\":4,\"parentId\":0,\"type\":\"workflow\",\"rect\":{\"x\":245,\"y\":165,\"w\":240,\"h\":160},"
        "\"properties\":[{\"id\":\"data.nodes\",\"value\":\"start|entry|Entry|30|40|150|86\"}]}]}}";
    uid_document* form=NULL;
    xui_flow_graph flow=NULL;
    xui_workflow empty_workflow=NULL,custom_workflow=NULL,implicit_workflow=NULL;
    char* json=NULL;
    xide_form_sources generated={0};
    xide_model_error error={0};
    uid_node_info empty_flow,empty,custom,implicit;
    xui_workflow_variable_desc_t variable={.iSize=sizeof(variable)};
    xstrview default_value={0};
    int okay=xideLegacyFormConvert(legacy,sizeof(legacy)-1,"LegacyGraphCollections",&json,&generated,&error) &&
        uidDocumentLoad(context,json,strlen(json),&form)==UID_OK &&
        uidNodeAt(form,1,&empty_flow)==UID_OK && uidNodeAt(form,2,&empty)==UID_OK &&
        uidNodeAt(form,3,&custom)==UID_OK && uidNodeAt(form,4,&implicit)==UID_OK &&
        uidGraphBuild(form,empty_flow.id,NULL,1.0f,&flow)==UID_OK &&
        xuiFlowGraphGetNodeCount(flow)==0 && xuiFlowGraphGetEdgeCount(flow)==0 &&
        xuiFlowGraphGetDiagnosticCount(flow)==0 &&
        uidWorkflowBuild(form,empty.id,NULL,1.0f,&empty_workflow)==UID_OK &&
        xuiWorkflowGetNodeTypeCount(empty_workflow)==0 && xuiWorkflowGetNodeCount(empty_workflow)==0 &&
        xuiWorkflowGetVariableCount(empty_workflow)==0 &&
        uidWorkflowBuild(form,custom.id,NULL,1.0f,&custom_workflow)==UID_OK &&
        xuiWorkflowGetNodeTypeCount(custom_workflow)==1 && xuiWorkflowGetNodeCount(custom_workflow)==1 &&
        xuiWorkflowGetVariableCount(custom_workflow)==1 &&
        xuiFlowGraphFindNode(xuiWorkflowGetGraph(custom_workflow),"custom_entry")==0 &&
        xuiFlowGraphGetEdgeCount(xuiWorkflowGetGraph(custom_workflow))==0 &&
        xuiWorkflowGetVariable(custom_workflow,0,&variable)==XUI_OK &&
        xrtValueGetString(variable.pDefaultValue,&default_value) && default_value.Size==3 &&
        !memcmp(default_value.Data,"Ada",3) &&
        uidWorkflowBuild(form,implicit.id,NULL,1.0f,&implicit_workflow)==UID_OK &&
        xuiWorkflowGetNodeCount(implicit_workflow)==1 && xuiWorkflowGetVariableCount(implicit_workflow)==0 &&
        xuiFlowGraphFindNode(xuiWorkflowGetGraph(implicit_workflow),"entry")==0 &&
        xuiFlowGraphGetEdgeCount(xuiWorkflowGetGraph(implicit_workflow))==0 &&
        strstr(generated.designer,"\"custom_entry\"") && strstr(generated.designer,"addVariable(\"customer\"") &&
        !strstr(generated.designer,"\"e_start_llm\"");
    if (implicit_workflow) xuiWorkflowDestroy(implicit_workflow);
    if (custom_workflow) xuiWorkflowDestroy(custom_workflow);
    if (empty_workflow) xuiWorkflowDestroy(empty_workflow);
    if (flow) xuiFlowGraphDestroy(flow);
    if (form) uidDocumentDestroy(form);
    uidFree(json);
    xideFormSourcesClear(&generated);
    if (okay) puts("Legacy graph collections: empty graphs and custom workflow preserved in model, native graph and generated source.");
    else fprintf(stderr,"Legacy graph collection migration failed: %s\n",error.message);
    return okay;
}

static int testCollectionValidation(uid_context *context)
{
    uid_document *form=NULL;
    uid_id code, workflow;
    char *before=NULL,*after=NULL;
    const uid_value scalarRows=uidArray("[\"invalid row\"]");
    if (uidDocumentCreate(context,"CollectionValidation",&form)!=UID_OK) return 0;
    uid_id root=uidDocumentRoot(form);
    int okay=uidAddNode(form,"xui.codeEdit",root,"content",&code)==UID_OK &&
        uidAddNode(form,"xui.workflow",root,"content",&workflow)==UID_OK &&
        uidDocumentSerialize(form,&before,NULL)==UID_OK;
    if (okay) {
        uint64_t revision=uidDocumentRevision(form);
        const uid_change changes[]={
            {code,"data.margins",uidArray("[{\"id\":31,\"kind\":1,\"width\":48}]")},
            {code,"data.menuTitles",scalarRows},
        };
        okay=uidSetProperty(form,code,"data.margins",scalarRows)==UID_INVALID &&
            uidSetProperty(form,workflow,"data.diagnostics",scalarRows)==UID_INVALID &&
            uidSetProperty(form,workflow,"data.nodeTypes",scalarRows)==UID_INVALID &&
            uidSetProperties(form,changes,(int)(sizeof(changes)/sizeof(*changes)))==UID_INVALID &&
            uidDocumentRevision(form)==revision && uidDocumentSerialize(form,&after,NULL)==UID_OK &&
            !strcmp(before,after);
    }
    uidFree(before);
    uidFree(after);
    uidDocumentDestroy(form);
    if (okay) puts("CodeEdit and Workflow reject malformed rows without changing the form or history.");
    return okay;
}

static int testChartViewportTransaction(uid_context *context)
{
    uid_document *form=NULL;
    uid_id chart;
    char *before=NULL,*after=NULL;
    const double original[]={0,10,0,10}, translated[]={20.25,30.5,45.125,60.75};
    const double invalid[]={0,10,20,20}, tooLarge[]={0,10,20,UID_CHART_COORD_LIMIT*2};
    int okay=uidDocumentCreate(context,"ChartViewportTransaction",&form)==UID_OK &&
        uidAddNode(form,"xui.chart",uidDocumentRoot(form),"content",&chart)==UID_OK &&
        uidChartSetViewport(form,chart,0,1,original)==UID_OK &&
        uidDocumentSerialize(form,&before,NULL)==UID_OK;
    if (okay) {
        uint64_t revision=uidDocumentRevision(form);
        okay=uidChartSetViewport(form,chart,1,1,invalid)==UID_INVALID &&
            uidChartSetViewport(form,chart,0,1,tooLarge)==UID_INVALID &&
            uidChartSetViewport(form,chart,0,1,original)==UID_OK &&
            uidDocumentRevision(form)==revision && uidDocumentSerialize(form,&after,NULL)==UID_OK &&
            !strcmp(before,after) &&
            uidChartSetViewport(form,chart,0,1,translated)==UID_OK;
    }
    if (okay) {
        uid_chart_style style=uidChartStyle(form,chart);
        okay=style.useViewRange && style.minX==20.25 && style.maxX==30.5 && style.minY==45.125 && style.maxY==60.75 &&
            uidUndo(form)==UID_OK;
        if (okay) {
            style=uidChartStyle(form,chart);
            okay=style.useViewRange && style.minX==0 && style.maxX==10 && style.minY==0 && style.maxY==10;
        }
    }
    uidFree(before);
    uidFree(after);
    if (form) uidDocumentDestroy(form);
    if (okay) puts("Chart coordinates move in one undoable transaction and roll back invalid input.");
    return okay;
}

int main(int argc, char** argv)
{
    uid_context* context = NULL;
    uid_document* document = NULL;
    uid_document* reopened = NULL;
    uid_snapshot* first = NULL;
    uid_snapshot* second = NULL;
    char* json = NULL;
    size_t size = 0;
    xide_form_sources before = {0}, after = {0};
    const char title[] = "设计属性：\"按钮\" | 第一行\n第二行\\";
    uid_id button = 0, panel = 0, label = 0, input = 0, check = 0, split = 0, list = 0, grid = 0, dock = 0;
    uid_id separator = 0, slider = 0, range = 0, scroll = 0;
    uid_id multiSplit = 0;
    uid_id hyperlink = 0;
    uid_id widget = 0, scrollView = 0, scrollFrame = 0, table = 0, tree = 0, emptyTree = 0;
    uid_id tabs=0, accordion=0, sectionChild=0;
    uid_id window=0, windowChild=0;
    uid_id listWithFallback=0;
    uid_list_rows rows = {.count = 2, .items = {{2, 0, "禁用 | first", UID_LIST_UNSELECTED},
        {1, 1, "启用 \"second\"", UID_LIST_SELECTED}}};
    char* listItems = NULL;
    uid_table_columns columns = {.count = 2, .items = {
        {.id=17,.width=132.5,.type=UID_COLUMN_TEXT,.resizable=1,.title="备注 | \"文档\"",.key="note_key",
         .align=2,.has_limits=1,.minimum=32,.maximum=156.5,.has_style=1,
         .background=0xF6F3E7FFu,.text_color=0x203040FFu,.grid_color=0xAABBCCFFu,
         .editor={.present=UID_EDIT_MIN|UID_EDIT_MAX|UID_EDIT_PRECISION,.minimum=2,.maximum=90,.precision=2}},
        {.id=6,.width=86,.type=UID_COLUMN_CHECKBOX,.title="启用",.hidden=1}}};
    char* tableColumns = NULL;
    uid_table_rows tableRows = {.count=1,.items={{9,2,{{6,"true"},{17,"中文, | \"内容\""}}}}};
    char* tableData = NULL;
    uid_table_merges tableMerges = {.count=1,.items={{0,0,1,2,1}}};
    char* tableSpans = NULL;
    uid_split_panes panes = {.count=3,.items={
        {41,UID_SPLIT_GROW,2,0,32,0,"Left"}, {63,UID_SPLIT_FIXED,1,94,40,180,"Middle"},
        {22,UID_SPLIT_GROW,3,0,60,0,"Right | 文本"}}};
    char* splitPanes = NULL;
    int64_t date=0, clock=0, span=0;
    char dateText[40]={0};
    int datesOkay=uidTableEditorParseDate("2026-09-17",XUI_DATE_PICKER_MODE_DATE,&date) &&
        uidTableEditorParseDate("15:20:01",XUI_DATE_PICKER_MODE_TIME,&clock) && clock==55201000 &&
        uidTableEditorParseSpan("1d, 2h",&span) && span==93600000;
    uidTableEditorFormatDate(date,XUI_DATE_PICKER_MODE_DATE,dateText,sizeof(dateText));
    uid_tree_items nodes;
    int treeOkay=uidTreeItemsRead("[{\"id\":7,\"parent\":0,\"text\":\"子节点\"},{\"id\":9,\"text\":\"同级\"},"
        "{\"id\":0,\"text\":\"节点 | \\\"内容\\\"\\n第二行\"}]",&nodes)==UID_OK &&
        nodes.count==3 && nodes.items[2].id==7 && uidTreeDepth(&nodes,2)==1 &&
        uidTreeMoveItem(&nodes,0,7,-1)==UID_CONFLICT &&
        uidTreeMoveItem(&nodes,0,-1,9)==UID_OK && nodes.items[0].id==0 && nodes.items[1].id==7;
    char* treeNodes=NULL;
    if (treeOkay) treeOkay=uidTreeItemsWrite(&nodes,&treeNodes)==UID_OK;
    uidTreeItemsClear(&nodes);
    int okay =
        datesOkay && treeOkay && !strcmp(dateText,"2026-09-17") && uidContextCreate(&context) == UID_OK &&
        uidRegisterBuiltins(context) == UID_OK && testWidgetFactories(context,argc==2 ? argv[1] : NULL) &&
        testDockMoveTransaction(context) && testLegacySiblingOrder(context) &&
        testHistoryCheckpoints(context) && testLegacyGraphCollections(context) && testCollectionValidation(context) && testChartViewportTransaction(context) &&
        uidDocumentCreate(context, "MainForm", &document) == UID_OK &&
        uidAddNode(document, "xui.button", uidDocumentRoot(document), "content", &button) == UID_OK &&
        uidSetProperty(document, button, "x", uidNumber(24)) == UID_OK &&
        uidSetProperty(document, button, "y", uidNumber(24)) == UID_OK &&
        uidSetProperty(document, button, "text", uidString(title)) == UID_OK &&
        uidSetBinding(document, button, "click", "on_button1_click") == UID_OK &&
        uidAddNode(document, "xui.panel", uidDocumentRoot(document), "content", &panel) == UID_OK &&
        uidSetProperty(document, panel, "x", uidNumber(240)) == UID_OK &&
        uidAddNode(document, "xui.label", panel, "content", &label) == UID_OK &&
        uidAddNode(document, "xui.input", panel, "content", &input) == UID_OK &&
        uidSetProperty(document, input, "y", uidNumber(40)) == UID_OK &&
        uidSetBinding(document, input, "textChanged", "on_input1_textChanged") == UID_OK &&
        uidAddNode(document, "xui.checkbox", panel, "content", &check) == UID_OK &&
        uidSetProperty(document, check, "y", uidNumber(80)) == UID_OK &&
        uidSetProperty(document, check, "checked", uidBool(1)) == UID_OK &&
        uidSetBinding(document, check, "checkedChanged", "on_checkBox1_checkedChanged") == UID_OK &&
        uidAddNode(document, "xui.splitLayout", uidDocumentRoot(document), "content", &split) == UID_OK &&
        uidSetProperty(document, split, "y", uidNumber(180)) == UID_OK &&
        uidSetProperty(document, split, "firstPanePercent", uidNumber(65)) == UID_OK &&
        uidAddNode(document, "xui.label", split, "pane1", &label) == UID_OK &&
        uidAddNode(document, "xui.label", split, "pane2", &label) == UID_OK &&
        uidAddNode(document, "xui.listView", uidDocumentRoot(document), "content", &list) == UID_OK &&
        uidSetProperty(document, list, "x", uidNumber(400)) == UID_OK &&
        uidListRowsWrite(&rows, &listItems) == UID_OK &&
        uidSetProperty(document, list, "items", uidArray(listItems)) == UID_OK &&
        uidSetProperty(document,list,"behavior.selectionMode",uidNumber(1))==UID_OK &&
        uidSetProperty(document,list,"behavior.repeatSelect",uidBool(1))==UID_OK &&
        uidSetProperty(document,list,"behavior.scrollbarMode",uidNumber(1))==UID_OK &&
        uidSetProperty(document,list,"metrics.itemHeight",uidNumber(32.5))==UID_OK &&
        uidSetProperty(document,list,"metrics.padding",uidNumber(0))==UID_OK &&
        uidSetProperty(document,list,"appearance.selectedColor",uidColor(0x21477500u))==UID_OK &&
        uidSetProperty(document,list,"value.scrollY",uidNumber(21.5))==UID_OK &&
        uidSetProperty(document,list,"data.selected",uidNumber(0.5))==UID_INVALID &&
        uidSetBinding(document, list, "selectionChanged", "on_list1_selectionChanged") == UID_OK &&
        uidAddNode(document,"xui.listView",uidDocumentRoot(document),"content",&listWithFallback)==UID_OK &&
        uidSetProperty(document,listWithFallback,"items",uidArray(
            "[{\"id\":20,\"enabled\":true,\"text\":\"old\"},{\"id\":21,\"enabled\":true,\"text\":\"fallback\"}]"))==UID_OK &&
        uidSetProperty(document,listWithFallback,"data.selected",uidNumber(1))==UID_OK &&
        uidAddNode(document, "xui.tableGrid", uidDocumentRoot(document), "content", &grid) == UID_OK &&
        uidSetProperty(document, grid, "y", uidNumber(370)) == UID_OK &&
        uidTableColumnsWrite(&columns, &tableColumns) == UID_OK &&
        uidSetProperty(document, grid, "columns", uidArray(tableColumns)) == UID_OK &&
        uidTableRowsWrite(&tableRows,&tableData) == UID_OK &&
        uidSetProperty(document,grid,"rows",uidArray(tableData)) == UID_OK &&
        uidSetProperty(document,grid,"editorConfigs",uidArray("["
            "{\"row\":9,\"column\":17,\"type\":1,\"minimum\":4,\"maximum\":50,\"step\":0.25,\"nullable\":false},"
            "{\"column\":6,\"type\":8,\"choices\":[{\"text\":\"项 | A\",\"value\":17,\"enabled\":false}],\"selected\":0,\"useValue\":true,\"selectedValue\":17},"
            "{\"type\":9,\"alpha\":false,\"palette\":[287454207]},"
            "{\"type\":5,\"dateMode\":3,\"dateMinimum\":63713433600000,\"dateMaximum\":64029052800000,\"seconds\":true,\"span\":86400000,\"dateFormat\":\"yyyy/mm/dd\",\"rangeSeparator\":\" 至 \"},"
            "{\"type\":12,\"action\":\"选择图片\",\"fileFilter\":\"*.png\"}]")) == UID_OK &&
        uidSetProperty(document,grid,"editorConfigs",uidArray("[{\"minimum\":40,\"maximum\":2}]")) == UID_INVALID &&
        uidTableMergesWrite(&tableMerges,&tableSpans) == UID_OK &&
        uidSetProperty(document,grid,"merges",uidArray(tableSpans)) == UID_OK &&
        uidSetProperty(document,grid,"merges",uidArray("[{\"row\":0,\"column\":0,\"rows\":1,\"columns\":2,\"enabled\":true},"
            "{\"row\":0,\"column\":1,\"rows\":1,\"columns\":2,\"enabled\":true}]")) == UID_CONFLICT &&
        uidAddNode(document, "xui.tableView", uidDocumentRoot(document), "content", &table) == UID_OK &&
        uidSetProperty(document,table,"columns",uidArray(tableColumns)) == UID_OK &&
        uidSetProperty(document,table,"rows",uidArray(tableData)) == UID_OK &&
        uidSetProperty(document,table,"merges",uidArray(tableSpans)) == UID_OK &&
        uidSetProperty(document,table,"rowStyles",uidArray("[{\"row\":9,\"height\":40.5,\"selected\":true,\"background\":287454207}]")) == UID_OK &&
        uidSetProperty(document,table,"cellStyles",uidArray("[{\"row\":9,\"column\":17,\"type\":3,\"tooltip\":\"备注 | 提示\",\"invalid\":true}]")) == UID_OK &&
        uidSetProperty(document,grid,"cellStyles",uidArray("[{\"row\":9,\"column\":17},{\"row\":9,\"column\":17}]")) == UID_CONFLICT &&
        uidSetProperty(document,table,"appearance.headerColor",uidColor(0xC3D2E1FFu)) == UID_OK &&
        uidAddNode(document, "xui.dockPanel", uidDocumentRoot(document), "content", &dock) == UID_OK &&
        uidSetProperty(document, dock, "x", uidNumber(340)) == UID_OK &&
        uidSetProperty(document, dock, "y", uidNumber(158)) == UID_OK &&
        uidSetProperty(document, dock, "leftPercent", uidNumber(33)) == UID_OK &&
        uidSetProperty(document,dock,"data.regions",uidArray("[{\"region\":1,\"mode\":1,\"size\":140},"
            "{\"region\":1,\"mode\":1,\"size\":130}]"))==UID_CONFLICT &&
        uidSetProperty(document,dock,"data.regions",uidArray("[{\"region\":1,\"mode\":0,\"size\":1.5}]"))==UID_INVALID &&
        uidSetProperty(document,dock,"data.regions",uidArray("[{\"region\":2,\"mode\":1,\"size\":137.5}]"))==UID_OK &&
        uidSetProperty(document,dock,"data.menuTitles",uidArray("[{\"id\":1,\"text\":\"浮动 | \\\"窗格\\\"\"}]"))==UID_OK &&
        uidSetProperty(document,dock,"data.tooltips",uidArray("[{\"id\":4,\"text\":\"更多 | 标签\"}]"))==UID_OK &&
        uidSetProperty(document,dock,"metrics.tabMinWidth",uidNumber(205))==UID_OK &&
        uidSetProperty(document,dock,"appearance.autoHideHoverColor",uidColor(0x4A668800u))==UID_OK &&
        uidAddNode(document, "xui.label", dock, "window_2", &label) == UID_OK &&
        uidSetProperty(document, dock, "windows", uidArray("[]")) == UID_CONFLICT &&
        uidAddNode(document, "xui.separator", uidDocumentRoot(document), "content", &separator) == UID_OK &&
        uidSetProperty(document, separator, "behavior.lineStyle", uidNumber(1.5)) == UID_INVALID &&
        uidSetProperty(document, separator, "behavior.lineStyle", uidNumber(2)) == UID_OK &&
        uidSetProperty(document, separator, "appearance.color", uidColor(0x274169E0u)) == UID_OK &&
        uidAddNode(document, "xui.slider", uidDocumentRoot(document), "content", &slider) == UID_OK &&
        uidSetProperty(document, slider, "value.value", uidNumber(32.5)) == UID_OK &&
        uidSetBinding(document, slider, "valueChanged", "on_slider1_valueChanged") == UID_OK &&
        uidAddNode(document, "xui.rangeSlider", uidDocumentRoot(document), "content", &range) == UID_OK &&
        uidSetProperty(document, range, "value.minInterval", uidNumber(5)) == UID_OK &&
        uidSetProperty(document, range, "value.maxInterval", uidNumber(3)) == UID_INVALID &&
        uidSetProperty(document, range, "value.maxInterval", uidNumber(30)) == UID_OK &&
        uidEventArgumentKind(uidFindEvent(context,"xui.rangeSlider","valueChanged"),1) == UID_NUMBER &&
        uidSetBinding(document,range,"valueChanged","on_rangeSlider1_valueChanged") == UID_OK &&
        uidAddNode(document, "xui.scrollBar", uidDocumentRoot(document), "content", &scroll) == UID_OK &&
        uidSetProperty(document, scroll, "behavior.buttonMode", uidNumber(2)) == UID_OK &&
        uidAddNode(document,"xui.hyperlink",uidDocumentRoot(document),"content",&hyperlink) == UID_OK &&
        uidSetProperty(document,hyperlink,"text.wrapMode",uidNumber(1)) == UID_OK &&
        uidSetProperty(document,hyperlink,"text.hoverUnderline",uidBool(0)) == UID_OK &&
        uidSetProperty(document,hyperlink,"appearance.hoverTextColor",uidColor(0x2060B0FFu)) == UID_OK &&
        uidSetBinding(document,hyperlink,"click","on_hyperlink1_click") == UID_OK &&
        uidAddNode(document, "xui.splitLayout", uidDocumentRoot(document), "content", &multiSplit) == UID_OK &&
        uidSplitPanesWrite(&panes, &splitPanes) == UID_OK &&
        uidSetProperty(document, multiSplit, "panes", uidArray(splitPanes)) == UID_OK &&
        uidSetProperty(document, multiSplit, "metrics.dividerVisualSize", uidNumber(5)) == UID_OK &&
        uidAddNode(document, "xui.label", multiSplit, "pane22", &label) == UID_OK &&
        uidSetProperty(document, multiSplit, "panes", uidArray("[]")) == UID_CONFLICT &&
        uidAddNode(document,"xui.widget",uidDocumentRoot(document),"content",&widget) == UID_OK &&
        uidSetProperty(document,widget,"appearance.borderColor",uidColor(0x255B7AFFu)) == UID_OK &&
        uidAddNode(document,"xui.scrollView",widget,"content",&scrollView) == UID_OK &&
        uidAddNode(document,"xui.scrollFrame",scrollView,"content",&scrollFrame) == UID_OK &&
        uidAddNode(document,"xui.label",scrollFrame,"pane1",&label) == UID_INVALID &&
        uidAddNode(document,"xui.label",scrollFrame,"content",&label) == UID_OK &&
        uidSetProperty(document,scrollView,"metrics.contentWidth",uidNumber(640)) == UID_OK &&
        uidSetProperty(document,scrollView,"value.offsetX",uidNumber(37)) == UID_OK &&
        uidSetProperty(document,scrollView,"appearance.trackColor",uidColor(0)) == UID_OK &&
        uidSetProperty(document,scrollFrame,"behavior.contentDrag",uidBool(1)) == UID_OK &&
        uidSetProperty(document,scrollFrame,"behavior.policyY",uidNumber(2)) == UID_OK &&
        uidSetBinding(document,scrollView,"offsetChanged","on_scrollView1_offsetChanged") == UID_OK &&
        uidSetBinding(document,scrollFrame,"offsetChanged","on_scrollFrame1_offsetChanged") == UID_OK &&
        uidSetBinding(document,split,"dividerChanged","on_split1_dividerChanged") == UID_OK &&
        uidAddNode(document,"xui.treeView",uidDocumentRoot(document),"content",&tree) == UID_OK &&
        uidSetProperty(document,tree,"nodes",uidArray(treeNodes)) == UID_OK &&
        uidSetProperty(document,tree,"nodes",uidArray("[{\"id\":0,\"text\":\"A\"},{\"id\":0,\"text\":\"B\"}]")) == UID_CONFLICT &&
        uidSetProperty(document,tree,"nodes",uidArray("[{\"id\":0,\"parent\":3,\"text\":\"A\"},{\"id\":3,\"parent\":0,\"text\":\"B\"}]")) == UID_CONFLICT &&
        uidSetProperty(document,tree,"data.selected",uidNumber(0.5)) == UID_INVALID &&
        uidSetProperty(document,tree,"data.selected",uidNumber(0)) == UID_OK &&
        uidSetProperty(document,tree,"value.scrollY",uidNumber(9.5)) == UID_OK &&
        uidSetProperty(document,tree,"appearance.checkColor",uidColor(0x317ED600u)) == UID_OK &&
        uidSetBinding(document,tree,"selectionChanged","on_tree1_selectionChanged") == UID_OK &&
        uidAddNode(document,"xui.treeView",uidDocumentRoot(document),"content",&emptyTree) == UID_OK &&
        uidSetProperty(document,emptyTree,"nodes",uidArray("[]")) == UID_OK &&
        uidAddNode(document,"xui.tabs",uidDocumentRoot(document),"content",&tabs)==UID_OK &&
        uidSetProperty(document,tabs,"pages",uidArray("[{\"id\":8,\"title\":\"图标 | 预览\",\"icon\":\"assets/icon.png\","
            "\"dirty\":true,\"iconX\":-1.75,\"iconY\":1.875,\"iconWidth\":3.75,\"iconHeight\":2.5}]"))==UID_OK &&
        uidSetProperty(document,tabs,"pages",uidArray("[{\"id\":8,\"title\":\"图标 | 预览\",\"iconWidth\":-0.25}]"))==UID_INVALID &&
        uidSetProperty(document,tabs,"pages",uidArray("[{\"id\":8,\"title\":\"A\"},{\"id\":8,\"title\":\"B\"}]"))==UID_CONFLICT &&
        uidAddNode(document,"xui.accordion",tabs,"section_8",&accordion)==UID_OK &&
        uidSetProperty(document,accordion,"sections",uidArray("[{\"id\":14,\"title\":\"组\",\"value\":-88,\"expanded\":true}]"))==UID_OK &&
        uidAddNode(document,"xui.label",accordion,"section_14",&sectionChild)==UID_OK &&
        uidSetProperty(document,sectionChild,"name",uidString("insideAccordion"))==UID_OK &&
        uidSetProperty(document,accordion,"sections",uidArray("[]"))==UID_CONFLICT &&
        uidSetBinding(document,tabs,"selectionChanged","on_tabs1_selectionChanged")==UID_OK &&
        uidSetBinding(document,accordion,"sectionChanged","on_accordion1_sectionChanged")==UID_OK &&
        uidAddNode(document,"xui.window",uidDocumentRoot(document),"content",&window)==UID_OK &&
        uidSetProperty(document,window,"text.title",uidString("预览 | \"窗口\""))==UID_OK &&
        uidSetProperty(document,window,"behavior.open",uidBool(0))==UID_OK &&
        uidSetProperty(document,window,"behavior.resizeEdges",uidNumber(9.5))==UID_INVALID &&
        uidSetProperty(document,window,"behavior.resizeEdges",uidNumber(0))==UID_OK &&
        uidSetProperty(document,window,"metrics.titleBarHeight",uidNumber(0))==UID_OK &&
        uidSetProperty(document,window,"metrics.resizeGrip",uidNumber(1))==UID_OK &&
        uidSetProperty(document,window,"metrics.iconSize",uidNumber(0))==UID_OK &&
        uidSetProperty(document,window,"behavior.collapsed",uidBool(1))==UID_OK &&
        uidSetProperty(document,window,"data.iconSource",uidString("assets/icon.png"))==UID_OK &&
        uidAddNode(document,"xui.label",window,"pane1",&windowChild)==UID_INVALID &&
        uidAddNode(document,"xui.label",window,"content",&windowChild)==UID_OK &&
        uidSetProperty(document,windowChild,"name",uidString("insideWindow"))==UID_OK &&
        uidSetBinding(document,window,"close","on_window1_close")==UID_OK &&
        uidSnapshotCreate(document, &first) == UID_OK &&
        xideFormGenerate(first, "MainForm", &before) == UID_OK &&
        uidDocumentSerialize(document, &json, &size) == UID_OK &&
        uidDocumentLoad(context, json, size, &reopened) == UID_OK &&
        uidSnapshotCreate(reopened, &second) == UID_OK &&
        xideFormGenerate(second, "MainForm", &after) == UID_OK;
    const char* listAttached = okay ? strstr(after.designer, "assert root.addChild(control_list1)==0") : NULL;
    const char* initialLayout = listAttached ? strstr(listAttached, "assert ui.layout()==0") : NULL;
    okay = okay && initialLayout &&
        strstr(initialLayout, "assert self.control_list1.setScroll(c_float(21.5))==0") &&
        strcmp(before.designer, after.designer) == 0 &&
        strcmp(before.events, after.events) == 0 &&
        strstr(after.designer, "按钮\\\" | 第一行\\n第二行\\\\") &&
        strstr(after.designer, "func createFormControl_panel1(") &&
        strstr(after.designer, "self.control_panel1,self.control_label1,self.control_input1,self.control_checkBox1=createFormControl_panel1(") &&
        strstr(after.designer, "control_panel1.addChild(control_label1)") &&
        strstr(after.designer, "control_split1.setPaneWeight(c_int(0),c_float(65))") &&
        strstr(after.designer, "control_split1.addPaneChild(c_int(0),control_label2)") &&
        strstr(after.designer, "control_split1.addPaneChild(c_int(1),control_label3)") &&
        strstr(after.designer, "control_split2.setPaneFixedSize(c_int(1),c_float(94))") &&
        strstr(after.designer, "control_split2.setDividerMetrics(c_float(3),c_float(5),c_float(12))") &&
        strstr(after.designer, "control_split2.addPaneChild(c_int(2),control_label5)") &&
        strstr(json, "\"id\":\"items\",\"kind\":5,\"value\":[{") &&
        strstr(after.designer, "control_list1.setEnabledItems([c_int(0), c_int(1)])") &&
        strstr(after.designer,"control_list1.setSelectionMode(c_int(1))") &&
        strstr(after.designer,"control_list1.setNotifyRepeatSelect(c_int(1))") &&
        strstr(after.designer,"control_list1.setScrollbarMode(xui.XUI_SCROLLBAR_MODE_COMPACT)") &&
        strstr(after.designer,"control_list1.setItemSelected(c_int(1),c_int(1))") &&
        strstr(after.designer,"control_list1.setMetrics(c_float(32.5), c_float(0), c_float(1))") &&
        strstr(after.designer,"c_uint(0x21477500)") &&
        strstr(after.designer,"control_list2.setItemSelected(c_int(1),c_int(1))") &&
        strstr(after.events, "on_list1_selectionChanged(form,sender,value)") &&
        strstr(json, "\"id\":\"columns\",\"kind\":5,\"value\":[{") &&
        strstr(after.designer, "column_grid1_17.fWidth=c_float(132.5)") &&
        strstr(after.designer, "column_grid1_17.fMaxWidth=c_float(156.5)") &&
        strstr(after.designer, "column_grid1_17.iAlign=c_int(2)") &&
        strstr(after.designer, "column_grid1_17.iBackgroundColor=c_uint(0xF6F3E7FF)") &&
        strstr(after.designer, "column_grid1_6.bVisible=c_int(0)") &&
        strstr(after.designer, "column_ids_table1=[\"note_key\", \"column_6\"]") &&
        strstr(after.designer, "table_colors_table1.iHeaderColor=c_uint(0xC3D2E1FF)") &&
        strstr(after.designer, "control_table1.setAdapter(func") &&
        strstr(after.designer, "row_style_table1_0.fHeight=c_float(40.5)") &&
        strstr(after.designer, "control_table1.setRows(row_styles_table1)") &&
        strstr(after.designer, "cell.setTooltip(\"备注 | 提示\")") &&
        strstr(after.designer, "cell.iType=xui.XUI_TABLE_CELL_TYPE_INT") &&
        strstr(after.designer, "cell.bInvalid=c_int(1)") &&
        strstr(after.designer, "column_grid1_6.iType=xui.XUI_TABLE_CELL_TYPE_BOOL") &&
        strstr(after.designer, "[\"中文, | \\\"内容\\\"\", \"true\"]") &&
        strstr(after.designer, "control_grid1.setAdapter(func") &&
        strstr(after.designer, "func formGridTableView(TableGrid grid) as TableView") &&
        strstr(after.designer, "table_body_grid1=formGridTableView(control_grid1)") &&
        strstr(after.designer, "control_grid1.setEditorConfig(func(") &&
        strstr(after.designer, "editor.fStep=c_float(0.25)") &&
        strstr(after.designer, "editor.setEnumItem(c_int(0),\"项 | A\",c_int(17),c_int(0)") &&
        strstr(after.designer, "editor.setPaletteItem(c_int(0),c_uint(0x112233FF))") &&
        strstr(after.designer, "editor.tDateMin=time(63713433600000)") &&
        strstr(after.designer, "editor.setRangeSeparator(\" 至 \")") &&
        strstr(after.designer, "editor.setFileFilter(\"*.png\")") &&
        strstr(after.designer, "   return c_int(0)\n  end)\n") &&
        strstr(after.designer, "cell.iColSpan=c_int(2)") &&
        strstr(after.designer, "dock_client_dock1_2.addChild(control_label4)") &&
        strstr(after.designer, "XUI_DOCK_PANEL_REGION_LEFT,xui.XUI_DOCK_PANEL_SIZE_PORTION,c_float(0.33000000)") &&
        strstr(after.designer,"XUI_DOCK_PANEL_REGION_RIGHT,xui.XUI_DOCK_PANEL_SIZE_PIXEL,c_float(137.50000000)") &&
        strstr(after.designer,"dock_metrics_dock1.fTabMaxWidth=c_float(205)") &&
        strstr(after.designer,"dock_colors_dock1.iAutoHideHoverColor=c_uint(0x4A668800)") &&
        strstr(after.designer,"control_dock1.setMenuTitle(c_int(1),\"浮动 | \\\"窗格\\\"\")") &&
        strstr(after.designer,"control_dock1.setTooltipText(c_int(4),\"更多 | 标签\")") &&
        strstr(after.events, "on_button1_click(form,sender)") &&
        strstr(after.events, "on_hyperlink1_click(form,sender)") &&
        strstr(after.designer, "control_hyperlink1.setHoverTextColor(c_uint(0x2060B0FF))") &&
        strstr(after.designer, "control_hyperlink1.setUnderline(c_int(1),c_int(0),c_int(1))") &&
        !strstr(after.designer, ".proxy()") &&
        strstr(after.designer, "xui.strokeRect(draw,area,c_float(1),c_uint(0x255B7AFF))") &&
        strstr(after.designer, "settings_scrollView1.fContentWidth=c_float(640)") &&
        strstr(after.designer, "settings_scrollView1.fOffsetX=c_float(37)") &&
        strstr(after.designer, "control_scrollView1.setColors(settings_scrollView1.iTrackColor") &&
        strstr(after.designer, "settings_scrollFrame1.bContentDragEnabled=c_int(1)") &&
        strstr(after.designer, "scroll_content_scrollView1=control_scrollView1.getContentWidget() as Widget") &&
        strstr(after.designer, "scroll_content_scrollFrame1=control_scrollFrame1.getViewportWidget() as Widget") &&
        strstr(after.designer, "scroll_content_scrollView1.addChild(control_scrollFrame1)") &&
        strstr(after.designer, "scroll_content_scrollFrame1.addChild(control_label6)") &&
        strstr(after.events, "on_input1_textChanged(form,sender,value)") &&
        strstr(after.events, "on_checkBox1_checkedChanged(form,sender,value)") &&
        strstr(after.events, "func(xui.Widget sender, c_float value)") &&
        strstr(after.events,"on_rangeSlider1_valueChanged(form,sender,rangeStart,rangeEnd)") &&
        strstr(after.events,"on_scrollView1_offsetChanged(form,sender,offsetX,offsetY)") &&
        strstr(after.events,"on_scrollFrame1_offsetChanged(form,sender,offsetX,offsetY)") &&
        strstr(after.events,"on_split1_dividerChanged(form,sender,divider)") &&
        strstr(after.events,"on_tree1_selectionChanged(form,sender,nodeId)") &&
        strstr(after.designer,"node_tree1_1.iParent=c_int(0)") &&
        strstr(after.designer,"节点 | \\\"内容\\\"\\n第二行") &&
        strstr(after.designer,"control_tree1.setScroll(c_float(9.5))") &&
        strstr(after.designer,"c_uint(0x317ED600)") &&
        !strstr(after.designer,"control_tree2.setNodes") &&
        strstr(after.designer,"section_tabs1_8.addChild(control_accordion1)") &&
        strstr(after.designer,"section_accordion1_14.addChild(control_insideAccordion)") &&
        strstr(after.designer,"loadFormTabIcon(ui,assetDirectory,\"assets/icon.png\")") &&
        strstr(after.designer,"crop_tabs1_0.fX=c_int(-1)") &&
        strstr(after.designer,"crop_tabs1_0.fY=c_int(1)") &&
        strstr(after.designer,"crop_tabs1_0.fW=c_int(3)") &&
        strstr(after.designer,"crop_tabs1_0.fH=c_int(2)") &&
        strstr(after.designer,".addSection(\"组\",c_int(-88),c_int(1))") &&
        strstr(after.events,"on_tabs1_selectionChanged(form,sender,index)") &&
        strstr(after.events,"on_accordion1_sectionChanged(form,sender,index,sectionId)") &&
        strstr(after.designer,"createFormWindow(ui,c_int(1))") &&
        strstr(after.designer,"control_window1.setResizeEdges(c_uint(0))") &&
        strstr(after.designer,"control_window1.setChrome(c_float(30), c_float(1), c_float(2), c_float(24))") &&
        strstr(after.designer,"control_window1.setIconSize(c_float(16))") &&
        strstr(after.designer,"window_client_window1.addChild(control_insideWindow)") &&
        strstr(after.designer,"placeFormWindow(ui,self.control_window1,origin_window1)") &&
        strstr(after.designer,"self.control_window1.setCollapsed(c_int(1))") &&
        !strstr(after.designer,"self.control_window1.setOpen") &&
        strstr(after.events,"on_window1_close(form,sender)") &&
        strstr(after.designer, "settings_separator1.iColor=c_uint(0x274169E0)") &&
        strstr(after.designer, "settings_separator1.iLineStyle=c_int(2)") &&
        strstr(after.designer, "settings_slider1.fValue=c_float(32.5)") &&
        strstr(after.designer, "settings_rangeSlider1.fMaxInterval=c_float(30)") &&
        strstr(after.designer, "settings_scrollBar1.iButtonMode=c_int(2)");
    if (okay && argc == 2) {
        okay = writeSource(argv[1], "MainForm.designer.xl", after.designer) &&
            writeSource(argv[1], "MainForm.events.g.xl", after.events) &&
            writeSource(argv[1], "MainForm.xform.json", json);
    }
    xideFormSourcesClear(&after);
    xideFormSourcesClear(&before);
    uidFree(json);
    uidFree(listItems);
    uidFree(treeNodes);
    uidFree(tableColumns);
    uidFree(tableData);
    uidFree(tableSpans);
    uidFree(splitPanes);
    if (second) uidSnapshotDestroy(second);
    if (first) uidSnapshotDestroy(first);
    if (reopened) uidDocumentDestroy(reopened);
    if (document) uidDocumentDestroy(document);
    if (context) uidContextDestroy(context);
    if (okay) puts("form_codegen_test: typed events, complex records, four scalar controls and deterministic reload");
    else fputs("form_codegen_test: Button round-trip failed\n", stderr);
    return okay ? 0 : 1;
}

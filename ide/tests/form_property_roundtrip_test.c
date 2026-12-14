/* Exercise the registered property contracts independently of the property grid.
   One control per document keeps a rejected edit from masking the next probe.
   TSV statuses: 0 rejected or inapplicable, 1 unchanged, 2 changed, round-tripped
   and generated. A negative status fails the test. */
#include "designer/form_codegen.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "designer/uid/uidesign_xui.h"

static int sameDocument(uid_document *document,const char *expected,size_t size)
{
    char *actual=NULL;
    size_t length=0;
    int ok=uidDocumentSerialize(document,&actual,&length)==UID_OK &&
        length==size && !memcmp(actual,expected,size);
    uidFree(actual);
    return ok;
}

static int probe(uid_context *registry,const char *base,size_t length,uid_id id,
                 const char *key,uid_value value,int mustReject)
{
    uid_document *doc=NULL,*reloaded=NULL;
    char *changed=NULL;
    size_t size=0;
    int result=-1;
    if (uidDocumentLoad(registry,base,length,&doc)!=UID_OK) goto done;
    int status;
    /* Removing workflow types requires removing dependent nodes, ports and
       edges in the same draft, as in the workflow property window. */
    if (!strcmp(key,"data.nodeTypes") && value.kind==UID_ARRAY && !strcmp(value.text,"[]")) {
        const uid_change clear[]={
            {id,"data.edges",uidArray("[]")},{id,"data.nodes",uidArray("[]")},
            {id,"data.nodeConfigs",uidArray("[]")},{id,"data.typePorts",uidArray("[]")},
            {id,"data.configFields",uidArray("[]")},{id,"data.diagnostics",uidArray("[]")},
            {id,key,value}
        };
        status=uidSetProperties(doc,clear,(int)(sizeof(clear)/sizeof(*clear)));
    } else status=uidSetProperty(doc,id,key,value);
    if (status!=UID_OK) {
        if ((status==UID_INVALID || status==UID_LIMIT || status==UID_CONFLICT ||
             status==UID_UNSUPPORTED || status==UID_NOT_FOUND) && sameDocument(doc,base,length))
            result=0;
        goto done;
    }
    if (mustReject || uidDocumentSerialize(doc,&changed,&size)!=UID_OK ||
        uidDocumentLoad(registry,changed,size,&reloaded)!=UID_OK ||
        !sameDocument(reloaded,changed,size)) goto done;
    if (size==length && !memcmp(changed,base,length)) {
        result=1;
        goto done;
    }
    if (uidUndo(doc)!=UID_OK || !sameDocument(doc,base,length) ||
        uidRedo(doc)!=UID_OK || !sameDocument(doc,changed,size)) goto done;
    uid_snapshot *snapshot=NULL;
    xide_form_sources generated={0};
    if (uidSnapshotCreate(reloaded,&snapshot)==UID_OK) {
        int code=xideFormGenerate(snapshot,"ContractProbe",&generated);
        if (!code) result=2;
        else fprintf(stderr,"Cannot generate property %s (error %d)\n",key,code);
        xideFormSourcesClear(&generated);
        uidSnapshotDestroy(snapshot);
    }
done:
    uidFree(changed);
    if (reloaded) uidDocumentDestroy(reloaded);
    if (doc) uidDocumentDestroy(doc);
    return result;
}

/* Named layout properties only accept a live sibling slot in the proper host. */
static int checkSlot(uid_context *registry,const char *type,const char *key)
{
    static const struct { const char *key,*type,*property,*first,*rows; } cases[]={
        {"layout.splitPane","xui.splitLayout","panes","pane17",
         "[{\"id\":17,\"title\":\"左\",\"mode\":0,\"weight\":1,\"fixed\":0,\"minimum\":0,\"maximum\":0},"
         "{\"id\":59,\"title\":\"右\",\"mode\":0,\"weight\":1,\"fixed\":0,\"minimum\":0,\"maximum\":0}]"},
        {"layout.tabPage","xui.tabs","pages","section_17","[{\"id\":17,\"title\":\"甲\"},{\"id\":59,\"title\":\"乙\"}]"},
        {"layout.accordionSection","xui.accordion","sections","section_17","[{\"id\":17,\"title\":\"甲\"},{\"id\":59,\"title\":\"乙\"}]"},
        {"layout.carouselPage","xui.carousel","data.carouselPages","section_17","[{\"id\":17,\"title\":\"甲\"},{\"id\":59,\"title\":\"乙\"}]"},
        {"layout.dockWindow","xui.dockPanel","windows","window_17",
         "[{\"id\":17,\"title\":\"甲\",\"region\":0,\"active\":true,\"closable\":false},"
         "{\"id\":59,\"title\":\"乙\",\"region\":0,\"active\":false,\"closable\":false}]"}
    };
    for (size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
        if (strcmp(key,cases[i].key)) continue;
        uid_document *doc=NULL;
        uid_id host,id;
        char *base=NULL;
        size_t length=0;
        int result=-1;
        if (uidDocumentCreate(registry,"SlotProbe",&doc)!=UID_OK) return -1;
        if (uidAddNode(doc,cases[i].type,uidDocumentRoot(doc),"content",&host)==UID_OK &&
            uidSetProperty(doc,host,cases[i].property,uidArray(cases[i].rows))==UID_OK &&
            uidAddNode(doc,type,host,cases[i].first,&id)==UID_OK &&
            uidDocumentSerialize(doc,&base,&length)==UID_OK &&
            probe(registry,base,length,id,key,uidNumber(2),1)==0 &&
            probe(registry,base,length,id,key,uidNumber(1),0)==2)
            result=2;
        uidFree(base);
        uidDocumentDestroy(doc);
        return result;
    }
    return 0;
}

/* Non-empty samples for the 88 upstream custom properties plus the hex
   color and QR version fields whose generic boundary values are insufficient. */
static uid_value authoredValue(const char *type,const char *key)
{
    if (!strcmp(type,"xui.carousel") && !strcmp(key,"data.carouselPages"))
        return uidArray("[{\"id\":19,\"title\":\"首页\"},{\"id\":53,\"title\":\"详情\"}]");
    if (!strcmp(type,"xui.accordion")) {
        if (!strcmp(key,"sections")) return uidArray("[{\"id\":17,\"title\":\"概览\"},{\"id\":59,\"title\":\"详细\"}]");
    }
    if (!strcmp(type,"xui.breadcrumb")) {
        if (!strcmp(key,"data.items")) return uidArray(
            "[{\"text\":\"资料|原始\",\"clickable\":true,\"value\":71},{\"text\":\"历史\",\"clickable\":false,\"value\":72}]");
    }
    if (!strcmp(type,"xui.button")) {
        if (!strcmp(key,"data.statePatches")) return uidArray(
            "[{\"state\":0,\"source\":\"assets/button.png\",\"crop\":[0,0,4,4],\"slice\":[1,1,1,1]}]");
    }
    if (!strcmp(type,"xui.canvas")) {
        if (!strcmp(key,"data.commands")) return uidArray(
            "[{\"kind\":\"text\",\"x\":18.0,\"y\":126.0,\"width\":220.0,\"height\":28.0,\"color\":877092351,"
            "\"flags\":272,\"text\":\"字|行\\n尾\"}]");
    }
    if (!strcmp(type,"xui.cascader")) {
        if (!strcmp(key,"data.items")) return uidArray(
            "[{\"id\":1,\"parent\":-1,\"text\":\"根\",\"value\":20,\"enabled\":false,\"leaf\":false},{\"id\":2,\"parent\":1,"
            "\"text\":\"叶\",\"value\":-8,\"enabled\":true,\"leaf\":true}]");
    }
    if (!strcmp(type,"xui.chart")) {
        if (!strcmp(key,"data.series")) return uidArray(
            "[{\"series\":1,\"x\":0.0,\"y\":2.25,\"label\":\"旧类别\"},{\"series\":1,\"x\":4.0,\"y\":6.0,\"value\":8.0,"
            "\"color\":1436138495,\"label\":\"有值\"}]");
        if (!strcmp(key,"data.seriesList")) return uidArray(
            "[{\"id\":22,\"type\":4,\"visible\":true,\"fill\":false,\"smooth\":false,\"symbol\":3,\"symbolSize\":5.0,"
            "\"radiusMin\":3.0,\"radiusMax\":9.0,\"name\":\"散点 | 成交\"},{\"id\":21,\"type\":1,\"visible\":true,"
            "\"fill\":true,\"smooth\":true,\"symbol\":5,\"symbolSize\":8.0,\"radiusMin\":0.0,\"radiusMax\":0.0,"
            "\"name\":\"预报 | 每周\",\"color\":827396863,\"fillColor\":830395968,\"dash\":[5.0,2.0,1.5,2.0]}]");
    }
    if (!strcmp(type,"xui.codeEdit")) {
        if (!strcmp(key,"data.diagnostics")) return uidArray("[{\"message\":\"行首\",\"severity\":2,\"start\":0,\"end\":1}]");
        if (!strcmp(key,"data.folds")) return uidArray("[{\"startLine\":1,\"endLine\":2}]");
        if (!strcmp(key,"data.indicators")) return uidArray("[{\"id\":1,\"start\":0,\"end\":1}]");
        if (!strcmp(key,"data.margins")) return uidArray(
            "[{\"id\":31,\"kind\":1,\"width\":77.0,\"visible\":true,\"clickable\":false,\"resizable\":true},"
            "{\"id\":2147483647,\"kind\":2,\"width\":24.0,\"visible\":true,\"clickable\":true,\"resizable\":false}]");
        if (!strcmp(key,"data.markers")) return uidArray("[{\"line\":2,\"kind\":4,\"flags\":1,\"tooltip\":\"旧书签\"}]");
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":25,\"title\":\"复制当前代码\"}]");
        if (!strcmp(key,"data.selections")) return uidArray("[{\"anchor\":0,\"caret\":8,\"column\":-1,\"flags\":0}]");
        if (!strcmp(key,"data.styles")) return uidArray(
            "[{\"style\":1,\"foreground\":828017591,\"background\":759337328,\"bold\":true,\"italic\":false,"
            "\"underline\":false,\"strike\":false}]");
        if (!strcmp(key,"data.tokenStyles")) return uidArray("[{\"token\":2,\"style\":1}]");
    }
    if (!strcmp(type,"xui.colorPicker")) {
        if (!strcmp(key,"data.palette")) return uidArray("[336356778,2759467263]");
        if (!strcmp(key,"value.hex")) return uidString("#140C65AA");
    }
    if (!strcmp(type,"xui.comboBox")) {
        if (!strcmp(key,"data.items")) return uidArray(
            "[{\"text\":\"First\",\"value\":18,\"icon\":4,\"enabled\":false,\"separator\":false},{\"text\":\"-\","
            "\"value\":1,\"icon\":0,\"enabled\":false,\"separator\":true},{\"text\":\"第二项\",\"value\":-72,\"icon\":9,"
            "\"enabled\":true,\"separator\":false}]");
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":\"copy\",\"text\":\"复制旧选项\"}]");
    }
    if (!strcmp(type,"xui.dockPanel")) {
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"id\":4,\"text\":\"关闭其他|标签\"}]");
        if (!strcmp(key,"data.regions")) return uidArray("[{\"region\":1,\"mode\":1,\"size\":146},{\"region\":2,\"mode\":0,\"size\":0.37}]");
        if (!strcmp(key,"data.tooltips")) return uidArray("[{\"id\":5,\"text\":\"恢复停靠说明\"}]");
        if (!strcmp(key,"windows")) return uidArray(
            "[{\"id\":17,\"title\":\"文档\",\"region\":0,\"active\":true,\"closable\":false},{\"id\":59,\"title\":\"工具\","
            "\"region\":0,\"active\":false,\"closable\":false}]");
    }
    if (!strcmp(type,"xui.fileDialog")) {
        if (!strcmp(key,"data.buttonTitles")) return uidArray(
            "[{\"text\":\"读取文件\",\"target\":\"ok\"},{\"text\":\"文件类型\",\"target\":\"type\"}]");
        if (!strcmp(key,"data.entries")) return uidArray(
            "[{\"text\":\"旧|文档\",\"kind\":\"document\",\"selected\":true,\"enabled\":true,\"size\":\"12 KB\","
            "\"modified\":\"昨天\"}]");
        if (!strcmp(key,"data.filter")) return uidArray(
            "[{\"text\":\"文本|档案\",\"pattern\":\"*.txt\"},{\"text\":\"图像\",\"pattern\":\"*.png\"}]");
        if (!strcmp(key,"data.roots")) return uidArray(
            "[{\"text\":\"项目\",\"path\":\".\",\"selected\":true,\"enabled\":true},{\"text\":\"只读资料\",\"path\":\"../docs\","
            "\"selected\":false,\"enabled\":false}]");
    }
    if (!strcmp(type,"xui.flowGraph")) {
        if (!strcmp(key,"data.diagnostics")) return uidArray("[{\"severity\":2,\"message\":\"检查流程\",\"node\":\"source\"}]");
        if (!strcmp(key,"data.edges")) return uidArray(
            "[{\"id\":\"edge1\",\"fromNode\":\"source\",\"fromPort\":\"send\",\"toNode\":\"b\",\"toPort\":\"receive\","
            "\"kind\":1}]");
        if (!strcmp(key,"data.nodeConfigs")) return uidArray(
            "[{\"node\":\"a\",\"key\":\"tags\",\"value\":[\"一\",\"二\"]},{\"node\":\"a\",\"key\":\"enabled\",\"value\":true}]");
        if (!strcmp(key,"data.nodes")) return uidArray(
            "[{\"id\":\"source\",\"title\":\"流程 | 开始\",\"x\":70.0,\"y\":67.0,\"state\":2,\"preview\":\"执行中\"},{\"id\":\"b\","
            "\"title\":\"结束\",\"x\":270,\"y\":48}]");
        if (!strcmp(key,"data.ports")) return uidArray(
            "[{\"node\":\"source\",\"id\":\"send\",\"direction\":1,\"kind\":1,\"dynamic\":true,\"dataType\":\"text\"},"
            "{\"node\":\"b\",\"id\":\"receive\",\"kind\":1,\"dataType\":\"text\",\"required\":true}]");
    }
    if (!strcmp(type,"xui.image")) {
        if (!strcmp(key,"data.source")) return uidString("tab-icon.png");
    }
    if (!strcmp(type,"xui.input")) {
        if (!strcmp(key,"data.decorations")) return uidArray("[{\"side\":0,\"kind\":2,\"text\":\"￥\",\"width\":32}]");
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":\"copy\",\"text\":\"复制正文\"}]");
    }
    if (!strcmp(type,"xui.inventoryGrid")) {
        if (!strcmp(key,"data.selectedSlots")) return uidArray("[{\"index\":0,\"selected\":true},{\"index\":2,\"selected\":false}]");
        if (!strcmp(key,"data.slots")) return uidArray(
            "[{\"index\":0,\"slotId\":19,\"itemId\":42,\"count\":4,\"maxCount\":9,\"slotType\":2,\"itemType\":3,"
            "\"quality\":305420031,\"iconTint\":4294967295,\"animationTint\":4210818303,"
            "\"cooldown\":0.30000001192092896,\"durability\":0.699999988079071,"
            "\"animationScale\":1.100000023841858,\"iconX\":1,\"iconY\":0,\"iconW\":2,\"iconH\":3,\"flags\":260,"
            "\"animationFlags\":1,\"text\":\"药水\",\"hotkey\":\"2\",\"icon\":\"game-icon.png\"}]");
    }
    if (!strcmp(type,"xui.listView")) {
        if (!strcmp(key,"items")) return uidArray(
            "[{\"id\":2,\"text\":\"Beta\",\"enabled\":false},{\"id\":1,\"text\":\"Alpha | \\\"文字\\\"\",\"enabled\":true}]");
    }
    if (!strcmp(type,"xui.menu")) {
        if (!strcmp(key,"data.items")) return uidArray(
            "[{\"id\":1,\"value\":1,\"enabled\":true,\"text\":\"New\",\"shortcut\":\"Ctrl+N\"},{\"id\":2,\"value\":2,"
            "\"enabled\":true,\"text\":\"Open\",\"shortcut\":\"Ctrl+O\"},{\"id\":3,\"type\":1,\"value\":0,"
            "\"enabled\":false},{\"id\":4,\"type\":2,\"value\":3,\"enabled\":true,\"checked\":true,"
            "\"text\":\"Show Grid\"},{\"id\":5,\"value\":4,\"enabled\":true,\"danger\":true,\"text\":\"Danger Action\"},"
            "{\"id\":6,\"type\":4,\"value\":5,\"enabled\":true,\"text\":\"More\"}]");
        if (!strcmp(key,"data.submenus")) return uidArray(
            "[{\"id\":7,\"parent\":6,\"value\":905,\"enabled\":true,\"text\":\"最近 | 文件\",\"shortcut\":\"Ctrl+Shift+R\"},"
            "{\"id\":8,\"parent\":6,\"value\":52,\"enabled\":true,\"text\":\"Settings\"}]");
    }
    if (!strcmp(type,"xui.menuBar")) {
        if (!strcmp(key,"data.items")) return uidArray("[{\"id\":1,\"mnemonic\":65,\"value\":31,\"enabled\":true,\"text\":\"A|B\"}]");
        if (!strcmp(key,"data.menus")) return uidArray(
            "[{\"id\":6,\"parent\":1,\"type\":4,\"value\":44,\"enabled\":true,\"text\":\"Actions\"}]");
        if (!strcmp(key,"data.submenus")) return uidArray(
            "[{\"id\":15,\"parent\":6,\"value\":1102,\"enabled\":true,\"text\":\"Project Beta\",\"shortcut\":\"Ctrl+2\"},"
            "{\"id\":14,\"parent\":6,\"value\":1701,\"enabled\":true,\"text\":\"运行 | 测试\",\"shortcut\":\"Ctrl+1\"}]");
    }
    if (!strcmp(type,"xui.messageList")) {
        if (!strcmp(key,"data.messages")) return uidArray(
            "[{\"id\":\"m1\",\"sender\":\"System\",\"time\":\"08:50\",\"text\":\"原生内容\",\"type\":2,\"flags\":3}]");
    }
    if (!strcmp(type,"xui.msgBox")) {
        if (!strcmp(key,"data.buttonTitles")) return uidArray("[{\"id\":3,\"text\":\"现在继续\"},{\"id\":4,\"text\":\"稍后处理\"}]");
        if (!strcmp(key,"data.customButtons")) return uidArray(
            "[{\"text\":\"删除 | 继续\",\"result\":-37,\"semantic\":2},{\"text\":\"Accept\",\"result\":0,\"semantic\":1}]");
    }
    if (!strcmp(type,"xui.numericInput")) {
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":\"copy\",\"text\":\"复制正文\"}]");
    }
    if (!strcmp(type,"xui.popup")) {
        if (!strcmp(key,"data.content")) return uidArray(
            "[{\"text\":\"A|B\",\"x\":10.5,\"y\":20.0,\"width\":100.0,\"height\":24.0,\"color\":273711359,\"align\":2}]");
    }
    if (!strcmp(type,"xui.propertyGrid")) {
        if (!strcmp(key,"data.properties")) return uidArray(
            "[{\"group\":\"validation\",\"title\":\"校验\",\"expanded\":true},{\"category\":\"validation\","
            "\"id\":\"validation.title\",\"name\":\"名称\",\"type\":0,\"value\":\"原值\"},{\"category\":\"validation\","
            "\"id\":\"asset.file\",\"name\":\"文件\",\"type\":12,\"value\":\"原文件.xl\",\"editor\":{\"action\":\"选文件\"}},"
            "{\"category\":\"validation\",\"id\":\"asset.image\",\"name\":\"图片\",\"type\":13,\"value\":\"原图.png\","
            "\"editor\":{\"action\":\"选图片\"}},{\"category\":\"validation\",\"id\":\"asset.custom\",\"name\":\"自定义\","
            "\"type\":11,\"value\":\"保留\"}]");
    }
    if (!strcmp(type,"xui.qrCode")) {
        if (!strcmp(key,"behavior.maxVersion")) return uidNumber(3);
    }
    if (!strcmp(type,"xui.radioGroup")) {
        if (!strcmp(key,"data.options")) return uidArray(
            "[{\"id\":1,\"text\":\"禁用\",\"enabled\":false},{\"id\":2,\"text\":\"移植\",\"enabled\":true}]");
    }
    if (!strcmp(type,"xui.splitLayout")) {
        if (!strcmp(key,"panes")) return uidArray(
            "[{\"id\":17,\"title\":\"左栏\",\"mode\":0,\"weight\":1,\"fixed\":0,\"minimum\":0,\"maximum\":0},{\"id\":59,"
            "\"title\":\"右栏\",\"mode\":0,\"weight\":1,\"fixed\":0,\"minimum\":0,\"maximum\":0}]");
    }
    if (!strcmp(type,"xui.statusBar")) {
        if (!strcmp(key,"data.items")) return uidArray(
            "[{\"type\":0,\"value\":57,\"enabled\":true,\"clickable\":true,\"text\":\"预览|完成\",\"section\":0,"
            "\"width\":90.0,\"flex\":0.0,\"min\":0.0,\"max\":1.0,\"progress\":0.0},{\"type\":2,\"value\":0,"
            "\"enabled\":false,\"clickable\":false,\"section\":1,\"width\":0.0,\"flex\":2.0,\"min\":0.0,\"max\":1.0,"
            "\"progress\":0.0},{\"type\":1,\"value\":58,\"enabled\":true,\"clickable\":false,\"text\":\"已同步\","
            "\"section\":2,\"width\":118.0,\"flex\":0.0,\"min\":10.0,\"max\":50.0,\"progress\":44.5}]");
    }
    if (!strcmp(type,"xui.stepBar")) {
        if (!strcmp(key,"data.steps")) return uidArray(
            "[{\"id\":1,\"text\":\"旧 | 录入\",\"enabled\":true},{\"id\":2,\"text\":\"检查\",\"enabled\":true},{\"id\":3,"
            "\"text\":\"发布\",\"enabled\":true}]");
    }
    if (!strcmp(type,"xui.tableGrid")) {
        if (!strcmp(key,"cellStyles")) return uidArray("[{\"row\":2,\"column\":1,\"tooltip\":\"字段 | 说明\"}]");
        if (!strcmp(key,"columns")) return uidArray(
            "[{\"id\":1,\"title\":\"编辑\",\"width\":225,\"type\":8,\"resizable\":true,\"maximum\":245}]");
        if (!strcmp(key,"editorConfigs")) return uidArray(
            "[{\"row\":102,\"column\":3,\"type\":8,\"choices\":[{\"text\":\"休眠选项\",\"value\":7,\"enabled\":true}]}]");
        if (!strcmp(key,"merges")) return uidArray("[{\"row\":0,\"column\":0,\"rows\":1,\"columns\":2,\"enabled\":true}]");
        if (!strcmp(key,"rowStyles")) return uidArray("[{\"row\":2,\"height\":38.5}]");
        if (!strcmp(key,"rows")) return uidArray("[{\"id\":103,\"cells\":[]}]");
    }
    if (!strcmp(type,"xui.tableView")) {
        if (!strcmp(key,"cellStyles")) return uidArray("[{\"row\":1,\"column\":7,\"tooltip\":\"Subject tooltip\",\"dirty\":true}]");
        if (!strcmp(key,"columns")) return uidArray(
            "[{\"id\":1,\"title\":\"甲\",\"width\":70,\"type\":0,\"resizable\":true},{\"id\":2,\"title\":\"乙\",\"width\":70,"
            "\"type\":0,\"resizable\":true}]");
        if (!strcmp(key,"merges")) return uidArray("[{\"row\":0,\"column\":0,\"rows\":1,\"columns\":2,\"enabled\":true}]");
        if (!strcmp(key,"rowStyles")) return uidArray("[{\"row\":1,\"height\":31,\"background\":3861255679}]");
        if (!strcmp(key,"rows")) return uidArray("[{\"id\":1,\"cells\":[{\"column\":7,\"text\":\"Read-only table\"}]}]");
    }
    if (!strcmp(type,"xui.tabs")) {
        if (!strcmp(key,"pages")) return uidArray("[{\"id\":41,\"title\":\"接收页面\"},{\"id\":63,\"title\":\"其他\"}]");
    }
    if (!strcmp(type,"xui.tagInput")) {
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":\"copy\",\"text\":\"复制原文\"}]");
        if (!strcmp(key,"data.tags")) return uidArray("[\"原有|标签\",\"第二项\"]");
    }
    if (!strcmp(type,"xui.terminal")) {
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":\"copy\",\"text\":\"复制 | 终端\"}]");
        if (!strcmp(key,"data.palette")) return uidArray("[{\"index\":1,\"color\":1254330879},{\"index\":200,\"color\":1712696319}]");
        if (!strcmp(key,"data.selection")) return uidArray("[{\"anchorLine\":2,\"anchorColumn\":3,\"endLine\":4,\"endColumn\":5}]");
    }
    if (!strcmp(type,"xui.textEdit")) {
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":\"copy\",\"text\":\"复制正文\"}]");
    }
    if (!strcmp(type,"xui.timeLineView")) {
        if (!strcmp(key,"data.menuTitles")) return uidArray("[{\"command\":202,\"text\":\"插入空帧\"}]");
        if (!strcmp(key,"data.selection")) return uidArray("[{\"layer\":1,\"start\":5,\"end\":7,\"endLayer\":1,\"selected\":true}]");
        if (!strcmp(key,"data.timelineFrames")) return uidArray("[{\"layer\":1,\"frame\":8,\"type\":2}]");
        if (!strcmp(key,"data.timelineLayers")) return uidArray(
            "[{\"id\":1,\"name\":\"Secondary\",\"visible\":true,\"locked\":false,\"height\":0.0}]");
        if (!strcmp(key,"data.timelineSpans")) return uidArray(
            "[{\"layer\":1,\"start\":1,\"end\":4,\"type\":1,\"label\":\"片段|A\",\"customType\":\"move\","
            "\"color\":578246143}]");
    }
    if (!strcmp(type,"xui.toast")) {
        if (!strcmp(key,"data.toasts")) return uidArray(
            "[{\"type\":2,\"duration\":5.5,\"title\":\"A|B\",\"message\":\"line\\nnext\",\"clickable\":false,"
            "\"progress\":0.25}]");
    }
    if (!strcmp(type,"xui.toolbar")) {
        if (!strcmp(key,"data.items")) return uidArray(
            "[{\"type\":1,\"value\":91,\"enabled\":true,\"checked\":true,\"text\":\"运行|外部\",\"tooltip\":\"提示|检查\","
            "\"icon\":\"tab-icon.png\",\"group\":5,\"iconX\":1.0,\"iconY\":1.0,\"iconW\":2.0,\"iconH\":2.0},{\"type\":2,"
            "\"value\":0,\"enabled\":false,\"checked\":false,\"group\":0,\"iconX\":0.0,\"iconY\":0.0,\"iconW\":0.0,"
            "\"iconH\":0.0},{\"type\":0,\"value\":3,\"enabled\":false,\"checked\":false,\"text\":\"旧按钮\","
            "\"tooltip\":\"旧提示\",\"group\":0,\"iconX\":0.0,\"iconY\":0.0,\"iconW\":0.0,\"iconH\":0.0}]");
    }
    if (!strcmp(type,"xui.treeView")) {
        if (!strcmp(key,"nodes")) return uidArray(
            "[{\"id\":19,\"parent\":-1,\"text\":\"目录\",\"expanded\":false,\"enabled\":true,\"icon\":true,"
            "\"checkbox\":false,\"checked\":false},{\"id\":44,\"parent\":19,\"text\":\"旧子节点\",\"expanded\":true,"
            "\"enabled\":true,\"icon\":true,\"checkbox\":false,\"checked\":false}]");
    }
    if (!strcmp(type,"xui.virtualJoystick")) {
        if (!strcmp(key,"data.channels")) return uidArray(
            "[{\"channel\":0,\"pressed\":true,\"value\":0.800000011920929},{\"channel\":2,\"pressed\":false,"
            "\"value\":0.5}]");
    }
    if (!strcmp(type,"xui.workflow")) {
        if (!strcmp(key,"data.configFields")) return uidArray(
            "[{\"type\":\"emit\",\"id\":\"caption\",\"title\":\"显示名\",\"kind\":1,\"required\":true,\"value\":\"默认\","
            "\"group\":\"常规\",\"tab\":\"显示\"},{\"type\":\"emit\",\"id\":\"mode\",\"title\":\"模式\",\"kind\":7,\"required\":false,"
            "\"value\":\"auto\",\"options\":[\"auto\",\"manual\"]}]");
        if (!strcmp(key,"data.diagnostics")) return uidArray(
            "[{\"severity\":2,\"code\":\"authored.check\",\"message\":\"核对流程配置\",\"node\":\"a\"}]");
        if (!strcmp(key,"data.edges")) return uidArray(
            "[{\"id\":\"edge1\",\"fromNode\":\"a\",\"fromPort\":\"publish\",\"toNode\":\"b\",\"toPort\":\"receive\","
            "\"kind\":1}]");
        if (!strcmp(key,"data.nodeConfigs")) return uidArray("[{\"node\":\"begin\",\"key\":\"caption\",\"value\":\"旧值\"}]");
        if (!strcmp(key,"data.nodeTypes")) return uidArray(
            "[{\"id\":\"start\",\"title\":\"起始节点\",\"outputs\":[\"out\"]},{\"id\":\"llm.mock\",\"title\":\"LLM Mock\","
            "\"inputs\":[\"in\"],\"outputs\":[\"out\"]},{\"id\":\"condition\",\"title\":\"Condition\",\"inputs\":[\"in\"],"
            "\"outputs\":[\"true\",\"false\"]},{\"id\":\"http.mock\",\"title\":\"HTTP Mock\",\"inputs\":[\"in\"],"
            "\"outputs\":[\"out\"]},{\"id\":\"variable.mock\",\"title\":\"Variable Mock\",\"inputs\":[\"in\"],"
            "\"outputs\":[\"out\"]},{\"id\":\"end\",\"title\":\"End\",\"inputs\":[\"in\"]}]");
        if (!strcmp(key,"data.nodes")) return uidArray(
            "[{\"id\":\"authored\",\"type\":\"start\",\"title\":\"入口\",\"x\":14,\"y\":20,\"width\":120,\"height\":50}]");
        if (!strcmp(key,"data.typePorts")) return uidArray(
            "[{\"type\":\"publisher\",\"id\":\"publish\",\"title\":\"数据输出\",\"direction\":1,\"kind\":1,"
            "\"dataType\":\"text\"},{\"type\":\"sinkType\",\"id\":\"receive\",\"kind\":1,\"dataType\":\"text\","
            "\"required\":true}]");
        if (!strcmp(key,"data.variables")) return uidArray(
            "[{\"id\":\"names\",\"title\":\"名称\",\"type\":\"array\",\"scope\":\"workflow\",\"value\":[\"甲\",\"乙\"]}]");
    }
    return (uid_value){0};
}

static int checkControl(uid_context *registry,const uid_control_desc *control)
{
    uid_document *doc=NULL;
    char *base=NULL;
    size_t length=0;
    int ok=0;
    if (uidDocumentCreate(registry,"PropertyProbe",&doc)!=UID_OK) return 0;
    uid_id id=uidDocumentRoot(doc);
    if (!(control->flags&UID_ROOT) && uidAddNode(doc,control->id,id,"content",&id)!=UID_OK) goto done;
    if (uidDocumentSerialize(doc,&base,&length)!=UID_OK) goto done;
    ok=1;
    for (int i=0;i<control->property_count;++i) {
        const uid_property_desc *p=&control->properties[i];
        uid_value initial;
        if (uidGetProperty(doc,id,p->id,&initial)!=UID_OK || initial.kind!=p->initial.kind) {
            fprintf(stderr,"Default read failed for %s.%s\n",control->id,p->id);
            ok=0;
            continue;
        }
        uid_value low=initial,high=initial,bad=uidString("");
        if (initial.kind==UID_STRING) {
            low=uidString("");
            high=uidString(!strcmp(p->id,"name") ? "RenamedControl" : "本地资源/图标 甲.png");
            bad=uidNumber(1);
        } else if (initial.kind==UID_ARRAY) {
            low=uidArray("[]");
            high=initial;
            bad=uidArray("[");
        } else {
            low.number=p->choice_count ? p->choices[0].value : p->minimum;
            high.number=p->choice_count ? p->choices[p->choice_count-1].value : p->maximum;
            bad=initial;
            bad.number=NAN;
        }
        int a=probe(registry,base,length,id,p->id,low,0);
        int b=probe(registry,base,length,id,p->id,high,0);
        int c=probe(registry,base,length,id,p->id,bad,1);
        int slot=control->flags&UID_ROOT ? 0 : checkSlot(registry,control->id,p->id);
        uid_value sample=authoredValue(control->id,p->id);
        int edit=sample.kind ? probe(registry,base,length,id,p->id,sample,0) : 0;
        printf("%s\t%s\t%d\t%d\t%d\t%d\t%d\t%d\n",control->id,p->id,initial.kind,a,b,c,slot,edit);
        /* Form roots cannot be moved to a slot. A dock snapshot can only be
           captured from a live widget, exercised by the dock-state fixture. */
        int needsChange=!(control->flags&UID_ROOT) && strcmp(p->id,"data.dockLayout");
        if (a<0 || b<0 || c!=0 || slot<0 || (sample.kind && edit!=2) ||
            (needsChange && a!=2 && b!=2 && slot!=2 && edit!=2)) {
            fprintf(stderr,"Round trip failed for %s.%s (%d %d %d %d %d)\n",control->id,p->id,a,b,c,slot,edit);
            ok=0;
        }
    }
done:
    uidFree(base);
    uidDocumentDestroy(doc);
    return ok;
}

int main(void)
{
    uid_context *registry=NULL;
    if (uidContextCreate(&registry)!=UID_OK || uidXuiRegisterBuiltins(registry)!=UID_OK) return 1;
    int ok=uidControlCount(registry)>0;
    puts("control\tproperty\tkind\temptyOrLow\tvalueOrHigh\tinvalid\tslot\tauthored");
    for (int i=0;i<uidControlCount(registry);++i) {
        const uid_control_desc *control=uidControlAt(registry,i);
        if (!checkControl(registry,control)) {
            fprintf(stderr,"Failed control %s\n",control->id);
            ok=0;
        }
        fflush(stdout);
    }
    return uidContextDestroy(registry)==UID_OK && ok ? 0 : 1;
}

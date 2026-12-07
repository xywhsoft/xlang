#include "uid_graph.h"
#include "uid_workflow.h"
#include "uid_internal.h"
#include "xrt.h"
#include <math.h>
#include <stdio.h>

static const char *const directions[]={"输入","输出"};
static const char *const kinds[]={"控制","数据"};
static const char *const routes[]={"自动","直线","直角","贝塞尔曲线"};
static const char *const node_states[]={"空闲","排队","运行中","成功","失败","已跳过","警告"};
static const char *const edge_states[]={"空闲","活动","已通过","已跳过","无效"};
static const char *const severities[]={"默认","错误","警告","信息","提示"};
static const char *const field_types[]={"默认文本","文本","多行文本","整数","小数","开关","表达式","单选",
    "多选","变量引用","节点输出引用","对象","列表","分组","选项卡","条件构建器","映射构建器"};

#define T(ID,LABEL,INITIAL) {ID,LABEL,INITIAL,UID_GRAPH_TEXT,NULL,0}
#define N(ID,LABEL,INITIAL) {ID,LABEL,INITIAL,UID_GRAPH_NUMBER,NULL,0}
#define B(ID,LABEL) {ID,LABEL,"false",UID_GRAPH_BOOLEAN,NULL,0}
#define E(ID,LABEL,INITIAL,CHOICES) {ID,LABEL,INITIAL,UID_GRAPH_ENUM,CHOICES,(int)(sizeof(CHOICES)/sizeof(*(CHOICES)))}
#define L(ID,LABEL) {ID,LABEL,"",UID_GRAPH_LIST,NULL,0}
static const uid_graph_field node_fields[]={
    T("id","节点 ID",""),T("type","节点类型","node"),T("title","标题",""),N("x","X","40"),N("y","Y","40"),
    N("width","宽度","150"),N("height","高度","86"),T("summary","摘要",""),
    E("state","运行状态","0",node_states),T("preview","运行预览","")
};
static const uid_graph_field port_fields[]={
    T("node","所属节点",""),T("id","端口 ID",""),T("title","标题",""),E("direction","方向","0",directions),
    E("kind","端口类型","0",kinds),B("required","必需"),B("multiple","允许多条入线"),B("dynamic","动态端口"),T("dataType","数据类型","")
};
static const uid_graph_field config_fields[]={
    T("node","所属节点",""),T("key","配置项",""),{"value","值","",UID_GRAPH_VALUE,NULL,0}
};
static const uid_graph_field edge_fields[]={
    T("id","连线 ID",""),T("fromNode","起点节点",""),T("fromPort","起点端口",""),
    T("toNode","终点节点",""),T("toPort","终点端口",""),E("route","走线","-1",routes),E("kind","连线类型","0",kinds),
    E("state","运行状态","0",edge_states),T("preview","运行预览",""),
    N("bias","走线偏移比例","0"),N("sourceOffset","起点偏移","0"),N("targetOffset","终点偏移","0")
};
static const uid_graph_field diagnostic_fields[]={
    E("severity","级别","1",severities),T("code","诊断代码",""),T("message","消息",""),
    T("node","相关节点",""),T("edge","相关连线",""),T("path","相关路径","")
};
static const uid_graph_field type_fields[]={
    T("id","类型 ID",""),T("title","标题",""),T("category","分类","Flow"),N("version","版本","1"),
    T("description","说明",""),T("icon","图标标识",""),L("inputs","输入端口"),L("outputs","输出端口")
};
static const uid_graph_field type_port_fields[]={
    T("type","节点类型",""),T("id","端口 ID",""),T("title","标题",""),E("direction","方向","0",directions),
    E("kind","端口类型","0",kinds),B("required","必需"),B("multiple","允许多条入线"),B("dynamic","动态端口"),T("dataType","数据类型","")
};
static const uid_graph_field schema_fields[]={
    T("type","节点类型",""),T("id","字段 ID",""),T("title","标题",""),E("kind","字段类型","1",field_types),
    B("required","必填"),{"value","默认值","",UID_GRAPH_VALUE,NULL,0},
    {"min","最小值","",UID_GRAPH_OPTIONAL_NUMBER,NULL,0},{"max","最大值","",UID_GRAPH_OPTIONAL_NUMBER,NULL,0},
    L("options","选项"),L("children","子字段"),T("language","表达式语言",""),T("refScope","引用范围",""),
    T("refType","引用类型",""),T("group","分组",""),T("tab","选项卡","")
};
static const uid_graph_field variable_fields[]={
    T("id","变量 ID",""),T("title","标题",""),T("type","数据类型","string"),T("scope","作用域","workflow"),
    {"value","默认值","",UID_GRAPH_VALUE,NULL,0}
};
#undef L
#undef E
#undef B
#undef N
#undef T

const uid_graph_part *uidGraphPart(int part)
{
#define PART(ID,LABEL,FIELDS,IDENTITY) {ID,LABEL,FIELDS,(int)(sizeof(FIELDS)/sizeof(*(FIELDS))),IDENTITY}
    static const uid_graph_part parts[]={
        PART("data.nodes","流程节点",node_fields,0),PART("data.ports","节点端口",port_fields,1),
        PART("data.nodeConfigs","节点配置",config_fields,1),PART("data.edges","节点连线",edge_fields,0),
        PART("data.diagnostics","流程诊断",diagnostic_fields,2),
        PART("data.nodeTypes","节点类型",type_fields,0),PART("data.typePorts","类型端口",type_port_fields,1),
        PART("data.configFields","配置字段",schema_fields,1),PART("data.variables","工作流变量",variable_fields,0)
    };
#undef PART
    return part>=0 && part<UID_GRAPH_PART_COUNT ? &parts[part] : NULL;
}

int uidGraphPartForKey(const char *key)
{
    for (int part=0;part<UID_GRAPH_PART_COUNT;++part)
        if (!strcmp(uidGraphPart(part)->key,key)) return part;
    return -1;
}

int uidGraphIsWorkflow(const char *type)
{
    return type && !strcmp(type,"xui.workflow");
}

int uidGraphHasPart(int workflow,int part)
{
    return part>=0 && part<UID_GRAPH_PART_COUNT && (workflow ? part!=UID_GRAPH_PORTS : part<UID_GRAPH_TYPES);
}

static int is_workflow(const uid_document *doc,uid_id node)
{
    uid_node_info info;
    return uidNodeGet(doc,node,&info)==UID_OK && uidGraphIsWorkflow(info.type);
}

const xvalue *uidGraphField(const xvalue *row,const char *field)
{
    return row && xrtValueType(row)==XVALUE_OBJECT ? xrtValueObjectGet(row,(xstrview){field,strlen(field)}) : NULL;
}

const char *uidGraphText(const xvalue *row,const char *field,const char *fallback)
{
    const xvalue *value=uidGraphField(row,field);
    xstrview text;
    return value && xrtValueType(value)==XVALUE_STRING && xrtValueGetString(value,&text) &&
        !memchr(text.Data,0,text.Size) ? text.Data : fallback;
}

double uidGraphNumber(const xvalue *row,const char *field,double fallback)
{
    const xvalue *value=uidGraphField(row,field);
    if (!value) return fallback;
    int64 i;
    double f;
    if (xrtValueType(value)==XVALUE_INT && xrtValueGetInt(value,&i)) return (double)i;
    if (xrtValueType(value)==XVALUE_FLOAT && xrtValueGetFloat(value,&f) && isfinite(f)) return f;
    return fallback;
}

int uidGraphBool(const xvalue *row,const char *field)
{
    const xvalue *value=uidGraphField(row,field);
    bool flag=false;
    return value && xrtValueType(value)==XVALUE_BOOL && xrtValueGetBool(value,&flag) && flag;
}

int uidGraphSetField(xvalue *row,const char *field,xvalue *value)
{
    return value && xrtValueObjectSetNew(row,(xstrview){field,strlen(field)},value) ? UID_OK : UID_ERROR;
}

int uidGraphRowsRead(const char *json,xvalue **rows)
{
    *rows=NULL;
    if (!json) return UID_INVALID;
    xvalue *array=xrtJsonParse((xstrview){json,strlen(json)});
    if (!array) return UID_INVALID;
    if (xrtValueType(array)!=XVALUE_ARRAY) {
        xrtValueRelease(array);
        return UID_INVALID;
    }
    for (size_t i=0;i<xrtValueCount(array);++i) {
        if (xrtValueType(xrtValueArrayAt(array,i))!=XVALUE_OBJECT) {
            xrtValueRelease(array);
            return UID_INVALID;
        }
    }
    *rows=array;
    return UID_OK;
}

int uidGraphRead(const uid_document *doc,uid_id node,int part,xvalue **rows)
{
    const uid_graph_part *schema=uidGraphPart(part);
    uid_value value;
    *rows=NULL;
    if (!schema || uidGetProperty(doc,node,schema->key,&value) || value.kind!=UID_ARRAY) return UID_INVALID;
    return uidGraphRowsRead(value.text,rows);
}

int uidGraphReadAll(const uid_document *doc,uid_id node,xvalue *rows[UID_GRAPH_PART_COUNT])
{
    memset(rows,0,sizeof(*rows)*UID_GRAPH_PART_COUNT);
    int workflow=is_workflow(doc,node);
    for (int part=0;part<UID_GRAPH_PART_COUNT;++part) {
        if (!uidGraphHasPart(workflow,part)) continue;
        int result=uidGraphRead(doc,node,part,&rows[part]);
        if (!result) continue;
        while (--part>=0) {
            xrtValueRelease(rows[part]);
            rows[part]=NULL;
        }
        return result;
    }
    return UID_OK;
}

int uidGraphWrite(const xvalue *rows,char **json)
{
    size_t size=0;
    char *text=xrtJsonStringify(rows,false,&size);
    *json=text && size<=UID_MAX_ARRAY_BYTES ? uid_dup(text) : NULL;
    xrtFree(text);
    return *json ? UID_OK : UID_ERROR;
}

int uidGraphStore(uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],
                  unsigned changed,const char *selected_node,const char *selected_edge)
{
    char *json[UID_GRAPH_PART_COUNT]={0};
    uid_change values[UID_GRAPH_PART_COUNT+2];
    int count=0,result=UID_OK;
    for (int part=0;!result && part<UID_GRAPH_PART_COUNT;++part) {
        if (!(changed&(1u<<part))) continue;
        result=uidGraphWrite(rows[part],&json[part]);
        if (!result) values[count++]=(uid_change){node,uidGraphPart(part)->key,uidArray(json[part])};
    }
    if (selected_node) values[count++]=(uid_change){node,"data.selectedNode",uidString(selected_node)};
    if (selected_edge) values[count++]=(uid_change){node,"data.selectedEdge",uidString(selected_edge)};
    if (!result && count) result=uidSetProperties(doc,values,count);
    for (int part=0;part<UID_GRAPH_PART_COUNT;++part) uidFree(json[part]);
    return result;
}

int uidGraphPosition(uid_document *doc,uid_id node,const char *id,float x,float y)
{
    xvalue *rows[UID_GRAPH_PART_COUNT]={0};
    int result=uidGraphRead(doc,node,UID_GRAPH_NODES,&rows[UID_GRAPH_NODES]);
    if (result) return result;
    xvalue *nodes=rows[UID_GRAPH_NODES];
    result=UID_NOT_FOUND;
    for (size_t i=0;i<xrtValueCount(nodes);++i) {
        xvalue *row=xrtValueArrayAt(nodes,i);
        if (strcmp(uidGraphText(row,"id",""),id)) continue;
        result=uidGraphSetField(row,"x",xrtValueFloat(x));
        if (!result) result=uidGraphSetField(row,"y",xrtValueFloat(y));
        if (!result) result=uidGraphStore(doc,node,rows,1u<<UID_GRAPH_NODES,id,"");
        break;
    }
    xrtValueRelease(nodes);
    return result;
}

int uidGraphConnect(uid_document *doc,uid_id node,xui_widget control,int origin_node,int origin_port,int target_node,int target_port)
{
    int workflow=is_workflow(doc,node);
    xui_workflow work=workflow ? xuiWorkflowWidgetGetWorkflow(control) : NULL;
    xui_flow_graph graph=workflow ? (work ? xuiWorkflowGetGraph(work) : NULL) : xuiFlowGraphWidgetGetGraph(control);
    if (!graph) return UID_NOT_FOUND;
    xui_flow_node_info_t from={.iSize=sizeof(from)},to={.iSize=sizeof(to)};
    xui_flow_port_info_t output={.iSize=sizeof(output)},input={.iSize=sizeof(input)};
    if (xuiFlowGraphGetNode(graph,origin_node,&from) || xuiFlowGraphGetNode(graph,target_node,&to) ||
        xuiFlowGraphGetPort(graph,origin_node,origin_port,&output) || xuiFlowGraphGetPort(graph,target_node,target_port,&input))
        return UID_INVALID;
    if (output.iDirection==input.iDirection || output.iKind!=input.iKind) return UID_CONFLICT;
    if (output.iDirection==XUI_FLOW_PORT_INPUT) {
        xui_flow_node_info_t swap_node=from;
        xui_flow_port_info_t swap_port=output;
        from=to;
        to=swap_node;
        output=input;
        input=swap_port;
    }
    xvalue *rows[UID_GRAPH_PART_COUNT]={0};
    int result=uidGraphRead(doc,node,UID_GRAPH_EDGES,&rows[UID_GRAPH_EDGES]);
    if (result) return result;
    xvalue *edges=rows[UID_GRAPH_EDGES];
    char id[48];
    for (size_t suffix=1;;++suffix) {
        snprintf(id,sizeof(id),"edge%zu",suffix);
        size_t i=0;
        while (i<xrtValueCount(edges) && strcmp(uidGraphText(xrtValueArrayAt(edges,i),"id",""),id)) ++i;
        if (i==xrtValueCount(edges)) break;
    }
    const xui_flow_edge_desc_t edge={.iSize=sizeof(edge),.sId=id,.sFromNode=from.sId,.sFromPort=output.sId,
        .sToNode=to.sId,.sToPort=input.sId,.iKind=output.iKind,.iRouteStyle=(int)uid_num(doc,node,"behavior.defaultRoute",0)};
    xvalue *row=xrtValueObject();
    if (!row) result=UID_ERROR;
    const char *keys[]={"id","fromNode","fromPort","toNode","toPort"};
    const char *values[]={id,from.sId,output.sId,to.sId,input.sId};
    for (int i=0;!result && i<5;++i)
        result=uidGraphSetField(row,keys[i],xrtValueString((xstrview){values[i],strlen(values[i])}));
    if (!result) result=uidGraphSetField(row,"kind",xrtValueInt(output.iKind));
    if (!result) {
        int native=work ? xuiWorkflowConnect(work,id,from.sId,output.sId,to.sId,input.sId,NULL)
                        : xuiFlowGraphAddEdge(graph,&edge,NULL);
        if (native) result=UID_CONFLICT;
    }
    if (!result && !xrtValueArrayAppend(edges,row)) result=UID_ERROR;
    xrtValueRelease(row);
    if (!result) result=uidGraphStore(doc,node,rows,1u<<UID_GRAPH_EDGES,"",id);
    xrtValueRelease(edges);
    return result;
}

xui_widget uidGraphCanvas(xui_widget widget,int workflow)
{
    return widget && workflow ? xuiWorkflowWidgetGetCanvas(widget) : widget;
}

xui_flow_graph_desc_t uidGraphStyle(const uid_document *doc,uid_id node,int workflow)
{
#define COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) .FIELD=(uint32_t)uid_num(doc,node,KEY,workflow ? WORKFLOW : FLOW),
    return (xui_flow_graph_desc_t){.iSize=sizeof(xui_flow_graph_desc_t),UID_GRAPH_COLORS(COLOR)};
#undef COLOR
}

#define TRY(CALL) do { int result_=(CALL); if (result_!=XUI_OK) return result_; } while (0)
static int add_port(xui_flow_graph graph,int node,const char *id,const xvalue *row,int direction,int kind)
{
    for (int i=0;i<xuiFlowGraphGetNodePortCount(graph,node);++i) {
        xui_flow_port_info_t state={.iSize=sizeof(state)};
        TRY(xuiFlowGraphGetPort(graph,node,i,&state));
        if (!strcmp(state.sId,id)) return XUI_OK;
    }
    const xui_flow_port_desc_t port={.iSize=sizeof(port),.sId=id,.sTitle=uidGraphText(row,"title",id),
        .sDataType=uidGraphText(row,"dataType",""),.iDirection=direction,.iKind=kind,.bRequired=uidGraphBool(row,"required"),
        .bMulti=uidGraphBool(row,"multiple"),.bDynamic=uidGraphBool(row,"dynamic")};
    return xuiFlowGraphAddPort(graph,node,&port,NULL);
}

static int add_nodes(xui_flow_graph graph,const xvalue *nodes,const xvalue *configs)
{
    for (size_t i=0;i<xrtValueCount(nodes);++i) {
        const xvalue *row=xrtValueArrayAt(nodes,i);
        const char *id=uidGraphText(row,"id","");
        if (!*id) return UID_INVALID;
        const xui_flow_node_desc_t node={.iSize=sizeof(node),.sId=id,.sType=uidGraphText(row,"type","node"),
            .sTitle=uidGraphText(row,"title",id),.sSummary=uidGraphText(row,"summary",""),
            .fX=(float)uidGraphNumber(row,"x",40),.fY=(float)uidGraphNumber(row,"y",40),
            .fW=(float)fmax(24,uidGraphNumber(row,"width",150)),.fH=(float)fmax(24,uidGraphNumber(row,"height",86))};
        TRY(xuiFlowGraphAddNode(graph,&node,NULL));
        const char *preview=uidGraphText(row,"preview","");
        int state=(int)uidGraphNumber(row,"state",0);
        if (state || *preview) TRY(xuiFlowGraphSetNodeRunState(graph,id,state,preview));
        xvalue *config=NULL;
        int result=UID_OK;
        for (size_t j=0;j<xrtValueCount(configs);++j) {
            const xvalue *entry=xrtValueArrayAt(configs,j);
            if (strcmp(uidGraphText(entry,"node",""),id)) continue;
            const char *key=uidGraphText(entry,"key","");
            const xvalue *value=uidGraphField(entry,"value");
            if (!*key || !value) continue;
            if (!config) config=xrtValueObject();
            if (!config || !xrtValueObjectSet(config,(xstrview){key,strlen(key)},(xvalue*)value)) {
                result=UID_ERROR;
                break;
            }
        }
        if (!result && config) result=xuiFlowGraphSetNodeConfig(graph,id,config);
        xrtValueRelease(config);
        if (result) return result;
    }
    return XUI_OK;
}

static int add_edges(xui_flow_graph graph,const xvalue *edges,int default_route)
{
    for (size_t i=0;i<xrtValueCount(edges);++i) {
        const xvalue *row=xrtValueArrayAt(edges,i);
        int route=(int)uidGraphNumber(row,"route",-1);
        const xui_flow_edge_desc_t edge={.iSize=sizeof(edge),.sId=uidGraphText(row,"id",""),
            .sFromNode=uidGraphText(row,"fromNode",""),.sFromPort=uidGraphText(row,"fromPort",""),
            .sToNode=uidGraphText(row,"toNode",""),.sToPort=uidGraphText(row,"toPort",""),
            .iKind=(int)uidGraphNumber(row,"kind",0),.iRouteStyle=route<0 ? default_route : route,
            .fRouteBias=(float)uidGraphNumber(row,"bias",0),.fRouteSourceOffset=(float)uidGraphNumber(row,"sourceOffset",0),
            .fRouteTargetOffset=(float)uidGraphNumber(row,"targetOffset",0)};
        int from=xuiFlowGraphFindNode(graph,edge.sFromNode),to=xuiFlowGraphFindNode(graph,edge.sToNode);
        if (from<0 || to<0 || !*edge.sId || !*edge.sFromPort || !*edge.sToPort) continue;
        TRY(add_port(graph,from,edge.sFromPort,NULL,XUI_FLOW_PORT_OUTPUT,edge.iKind));
        TRY(add_port(graph,to,edge.sToPort,NULL,XUI_FLOW_PORT_INPUT,edge.iKind));
        TRY(xuiFlowGraphAddEdgePreserveInvalid(graph,&edge,NULL));
        const char *preview=uidGraphText(row,"preview","");
        int state=(int)uidGraphNumber(row,"state",0);
        if (state || *preview) TRY(xuiFlowGraphSetEdgeRunState(graph,edge.sId,state,preview));
    }
    return XUI_OK;
}

int uidGraphDiagnostics(xui_flow_graph graph,const xvalue *items)
{
    for (size_t i=0;i<xrtValueCount(items);++i) {
        const xvalue *row=xrtValueArrayAt(items,i);
        const char *message=uidGraphText(row,"message","");
        if (!*message) continue;
        const xui_flow_diagnostic_desc_t diagnostic={.iSize=sizeof(diagnostic),.sMessage=message,
            .iSeverity=(int)fmax(1,uidGraphNumber(row,"severity",1)),.sCode=uidGraphText(row,"code",""),
            .sNode=uidGraphText(row,"node",""),.sEdge=uidGraphText(row,"edge",""),.sPath=uidGraphText(row,"path","")};
        TRY(xuiFlowGraphAddDiagnostic(graph,&diagnostic,NULL));
    }
    return XUI_OK;
}

int uidGraphInitialize(const uid_document *doc,uid_id node,int workflow,float zoom,xui_flow_graph graph)
{
    TRY(xuiFlowGraphSetCommandHistoryLimit(graph,(int)uid_num(doc,node,"behavior.commandHistoryLimit",128)));
    const xui_flow_viewport_t viewport={.iSize=sizeof(viewport),.fPanX=(float)uid_num(doc,node,"value.panX",workflow ? 20 : 28),
        .fPanY=(float)uid_num(doc,node,"value.panY",workflow ? 90 : 24),.fZoom=(float)uid_num(doc,node,"value.zoom",workflow ? .75 : .85)*zoom,
        .fWidth=(float)uid_num(doc,node,"width",workflow ? 460 : 420)*zoom,.fHeight=(float)uid_num(doc,node,"height",workflow ? 280 : 260)*zoom};
    return xuiFlowGraphSetViewport(graph,&viewport);
}

static int build_graph(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],float zoom,xui_flow_graph graph)
{
    TRY(uidGraphInitialize(doc,node,0,zoom,graph));
    TRY(add_nodes(graph,rows[UID_GRAPH_NODES],rows[UID_GRAPH_CONFIGS]));
    const xvalue *ports=rows[UID_GRAPH_PORTS];
    for (size_t i=0;i<xrtValueCount(ports);++i) {
        const xvalue *row=xrtValueArrayAt(ports,i);
        const char *id=uidGraphText(row,"id","");
        int owner=xuiFlowGraphFindNode(graph,uidGraphText(row,"node",""));
        if (owner>=0 && *id) TRY(add_port(graph,owner,id,row,(int)uidGraphNumber(row,"direction",0),(int)uidGraphNumber(row,"kind",0)));
    }
    TRY(add_edges(graph,rows[UID_GRAPH_EDGES],(int)uid_num(doc,node,"behavior.defaultRoute",0)));
    TRY(uidGraphDiagnostics(graph,rows[UID_GRAPH_DIAGNOSTICS]));
    const char *id=uid_text(doc,node,"data.selectedNode","");
    if (*id && xuiFlowGraphFindNode(graph,id)>=0) TRY(xuiFlowGraphSelectNode(graph,id,1));
    id=uid_text(doc,node,"data.selectedEdge","");
    if (*id && xuiFlowGraphFindEdge(graph,id)>=0) TRY(xuiFlowGraphSelectEdge(graph,id,1));
    return xuiFlowGraphMarkClean(graph);
}

int uidGraphBuild(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],float zoom,xui_flow_graph *out)
{
    xvalue *loaded[UID_GRAPH_PART_COUNT]={0};
    *out=NULL;
    int result=rows ? UID_OK : uidGraphReadAll(doc,node,loaded);
    if (!result) result=xuiFlowGraphCreate(out);
    if (!result) result=build_graph(doc,node,rows ? rows : loaded,zoom,*out);
    for (int i=0;i<UID_GRAPH_PART_COUNT;++i) xrtValueRelease(loaded[i]);
    if (result && *out) {
        xuiFlowGraphDestroy(*out);
        *out=NULL;
    }
    return result;
}

int uidGraphApplyStyle(xui_widget widget,const xui_flow_graph_desc_t *style)
{
#define COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) \
    {.iSize=sizeof(xui_style_property_t),.sName=STYLE,.tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=style->FIELD}},
    const xui_style_property_t props[]={UID_GRAPH_COLORS(COLOR)};
#undef COLOR
    return xuiWidgetSetInlineStyle(widget,props,(int)(sizeof(props)/sizeof(*props)));
}

int uidGraphCreateWidget(const uid_document *doc,uid_id node,xui_context context,xui_widget *out)
{
    int workflow=is_workflow(doc,node);
    xui_flow_graph_desc_t style=uidGraphStyle(doc,node,workflow);
    if (workflow) {
        const xui_workflow_desc_t desc={.iSize=sizeof(desc),.tGraph=style};
        TRY(xuiWorkflowWidgetCreate(context,out,&desc));
    } else TRY(xuiFlowGraphWidgetCreate(context,out,&style));
    xui_widget canvas=uidGraphCanvas(*out,workflow);
    int result=canvas ? uidGraphApplyStyle(canvas,&style) : UID_INVALID;
    if (result) {
        xuiWidgetDestroy(*out);
        *out=NULL;
    }
    return result;
}

int uidGraphUpdateWidget(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],xui_widget widget,float zoom)
{
    if (is_workflow(doc,node)) {
        xui_workflow workflow=NULL;
        TRY(uidWorkflowBuild(doc,node,rows,zoom,&workflow));
        int result=xuiWorkflowWidgetSetWorkflow(widget,workflow,1);
        if (result) xuiWorkflowDestroy(workflow);
        return result;
    }
    xui_flow_graph graph=NULL;
    TRY(uidGraphBuild(doc,node,rows,zoom,&graph));
    int result=xuiFlowGraphWidgetSetGraph(widget,graph,1);
    if (result) xuiFlowGraphDestroy(graph);
    return result;
}
#undef TRY

#include "uid_workflow.h"
#include "uid_internal.h"
#include "xrt.h"
#include <math.h>

static xvalue *field_value(const xvalue *row,const char *key)
{
    const xvalue *value=uidGraphField(row,key);
    return value && xrtValueType(value)!=XVALUE_NULL ? (xvalue*)value : NULL;
}

static int is_number(const xvalue *value)
{
    return value && (xrtValueType(value)==XVALUE_INT || xrtValueType(value)==XVALUE_FLOAT);
}

xui_workflow_config_field_desc_t uidWorkflowField(const xvalue *row)
{
    const char *id=uidGraphText(row,"id","");
    xvalue *value=field_value(row,"value");
    int kind=(int)uidGraphNumber(row,"kind",XUI_WORKFLOW_CONFIG_FIELD_STRING);
    xui_workflow_config_field_desc_t field={
        .iSize=sizeof(field),.sId=id,.sTitle=uidGraphText(row,"title",id),
        .iKind=kind ? kind : XUI_WORKFLOW_CONFIG_FIELD_STRING,.bRequired=uidGraphBool(row,"required"),
        .bHasDefault=value!=NULL,.pDefaultValue=value,
        .bHasMin=is_number(field_value(row,"min")),.fMin=uidGraphNumber(row,"min",0),
        .bHasMax=is_number(field_value(row,"max")),.fMax=uidGraphNumber(row,"max",0),
        .sExpressionLanguage=uidGraphText(row,"language",NULL),.pOptions=field_value(row,"options"),
        .pChildren=field_value(row,"children"),.sRefScope=uidGraphText(row,"refScope",NULL),
        .sRefType=uidGraphText(row,"refType",NULL),.sGroup=uidGraphText(row,"group",NULL),.sTab=uidGraphText(row,"tab",NULL)
    };
    return field;
}

static int append_port(xui_flow_port_desc_t *ports,int *count,xui_flow_port_desc_t port)
{
    if (!*port.sId) return UID_INVALID;
    for (int i=0;i<*count;++i) {
        if (strcmp(ports[i].sId,port.sId)) continue;
        ports[i]=port;
        return UID_OK;
    }
    ports[(*count)++]=port;
    return UID_OK;
}

static int describe_ports(const xvalue *type,const xvalue *items,int direction,int *count,const xui_flow_port_desc_t **out)
{
    const char *type_id=uidGraphText(type,"id","");
    const xvalue *short_ports=field_value(type,direction==XUI_FLOW_PORT_OUTPUT ? "outputs" : "inputs");
    size_t shorthand=short_ports ? xrtValueCount(short_ports) : 0,extended=0;
    if (short_ports && xrtValueType(short_ports)!=XVALUE_ARRAY) return UID_INVALID;
    for (size_t i=0;i<xrtValueCount(items);++i) {
        const xvalue *row=xrtValueArrayAt(items,i);
        if (!strcmp(uidGraphText(row,"type",""),type_id) && (int)uidGraphNumber(row,"direction",0)==direction) ++extended;
    }
    *out=NULL;
    *count=0;
    if (!shorthand && !extended) return UID_OK;
    if (shorthand+extended>INT32_MAX) return UID_LIMIT;
    xui_flow_port_desc_t *ports=calloc(shorthand+extended,sizeof(*ports));
    if (!ports) return UID_ERROR;
    *out=ports;
    for (size_t i=0;i<shorthand;++i) {
        const xvalue *value=xrtValueArrayAt(short_ports,i);
        xstrview id;
        if (xrtValueType(value)!=XVALUE_STRING || !xrtValueGetString(value,&id) || !id.Size || memchr(id.Data,0,id.Size))
            return UID_INVALID;
        const xui_flow_port_desc_t port={.iSize=sizeof(port),.sId=id.Data,.sTitle=id.Data,.iDirection=direction};
        int result=append_port(ports,count,port);
        if (result) return result;
    }
    /* A detailed row edits its corresponding shortcut without changing the port's order. */
    for (size_t i=0;i<xrtValueCount(items);++i) {
        const xvalue *row=xrtValueArrayAt(items,i);
        if (strcmp(uidGraphText(row,"type",""),type_id) || (int)uidGraphNumber(row,"direction",0)!=direction) continue;
        const char *id=uidGraphText(row,"id","");
        const xui_flow_port_desc_t port={.iSize=sizeof(port),.sId=id,.sTitle=uidGraphText(row,"title",id),
            .sDataType=uidGraphText(row,"dataType",NULL),.iDirection=direction,.iKind=(int)uidGraphNumber(row,"kind",0),
            .bRequired=uidGraphBool(row,"required"),.bMulti=uidGraphBool(row,"multiple"),.bDynamic=uidGraphBool(row,"dynamic")};
        int result=append_port(ports,count,port);
        if (result) return result;
    }
    return UID_OK;
}

int uidWorkflowType(const xvalue *row,const xvalue *ports,xui_workflow_node_type_desc_t *out)
{
    const char *id=uidGraphText(row,"id","");
    *out=(xui_workflow_node_type_desc_t){.iSize=sizeof(*out),.sId=id,.sTitle=uidGraphText(row,"title",id),
        .iVersion=(int)uidGraphNumber(row,"version",1),.sCategory=uidGraphText(row,"category","Flow"),
        .sDescription=uidGraphText(row,"description",NULL),.sIcon=uidGraphText(row,"icon",NULL)};
    if (!*id) return UID_INVALID;
    int result=describe_ports(row,ports,XUI_FLOW_PORT_INPUT,&out->iInputCount,&out->pInputs);
    if (!result) result=describe_ports(row,ports,XUI_FLOW_PORT_OUTPUT,&out->iOutputCount,&out->pOutputs);
    return result;
}

void uidWorkflowClearType(xui_workflow_node_type_desc_t *type)
{
    free((void*)type->pInputs);
    free((void*)type->pOutputs);
    xrtValueRelease(type->pConfigSchema);
    *type=(xui_workflow_node_type_desc_t){0};
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int register_types(xui_workflow workflow,const xvalue *types,const xvalue *ports,const xvalue *fields)
{
    for (size_t i=0;i<xrtValueCount(types);++i) {
        xui_workflow_node_type_desc_t type;
        int result=uidWorkflowType(xrtValueArrayAt(types,i),ports,&type);
        for (size_t item=0;!result && item<xrtValueCount(fields);++item) {
            const xvalue *row=xrtValueArrayAt(fields,item);
            if (strcmp(type.sId,uidGraphText(row,"type",""))) continue;
            if (!type.pConfigSchema) result=xuiWorkflowConfigSchemaCreate(&type.pConfigSchema);
            const xui_workflow_config_field_desc_t field=uidWorkflowField(row);
            if (!result) result=xuiWorkflowConfigSchemaAddField(type.pConfigSchema,&field);
        }
        if (!result) result=xuiWorkflowRegisterNodeType(workflow,&type,NULL);
        uidWorkflowClearType(&type);
        if (result) return result;
    }
    return UID_OK;
}

static int apply_config(xui_workflow workflow,xui_flow_graph graph,const char *id,const char *type,const xvalue *overrides)
{
    xvalue *config=NULL;
    int result=UID_OK;
    for (size_t i=0;i<xrtValueCount(overrides);++i) {
        const xvalue *row=xrtValueArrayAt(overrides,i);
        if (strcmp(uidGraphText(row,"node",""),id)) continue;
        const char *key=uidGraphText(row,"key","");
        const xvalue *value=uidGraphField(row,"value");
        if (!*key || !value) continue;
        if (!config) {
            result=xuiWorkflowGetNodeConfig(workflow,id,&config);
            if (result) break;
            if (!config) config=xrtValueObject();
        }
        if (!config || !xrtValueObjectSet(config,(xstrview){key,strlen(key)},value)) {
            result=UID_ERROR;
            break;
        }
    }
    if (!result && config) {
        int diagnostics=0;
        result=xuiWorkflowValidateConfig(workflow,type,config,&diagnostics);
        if (!result) result=diagnostics ? xuiFlowGraphSetNodeConfig(graph,id,config)
                                       : xuiWorkflowSetNodeConfig(workflow,id,config);
    }
    xrtValueRelease(config);
    return result;
}

static int create_nodes(xui_workflow workflow,xui_flow_graph graph,const xvalue *nodes,const xvalue *configs)
{
    for (size_t i=0;i<xrtValueCount(nodes);++i) {
        const xvalue *row=xrtValueArrayAt(nodes,i);
        const char *type=uidGraphText(row,"type","");
        const char *id=uidGraphText(row,"id","");
        const float x=(float)uidGraphNumber(row,"x",40),y=(float)uidGraphNumber(row,"y",40);
        TRY(xuiWorkflowAddNode(workflow,type,id,uidGraphText(row,"title",id),x,y,NULL));
        TRY(xuiFlowGraphSetNodeBounds(graph,id,x,y,(float)fmax(24,uidGraphNumber(row,"width",220)),
                                     (float)fmax(24,uidGraphNumber(row,"height",120))));
        TRY(apply_config(workflow,graph,id,type,configs));
        const char *summary=uidGraphText(row,"summary",NULL);
        if (summary) TRY(xuiFlowGraphSetNodeSummary(graph,id,summary));
        const xui_workflow_node_run_state_t state={.iSize=sizeof(state),.sNodeId=id,.iState=(int)uidGraphNumber(row,"state",0),
            .sPreview=uidGraphText(row,"preview","")};
        if (state.iState || *state.sPreview) TRY(xuiWorkflowSetNodeRunState(workflow,&state));
    }
    return UID_OK;
}

static int create_edges(xui_workflow workflow,xui_flow_graph graph,const xvalue *edges,int default_route)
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
        if (!*edge.sId || !*edge.sFromNode || !*edge.sFromPort || !*edge.sToNode || !*edge.sToPort) continue;
        int result=xuiWorkflowConnect(workflow,edge.sId,edge.sFromNode,edge.sFromPort,edge.sToNode,edge.sToPort,NULL);
        if (result==XUI_ERROR_INVALID_ARGUMENT || result==XUI_ERROR_INVALID_STATE) {
            result=xuiFlowGraphAddEdgePreserveInvalid(graph,&edge,NULL);
        }
        if (result) return result;
        TRY(xuiFlowGraphSetEdgeRoute(graph,edge.sId,edge.iRouteStyle,edge.fRouteBias,edge.fRouteSourceOffset,edge.fRouteTargetOffset));
        const xui_workflow_edge_run_state_t state={.iSize=sizeof(state),.sEdgeId=edge.sId,
            .iState=(int)uidGraphNumber(row,"state",0),.sPreview=uidGraphText(row,"preview","")};
        if (state.iState || *state.sPreview) TRY(xuiWorkflowSetEdgeRunState(workflow,&state));
    }
    return UID_OK;
}

static int create_variables(xui_workflow workflow,const xvalue *variables)
{
    for (size_t i=0;i<xrtValueCount(variables);++i) {
        const xvalue *row=xrtValueArrayAt(variables,i);
        const char *id=uidGraphText(row,"id","");
        const xui_workflow_variable_desc_t desc={.iSize=sizeof(desc),.sId=id,.sTitle=uidGraphText(row,"title",id),
            .sType=uidGraphText(row,"type","string"),.sScope=uidGraphText(row,"scope","workflow"),.pDefaultValue=field_value(row,"value")};
        TRY(xuiWorkflowAddVariable(workflow,&desc,NULL));
    }
    return UID_OK;
}

static int build(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],float zoom,xui_workflow workflow)
{
    xui_flow_graph graph=xuiWorkflowGetGraph(workflow);
    if (!graph) return UID_INVALID;
    TRY(uidGraphInitialize(doc,node,1,zoom,graph));
    TRY(register_types(workflow,rows[UID_GRAPH_TYPES],rows[UID_GRAPH_TYPE_PORTS],rows[UID_GRAPH_CONFIG_FIELDS]));
    TRY(create_nodes(workflow,graph,rows[UID_GRAPH_NODES],rows[UID_GRAPH_CONFIGS]));
    TRY(create_edges(workflow,graph,rows[UID_GRAPH_EDGES],(int)uid_num(doc,node,"behavior.defaultRoute",0)));
    TRY(create_variables(workflow,rows[UID_GRAPH_VARIABLES]));
    const char *selected=uid_text(doc,node,"data.selectedNode","");
    if (*selected && xuiFlowGraphFindNode(graph,selected)>=0) TRY(xuiWorkflowSelectNode(workflow,selected,1));
    selected=uid_text(doc,node,"data.selectedEdge","");
    if (*selected && xuiFlowGraphFindEdge(graph,selected)>=0) TRY(xuiFlowGraphSelectEdge(graph,selected,1));
    int diagnostics=0;
    TRY(xuiWorkflowValidateGraph(workflow,&diagnostics));
    TRY(uidGraphDiagnostics(graph,rows[UID_GRAPH_DIAGNOSTICS]));
    return xuiFlowGraphMarkClean(graph);
}

int uidWorkflowBuild(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],float zoom,xui_workflow *out)
{
    xvalue *loaded[UID_GRAPH_PART_COUNT]={0};
    *out=NULL;
    int result=rows ? UID_OK : uidGraphReadAll(doc,node,loaded);
    if (!result) result=xuiWorkflowCreate(out);
    if (!result) result=build(doc,node,rows ? rows : loaded,zoom,*out);
    for (int i=0;i<UID_GRAPH_PART_COUNT;++i) xrtValueRelease(loaded[i]);
    if (result && *out) {
        xuiWorkflowDestroy(*out);
        *out=NULL;
    }
    return result;
}
#undef TRY

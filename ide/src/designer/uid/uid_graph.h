#ifndef UID_GRAPH_H
#define UID_GRAPH_H

#include "uidesign.h"
#include "xui.h"

typedef struct xvalue xvalue;

enum {
    UID_GRAPH_NODES, UID_GRAPH_PORTS, UID_GRAPH_CONFIGS, UID_GRAPH_EDGES, UID_GRAPH_DIAGNOSTICS,
    UID_GRAPH_TYPES, UID_GRAPH_TYPE_PORTS, UID_GRAPH_CONFIG_FIELDS, UID_GRAPH_VARIABLES, UID_GRAPH_PART_COUNT
};
enum { UID_GRAPH_TEXT, UID_GRAPH_NUMBER, UID_GRAPH_BOOLEAN, UID_GRAPH_ENUM, UID_GRAPH_VALUE,
       UID_GRAPH_LIST, UID_GRAPH_OPTIONAL_NUMBER };

typedef struct uid_graph_field {
    const char *id,*label,*initial;
    int kind;
    const char *const *choices;
    int choice_count;
} uid_graph_field;

typedef struct uid_graph_part {
    const char *key,*label;
    const uid_graph_field *fields;
    int count,identity;
} uid_graph_part;

#define UID_GRAPH_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","flowgraph.background.color",0xF6F8FCFFu,0xF4F8FCFFu) \
    F(iGridColor,"appearance.gridColor","网格","flowgraph.grid.color",0xD6DCE67Au,0xD2DCE8BEu) \
    F(iNodeColor,"appearance.nodeColor","节点","flowgraph.node.color",0xFFFFFFFFu,0xFFFFFFFFu) \
    F(iSelectedNodeColor,"appearance.selectedNodeColor","选中节点","flowgraph.node.selected_color",0xE2F2FFFFu,0xE2F2FFFFu) \
    F(iNodeBorderColor,"appearance.nodeBorderColor","节点边框","flowgraph.node.border_color",0x4A5D76B4u,0x4A5D76B4u) \
    F(iPortColor,"appearance.portColor","端口","flowgraph.port.color",0x2A86E6FFu,0x2A86E6FFu) \
    F(iEdgeColor,"appearance.edgeColor","连线","flowgraph.edge.color",0x566C86DCu,0x566C86DCu) \
    F(iSelectedEdgeColor,"appearance.selectedEdgeColor","选中连线","flowgraph.edge.selected_color",0x1A73E8FFu,0x1A73E8FFu)

#define UID_FLOW_NODES \
    "[{\"id\":\"start\",\"type\":\"event.start\",\"title\":\"Start\",\"x\":40,\"y\":150,\"summary\":\"Entry\"}," \
    "{\"id\":\"llm\",\"type\":\"action.llm\",\"title\":\"LLM Prompt\",\"x\":260,\"y\":150,\"width\":170,\"height\":96,\"summary\":\"Prompt step\"}," \
    "{\"id\":\"condition\",\"type\":\"logic.condition\",\"title\":\"Condition\",\"x\":500,\"y\":150,\"width\":170,\"height\":96,\"summary\":\"Branch\"}," \
    "{\"id\":\"end\",\"type\":\"event.end\",\"title\":\"End\",\"x\":740,\"y\":80,\"summary\":\"Done\"}," \
    "{\"id\":\"fallback\",\"type\":\"event.end\",\"title\":\"Fallback\",\"x\":740,\"y\":240,\"summary\":\"Retry path\"}]"
#define UID_FLOW_PORTS \
    "[{\"node\":\"start\",\"id\":\"out\",\"title\":\"Out\",\"direction\":1}," \
    "{\"node\":\"llm\",\"id\":\"in\",\"title\":\"In\",\"required\":true},{\"node\":\"llm\",\"id\":\"out\",\"title\":\"Out\",\"direction\":1}," \
    "{\"node\":\"condition\",\"id\":\"in\",\"title\":\"In\",\"required\":true}," \
    "{\"node\":\"condition\",\"id\":\"true\",\"title\":\"True\",\"direction\":1},{\"node\":\"condition\",\"id\":\"false\",\"title\":\"False\",\"direction\":1}," \
    "{\"node\":\"end\",\"id\":\"in\",\"title\":\"In\",\"required\":true},{\"node\":\"fallback\",\"id\":\"in\",\"title\":\"In\",\"required\":true}]"
#define UID_FLOW_CONFIGS \
    "[{\"node\":\"llm\",\"key\":\"model\",\"value\":\"glm-4\"},{\"node\":\"llm\",\"key\":\"temperature\",\"value\":0.7}," \
    "{\"node\":\"condition\",\"key\":\"enabled\",\"value\":true}]"
#define UID_FLOW_EDGES \
    "[{\"id\":\"e_start_llm\",\"fromNode\":\"start\",\"fromPort\":\"out\",\"toNode\":\"llm\",\"toPort\":\"in\",\"route\":1,\"bias\":0.5,\"sourceOffset\":36,\"targetOffset\":36}," \
    "{\"id\":\"e_llm_condition\",\"fromNode\":\"llm\",\"fromPort\":\"out\",\"toNode\":\"condition\",\"toPort\":\"in\",\"route\":3,\"bias\":0.5,\"sourceOffset\":48,\"targetOffset\":48}," \
    "{\"id\":\"e_condition_end\",\"fromNode\":\"condition\",\"fromPort\":\"true\",\"toNode\":\"end\",\"toPort\":\"in\",\"route\":0,\"bias\":0.45,\"sourceOffset\":36,\"targetOffset\":36}," \
    "{\"id\":\"e_condition_fallback\",\"fromNode\":\"condition\",\"fromPort\":\"false\",\"toNode\":\"fallback\",\"toPort\":\"in\",\"route\":2,\"bias\":0.55,\"sourceOffset\":36,\"targetOffset\":36}]"
#define UID_FLOW_DIAGNOSTICS \
    "[{\"severity\":2,\"code\":\"sample.branch\",\"message\":\"Check branch condition\",\"node\":\"condition\",\"path\":\"nodes.condition\"}]"

const uid_graph_part *uidGraphPart(int part);
int uidGraphPartForKey(const char *key);
int uidGraphIsWorkflow(const char *type);
int uidGraphHasPart(int workflow,int part);
int uidGraphRowsRead(const char *json,xvalue **rows);
int uidGraphRead(const uid_document *doc,uid_id node,int part,xvalue **rows);
int uidGraphReadAll(const uid_document *doc,uid_id node,xvalue *rows[UID_GRAPH_PART_COUNT]);
const xvalue *uidGraphField(const xvalue *row,const char *field);
const char *uidGraphText(const xvalue *row,const char *field,const char *fallback);
double uidGraphNumber(const xvalue *row,const char *field,double fallback);
int uidGraphBool(const xvalue *row,const char *field);
int uidGraphSetField(xvalue *row,const char *field,xvalue *value);
int uidGraphWrite(const xvalue *rows,char **json);
int uidGraphStore(uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],
                  unsigned changed,const char *selected_node,const char *selected_edge);
int uidGraphPosition(uid_document *doc,uid_id node,const char *id,float x,float y);
int uidGraphConnect(uid_document *doc,uid_id node,xui_widget control,int origin_node,int origin_port,int target_node,int target_port);
xui_widget uidGraphCanvas(xui_widget widget,int workflow);
xui_flow_graph_desc_t uidGraphStyle(const uid_document *doc,uid_id node,int workflow);
int uidGraphInitialize(const uid_document *doc,uid_id node,int workflow,float zoom,xui_flow_graph graph);
int uidGraphDiagnostics(xui_flow_graph graph,const xvalue *items);
int uidGraphBuild(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],float zoom,xui_flow_graph *out);
int uidGraphApplyStyle(xui_widget widget,const xui_flow_graph_desc_t *style);
int uidGraphCreateWidget(const uid_document *doc,uid_id node,xui_context context,xui_widget *out);
int uidGraphUpdateWidget(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],xui_widget widget,float zoom);

#endif

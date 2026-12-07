#ifndef UID_WORKFLOW_H
#define UID_WORKFLOW_H

#include "uid_graph.h"

#define UID_WORKFLOW_TYPES \
    "[{\"id\":\"start\",\"title\":\"Start\",\"category\":\"Flow\",\"outputs\":[\"out\"],\"description\":\"Workflow entry\"}," \
    "{\"id\":\"llm.mock\",\"title\":\"LLM Mock\",\"category\":\"Action\",\"inputs\":[\"in\"],\"outputs\":[\"out\"],\"description\":\"Prompt processing\"}," \
    "{\"id\":\"condition\",\"title\":\"Condition\",\"category\":\"Logic\",\"inputs\":[\"in\"],\"outputs\":[\"true\",\"false\"],\"description\":\"Branch by expression\"}," \
    "{\"id\":\"http.mock\",\"title\":\"HTTP Mock\",\"category\":\"Action\",\"inputs\":[\"in\"],\"outputs\":[\"out\"],\"description\":\"HTTP request\"}," \
    "{\"id\":\"variable.mock\",\"title\":\"Variable Mock\",\"category\":\"Data\",\"inputs\":[\"in\"],\"outputs\":[\"out\"],\"description\":\"Variable operation\"}," \
    "{\"id\":\"end\",\"title\":\"End\",\"category\":\"Flow\",\"inputs\":[\"in\"],\"description\":\"Workflow exit\"}]"
#define UID_WORKFLOW_PORTS \
    "[{\"type\":\"start\",\"id\":\"out\",\"title\":\"Out\",\"direction\":1}," \
    "{\"type\":\"llm.mock\",\"id\":\"in\",\"title\":\"In\",\"required\":true},{\"type\":\"llm.mock\",\"id\":\"out\",\"title\":\"Out\",\"direction\":1}," \
    "{\"type\":\"condition\",\"id\":\"in\",\"title\":\"In\",\"required\":true}," \
    "{\"type\":\"condition\",\"id\":\"true\",\"title\":\"True\",\"direction\":1},{\"type\":\"condition\",\"id\":\"false\",\"title\":\"False\",\"direction\":1}," \
    "{\"type\":\"http.mock\",\"id\":\"in\",\"title\":\"In\",\"required\":true},{\"type\":\"http.mock\",\"id\":\"out\",\"title\":\"Out\",\"direction\":1}," \
    "{\"type\":\"variable.mock\",\"id\":\"in\",\"title\":\"In\",\"required\":true},{\"type\":\"variable.mock\",\"id\":\"out\",\"title\":\"Out\",\"direction\":1}," \
    "{\"type\":\"end\",\"id\":\"in\",\"title\":\"In\",\"required\":true}]"
#define UID_WORKFLOW_FIELDS \
    "[{\"type\":\"llm.mock\",\"id\":\"model\",\"title\":\"Model\",\"kind\":1,\"required\":true,\"value\":\"glm\"}," \
    "{\"type\":\"llm.mock\",\"id\":\"temperature\",\"title\":\"Temperature\",\"kind\":4,\"value\":0.7,\"min\":0,\"max\":2}," \
    "{\"type\":\"condition\",\"id\":\"expression\",\"title\":\"Expression\",\"kind\":6,\"required\":true,\"language\":\"xexpr\"}," \
    "{\"type\":\"condition\",\"id\":\"mode\",\"title\":\"Mode\",\"kind\":7,\"value\":\"auto\",\"options\":[\"auto\",\"manual\"]}]"
#define UID_WORKFLOW_NODES \
    "[{\"type\":\"start\",\"id\":\"start\",\"title\":\"Start\",\"x\":30,\"y\":130,\"width\":150,\"height\":86,\"summary\":\"Entry\"}," \
    "{\"type\":\"llm.mock\",\"id\":\"llm\",\"title\":\"LLM Mock\",\"x\":290,\"y\":130,\"width\":170,\"height\":96,\"summary\":\"Prompt\",\"state\":2,\"preview\":\"Running\"}," \
    "{\"type\":\"condition\",\"id\":\"condition\",\"title\":\"Condition\",\"x\":550,\"y\":130,\"width\":170,\"height\":96,\"summary\":\"Branch\"}," \
    "{\"type\":\"end\",\"id\":\"end\",\"title\":\"End\",\"x\":810,\"y\":40,\"width\":150,\"height\":86,\"summary\":\"Done\"}," \
    "{\"type\":\"http.mock\",\"id\":\"http\",\"title\":\"HTTP Mock\",\"x\":810,\"y\":220,\"width\":170,\"height\":96,\"summary\":\"Fallback\"}]"
#define UID_WORKFLOW_CONFIGS \
    "[{\"node\":\"llm\",\"key\":\"model\",\"value\":\"glm-4\"},{\"node\":\"llm\",\"key\":\"temperature\",\"value\":0.7}," \
    "{\"node\":\"condition\",\"key\":\"expression\",\"value\":\"${input.ready}\"},{\"node\":\"condition\",\"key\":\"mode\",\"value\":\"auto\"}]"
#define UID_WORKFLOW_EDGES \
    "[{\"id\":\"e_start_llm\",\"fromNode\":\"start\",\"fromPort\":\"out\",\"toNode\":\"llm\",\"toPort\":\"in\",\"route\":1,\"state\":1,\"bias\":0.5,\"sourceOffset\":36,\"targetOffset\":36}," \
    "{\"id\":\"e_llm_condition\",\"fromNode\":\"llm\",\"fromPort\":\"out\",\"toNode\":\"condition\",\"toPort\":\"in\",\"route\":3,\"bias\":0.5,\"sourceOffset\":48,\"targetOffset\":48}," \
    "{\"id\":\"e_condition_end\",\"fromNode\":\"condition\",\"fromPort\":\"true\",\"toNode\":\"end\",\"toPort\":\"in\",\"route\":0,\"bias\":0.45,\"sourceOffset\":36,\"targetOffset\":36}," \
    "{\"id\":\"e_condition_http\",\"fromNode\":\"condition\",\"fromPort\":\"false\",\"toNode\":\"http\",\"toPort\":\"in\",\"route\":2,\"bias\":0.55,\"sourceOffset\":36,\"targetOffset\":36}]"
#define UID_WORKFLOW_VARIABLES "[{\"id\":\"var_prompt\",\"title\":\"Prompt\",\"type\":\"string\",\"scope\":\"workflow\",\"value\":\"user_prompt\"}]"

xui_workflow_config_field_desc_t uidWorkflowField(const xvalue *row);
int uidWorkflowType(const xvalue *row,const xvalue *ports,xui_workflow_node_type_desc_t *out);
void uidWorkflowClearType(xui_workflow_node_type_desc_t *type);
int uidWorkflowBuild(const uid_document *doc,uid_id node,xvalue *const rows[UID_GRAPH_PART_COUNT],float zoom,xui_workflow *out);

#endif

/* Compile with -I<graph> and link graph_native.c plus the graph test runtime.
   Count only queue expansions in the traversal unit, after full graph loading. */
#include "test/graph_test.h"
#include "graph_internal.h"

static int expanded;

static xgnode* count_expansion(xgmodel* model)
{
    ++expanded;
    return xgNodes(model);
}

#define xgNodes(model) count_expansion(model)
#include "graph_traversal.c"
#undef xgNodes

static int measure(xvalue* graph, int target)
{
    char label[32];
    int length = snprintf(label, sizeof(label), "v%d", target);
    expanded = 0;
    xvalue* path = xg_shortest_path(graph, "v0", 2, label, (size_t)length);
    assert(path && xrtValueCount(path) == (size_t)target + 1);
    for (int i = 0; i <= target; ++i) {
        length = snprintf(label, sizeof(label), "v%d", i);
        assert(named(xrtValueArrayAt(path, i), label, (size_t)length));
    }
    xrtValueRelease(path);
    printf("target=%d expanded=%d\n", target, expanded);
    return expanded;
}

int main(void)
{
    xmemdebugsnapshot initial;
    xrtMemDebugSnapshot(&initial);
    xvalue* graph = xrtValueArray();
    assert(graph);
    for (int i = 1; i < XG_MAX_NODES; ++i) {
        char from[32], to[32];
        snprintf(from, sizeof(from), "v%d", i - 1);
        snprintf(to, sizeof(to), "v%d", i);
        edge(graph, from, to, 1.0);
    }
    int same = measure(graph, 0);
    int near_count = measure(graph, 1);
    int middle = measure(graph, XG_MAX_NODES / 2);
    int last = measure(graph, XG_MAX_NODES - 1);
    expanded = 0;
    xvalue* all = xg_bfs(graph, "v0", 2);
    assert(all && xrtValueCount(all) == XG_MAX_NODES);
    printf("full BFS expanded=%d\n", expanded);
    assert(expanded == XG_MAX_NODES);
    xrtValueRelease(all);

    /* Even a zero-edge answer must reject an invalid row at the end. */
    assert(xrtValueArrayAppendNew(graph, xrtValueArray()));
    assert(!xg_shortest_path(graph, "v0", 2, "v0", 2));
    assert(xrtErrorKind(xrtGetError()) == XERR_VALUE);
    xrtValueRelease(graph);
    balanced(&initial);
    return !(same == 0 && near_count == 1 &&
             middle == XG_MAX_NODES / 2 && last == XG_MAX_NODES - 1);
}

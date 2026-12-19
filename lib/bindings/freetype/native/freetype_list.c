#include "../include/freetype_list_abi.h"
#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef struct {
    FT_ListNodeRec link;  // FT_List_Finalize passes the first member to memory.free.
    FT_List owner;
    size_t refs;
} Node;

API void *xl_ft_node_new(void *data)
{
    Node *node = calloc(1, sizeof(*node));
    if (node) {
        node->link.data = data;
        node->refs = 1;
    }
    return node;
}

API void xl_ft_node_retain(void *handle)
{
    ++((Node *)handle)->refs;
}

API void xl_ft_node_release(void *handle)
{
    if (handle && !--((Node *)handle)->refs) free(handle);
}

API void *xl_ft_node_data(void *node) { return ((Node *)node)->link.data; }
API int xl_ft_node_linked(void *node) { return ((Node *)node)->owner != NULL; }

API void *xl_ft_node_neighbor(void *node, int forward)
{
    FT_ListNode link = node;
    return forward ? link->next : link->prev;
}

API void *xl_ft_list_new(void) { return calloc(1, sizeof(FT_ListRec)); }

API void *xl_ft_list_end(void *list, int tail)
{
    return tail ? ((FT_List)list)->tail : ((FT_List)list)->head;
}

API void *xl_ft_list_find(void *list, void *data) { return FT_List_Find(list, data); }

API int xl_ft_list_add(void *list, void *handle, int front)
{
    Node *node = handle;
    if (node->owner) return 0;
    node->owner = list;
    xl_ft_node_retain(node);
    if (front) FT_List_Insert(list, &node->link);
    else FT_List_Add(list, &node->link);
    return 1;
}

static void detach(FT_Memory memory, void *handle)
{
    (void)memory;
    Node *node = handle;
    // Finalize advances through the original forward chain. Break a
    // backward link before the previous node can be freed.
    if (node->link.next && node->link.next->prev == &node->link)
        node->link.next->prev = NULL;
    node->owner = NULL;
    node->link.prev = node->link.next = NULL;
    xl_ft_node_release(node);
}

API int xl_ft_list_remove(void *list, void *handle)
{
    Node *node = handle;
    if (node->owner != list) return 0;
    FT_List_Remove(list, &node->link);
    detach(NULL, node);
    return 1;
}

API int xl_ft_list_up(void *list, void *handle)
{
    Node *node = handle;
    if (node->owner != list) return 0;
    FT_List_Up(list, &node->link);
    return 1;
}

typedef struct {
    xl_ft_visit visit;
    xl_ft_dispose dispose;
    void *user;
} Call;

static FT_Error visit_node(FT_ListNode node, void *opaque)
{
    Call *call = opaque;
    return call->visit(node, call->user);
}

API FT_Error xl_ft_list_iterate(void *list, xl_ft_visit visit, void *user)
{
    Call call = {visit, NULL, user};
    return FT_List_Iterate(list, visit_node, &call);
}

static void dispose_data(FT_Memory memory, void *data, void *opaque)
{
    (void)memory;
    Call *call = opaque;
    call->dispose(data, call->user);
}

API void xl_ft_list_clear(void *list, xl_ft_dispose dispose, void *user)
{
    Call call = {NULL, dispose, user};
    struct FT_MemoryRec_ memory = {.free = detach};
    FT_List_Finalize(list, dispose ? dispose_data : NULL, &memory, &call);
}

API void xl_ft_list_delete(void *list)
{
    if (!list) return;
    xl_ft_list_clear(list, NULL, NULL);
    free(list);
}

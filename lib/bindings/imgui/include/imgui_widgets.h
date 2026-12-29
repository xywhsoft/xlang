#ifndef XL_IMGUI_WIDGETS_H
#define XL_IMGUI_WIDGETS_H
#include "dcimgui.h"
#include <string.h>
#include <stdlib.h>
#include <limits.h>
#include <stddef.h>

/* Work in screen space after rounding to float, like the renderer. */
static inline double xl_imgui_turn(ImVec2 a, ImVec2 b, ImVec2 c) {
    return ((double)b.x - a.x) * ((double)c.y - a.y) - ((double)b.y - a.y) * ((double)c.x - a.x);
}

static inline int xl_imgui_between(ImVec2 a, ImVec2 b, ImVec2 p) {
    return (a.x <= b.x ? a.x <= p.x && p.x <= b.x : b.x <= p.x && p.x <= a.x) &&
           (a.y <= b.y ? a.y <= p.y && p.y <= b.y : b.y <= p.y && p.y <= a.y);
}

static inline int xl_imgui_crosses(ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d) {
    double ac = xl_imgui_turn(a, b, c), ad = xl_imgui_turn(a, b, d);
    double ca = xl_imgui_turn(c, d, a), cb = xl_imgui_turn(c, d, b);
    if (ac == 0 && xl_imgui_between(a, b, c)) return 1;
    if (ad == 0 && xl_imgui_between(a, b, d)) return 1;
    if (ca == 0 && xl_imgui_between(c, d, a)) return 1;
    if (cb == 0 && xl_imgui_between(c, d, b)) return 1;
    return ac * ad < 0 && ca * cb < 0;
}

/* Accept either winding. ImGui wants clockwise order for the AA fringe.
 * Reject repeated, collinear or crossing edges before native triangulation. */
static inline int xl_imgui_polygon(ImVec2 *p, int n) {
    int positive = 0, negative = 0;
    double area = 0;
    if (!p || n < 3 || n > 512) return 0;
    for (int i = 0; i < n; ++i) {
        int next = (i + 1) % n;
        double turn = xl_imgui_turn(p[i], p[next], p[(i + 2) % n]);
        if (turn == 0) return 0;
        if (turn > 0) positive = 1;
        else negative = 1;
        area += xl_imgui_turn(p[0], p[i], p[next]);
        for (int j = i + 2; j < n; ++j) {
            if (i == 0 && j == n - 1) continue;
            if (xl_imgui_crosses(p[i], p[next], p[j], p[(j + 1) % n])) return 0;
        }
    }
    if (area == 0) return 0;
    if (area < 0) {
        for (int i = 1, j = n - 1; i < j; ++i, --j) {
            ImVec2 saved = p[i];
            p[i] = p[j];
            p[j] = saved;
        }
    }
    return positive && negative ? 2 : 1;
}

/* Modes 0, 1 and 2 draw an open line, closed line or filled polygon. */
static inline int xl_imgui_canvas(const ImVec2 *points, int count, ImVec2 origin, ImVec4 color,
                                  int mode, float thickness) {
    ImVec2 xy[1024];
    if (!points || mode < 0 || mode > 2 || count < (mode ? 3 : 2) || count > 1024 ||
        !(thickness > 0 && thickness <= 4096)) return 0;
    for (int i = 0; i < count; ++i) {
        float x = origin.x + points[i].x, y = origin.y + points[i].y;
        if (!(x >= -1048576 && x <= 1048576 && y >= -1048576 && y <= 1048576)) return 0;
        if (i && xy[i - 1].x == x && xy[i - 1].y == y) return 0;
        xy[i].x = x;
        xy[i].y = y;
    }
    if (mode && xy[0].x == xy[count - 1].x && xy[0].y == xy[count - 1].y) return 0;
    int shape = mode == 2 ? xl_imgui_polygon(xy, count) : 0;
    if (mode == 2 && !shape) return 0;
    ImDrawList *list = ImGui_GetWindowDrawList();
    /* Non-offset renderers use 16-bit indices. Budget for AA thick lines. */
    if (!(list->Flags & ImDrawListFlags_AllowVtxOffset) &&
        list->_VtxCurrentIdx >= 65536u - (unsigned)count * (shape ? 2u : 4u)) return -1;
    ImU32 ink = ImGui_GetColorU32ImVec4(color);
    if (shape == 1) ImDrawList_AddConvexPolyFilled(list, xy, count, ink);
    else if (shape == 2) ImDrawList_AddConcavePolyFilled(list, xy, count, ink);
    else ImDrawList_AddPolyline(list, xy, count, ink, mode ? ImDrawFlags_Closed : 0, thickness);
    return 1;
}

/* Read draw lists only while the ImDrawData owner is alive. Return plain
 * scalars so callers retain no pointers to the next frame's vector storage. */
static inline int xl_imgui_pixel_size(const ImDrawData *frame, int *width, int *height) {
    *width = *height = 0;
    if (!frame || !frame->Valid || frame->CmdListsCount < 0 || frame->CmdListsCount != frame->CmdLists.Size ||
        !(frame->FramebufferScale.x > 0) || !(frame->FramebufferScale.y > 0))
        return 0;
    float w = frame->DisplaySize.x * frame->FramebufferScale.x;
    float h = frame->DisplaySize.y * frame->FramebufferScale.y;
    if (!(w >= 0 && w < 2147483648.0f && h >= 0 && h < 2147483648.0f)) return 0;
    *width = (int)w;
    *height = (int)h;
    return 1;
}

static inline const ImDrawList *xl_imgui_draw_list(const ImDrawData *frame, int list) {
    if (!frame || !frame->Valid || list < 0 || list >= frame->CmdListsCount ||
        list >= frame->CmdLists.Size || frame->CmdLists.Size > frame->CmdLists.Capacity || !frame->CmdLists.Data) return NULL;
    return frame->CmdLists.Data[list];
}

static inline int xl_imgui_command_count(const ImDrawData *frame, int list) {
    const ImDrawList *data = xl_imgui_draw_list(frame, list);
    return data && data->CmdBuffer.Size <= data->CmdBuffer.Capacity ? data->CmdBuffer.Size : -1;
}

static inline const ImDrawCmd *xl_imgui_draw_command(const ImDrawList *data, int index) {
    if (!data || index < 0 || index >= data->CmdBuffer.Size || data->CmdBuffer.Size > data->CmdBuffer.Capacity ||
        !data->CmdBuffer.Data) return NULL;
    return &data->CmdBuffer.Data[index];
}

static inline int xl_imgui_command_range(const ImDrawData *frame, int list, int index,
                                         unsigned *first, unsigned *base, unsigned *count, int *callback) {
    *first = *base = *count = 0;
    *callback = 0;
    const ImDrawList *data = xl_imgui_draw_list(frame, list);
    const ImDrawCmd *cmd = xl_imgui_draw_command(data, index);
    if (!cmd || data->IdxBuffer.Size < 0 || data->VtxBuffer.Size < 0) return 0;
    if (!cmd->UserCallback && (cmd->IdxOffset > (unsigned)data->IdxBuffer.Size ||
        cmd->ElemCount > (unsigned)data->IdxBuffer.Size - cmd->IdxOffset ||
        cmd->VtxOffset > (unsigned)data->VtxBuffer.Size)) return 0;
    *first = cmd->IdxOffset;
    *base = cmd->VtxOffset;
    *count = cmd->ElemCount;
    *callback = cmd->UserCallback != NULL;
    return 1;
}

/* A texture reference holds an external ID or a pointer into ImGui's
 * texture list. Resolve pointers against this frame before reading them.
 * Never call GetTexID() on an atlas that has not been uploaded yet. */
static inline int xl_imgui_texture_count(const ImDrawData *frame) {
    if (!frame || !frame->Valid || !frame->Textures) return -1;
    const ImVector_ImTextureDataPtr *table = frame->Textures;
    if (table->Size < 0 || table->Size > table->Capacity || (table->Size && !table->Data)) return -1;
    return table->Size;
}

static inline int xl_imgui_command_texture(const ImDrawData *frame, int list, int index,
                                           int *slot, unsigned long long *id) {
    *slot = -1;
    *id = 0;
    const ImDrawCmd *cmd = xl_imgui_draw_command(xl_imgui_draw_list(frame, list), index);
    if (!cmd || cmd->UserCallback) return 0;
    const ImTextureData *texture = cmd->TexRef._TexData;
    if (!texture) {
        *id = cmd->TexRef._TexID;
        return 1;
    }
    if (cmd->TexRef._TexID != ImTextureID_Invalid) return 0;
    int count = xl_imgui_texture_count(frame);
    for (int i = 0; i < count; ++i) {
        if (frame->Textures->Data[i] != texture) continue;
        *slot = i;
        *id = texture->TexID;
        return 1;
    }
    return 0;
}

static inline int xl_imgui_copy_texture(const ImDrawData *frame, int slot, size_t limit,
                                        void **copy, size_t *size, int *width, int *height, int *channels) {
    *copy = NULL;
    *size = 0;
    *width = *height = *channels = 0;
    if (slot < 0 || slot >= xl_imgui_texture_count(frame)) return 0;
    const ImTextureData *tex = frame->Textures->Data[slot];
    if (!tex || !tex->Pixels || tex->Width <= 0 || tex->Height <= 0 ||
        (tex->Status != ImTextureStatus_OK && tex->Status != ImTextureStatus_WantCreate &&
         tex->Status != ImTextureStatus_WantUpdates)) return 0;
    int stride = tex->Format == ImTextureFormat_RGBA32 ? 4 :
                 tex->Format == ImTextureFormat_Alpha8 ? 1 : 0;
    if (!stride || tex->BytesPerPixel != stride || tex->Width > INT_MAX / stride / tex->Height) return 0;
    size_t length = (size_t)tex->Width * tex->Height * stride;
    if (length > limit) return -2;
    void *dst = malloc(length);
    if (!dst) return -1;
    memcpy(dst, tex->Pixels, length);
    *copy = dst;
    *size = length;
    *width = tex->Width;
    *height = tex->Height;
    *channels = stride;
    return 1;
}

/* The pinned ABI uses four floats and an RGBA word per vertex, and
 * 16-bit list-local indices. Reject incompatible layouts at build time. */
typedef char xl_imgui_mesh_layout[
    sizeof(ImDrawVert) == 20 && offsetof(ImDrawVert, pos) == 0 &&
    offsetof(ImDrawVert, uv) == 8 && offsetof(ImDrawVert, col) == 16 &&
    sizeof(ImDrawIdx) == 2 ? 1 : -1];

static inline int xl_imgui_mesh_valid(const ImDrawData *frame, int list) {
    const ImDrawList *data = xl_imgui_draw_list(frame, list);
    if (!data || data->CmdBuffer.Size < 0 || data->VtxBuffer.Size < 0 || data->IdxBuffer.Size < 0 ||
        data->CmdBuffer.Size > data->CmdBuffer.Capacity || data->VtxBuffer.Size > data->VtxBuffer.Capacity ||
        data->IdxBuffer.Size > data->IdxBuffer.Capacity ||
        (data->VtxBuffer.Size && !data->VtxBuffer.Data) ||
        (data->IdxBuffer.Size && !data->IdxBuffer.Data)) return 0;
    for (int i = 0; i < data->CmdBuffer.Size; ++i) {
        unsigned first, base, count;
        int callback;
        if (!xl_imgui_command_range(frame, list, i, &first, &base, &count, &callback)) return 0;
        if (callback) continue;
        unsigned limit = (unsigned)data->VtxBuffer.Size - base;
        for (unsigned j = 0; j < count; ++j)
            if (data->IdxBuffer.Data[first + j] >= limit) return 0;
    }
    return 1;
}

static inline int xl_imgui_mesh_copy(const ImDrawData *frame, int list, int indices,
                                     void **copy, size_t *size) {
    *copy = NULL;
    *size = 0;
    const ImDrawList *data = xl_imgui_draw_list(frame, list);
    if (!data) return 0;
    const void *src = indices ? (const void *)data->IdxBuffer.Data : (const void *)data->VtxBuffer.Data;
    int count = indices ? data->IdxBuffer.Size : data->VtxBuffer.Size;
    size_t stride = indices ? sizeof(ImDrawIdx) : sizeof(ImDrawVert);
    int capacity = indices ? data->IdxBuffer.Capacity : data->VtxBuffer.Capacity;
    if (count < 0 || count > capacity || (count && !src) || (size_t)count > (size_t)-1 / stride) return 0;
    if (!count) return 1;
    size_t length = (size_t)count * stride;
    void *dst = malloc(length);
    if (!dst) return -1;
    memcpy(dst, src, length);
    *copy = dst;
    *size = length;
    return 1;
}

/* The byte buffer may start at any alignment. Never cast it to a vertex pointer. */
static inline int xl_imgui_mesh_vertex(const char *bytes, size_t length, size_t index,
                                       float *x, float *y, float *u, float *v, unsigned *color) {
    ImDrawVert vertex;
    *x = *y = *u = *v = 0;
    *color = 0;
    if (!bytes || length % sizeof(vertex) || index >= length / sizeof(vertex)) return 0;
    memcpy(&vertex, bytes + index * sizeof(vertex), sizeof(vertex));
    *x = vertex.pos.x;
    *y = vertex.pos.y;
    *u = vertex.uv.x;
    *v = vertex.uv.y;
    *color = vertex.col;
    return 1;
}

static inline int xl_imgui_mesh_index(const char *bytes, size_t length, size_t index) {
    ImDrawIdx value;
    if (!bytes || length % sizeof(value) || index >= length / sizeof(value)) return -1;
    memcpy(&value, bytes + index * sizeof(value), sizeof(value));
    return (int)value;
}

/* Round outward, clamp to the framebuffer and keep an empty interval empty. */
static inline int xl_imgui_pixel_edge(float value, int limit, int upper) {
    if (value <= 0) return 0;
    if ((double)value >= (double)limit) return limit;
    int pixel = (int)value;
    return pixel + (upper && (float)pixel < value);
}

static inline int xl_imgui_command_clip(const ImDrawData *frame, int list, int index,
                                        int *left, int *top, int *right, int *bottom) {
    const ImDrawCmd *cmd = xl_imgui_draw_command(xl_imgui_draw_list(frame, list), index);
    *left = *top = *right = *bottom = 0;
    int w, h;
    if (!cmd || !xl_imgui_pixel_size(frame, &w, &h)) return 0;
    float x0 = (cmd->ClipRect.x - frame->DisplayPos.x) * frame->FramebufferScale.x;
    float y0 = (cmd->ClipRect.y - frame->DisplayPos.y) * frame->FramebufferScale.y;
    float x1 = (cmd->ClipRect.z - frame->DisplayPos.x) * frame->FramebufferScale.x;
    float y1 = (cmd->ClipRect.w - frame->DisplayPos.y) * frame->FramebufferScale.y;
    if (x0 != x0 || y0 != y0 || x1 != x1 || y1 != y1) return 0;
    *left = xl_imgui_pixel_edge(x0, w, 0);
    *top = xl_imgui_pixel_edge(y0, h, 0);
    *right = x1 <= x0 ? *left : xl_imgui_pixel_edge(x1, w, 1);
    *bottom = y1 <= y0 ? *top : xl_imgui_pixel_edge(y1, h, 1);
    return 1;
}

/* Configure only the navigation bits. An installed platform backend
 * owns device discovery and updates HasGamepad from its own frame hook. */
static inline void xl_imgui_navigation(bool keyboard, bool gamepad, bool swap) {
    ImGuiIO *io = ImGui_GetIO();
    io->ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
    if (keyboard) io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    if (gamepad) io->ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io->ConfigNavSwapGamepadButtons = swap;
}

static inline bool xl_imgui_gamepad_connection(bool connected) {
    ImGuiIO *io = ImGui_GetIO();
    if (io->BackendPlatformUserData) return false;
    if (connected) io->BackendFlags |= ImGuiBackendFlags_HasGamepad;
    else io->BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
    return true;
}

/* The key data array is indexed relative to the first named key. */
static inline float xl_imgui_gamepad_value(int key) {
    if (key < ImGuiKey_GamepadStart || key > ImGuiKey_GamepadRStickDown) return 0.0f;
    return ImGui_GetIO()->KeysData[key - ImGuiKey_NamedKey_BEGIN].AnalogValue;
}

/* SetDragDropPayload copies the bytes. Its return flag means a target
 * accepted the type, not whether BeginDragDropSource opened a scope. */
static inline bool xl_imgui_drag(const char *tag, const char *data, size_t length, const char *preview) {
    if (!ImGui_GetItemID() || length > INT_MAX) return false;
    if (!ImGui_BeginDragDropSource(*preview ? 0 : ImGuiDragDropFlags_SourceNoPreviewTooltip)) return false;
    ImGui_SetDragDropPayload(tag, length ? data : NULL, length, ImGuiCond_Always);
    if (*preview) ImGui_TextUnformatted(preview);
    ImGui_EndDragDropSource();
    return true;
}

static inline int xl_imgui_copy_drop(const ImGuiPayload *payload, void **out, size_t *size, unsigned *source) {
    if (!payload) return 0;
    if (payload->DataSize < 0 || (payload->DataSize && !payload->Data)) return -1;
    if (payload->DataSize) {
        void *copy = malloc((size_t)payload->DataSize);
        if (!copy) return -1;
        memcpy(copy, payload->Data, (size_t)payload->DataSize);
        *out = copy;
    }
    *size = (size_t)payload->DataSize;
    *source = payload->SourceId;
    return 1 | (payload->Preview ? 2 : 0) | (payload->Delivery ? 4 : 0);
}

static inline int xl_imgui_drop(const char *tag, bool preview, void **out, size_t *size, unsigned *source) {
    *out = NULL;
    *size = 0;
    *source = 0;
    if (!ImGui_BeginDragDropTarget()) return 0;
    const ImGuiPayload *payload = ImGui_AcceptDragDropPayload(tag,
        preview ? ImGuiDragDropFlags_AcceptBeforeDelivery : 0);
    int result = xl_imgui_copy_drop(payload, out, size, source);
    ImGui_EndDragDropTarget();
    return result;
}

/* TCC needs an out-of-line body when the address is used by cbytes.take. */
#ifdef __TINYC__
static void xl_imgui_drop_free(void *copy) { free(copy); }
#else
static inline void xl_imgui_drop_free(void *copy) { free(copy); }
#endif

/* Copy each key while the current table still owns its sorted array. */
static inline int xl_imgui_sort_key(const ImGuiTableSortSpecs *specs, int i,
                                     unsigned *id, int *column, int *order, int *direction) {
    if (!specs || !specs->Specs || i < 0 || i >= specs->SpecsCount) return false;
    const ImGuiTableColumnSortSpecs *key = &specs->Specs[i];
    *id = key->ColumnUserID;
    *column = key->ColumnIndex;
    *order = key->SortOrder;
    *direction = key->SortDirection;
    return true;
}

/* Keep scalar widget storage on the stack for the duration of the call. */
static inline int xl_imgui_tab_open(const char *label, int flags, int *requested) {
    bool open = true;
    bool visible = ImGui_BeginTabItem(label, &open, flags);
    *requested = !open;
    return visible;
}

static inline bool xl_imgui_checkbox(const char *label, bool value) {
    ImGui_Checkbox(label, &value);
    return value;
}

/* InputScalar edits exact-width storage. A group gets its own mutable
 * copy for InputScalarN. ImGui selects the integer formats and the two
 * floating formats retain enough digits for round trips. */
#define XL_IMGUI_SCALAR(kind, type, format) \
static inline type xl_imgui_input_##kind(const char *label, type value, type step, type fast, int flags) { \
    ImGui_InputScalarEx(label, ImGuiDataType_##kind, &value, \
                        step ? &step : NULL, fast ? &fast : NULL, format, flags); \
    return value; \
} \
static inline type xl_imgui_vertical_##kind(const char *label, ImVec2 size, type value, \
                                             type low, type high, int flags) { \
    ImGui_VSliderScalarEx(label, size, ImGuiDataType_##kind, &value, &low, &high, NULL, flags); \
    return value; \
} \
static inline type xl_imgui_drag_##kind(const char *label, type value, float speed, \
                                       type low, type high, int flags) { \
    ImGui_DragScalarEx(label, ImGuiDataType_##kind, &value, speed, &low, &high, NULL, flags); \
    return value; \
} \
static inline type *xl_imgui_copy_##kind(const type *input, int count) { \
    if (!input || count < 1 || count > INT_MAX / (int)sizeof(type)) return NULL; \
    size_t size = (size_t)count * sizeof(type); \
    type *values = (type *)malloc(size); \
    if (values) memcpy(values, input, size); \
    return values; \
} \
static inline type xl_imgui_slider_##kind(const char *label, type value, \
                                          type low, type high, int flags) { \
    ImGui_SliderScalarEx(label, ImGuiDataType_##kind, &value, &low, &high, NULL, flags); \
    return value; \
} \
static inline void *xl_imgui_slider_group_##kind(const char *label, const type *input, int count, \
                                                  type low, type high, int flags) { \
    type *values = xl_imgui_copy_##kind(input, count); \
    if (!values) return NULL; \
    ImGui_SliderScalarNEx(label, ImGuiDataType_##kind, values, count, &low, &high, NULL, flags); \
    return values; \
} \
static inline void *xl_imgui_drag_group_##kind(const char *label, const type *input, int count, \
                                             float speed, type low, type high, int flags) { \
    type *values = xl_imgui_copy_##kind(input, count); \
    if (!values) return NULL; \
    ImGui_DragScalarNEx(label, ImGuiDataType_##kind, values, count, speed, &low, &high, NULL, flags); \
    return values; \
} \
static inline void *xl_imgui_components_##kind(const char *label, const type *input, int count, \
                                               type step, type fast, int flags) { \
    type *values = xl_imgui_copy_##kind(input, count); \
    if (!values) return NULL; \
    ImGui_InputScalarNEx(label, ImGuiDataType_##kind, values, count, \
                         step ? &step : NULL, fast ? &fast : NULL, format, flags); \
    return values; \
} \
static inline type xl_imgui_component_##kind(void *values, int index) { \
    return ((type *)values)[index]; \
}
XL_IMGUI_SCALAR(S8, ImS8, NULL)
XL_IMGUI_SCALAR(U8, ImU8, NULL)
XL_IMGUI_SCALAR(S16, ImS16, NULL)
XL_IMGUI_SCALAR(U16, ImU16, NULL)
XL_IMGUI_SCALAR(S32, ImS32, NULL)
XL_IMGUI_SCALAR(U32, ImU32, NULL)
XL_IMGUI_SCALAR(S64, ImS64, NULL)
XL_IMGUI_SCALAR(U64, ImU64, NULL)
XL_IMGUI_SCALAR(Float, float, "%.9g")
XL_IMGUI_SCALAR(Double, double, "%.17g")
#undef XL_IMGUI_SCALAR

static inline void xl_imgui_components_free(void *values) {
    free(values);
}

/* Both handles use the most recently edited value of the other endpoint. */
static inline int xl_imgui_drag_int_range(const char *label, int first, int last,
                                          float speed, int low, int high, int flags,
                                          int *left, int *right) {
    *left = first;
    *right = last;
    return ImGui_DragIntRange2Ex(label, left, right, speed, low, high, "%d", NULL, flags);
}

static inline int xl_imgui_drag_float_range(const char *label, float first, float last,
                                            float speed, float low, float high, int flags,
                                            float *left, float *right) {
    *left = first;
    *right = last;
    return ImGui_DragFloatRange2Ex(label, left, right, speed, low, high, "%.3f", NULL, flags);
}

static inline float xl_imgui_slider_angle(const char *label, float radians,
                                          float low_degrees, float high_degrees, int flags) {
    ImGui_SliderAngleEx(label, &radians, low_degrees, high_degrees, NULL, flags);
    return radians;
}

static inline int xl_imgui_slider_int(const char *label, int value, int low, int high) {
    ImGui_SliderInt(label, &value, low, high);
    return value;
}

static inline float xl_imgui_slider_float(const char *label, float value, float low, float high) {
    ImGui_SliderFloat(label, &value, low, high);
    return value;
}

static inline ImVec4 xl_imgui_edit_color(const char *label, ImVec4 color, ImGuiColorEditFlags flags) {
    float rgba[] = {color.x, color.y, color.z, color.w};
    if (flags & ImGuiColorEditFlags_NoAlpha)
        ImGui_ColorEdit3(label, rgba, flags);
    else
        ImGui_ColorEdit4(label, rgba, flags);
    ImVec4 result = {rgba[0], rgba[1], rgba[2], rgba[3]};
    return result;
}

/* ImGui only borrows these two arrays for the duration of the call. */
static inline ImVec4 xl_imgui_pick_color(const char *label, ImVec4 color, ImGuiColorEditFlags flags,
                                       ImVec4 original, bool has_original) {
    float rgba[] = {color.x, color.y, color.z, color.w};
    const float ref[] = {original.x, original.y, original.z, original.w};
    if (!has_original && (flags & ImGuiColorEditFlags_NoAlpha))
        ImGui_ColorPicker3(label, rgba, flags);
    else
        ImGui_ColorPicker4(label, rgba, flags, has_original ? ref : NULL);
    ImVec4 result = {rgba[0], rgba[1], rgba[2], rgba[3]};
    return result;
}

typedef float (*XlImGuiSample)(void*, int);
typedef struct {
    XlImGuiSample sample;
    void *data;
    ImGuiContext *owner;
} XlImGuiSeries;

/* Another context can become current inside the synchronous xlang callback. */
static inline float xl_imgui_sample(void *user, int i) {
    XlImGuiSeries *series = (XlImGuiSeries *)user;
    float result = series->sample(series->data, i);
    if (ImGui_GetCurrentContext() != series->owner) ImGui_SetCurrentContext(series->owner);
    return result;
}

static inline void xl_imgui_plot_series(const char *label, XlImGuiSample fn, void *data,
                                         int count, int offset, const char *text, float low, float high,
                                         ImVec2 size, bool bars) {
    XlImGuiSeries series = {fn, data, ImGui_GetCurrentContext()};
    if (text && !text[0]) text = NULL;
    if (bars)
        ImGui_PlotHistogramCallbackEx(label, xl_imgui_sample, &series, count, offset, text, low, high, size);
    else
        ImGui_PlotLinesCallbackEx(label, xl_imgui_sample, &series, count, offset, text, low, high, size);
}

/* The SDK's array getter multiplies the sample index by a signed byte stride. */
static inline void xl_imgui_plot_values(const char *label, const float *values, int length,
                                         int stride, int column, int offset, const char *text,
                                         float low, float high, ImVec2 size, bool bars) {
    if (!values || length <= 0 || length > INT_MAX / (int)sizeof(float) ||
        stride < 1 || stride > length || length % stride || column < 0 || column >= stride) return;
    int count = length / stride;
    if (offset < 0 || offset >= count) return;
    if (text && !text[0]) text = NULL;
    values += column;
    stride *= (int)sizeof(float);
    if (bars)
        ImGui_PlotHistogramEx(label, values, count, offset, text, low, high, size, stride);
    else
        ImGui_PlotLinesEx(label, values, count, offset, text, low, high, size, stride);
}

typedef int (*XlImGuiHandler)(void *, void *);

/* Combo consumes the preview during BeginCombo, and the list consumes each
 * label during Selectable. Preserve the returned text until the next request,
 * including when the xlang getter returned a temporary string. */
typedef struct {
    XlImGuiHandler callback;
    void *data;
    ImGuiContext *owner;
    int count, index;
    bool ready, failed;
    char *text;
    size_t capacity;
    char small[128];
} XlImGuiItems;

static inline int xl_imgui_item_index(void *request) {
    return ((XlImGuiItems *)request)->index;
}

static inline bool xl_imgui_item_text(void *request, const char *text, size_t length) {
    XlImGuiItems *items = (XlImGuiItems *)request;
    if (!text || length > 2147483646u || memchr(text, 0, length)) return false;
    if (length >= items->capacity) {
        char *copy = (char *)malloc(length + 1);
        if (!copy) return false;
        if (items->text != items->small) free(items->text);
        items->text = copy;
        items->capacity = length + 1;
    }
    memcpy(items->text, text, length);
    items->text[length] = 0;
    items->ready = true;
    return true;
}

static inline const char *xl_imgui_item_get(void *data, int index) {
    XlImGuiItems *items = (XlImGuiItems *)data;
    if (items->failed || index < 0 || index >= items->count) return NULL;
    items->index = index;
    items->ready = false;
    int ok = items->callback(items->data, items);
    if (ImGui_GetCurrentContext() != items->owner) ImGui_SetCurrentContext(items->owner);
    if (!ok || !items->ready) {
        items->failed = true;
        return NULL;
    }
    return items->text;
}

static inline int xl_imgui_choice(const char *label, int current, int count, int rows, bool list,
                                  XlImGuiHandler callback, void *data) {
    XlImGuiItems items;
    items.callback = callback;
    items.data = data;
    items.owner = ImGui_GetCurrentContext();
    items.count = count;
    items.failed = false;
    items.text = items.small;
    items.capacity = sizeof(items.small);
    if (list)
        ImGui_ListBoxCallbackEx(label, &current, xl_imgui_item_get, &items, count, rows);
    else
        ImGui_ComboCallbackEx(label, &current, xl_imgui_item_get, &items, count, rows);
    if (items.text != items.small) free(items.text);
    return current;
}

/* SetNextWindowSizeConstraints retains user data until the matching Begin.
 * Keep both calls in one scope, including all intermediate sizing passes. */
typedef struct {
    XlImGuiHandler callback;
    void *data;
    ImGuiContext *owner;
    bool failed;
} XlImGuiWindowSizer;

static inline void xl_imgui_window_size(ImGuiSizeCallbackData *event) {
    XlImGuiWindowSizer *sizer = (XlImGuiWindowSizer *)event->UserData;
    if (sizer->failed) return;
    int ok = sizer->callback(sizer->data, event);
    if (ImGui_GetCurrentContext() != sizer->owner) ImGui_SetCurrentContext(sizer->owner);
    if (!ok) sizer->failed = true;
}

static inline bool xl_imgui_begin_constrained(const char *name, ImVec2 minimum, ImVec2 maximum,
                                              XlImGuiHandler callback, void *data) {
    XlImGuiWindowSizer sizer = {callback, data, ImGui_GetCurrentContext(), false};
    ImGui_SetNextWindowSizeConstraints(minimum, maximum, xl_imgui_window_size, &sizer);
    bool visible = ImGui_Begin(name, NULL, 0);
    /* On a callback exception the generated bridge rethrows after this function.
     * The managed window counter will not be incremented. */
    if (sizer.failed) ImGui_End();
    return visible && !sizer.failed;
}

typedef struct {
    XlImGuiHandler callback;
    void *data;
    ImGuiContext *owner;
} XlImGuiInput;

static inline int xl_imgui_input_event(ImGuiInputTextCallbackData *event) {
    XlImGuiInput *input = (XlImGuiInput *)event->UserData;
    int code = input->callback(input->data, event);
    if (ImGui_GetCurrentContext() != input->owner) ImGui_SetCurrentContext(input->owner);
    if (event->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
        if (code <= 0 || code > 0xffff || (code >= 0xd800 && code <= 0xdfff)) return 1;
        event->EventChar = (ImWchar)code;
    }
    return 0;
}

static inline const char *xl_imgui_event_text(void *data) {
    return ((ImGuiInputTextCallbackData *)data)->Buf;
}

static inline bool xl_imgui_boundary(const char *text, int len, int pos) {
    return pos >= 0 && pos <= len && (pos == len || (text[pos] & 0xc0) != 0x80);
}

/* Validate the entire replacement before touching ImGui's internal text or undo state. */
static inline bool xl_imgui_apply_event(void *data, const char *text, int len, int caret, int start, int end) {
    ImGuiInputTextCallbackData *event = (ImGuiInputTextCallbackData *)data;
    bool dynamic = (event->Flags & ImGuiInputTextFlags_CallbackResize) != 0;
    if (len < 0 || (!dynamic && len >= event->BufSize) || strlen(text) != (size_t)len ||
        !xl_imgui_boundary(text, len, caret) || !xl_imgui_boundary(text, len, start) ||
        !xl_imgui_boundary(text, len, end)) return false;
    if (len != event->BufTextLen || memcmp(event->Buf, text, (size_t)len)) {
        if (event->Flags & ImGuiInputTextFlags_ReadOnly) return false;
        if (ImGui_GetCurrentContext() != event->Ctx) ImGui_SetCurrentContext(event->Ctx);
        if (event->BufTextLen) ImGuiInputTextCallbackData_DeleteChars(event, 0, event->BufTextLen);
        if (len) ImGuiInputTextCallbackData_InsertChars(event, 0, text, text + len);
    }
    event->CursorPos = caret;
    event->SelectionStart = start;
    event->SelectionEnd = end;
    return true;
}

static inline const char *xl_imgui_text_value(void *buffer) {
    return (const char *)buffer;
}

static inline bool xl_imgui_input_callback(const char *label, const char *hint, void *buffer, int capacity,
                                           bool multiline, ImVec2 size, int flags,
                                           ImGuiInputTextCallback callback, void *user) {
    if (multiline)
        return ImGui_InputTextMultilineEx(label, (char *)buffer, capacity, size, flags, callback, user);
    if (*hint)
        return ImGui_InputTextWithHintEx(label, hint, (char *)buffer, capacity, flags, callback, user);
    return ImGui_InputTextEx(label, (char *)buffer, capacity, flags, callback, user);
}

static inline bool xl_imgui_input(const char *label, const char *hint, void *buffer, int capacity,
                                  bool multiline, ImVec2 size, int flags, XlImGuiInput *user) {
    ImGuiInputTextCallback callback = NULL;
    if (user) callback = xl_imgui_input_event;
    return xl_imgui_input_callback(label, hint, buffer, capacity, multiline, size, flags, callback, user);
}

#ifdef __cplusplus
extern "C" {
#endif
typedef int (*XlImGuiMarkerVisitor)(void *, int);
int xl_imgui_add_marker(int id);
int xl_imgui_marker_id(const ImDrawData *frame, int index, int command);
int xl_imgui_visit_markers(void *handle, int desktop, float r, float g, float b,
                           XlImGuiMarkerVisitor visitor, void *user);
unsigned int xl_imgui_attach_face(unsigned int id, int pixels, int face, const int *ranges,
                                   int count, const char *data, size_t length);
int xl_imgui_edit_dynamic(const char *label, const char *hint, void *storage, bool multiline,
                          ImVec2 size, int flags, XlImGuiHandler fn, void *data);
#ifdef __cplusplus
}
#endif

static inline bool xl_imgui_edit(const char *label, const char *hint, void *buffer, int capacity,
                                 bool multiline, ImVec2 size, int flags) {
    return xl_imgui_input(label, hint, buffer, capacity, multiline, size, flags, NULL);
}

static inline bool xl_imgui_edit_events(const char *label, const char *hint, void *buffer, int capacity,
                                          bool multiline, ImVec2 size, int flags,
                                          XlImGuiHandler fn, void *data) {
    XlImGuiInput input = {fn, data, ImGui_GetCurrentContext()};
    return xl_imgui_input(label, hint, buffer, capacity, multiline, size, flags, &input);
}
#endif

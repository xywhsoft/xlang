#include "uid_combo.h"
#include "uid_cascader.h"
#include "uid_message.h"
#include "uid_timeline.h"
#include "uid_code_edit.h"
#include "uid_game.h"
#include "uid_property_grid.h"
#include "uid_terminal.h"
#include "uid_internal.h"
#include "uid_layout.h"
#include "uid_button.h"
#include "uid_table_edit.h"
#include "uid_dock_fields.h"
#include "uid_canvas.h"
#include "uid_chart.h"
#include "uid_bar.h"
#include "uid_menu.h"
#include "uid_popup.h"
#include "uid_toast.h"
#include "uid_msgbox.h"
#include "uid_file_dialog.h"
#include "uid_input_fields.h"
#include "uid_navigation.h"
#include "uid_picker.h"
#include "extlibs/xrt/xrt_config.h"
#include "extlibs/xrt/xrt.h"
#include <stdarg.h>
#include <limits.h>
#include <math.h>

void uid_append(uid_builder *b, const char *format, ...) {
    va_list a, c;
    int n;
    size_t need, capacity;
    char *p;
    if (b->error)
        return;
    va_start(a, format);
    va_copy(c, a);
    n = vsnprintf(NULL, 0, format, c);
    va_end(c);
    if (n < 0 || (size_t)n > UID_MAX_DOCUMENT_BYTES - b->size) {
        b->error = UID_LIMIT;
        va_end(a);
        return;
    }
    need = b->size + (size_t)n + 1;
    if (need > b->capacity) {
        capacity = b->capacity ? b->capacity : 1024;
        while (capacity < need)
            capacity *= 2;
        p = realloc(b->text, capacity);
        if (!p) {
            b->error = UID_ERROR;
            va_end(a);
            return;
        }
        b->text = p;
        b->capacity = capacity;
    }
    vsnprintf(b->text + b->size, b->capacity - b->size, format, a);
    va_end(a);
    b->size += (size_t)n;
}
void uid_quote(uid_builder *b, const char *s) {
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    uid_append(b, "\"");
    for (; *p; ++p) {
        if (*p == '"' || *p == '\\')
            uid_append(b, "\\%c", *p);
        else if (*p < 32)
            uid_append(b, "\\u%04x", *p);
        else
            uid_append(b, "%c", *p);
    }
    uid_append(b, "\"");
}
int uidDocumentSerialize(const uid_document *d, char **out, size_t *size) {
    uid_builder b = {0};
    int i, j;
    const uid_node_i *n;
    if (!d || !out)
        return UID_INVALID;
    *out = NULL;
    if (size)
        *size = 0;
    uid_append(&b, "{\n  \"format\":\"xui.uidesign.component\",\"version\":1,\n  \"nodes\":[");
    for (i = 0; i < d->count; ++i) {
        n = &d->nodes[i];
        uid_append(&b, "%s\n    {\"id\":%llu,\"parent\":%llu,\"type\":", i ? "," : "",
                   (unsigned long long)n->id, (unsigned long long)n->parent);
        uid_quote(&b, n->type);
        uid_append(&b, ",\"name\":");
        uid_quote(&b, n->name);
        uid_append(&b, ",\"slot\":");
        uid_quote(&b, n->slot);
        uid_append(&b, ",\"properties\":[");
        for (j = 0; j < n->property_count; ++j) {
            const uid_prop_i *p = &n->properties[j];
            uid_append(&b, "%s{\"id\":", j ? "," : "");
            uid_quote(&b, p->id);
            uid_append(&b, ",\"kind\":%d,\"value\":", p->value.kind);
            if (p->value.kind == UID_STRING)
                uid_quote(&b, p->value.text);
            else if (p->value.kind == UID_ARRAY)
                uid_append(&b, "%s", p->value.text);
            else if (!isfinite(p->value.number))
                b.error = UID_INVALID;
            else
                uid_append(&b, "%.17g", p->value.number);
            uid_append(&b, "}");
        }
        uid_append(&b, "],\"bindings\":[");
        for (j = 0; j < n->binding_count; ++j) {
            uid_append(&b, "%s{\"event\":", j ? "," : "");
            uid_quote(&b, n->bindings[j].event_id);
            uid_append(&b, ",\"handler\":");
            uid_quote(&b, n->bindings[j].handler);
            uid_append(&b, "}");
        }
        uid_append(&b, "]}");
    }
    uid_append(&b, "\n  ]\n}\n");
    if (b.error) {
        free(b.text);
        return b.error;
    }
    *out = b.text;
    if (size)
        *size = b.size;
    return UID_OK;
}
static xvalue *get(const xvalue *v, const char *key) {
    return xrtValueObjectGet(v, (xstrview){key, strlen(key)});
}
static int string_copy(const xvalue *v, char *s, size_t cap) {
    xstrview view;
    if (!v || !xrtValueGetString(v, &view) || view.Size >= cap || memchr(view.Data, 0, view.Size))
        return 0;
    memcpy(s, view.Data, view.Size);
    s[view.Size] = 0;
    return 1;
}
static int number(const xvalue *v, double *out) {
    int64 i;
    if (!v)
        return 0;
    if (xrtValueType(v) == XVALUE_INT) {
        if (!xrtValueGetInt(v, &i))
            return 0;
        *out = (double)i;
        return 1;
    }
    return xrtValueType(v) == XVALUE_FLOAT && xrtValueGetFloat(v, out) && isfinite(*out);
}
static int integer(const xvalue *v, uint64_t *out) {
    double n;
    if (!number(v, &n) || n < 0 || n > INT32_MAX || floor(n) != n)
        return 0;
    *out = (uint64_t)n;
    return 1;
}
static int bounded_depth(const char *s, size_t n) {
    size_t i;
    int depth = 0, quoted = 0, escape = 0;
    for (i = 0; i < n; ++i) {
        if (!s[i])
            return 0;
        if (quoted) {
            if (escape)
                escape = 0;
            else if (s[i] == '\\')
                escape = 1;
            else if (s[i] == '"')
                quoted = 0;
        } else if (s[i] == '"')
            quoted = 1;
        else if (s[i] == '[' || s[i] == '{') {
            if (++depth > 64)
                return 0;
        } else if (s[i] == ']' || s[i] == '}') {
            if (--depth < 0)
                return 0;
        }
    }
    return depth == 0 && !quoted;
}
static xvalue *collection(const char *json) {
    size_t size = json ? strlen(json) : 0;
    if (!size || size > UID_MAX_ARRAY_BYTES || !bounded_depth(json, size))
        return NULL;
    xvalue *array = xrtJsonParse((xstrview){json, size});
    if (array && xrtValueType(array) == XVALUE_ARRAY)
        return array;
    xrtValueRelease(array);
    return NULL;
}
int uid_array_valid(const char *json) {
    xvalue *array = collection(json);
    int valid = array != NULL;
    xrtValueRelease(array);
    return valid;
}
static char *serialize_array(const xvalue *array, size_t limit) {
    size_t size = 0;
    char *encoded = xrtJsonStringify(array, false, &size);
    char *copy = encoded && size <= limit ? uid_dup(encoded) : NULL;
    xrtFree(encoded);
    return copy;
}
static char *serialize_collection(const xvalue *array) {
    return serialize_array(array, UID_MAX_ARRAY_BYTES);
}

#define BIT(FIELD) (1u<<UID_CANVAS_##FIELD)
#define XY (BIT(X)|BIT(Y))
#define RECT (XY|BIT(W)|BIT(H))
#define CROP (BIT(SRC_X)|BIT(SRC_Y)|BIT(SRC_W)|BIT(SRC_H))
#define LINE (XY|BIT(X2)|BIT(Y2))
#define TRIANGLE (LINE|BIT(X3)|BIT(Y3))
const uid_canvas_kind_info *uidCanvasKindInfo(enum uid_canvas_kind kind) {
    static const uid_canvas_kind_info types[]={
        {"clear","清空画布",0},{"clearRect","清空区域",RECT},{"image","图片",RECT|CROP},
        {"point","点",XY|BIT(SIZE)},{"line","线段",LINE|BIT(WIDTH)},
        {"rect","矩形轮廓",RECT|BIT(WIDTH)},{"rectFill","实心矩形",RECT},
        {"circle","圆形轮廓",XY|BIT(RADIUS)|BIT(WIDTH)},{"circleFill","实心圆",XY|BIT(RADIUS)},
        {"triangle","三角形轮廓",TRIANGLE|BIT(WIDTH)},{"triangleFill","实心三角形",TRIANGLE},
        {"text","文字",RECT}
    };
    return kind>=0 && kind<UID_CANVAS_KIND_COUNT ? &types[kind] : NULL;
}
#undef TRIANGLE
#undef LINE
#undef CROP
#undef RECT
#undef XY
#undef BIT

static const struct {const char *key; double min,max;} canvas_coordinates[]={
#define COORD(ID,KEY,LABEL,MIN,MAX) {KEY,MIN,MAX},
    UID_CANVAS_COORDINATES(COORD)
#undef COORD
};

void uidCanvasCommandInit(uid_canvas_command *command, enum uid_canvas_kind kind) {
    *command=(uid_canvas_command){.kind=kind};
    command->coordinate[UID_CANVAS_SIZE]=1;
}

void uidCanvasCommandClear(uid_canvas_command *command) {
    free(command->source);
    free(command->text);
    *command=(uid_canvas_command){0};
}

void uidCanvasCommandsClear(uid_canvas_commands *commands) {
    for (int i=0;i<commands->count;++i) uidCanvasCommandClear(&commands->items[i]);
    commands->count=0;
}

static int collection_uint(const xvalue *value, uint32_t *out, int *present) {
    if (!value) return UID_OK;
    int64 raw;
    if (!xrtValueGetInt(value,&raw) || raw<0 || raw>UINT32_MAX) return UID_INVALID;
    *out=(uint32_t)raw;
    *present=1;
    return UID_OK;
}

static int collection_text(const xvalue *value, char **out) {
    if (!value) return UID_OK;
    char text[UID_MAX_TEXT+1];
    if (!string_copy(value,text,sizeof(text))) return UID_INVALID;
    if (*text && !(*out=uid_dup(text))) return UID_ERROR;
    return UID_OK;
}

static int read_canvas_command(const xvalue *item, uid_canvas_command *command) {
    char name[32];
    if (!string_copy(get(item,"kind"),name,sizeof(name))) return UID_INVALID;
    int kind=0;
    while (kind<UID_CANVAS_KIND_COUNT && strcmp(uidCanvasKindInfo(kind)->key,name)) ++kind;
    const uid_canvas_kind_info *info=uidCanvasKindInfo(kind);
    if (!info) return UID_INVALID;
    uidCanvasCommandInit(command,kind);
    for (int i=0;i<UID_CANVAS_COORD_COUNT;++i) {
        xvalue *field=get(item,canvas_coordinates[i].key);
        if (!field) continue;
        double value;
        if (!(info->coordinates&(1u<<i)) || !number(field,&value) ||
            value<canvas_coordinates[i].min || value>canvas_coordinates[i].max) return UID_INVALID;
        command->coordinate[i]=value;
        if (i==UID_CANVAS_WIDTH) command->has_width=1;
    }
    int result=collection_uint(get(item,"color"),&command->color,&command->has_color);
    if (result==UID_OK) result=collection_uint(get(item,"flags"),&command->flags,&command->has_flags);
    if (result==UID_OK && kind==UID_CANVAS_IMAGE) result=collection_text(get(item,"source"),&command->source);
    if (result==UID_OK && kind==UID_CANVAS_TEXT) result=collection_text(get(item,"text"),&command->text);
    return result;
}

int uidCanvasCommandsRead(const char *json, uid_canvas_commands *out) {
    *out=(uid_canvas_commands){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_CANVAS_MAX_COMMANDS ? UID_OK : UID_LIMIT;
    for (size_t i=0;result==UID_OK && i<count;++i)
        result=read_canvas_command(xrtValueArrayAt(array,i),&out->items[out->count++]);
    xrtValueRelease(array);
    if (result!=UID_OK) uidCanvasCommandsClear(out);
    return result;
}

static int collection_set(xvalue *item, const char *key, xvalue *value) {
    return value && xrtValueObjectSetNew(item,(xstrview){key,strlen(key)},value);
}

static int collection_set_text(xvalue *item, const char *key, const char *text) {
    return collection_set(item,key,xrtValueString((xstrview){text,strlen(text)}));
}

void uidChartSeriesInit(uid_chart_series *series, int id) {
    *series=(uid_chart_series){.id=id,.visible=1,.symbol=1,.symbol_size=5};
}

void uidChartDataClear(uid_chart_data *data) {
    for (int i=0;i<data->series_count;++i) free(data->series[i].name);
    for (int i=0;i<data->point_count;++i) free(data->points[i].label);
    data->series_count=data->point_count=0;
}

static int chart_int(const xvalue *item, const char *key, int min, int max, int *out) {
    xvalue *entry=get(item,key);
    if (!entry) return *out>=min && *out<=max;
    int64 value;
    if (!xrtValueGetInt(entry,&value) || value<min || value>max) return 0;
    *out=(int)value;
    return 1;
}

static int chart_double(const xvalue *item, const char *key, double min, double max, double *out, int required) {
    xvalue *entry=get(item,key);
    return entry ? number(entry,out) && *out>=min && *out<=max : !required;
}

static int chart_bool(const xvalue *item, const char *key, int *out) {
    xvalue *entry=get(item,key);
    if (!entry) return 1;
    bool value;
    if (!xrtValueGetBool(entry,&value)) return 0;
    *out=value;
    return 1;
}

static int read_chart_series(const xvalue *item, uid_chart_series *series) {
    uidChartSeriesInit(series,0);
    if (!chart_int(item,"id",1,INT32_MAX,&series->id) ||
        !chart_int(item,"type",0,4,&series->type) || !chart_int(item,"symbol",0,UID_CHART_SYMBOL_HIDDEN,&series->symbol) ||
        !chart_bool(item,"visible",&series->visible) || !chart_bool(item,"fill",&series->fill) ||
        !chart_bool(item,"smooth",&series->smooth) ||
        !chart_double(item,"symbolSize",0,1e6,&series->symbol_size,0) ||
        !chart_double(item,"radiusMin",0,1e6,&series->radius_min,0) ||
        !chart_double(item,"radiusMax",0,1e6,&series->radius_max,0)) return UID_INVALID;
    xvalue *dash=get(item,"dash");
    if (dash) {
        size_t count=xrtValueCount(dash);
        if (xrtValueType(dash)!=XVALUE_ARRAY || count>UID_CHART_DASH_LIMIT) return UID_INVALID;
        for (size_t i=0;i<count;++i)
            if (!number(xrtValueArrayAt(dash,i),&series->dash[i]) || series->dash[i]<1e-6 || series->dash[i]>1e6)
                return UID_INVALID;
        series->dash_count=(int)count;
    }
    int result=collection_uint(get(item,"color"),&series->color,&series->has_color);
    if (!result) result=collection_uint(get(item,"fillColor"),&series->fill_color,&series->has_fill_color);
    if (!result) result=collection_uint(get(item,"valueMinColor"),&series->value_min_color,&series->has_value_min_color);
    if (!result) result=collection_uint(get(item,"valueMaxColor"),&series->value_max_color,&series->has_value_max_color);
    return result ? result : collection_text(get(item,"name"),&series->name);
}

static int read_chart_point(const xvalue *item, uid_chart_point *point) {
    *point=(uid_chart_point){0};
    if (!chart_int(item,"series",1,INT32_MAX,&point->series) ||
        !chart_double(item,"x",-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT,&point->x,1) ||
        !chart_double(item,"y",-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT,&point->y,1)) return UID_INVALID;
    point->has_value=get(item,"value")!=NULL;
    point->value=point->y;
    if (!chart_double(item,"value",-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT,&point->value,0)) return UID_INVALID;
    int result=collection_uint(get(item,"color"),&point->color,&point->has_color);
    return result ? result : collection_text(get(item,"label"),&point->label);
}

int uidChartSeriesRead(const char *json, uid_chart_data *data) {
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_CHART_SERIES_LIMIT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        uid_chart_series *series=&data->series[data->series_count++];
        result=read_chart_series(xrtValueArrayAt(array,i),series);
        for (size_t j=0;!result && j<i;++j)
            if (data->series[j].id==series->id) result=UID_CONFLICT;
    }
    xrtValueRelease(array);
    return result;
}

int uidChartPointsRead(const char *json, uid_chart_data *data) {
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_CHART_POINT_LIMIT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i)
        result=read_chart_point(xrtValueArrayAt(array,i),&data->points[data->point_count++]);
    xrtValueRelease(array);
    return result;
}

static int write_chart_series(xvalue *item, const uid_chart_series *series) {
#define SAVE(KEY,VALUE) if (!collection_set(item,KEY,VALUE)) return 0;
    SAVE("id",xrtValueInt(series->id))
    SAVE("type",xrtValueInt(series->type))
    SAVE("visible",xrtValueBool(series->visible!=0))
    SAVE("fill",xrtValueBool(series->fill!=0))
    SAVE("smooth",xrtValueBool(series->smooth!=0))
    SAVE("symbol",xrtValueInt(series->symbol))
    SAVE("symbolSize",xrtValueFloat(series->symbol_size))
    SAVE("radiusMin",xrtValueFloat(series->radius_min))
    SAVE("radiusMax",xrtValueFloat(series->radius_max))
    if (series->name && !collection_set_text(item,"name",series->name)) return 0;
    if (series->has_color) { SAVE("color",xrtValueInt(series->color)) }
    if (series->has_fill_color) { SAVE("fillColor",xrtValueInt(series->fill_color)) }
    if (series->has_value_min_color) { SAVE("valueMinColor",xrtValueInt(series->value_min_color)) }
    if (series->has_value_max_color) { SAVE("valueMaxColor",xrtValueInt(series->value_max_color)) }
    if (series->dash_count) {
        xvalue *dash=xrtValueArray();
        if (!dash) return 0;
        int okay=1;
        for (int i=0;okay && i<series->dash_count;++i) {
            xvalue *value=xrtValueFloat(series->dash[i]);
            okay=value && xrtValueArrayAppend(dash,value);
            xrtValueRelease(value);
        }
        if (!okay) { xrtValueRelease(dash); return 0; }
        SAVE("dash",dash)
    }
#undef SAVE
    return 1;
}

static int write_chart_point(xvalue *item, const uid_chart_point *point) {
    return collection_set(item,"series",xrtValueInt(point->series)) &&
        collection_set(item,"x",xrtValueFloat(point->x)) && collection_set(item,"y",xrtValueFloat(point->y)) &&
        (!point->has_value || collection_set(item,"value",xrtValueFloat(point->value))) &&
        (!point->has_color || collection_set(item,"color",xrtValueInt(point->color))) &&
        (!point->label || collection_set_text(item,"label",point->label));
}

static int write_chart_data(const uid_chart_data *data, int points, char **out) {
    *out=NULL;
    int count=points ? data->point_count : data->series_count;
    if (count<0 || count>(points ? UID_CHART_POINT_LIMIT : UID_CHART_SERIES_LIMIT)) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<count;++i) {
        xvalue *item=xrtValueObject();
        if (!item || !(points ? write_chart_point(item,&data->points[i]) : write_chart_series(item,&data->series[i])) ||
            !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidChartSeriesWrite(const uid_chart_data *data, char **out) { return write_chart_data(data,0,out); }
int uidChartPointsWrite(const uid_chart_data *data, char **out) { return write_chart_data(data,1,out); }

static int artwork_rectangle(const xvalue *item,const char *key,double rect[4])
{
    const xvalue *value=get(item,key);
    if (!value) return 1;
    if (xrtValueType(value)!=XVALUE_ARRAY || xrtValueCount(value)!=4) return 0;
    for (int i=0;i<4;++i)
        if (!number(xrtValueArrayAt(value,i),rect+i) || rect[i]<0 || rect[i]>32768) return 0;
    return 1;
}

int uidButtonPatchesRead(const char *json,uid_button_patches *set)
{
    for (int i=0;i<UID_BUTTON_STATES;++i) set->items[i]=uidButtonPatchDefault();
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    unsigned used=0;
    int result=count>UID_BUTTON_STATES ? UID_LIMIT : UID_OK;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *item=xrtValueArrayAt(array,i);
        int mask=-1;
        if (!item || xrtValueType(item)!=XVALUE_OBJECT ||
            !chart_int(item,"state",0,XUI_BUTTON_STATE_CHECKED,&mask)) { result=UID_INVALID; break; }
        int state=uidButtonPatchIndex((uint32_t)mask);
        if (state<0 || (used&(1u<<state))) { result=UID_INVALID; break; }
        used|=1u<<state;
        uid_button_patch *patch=&set->items[state];
        char path[UID_MAX_TEXT+1];
        double color=(double)patch->color;
        if (!string_copy(get(item,"source"),path,sizeof(path)) || !*path ||
            !artwork_rectangle(item,"crop",patch->crop) || !artwork_rectangle(item,"slice",patch->slice) ||
            !chart_int(item,"mode",XUI_NINE_PATCH_STRETCH,XUI_NINE_PATCH_TILE,&patch->mode) ||
            !chart_double(item,"color",0,UINT32_MAX,&color,0) || trunc(color)!=color) {
            result=UID_INVALID; break;
        }
        patch->color=(uint32_t)color;
        if (!(patch->source=uid_dup(path))) result=UID_ERROR;
    }
    xrtValueRelease(array);
    if (result) uidButtonPatchesClear(set);
    return result;
}

int uidButtonPatchesWrite(const uid_button_patches *set,char **json)
{
    *json=NULL;
    uid_builder b={0};
    uid_append(&b,"[");
    int written=0;
    for (int i=0;i<UID_BUTTON_STATES;++i) {
        const uid_button_patch *patch=&set->items[i];
        if (!patch->source || !*patch->source) continue;
        int valid=strlen(patch->source)<=UID_MAX_TEXT && (patch->mode==XUI_NINE_PATCH_STRETCH ||
            patch->mode==XUI_NINE_PATCH_TILE);
        for (int j=0;j<4 && valid;++j)
            valid=isfinite(patch->crop[j]) && patch->crop[j]>=0 && patch->crop[j]<=32768 &&
                isfinite(patch->slice[j]) && patch->slice[j]>=0 && patch->slice[j]<=32768;
        if (!valid) { free(b.text); return UID_INVALID; }
        uid_append(&b,"%s{\"state\":%u,\"source\":",written++ ? "," : "",(unsigned)uidButtonVisuals()[i].state);
        uid_quote(&b,patch->source);
        uid_append(&b,",\"crop\":[%.17g,%.17g,%.17g,%.17g],\"slice\":[%.17g,%.17g,%.17g,%.17g],\"color\":%u,\"mode\":%d}",
            patch->crop[0],patch->crop[1],patch->crop[2],patch->crop[3],
            patch->slice[0],patch->slice[1],patch->slice[2],patch->slice[3],(unsigned)patch->color,patch->mode);
    }
    uid_append(&b,"]");
    if (b.error) free(b.text);
    else *json=b.text;
    return b.error;
}

static int layout_track_valid(const uid_layout_track *track)
{
    return track->index>=0 && track->index<UID_LAYOUT_TRACK_LIMIT &&
        track->mode>=XUI_SIZE_FIXED && track->mode<=XUI_SIZE_FILL &&
        isfinite(track->value) && track->value>=0 && track->value<=262144 &&
        isfinite(track->minimum) && track->minimum>=0 && track->minimum<=262144 &&
        isfinite(track->maximum) && (track->maximum==-1 ||
            (track->maximum>=track->minimum && track->maximum<=262144)) &&
        isfinite(track->weight) && track->weight>0 && track->weight<=262144;
}

void uidLayoutTracksClear(uid_layout_axis *axis)
{
    free(axis->items);
    memset(axis,0,sizeof(*axis));
}

int uidLayoutTracksRead(const char *json,uid_layout_axis *axis)
{
    memset(axis,0,sizeof(*axis));
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count>UID_LAYOUT_TRACK_LIMIT ? UID_LIMIT : UID_OK;
    if (!result && count && !(axis->items=calloc(count,sizeof(*axis->items)))) result=UID_ERROR;
    unsigned char seen[UID_LAYOUT_TRACK_LIMIT]={0};
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *entry=xrtValueArrayAt(array,i);
        int index=-1;
        uid_layout_track track=uidLayoutTrackDefault(0);
        if (!entry || xrtValueType(entry)!=XVALUE_OBJECT ||
            !chart_int(entry,"index",0,UID_LAYOUT_TRACK_LIMIT-1,&index) ||
            !chart_int(entry,"mode",XUI_SIZE_FIXED,XUI_SIZE_FILL,&track.mode) ||
            !chart_double(entry,"value",0,262144,&track.value,0) ||
            !chart_double(entry,"min",0,262144,&track.minimum,0) ||
            !chart_double(entry,"max",-1,262144,&track.maximum,0) ||
            !chart_double(entry,"weight",0,262144,&track.weight,0) ||
            seen[index]) {
            result=UID_INVALID;
            break;
        }
        track.index=index;
        if (!layout_track_valid(&track)) result=UID_INVALID;
        else {
            seen[index]=1;
            axis->items[axis->count++]=track;
        }
    }
    xrtValueRelease(array);
    if (result) uidLayoutTracksClear(axis);
    return result;
}

int uidLayoutTracksWrite(const uid_layout_axis *axis,char **json)
{
    *json=NULL;
    if (axis->count<0 || axis->count>UID_LAYOUT_TRACK_LIMIT || (axis->count && !axis->items)) return UID_INVALID;
    uid_builder builder={0};
    unsigned char seen[UID_LAYOUT_TRACK_LIMIT]={0};
    uid_append(&builder,"[");
    for (int i=0;i<axis->count;++i) {
        const uid_layout_track *track=&axis->items[i];
        if (!layout_track_valid(track) || seen[track->index]) {
            free(builder.text);
            return UID_INVALID;
        }
        seen[track->index]=1;
        uid_append(&builder,"%s{\"index\":%d,\"mode\":%d,\"value\":%.17g,\"min\":%.17g,\"max\":%.17g,\"weight\":%.17g}",
            i ? "," : "",track->index,track->mode,track->value,track->minimum,track->maximum,track->weight);
    }
    uid_append(&builder,"]");
    if (builder.error) free(builder.text);
    else *json=builder.text;
    return builder.error;
}

int uidChartDataGet(const uid_document *document, uid_id node, uid_chart_data *data) {
    *data=(uid_chart_data){0};
    uid_value series, points;
    if (uidGetProperty(document,node,"data.seriesList",&series) || uidGetProperty(document,node,"data.series",&points))
        return UID_INVALID;
    int result=uidChartSeriesRead(series.text,data);
    if (!result) result=uidChartPointsRead(points.text,data);
    if (result) uidChartDataClear(data);
    return result;
}

uid_chart_style uidChartStyle(const uid_document *document, uid_id node) {
#define INT(FIELD,KEY,LABEL,DEFAULT,...) .FIELD=(int)uid_num(document,node,KEY,DEFAULT),
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,...) .FIELD=uid_num(document,node,KEY,DEFAULT),
#define COLOR(FIELD,KEY,LABEL,DEFAULT) .FIELD=(uint32_t)uid_num(document,node,KEY,DEFAULT),
    uid_chart_style style={UID_CHART_CHOICES(INT) UID_CHART_BOOLS(INT)
        UID_CHART_NUMBERS(NUM) UID_CHART_RANGES(NUM) UID_CHART_COLORS(COLOR)
        .padding={UID_CHART_PADDING(NUM)}};
#undef COLOR
#undef NUM
#undef INT
#define THRESHOLD(FIELD,KEY,LABEL,GROUP,DEFAULT,...) style.FIELD=(int)uid_num(document,node,KEY,DEFAULT);
    UID_CHART_INTS(THRESHOLD)
#undef THRESHOLD
    return style;
}

uint32_t uidChartSeriesColor(const uid_chart_style *style, const uid_chart_series *series) {
    return series->has_color ? series->color : style->seriesColor;
}

int uidBarKind(const char *type) {
    if (!type) return UID_BAR_NONE;
    if (!strcmp(type,"xui.toolbar")) return UID_BAR_TOOLBAR;
    if (!strcmp(type,"xui.statusBar")) return UID_BAR_STATUS;
    return UID_BAR_NONE;
}

int uidBarLimit(int kind) {
    return kind==UID_BAR_TOOLBAR ? XUI_TOOLBAR_ITEM_CAPACITY :
           kind==UID_BAR_STATUS ? XUI_STATUSBAR_ITEM_CAPACITY : 0;
}

void uidBarItemInit(uid_bar_item *item, int kind, int type, int value) {
    *item=(uid_bar_item){.type=type,.enabled=type!=2,.value=value,.maximum=1};
    if (kind==UID_BAR_STATUS) {
        item->section=type==2 ? 1 : 0;
        item->width=type==0 ? 96 : 0;
        item->flex=type==2 ? 1 : 0;
    }
}

void uidBarItemClear(uid_bar_item *item) {
    free(item->text);
    free(item->tooltip);
    free(item->icon);
    *item=(uid_bar_item){0};
}

void uidBarItemsClear(uid_bar_items *items) {
    for (int i=0;i<items->count;++i) uidBarItemClear(&items->items[i]);
    items->count=0;
}

static int read_bar_item(const xvalue *entry, int kind, uid_bar_item *item, int value) {
    int type=0;
    if (xrtValueType(entry)!=XVALUE_OBJECT || !chart_int(entry,"type",0,2,&type)) return UID_INVALID;
    uidBarItemInit(item,kind,type,value);
    int toolbar=kind==UID_BAR_TOOLBAR;
    if (!chart_int(entry,"value",INT32_MIN,INT32_MAX,&item->value) ||
        !chart_bool(entry,"enabled",&item->enabled) || !chart_bool(entry,toolbar ? "checked" : "clickable",&item->flag))
        return UID_INVALID;
    int result=collection_text(get(entry,"text"),&item->text);
    if (result) return result;
    if (toolbar) {
        if (!chart_int(entry,"group",0,INT32_MAX,&item->group) ||
            !chart_double(entry,"iconX",-32768,32768,&item->x,0) || !chart_double(entry,"iconY",-32768,32768,&item->y,0) ||
            !chart_double(entry,"iconW",0,32768,&item->w,0) || !chart_double(entry,"iconH",0,32768,&item->h,0)) return UID_INVALID;
        result=collection_text(get(entry,"tooltip"),&item->tooltip);
        if (!result) result=collection_text(get(entry,"icon"),&item->icon);
        return result;
    }
    return chart_int(entry,"section",0,2,&item->section) &&
        chart_double(entry,"width",0,16384,&item->width,0) && chart_double(entry,"flex",0,16384,&item->flex,0) &&
        chart_double(entry,"min",-1e30,1e30,&item->minimum,0) && chart_double(entry,"max",-1e30,1e30,&item->maximum,0) &&
        chart_double(entry,"progress",-1e30,1e30,&item->progress,0) ? UID_OK : UID_INVALID;
}

int uidBarItemsRead(const char *json, int kind, uid_bar_items *out) {
    *out=(uid_bar_items){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=(size_t)uidBarLimit(kind) ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i)
        result=read_bar_item(xrtValueArrayAt(array,i),kind,&out->items[out->count++],(int)i+1);
    xrtValueRelease(array);
    if (result) uidBarItemsClear(out);
    return result;
}

static int write_bar_item(xvalue *entry, int kind, const uid_bar_item *item) {
    int toolbar=kind==UID_BAR_TOOLBAR;
#define ADD(KEY,VALUE) if (!collection_set(entry,KEY,VALUE)) return 0;
#define TEXT(KEY,FIELD) if (item->FIELD && !collection_set_text(entry,KEY,item->FIELD)) return 0;
#define NUMBER(KEY,FIELD) ADD(KEY,xrtValueFloat(item->FIELD))
    ADD("type",xrtValueInt(item->type))
    ADD("value",xrtValueInt(item->value))
    ADD("enabled",xrtValueBool(item->enabled!=0))
    ADD(toolbar ? "checked" : "clickable",xrtValueBool(item->flag!=0))
    TEXT("text",text)
    if (toolbar) {
        TEXT("tooltip",tooltip)
        TEXT("icon",icon)
        ADD("group",xrtValueInt(item->group))
        NUMBER("iconX",x) NUMBER("iconY",y) NUMBER("iconW",w) NUMBER("iconH",h)
    } else {
        ADD("section",xrtValueInt(item->section))
        NUMBER("width",width) NUMBER("flex",flex)
        NUMBER("min",minimum) NUMBER("max",maximum) NUMBER("progress",progress)
    }
#undef NUMBER
#undef TEXT
#undef ADD
    return 1;
}

int uidBarItemsWrite(const uid_bar_items *items, int kind, char **out) {
    *out=NULL;
    if (items->count<0 || items->count>uidBarLimit(kind)) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<items->count;++i) {
        xvalue *entry=xrtValueObject();
        if (!entry || !write_bar_item(entry,kind,&items->items[i]) || !xrtValueArrayAppend(array,entry)) result=UID_ERROR;
        xrtValueRelease(entry);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

const char *const uidMenuKeys[UID_MENU_PARTS]={"data.items","data.menus","data.submenus"};

int uidMenuKind(const char *type) {
    if (!strcmp(type,"xui.menuBar")) return UID_MENU_BAR;
    if (!strcmp(type,"xui.menu")) return UID_MENU_POPUP;
    return UID_MENU_NONE;
}

double uidMenuPopupValue(const uid_document *document, uid_id id, int kind,
                         const char *key, double fallback) {
    uid_value source;
    if (kind!=UID_MENU_BAR || uidGetProperty(document,id,"legacyNode",&source)!=UID_OK || source.kind!=UID_ARRAY)
        return uid_num(document,id,key,fallback);
    /* Omitted fields in a legacy bar use the matching native popup defaults.
       Explicit fields, including zero, drive both the bar and dropdowns. */
    const uid_node_i *node=uid_node(document,id);
    for (int i=0;i<node->property_count;++i) {
        const uid_prop_i *property=&node->properties[i];
        if (!strcmp(key,property->id) &&
            (property->value.kind==UID_NUMBER || property->value.kind==UID_COLOR) &&
            isfinite(property->value.number)) return property->value.number;
    }
    return fallback;
}

int uidMenuFind(const uid_menu_data *data, int id) {
    if (id) for (int i=0;i<data->count;++i)
        if (data->items[i].id==id) return i;
    return -1;
}

int uidMenuChildren(const uid_menu_data *data, int parent) {
    int count=0;
    for (int i=0;i<data->count;++i) count+=data->items[i].parent==parent;
    return count;
}

unsigned uidMenuState(const uid_menu_item *item) {
    return (item->enabled ? XUI_MENU_ITEM_ENABLED : 0) | (item->checked ? XUI_MENU_ITEM_CHECKED : 0) |
        (item->preferred ? XUI_MENU_ITEM_DEFAULT : 0) | (item->danger ? XUI_MENU_ITEM_DANGER : 0);
}

void uidMenuItemClear(uid_menu_item *item) {
    free(item->text);
    free(item->shortcut);
    *item=(uid_menu_item){0};
}

void uidMenuDataClear(uid_menu_data *data) {
    for (int i=0;i<data->count;++i) uidMenuItemClear(&data->items[i]);
    data->count=0;
}

static int read_menu_item(const xvalue *entry, int part, uid_menu_item *item) {
    *item=(uid_menu_item){.part=part};
    if (xrtValueType(entry)!=XVALUE_OBJECT ||
        !chart_int(entry,"id",1,INT32_MAX,&item->id) ||
        !chart_int(entry,"parent",part==UID_MENU_ITEMS ? 0 : 1,part==UID_MENU_ITEMS ? 0 : INT32_MAX,&item->parent) ||
        !chart_int(entry,"type",XUI_MENU_ITEM_NORMAL,XUI_MENU_ITEM_SUBMENU,&item->type) ||
        !chart_int(entry,"mnemonic",0,0x10ffff,&item->mnemonic) ||
        !chart_int(entry,"value",INT32_MIN,INT32_MAX,&item->value) ||
        !chart_int(entry,"icon",INT32_MIN,INT32_MAX,&item->icon)) return UID_INVALID;
    item->enabled=item->type!=XUI_MENU_ITEM_SEPARATOR;
    if (!chart_bool(entry,"enabled",&item->enabled) || !chart_bool(entry,"checked",&item->checked) ||
        !chart_bool(entry,"default",&item->preferred) || !chart_bool(entry,"danger",&item->danger)) return UID_INVALID;
    int result=collection_text(get(entry,"text"),&item->text);
    return result ? result : collection_text(get(entry,"shortcut"),&item->shortcut);
}

int uidMenuPartRead(const char *json, int part, uid_menu_data *data) {
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int initial=data->count;
    int result=count<=(size_t)(UID_MENU_LIMIT-initial) ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        uid_menu_item *item=&data->items[data->count];
        result=read_menu_item(xrtValueArrayAt(array,i),part,item);
        if (!result && uidMenuFind(data,item->id)>=0) result=UID_INVALID;
        ++data->count;
    }
    xrtValueRelease(array);
    if (result) while (data->count>initial) uidMenuItemClear(&data->items[--data->count]);
    return result;
}

static int write_menu_item(xvalue *entry, const uid_menu_item *item) {
    return collection_set(entry,"id",xrtValueInt(item->id)) &&
        (!item->parent || collection_set(entry,"parent",xrtValueInt(item->parent))) &&
        (!item->type || collection_set(entry,"type",xrtValueInt(item->type))) &&
        (!item->mnemonic || collection_set(entry,"mnemonic",xrtValueInt(item->mnemonic))) &&
        collection_set(entry,"value",xrtValueInt(item->value)) &&
        (!item->icon || collection_set(entry,"icon",xrtValueInt(item->icon))) &&
        collection_set(entry,"enabled",xrtValueBool(item->enabled!=0)) &&
        (!item->checked || collection_set(entry,"checked",xrtValueBool(true))) &&
        (!item->preferred || collection_set(entry,"default",xrtValueBool(true))) &&
        (!item->danger || collection_set(entry,"danger",xrtValueBool(true))) &&
        (!item->text || collection_set_text(entry,"text",item->text)) &&
        (!item->shortcut || collection_set_text(entry,"shortcut",item->shortcut));
}

int uidMenuPartWrite(const uid_menu_data *data, int part, char **out) {
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<data->count;++i) {
        if (data->items[i].part!=part) continue;
        xvalue *entry=xrtValueObject();
        if (!entry || !write_menu_item(entry,&data->items[i]) || !xrtValueArrayAppend(array,entry)) result=UID_ERROR;
        xrtValueRelease(entry);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int validate_menu_tree(const uid_menu_data *data, int kind) {
    if (uidMenuChildren(data,0)>(kind==UID_MENU_BAR ? XUI_MENUBAR_ITEM_CAPACITY : XUI_MENU_ITEM_CAPACITY))
        return UID_LIMIT;
    for (int i=0;i<data->count;++i) {
        const uid_menu_item *item=&data->items[i];
        int parent=uidMenuFind(data,item->parent);
        if (item->parent && uidMenuChildren(data,item->parent)>XUI_MENU_ITEM_CAPACITY) return UID_LIMIT;
        if (parent>=0) {
            const uid_menu_item *owner=&data->items[parent];
            int title=kind==UID_MENU_BAR && !owner->parent;
            if (item->part!=(title ? UID_MENU_MENUS : UID_MENU_SUBMENUS) ||
                (!title && owner->type!=XUI_MENU_ITEM_SUBMENU)) return UID_INVALID;
        }
        for (int depth=1;parent>=0;++depth) {
            if (depth>=UID_MENU_DEPTH || parent==i) return UID_INVALID;
            parent=uidMenuFind(data,data->items[parent].parent);
        }
    }
    return UID_OK;
}

int uidMenuDataGet(const uid_document *document, uid_id node, int kind, uid_menu_data *data) {
    data->count=0;
    int result=UID_OK;
    for (int part=0;!result && part<UID_MENU_PARTS;++part) {
        if (part==UID_MENU_MENUS && kind!=UID_MENU_BAR) continue;
        uid_value value;
        result=uidGetProperty(document,node,uidMenuKeys[part],&value);
        if (!result) result=uidMenuPartRead(value.text,part,data);
    }
    if (!result) result=validate_menu_tree(data,kind);
    if (result) uidMenuDataClear(data);
    return result;
}

int uidMenuDataSet(uid_document *document, uid_id node, int kind, const uid_menu_data *data) {
    uid_change changes[UID_MENU_PARTS];
    char *serialized[UID_MENU_PARTS]={0};
    int count=0,result=validate_menu_tree(data,kind);
    for (int part=0;!result && part<UID_MENU_PARTS;++part) {
        if (part==UID_MENU_MENUS && kind!=UID_MENU_BAR) continue;
        result=uidMenuPartWrite(data,part,&serialized[part]);
        if (!result) changes[count++]=(uid_change){node,uidMenuKeys[part],{UID_ARRAY,0,serialized[part]}};
    }
    if (!result) result=uidSetProperties(document,changes,count);
    for (int i=0;i<UID_MENU_PARTS;++i) free(serialized[i]);
    return result;
}

const char *const uidInputMenuKeys[XUI_INPUT_MENU_COUNT]={"undo","cut","copy","paste","delete","selectAll","redo"};
const char *const uidInputMenuLabels[XUI_INPUT_MENU_COUNT]={"撤销","剪切","复制","粘贴","删除","全选","重做"};

int uidInputMenuCommand(const char *key) {
    for (int i=0;i<XUI_INPUT_MENU_COUNT;++i)
        if (!_stricmp(key,uidInputMenuKeys[i])) return i;
    return -1;
}

void uidTagItemsClear(uid_tag_items *items) {
    for (int i=0;i<items->count;++i) free(items->items[i]);
    items->count=0;
}

int uidTagItemsRead(const char *json,uid_tag_items *items) {
    *items=(uid_tag_items){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=XUI_TAG_INPUT_TAG_CAPACITY ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        char **text=&items->items[items->count++];
        result=collection_text(xrtValueArrayAt(array,i),text);
        if (!result && !*text) result=UID_INVALID;
    }
    xrtValueRelease(array);
    if (result) uidTagItemsClear(items);
    return result;
}

int uidTagItemsWrite(const uid_tag_items *items,char **out) {
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<items->count;++i) {
        const char *tag=items->items[i];
        xvalue *entry=xrtValueString((xstrview){tag,strlen(tag)});
        if (!entry || !xrtValueArrayAppend(array,entry)) result=UID_ERROR;
        xrtValueRelease(entry);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidTagItemsGet(const uid_document *document,uid_id node,uid_tag_items *items) {
    uid_value value;
    *items=(uid_tag_items){0};
    int result=uidGetProperty(document,node,"data.tags",&value);
    return result ? result : uidTagItemsRead(value.text,items);
}

void uidInputTitlesClear(uid_input_titles *titles) {
    for (int i=0;i<XUI_INPUT_MENU_COUNT;++i) free(titles->text[i]);
    *titles=(uid_input_titles){0};
}

int uidInputTitlesRead(const char *json,uid_input_titles *titles) {
    *titles=(uid_input_titles){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=XUI_INPUT_MENU_COUNT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        xvalue *item=(xvalue*)xrtValueArrayAt(array,i);
        char key[32];
        int command;
        if (xrtValueType(item)!=XVALUE_OBJECT || !string_copy(get(item,"command"),key,sizeof(key)) ||
            (command=uidInputMenuCommand(key))<0 || titles->text[command]) { result=UID_INVALID; break; }
        result=collection_text(get(item,"text"),&titles->text[command]);
        if (!result && !titles->text[command]) result=UID_INVALID;
    }
    xrtValueRelease(array);
    if (result) uidInputTitlesClear(titles);
    return result;
}

int uidInputTitlesWrite(const uid_input_titles *titles,char **out) {
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<XUI_INPUT_MENU_COUNT;++i) {
        if (!titles->text[i] || !*titles->text[i]) continue;
        xvalue *item=xrtValueObject();
        if (!item || !collection_set_text(item,"command",uidInputMenuKeys[i]) ||
            !collection_set_text(item,"text",titles->text[i]) || !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidInputTitlesGet(const uid_document *document,uid_id node,uid_input_titles *titles) {
    uid_value value;
    *titles=(uid_input_titles){0};
    int result=uidGetProperty(document,node,"data.menuTitles",&value);
    return result ? result : uidInputTitlesRead(value.text,titles);
}

static const char *const decorationColors[]={"color","hoverColor","activeColor","disabledColor"};

void uidInputDecorationRowClear(uid_input_decoration_row *row)
{
    free(row->text);
    free(row->source);
    *row=(uid_input_decoration_row){0};
}

void uidInputDecorationsClear(uid_input_decorations *decorations)
{
    for (int i=0;i<decorations->count;++i) uidInputDecorationRowClear(&decorations->rows[i]);
    decorations->count=0;
}

static int decoration_enum(const xvalue *item,const char *key,int high,int *result)
{
    const xvalue *value=get(item,key);
    double numeric=0;
    if (value && (!number(value,&numeric) || numeric<0 || numeric>high || trunc(numeric)!=numeric)) return 0;
    *result=(int)numeric;
    return 1;
}

int uidInputDecorationsRead(const char *json,uid_input_decorations *decorations)
{
    *decorations=(uid_input_decorations){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_INPUT_DECORATION_LIMIT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *item=xrtValueArrayAt(array,i);
        uid_input_decoration_row *row=&decorations->rows[decorations->count++];
        if (!item || xrtValueType(item)!=XVALUE_OBJECT ||
            !decoration_enum(item,"side",XUI_INPUT_DECORATION_SIDE_TRAILING,&row->side) ||
            !decoration_enum(item,"kind",XUI_INPUT_DECORATION_CUSTOM_PAINT,&row->kind) ||
            !decoration_enum(item,"visibility",XUI_INPUT_DECORATION_VISIBLE_FOCUSED_NOT_EMPTY,&row->visibility) ||
            !decoration_enum(item,"icon",XUI_INPUT_ICON_EYE,&row->icon) ||
            !chart_double(item,"width",0,4096,&row->width,0) || !chart_double(item,"padding",0,4096,&row->padding,0) ||
            !artwork_rectangle(item,"crop",row->crop)) { result=UID_INVALID; break; }
        for (int color=0;!result && color<UID_INPUT_DECORATION_COLORS;++color) {
            double rgba=0;
            if (!chart_double(item,decorationColors[color],0,UINT32_MAX,&rgba,0) || trunc(rgba)!=rgba)
                result=UID_INVALID;
            else row->colors[color]=(uint32_t)rgba;
        }
        if (!result) result=collection_text(get(item,"text"),&row->text);
        if (!result) result=collection_text(get(item,"source"),&row->source);
    }
    xrtValueRelease(array);
    if (result) uidInputDecorationsClear(decorations);
    return result;
}

int uidInputDecorationsWrite(const uid_input_decorations *decorations,char **out)
{
    *out=NULL;
    if (decorations->count<0 || decorations->count>UID_INPUT_DECORATION_LIMIT) return UID_LIMIT;
    uid_builder b={0};
    uid_append(&b,"[");
    for (int i=0;i<decorations->count;++i) {
        const uid_input_decoration_row *row=&decorations->rows[i];
        uid_append(&b,"%s{\"side\":%d,\"kind\":%d,\"visibility\":%d,\"icon\":%d,\"width\":%.17g,\"padding\":%.17g",
                   i ? "," : "",row->side,row->kind,row->visibility,row->icon,row->width,row->padding);
        if (row->text && *row->text) { uid_append(&b,",\"text\":"); uid_quote(&b,row->text); }
        if (row->source && *row->source) { uid_append(&b,",\"source\":"); uid_quote(&b,row->source); }
        uid_append(&b,",\"crop\":[%.17g,%.17g,%.17g,%.17g]",row->crop[0],row->crop[1],row->crop[2],row->crop[3]);
        for (int j=0;j<UID_INPUT_DECORATION_COLORS;++j)
            if (row->colors[j]) uid_append(&b,",\"%s\":%u",decorationColors[j],(unsigned)row->colors[j]);
        uid_append(&b,"}");
    }
    uid_append(&b,"]");
    if (b.error) free(b.text);
    else *out=b.text;
    return b.error;
}

int uidInputDecorationsGet(const uid_document *document,uid_id node,uid_input_decorations *decorations)
{
    *decorations=(uid_input_decorations){0};
    uid_value value;
    int result=uidGetProperty(document,node,"data.decorations",&value);
    return result ? result : uidInputDecorationsRead(value.text,decorations);
}

const char *const uidFileDialogKeys[UID_FILE_PARTS]={"data.filter","data.roots","data.entries","data.buttonTitles"};
const char *const uidFileDialogCaptionKeys[UID_FILE_CAPTION_COUNT]={"ok","cancel","up","refresh","path","file","folder","type"};

void uidFileRowClear(uid_file_row *row) {
    free(row->text);
    free(row->detail);
    free(row->size);
    free(row->modified);
    *row=(uid_file_row){0};
}

void uidFileRowsClear(uid_file_rows *rows) {
    for (int i=0;i<rows->count;++i) uidFileRowClear(&rows->items[i]);
    rows->count=0;
}

void uidFileDataClear(uid_file_data *data) {
    for (int i=0;i<UID_FILE_PARTS;++i) uidFileRowsClear(&data->parts[i]);
}

int uidFileDialogCaptionIndex(const char *key) {
    for (int i=0;i<UID_FILE_CAPTION_COUNT;++i)
        if (!_stricmp(key,uidFileDialogCaptionKeys[i])) return i;
    return -1;
}

const char *uidFileDialogCaption(const uid_file_data *data,int index,int mode) {
    const uid_file_row *row=&data->parts[UID_FILE_CAPTIONS].items[index];
    if (row->text && *row->text) return row->text;
    const char *const defaults[]={"Open","Cancel","Up","Refresh","Path","File","Folder","Type"};
    if (index==UID_FILE_OK && mode==XUI_FILE_DIALOG_MODE_SAVE_FILE) return "Save";
    if (index==UID_FILE_OK && mode==XUI_FILE_DIALOG_MODE_SELECT_FOLDER) return "Select";
    return defaults[index];
}

int uidFileRowsRead(uid_file_rows *rows,int part,const char *json) {
    *rows=(uid_file_rows){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    const char *const detailKeys[]={"pattern","path","kind"};
    size_t count=xrtValueCount(array);
    int limit=part==UID_FILE_CAPTIONS ? UID_FILE_CAPTION_COUNT : UID_FILE_DIALOG_LIMIT;
    int result=count<=(size_t)limit ? UID_OK : UID_LIMIT;
    if (part==UID_FILE_CAPTIONS) rows->count=UID_FILE_CAPTION_COUNT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *entry=xrtValueArrayAt(array,i);
        if (xrtValueType(entry)!=XVALUE_OBJECT) { result=UID_INVALID; break; }
        int index=(int)i;
        if (part==UID_FILE_CAPTIONS) {
            char target[24];
            if (!string_copy(get(entry,"target"),target,sizeof(target)) ||
                (index=uidFileDialogCaptionIndex(target))<0 || rows->items[index].text) {
                result=UID_INVALID;
                break;
            }
        } else ++rows->count;
        uid_file_row *row=&rows->items[index];
        row->enabled=1;
        result=collection_text(get(entry,"text"),&row->text);
        if (!result && !row->text) result=UID_INVALID;
        if (!result && part!=UID_FILE_CAPTIONS)
            result=collection_text(get(entry,detailKeys[part]),&row->detail);
        if (!result && part==UID_FILE_FILTERS && !row->detail) result=UID_INVALID;
        if (!result && (part==UID_FILE_ROOTS || part==UID_FILE_ENTRIES) &&
            (!chart_bool(entry,"selected",&row->selected) || !chart_bool(entry,"enabled",&row->enabled)))
            result=UID_INVALID;
        if (!result && part==UID_FILE_ENTRIES) result=collection_text(get(entry,"size"),&row->size);
        if (!result && part==UID_FILE_ENTRIES) result=collection_text(get(entry,"modified"),&row->modified);
    }
    xrtValueRelease(array);
    if (result) uidFileRowsClear(rows);
    return result;
}

int uidFileRowsWrite(const uid_file_rows *rows,int part,char **out) {
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    const char *const detailKeys[]={"pattern","path","kind"};
    int result=UID_OK;
    for (int i=0;!result && i<rows->count;++i) {
        const uid_file_row *row=&rows->items[i];
        if (part==UID_FILE_CAPTIONS && (!row->text || !*row->text)) continue;
        xvalue *entry=xrtValueObject();
        if (!entry || !row->text || !collection_set_text(entry,"text",row->text) ||
            (part==UID_FILE_CAPTIONS && !collection_set_text(entry,"target",uidFileDialogCaptionKeys[i])) ||
            (part!=UID_FILE_CAPTIONS && row->detail && !collection_set_text(entry,detailKeys[part],row->detail)) ||
            ((part==UID_FILE_ROOTS || part==UID_FILE_ENTRIES) &&
                (!collection_set(entry,"selected",xrtValueBool(row->selected!=0)) ||
                 !collection_set(entry,"enabled",xrtValueBool(row->enabled!=0)))) ||
            (part==UID_FILE_ENTRIES && row->size && !collection_set_text(entry,"size",row->size)) ||
            (part==UID_FILE_ENTRIES && row->modified && !collection_set_text(entry,"modified",row->modified)) ||
            !xrtValueArrayAppend(array,entry)) result=UID_ERROR;
        xrtValueRelease(entry);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidFileDataGet(const uid_document *document,uid_id id,uid_file_data *data) {
    *data=(uid_file_data){0};
    int result=UID_OK;
    for (int part=0;!result && part<UID_FILE_PARTS;++part) {
        uid_value value;
        result=uidGetProperty(document,id,uidFileDialogKeys[part],&value);
        if (!result) result=uidFileRowsRead(&data->parts[part],part,value.text);
    }
    if (result) uidFileDataClear(data);
    return result;
}

char *uidFileDialogFilterSpec(const uid_file_rows *rows,int selected) {
    if (!rows->count) return uid_dup("All Files (*.*)|*.*");
    size_t bytes=0;
    for (int i=0;i<rows->count;++i) bytes+=strlen(rows->items[i].text)+strlen(rows->items[i].detail)+2;
    if (selected<0 || selected>=rows->count) selected=0;
    char *spec=malloc(bytes);
    if (!spec) return NULL;
    char *end=spec;
    for (int i=0;i<rows->count;++i) {
        int index=i==0 ? selected : i<=selected ? i-1 : i;
        if (i) *end++='|';
        for (const char *s=rows->items[index].text;*s;++s)
            *end++=*s=='|' ? '/' : *s;
        *end++='|';
        for (const char *s=rows->items[index].detail;*s;++s)
            *end++=*s=='|' ? ';' : *s;
    }
    *end=0;
    return spec;
}

const char *const uidMsgBoxKeys[2]={"data.buttonTitles","data.customButtons"};
const char *const uidMsgBoxDefaultTitles[UID_MSGBOX_TITLES]={"OK","Cancel","Yes","No"};

void uidMsgBoxButtonsClear(uid_msgbox_buttons *buttons) {
    for (int i=0;i<UID_MSGBOX_TITLES;++i) free(buttons->titles[i]);
    for (int i=0;i<buttons->count;++i) free(buttons->rows[i].text);
    *buttons=(uid_msgbox_buttons){0};
}

int uidMsgBoxPartRead(uid_msgbox_buttons *buttons,int custom,const char *json) {
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int limit=custom ? XUI_MSGBOX_BUTTON_CAPACITY : UID_MSGBOX_TITLES;
    int result=count<=(size_t)limit ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *entry=xrtValueArrayAt(array,i);
        if (xrtValueType(entry)!=XVALUE_OBJECT) { result=UID_INVALID; break; }
        if (custom) {
            uid_msgbox_row *row=&buttons->rows[buttons->count++];
            if (!get(entry,"result") || !get(entry,"semantic") ||
                !chart_int(entry,"result",INT32_MIN,INT32_MAX,&row->result) ||
                !chart_int(entry,"semantic",0,2,&row->semantic)) { result=UID_INVALID; break; }
            result=collection_text(get(entry,"text"),&row->text);
            if (!result && !row->text) result=UID_INVALID;
        } else {
            int slot=0;
            if (!chart_int(entry,"id",1,UID_MSGBOX_TITLES,&slot) || !slot || buttons->titles[slot-1]) {
                result=UID_INVALID;
                break;
            }
            result=collection_text(get(entry,"text"),&buttons->titles[slot-1]);
            if (!result && (!buttons->titles[slot-1] || !*buttons->titles[slot-1])) result=UID_INVALID;
        }
    }
    xrtValueRelease(array);
    return result;
}

int uidMsgBoxPartWrite(const uid_msgbox_buttons *buttons,int custom,char **out) {
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK, count=custom ? buttons->count : UID_MSGBOX_TITLES;
    for (int i=0;!result && i<count;++i) {
        const char *text=custom ? buttons->rows[i].text : buttons->titles[i];
        if (!custom && (!text || !*text)) continue;
        xvalue *entry=xrtValueObject();
        if (!entry || !collection_set_text(entry,"text",text) ||
            !(custom ? (collection_set(entry,"result",xrtValueInt(buttons->rows[i].result)) &&
                         collection_set(entry,"semantic",xrtValueInt(buttons->rows[i].semantic))) :
                       collection_set(entry,"id",xrtValueInt(i+1))) ||
            !xrtValueArrayAppend(array,entry)) result=UID_ERROR;
        xrtValueRelease(entry);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidMsgBoxButtonsGet(const uid_document *document,uid_id id,uid_msgbox_buttons *buttons) {
    *buttons=(uid_msgbox_buttons){0};
    int result=UID_OK;
    for (int i=0;!result && i<2;++i) {
        uid_value value;
        result=uidGetProperty(document,id,uidMsgBoxKeys[i],&value);
        if (!result) result=uidMsgBoxPartRead(buttons,i,value.text);
    }
    if (result) uidMsgBoxButtonsClear(buttons);
    return result;
}

int uidMsgBoxEffectiveRows(const uid_msgbox_buttons *buttons,xui_msgbox_button_t rows[XUI_MSGBOX_BUTTON_CAPACITY]) {
    for (int i=0;i<buttons->count;++i)
        rows[i]=(xui_msgbox_button_t){buttons->rows[i].text,buttons->rows[i].result,buttons->rows[i].semantic};
    if (buttons->count) return buttons->count;
    rows[0]=(xui_msgbox_button_t){"Custom",XUI_MSGBOX_RESULT_OK,XUI_BUTTON_SEMANTIC_DEFAULT};
    return 1;
}

void uidToastRowClear(uid_toast_row *row) {
    free(row->title);
    free(row->message);
    *row=(uid_toast_row){0};
}

void uidToastQueueClear(uid_toast_queue *queue) {
    for (int i=0;i<queue->count;++i) uidToastRowClear(&queue->rows[i]);
    queue->count=0;
}

int uidToastQueueRead(const char *json, uid_toast_queue *queue) {
    queue->count=0;
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_TOAST_QUEUE_LIMIT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *value=xrtValueArrayAt(array,i);
        uid_toast_row *row=&queue->rows[queue->count++];
        *row=(uid_toast_row){.type=-1,.duration=-1,.clickable=1};
        if (xrtValueType(value)!=XVALUE_OBJECT || !chart_int(value,"type",-1,3,&row->type) ||
            !chart_bool(value,"clickable",&row->clickable) || !chart_double(value,"duration",0,86400,&row->duration,0) ||
            !chart_double(value,"progress",0,1,&row->progress,0)) result=UID_INVALID;
        if (!result) result=collection_text(get(value,"title"),&row->title);
        if (!result) result=collection_text(get(value,"message"),&row->message);
    }
    xrtValueRelease(array);
    if (result) uidToastQueueClear(queue);
    return result;
}

int uidToastQueueWrite(const uid_toast_queue *queue, char **out) {
    *out=NULL;
    if (queue->count<0 || queue->count>UID_TOAST_QUEUE_LIMIT) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<queue->count;++i) {
        const uid_toast_row *row=&queue->rows[i];
        xvalue *entry=xrtValueObject();
        if (!entry || (row->type>=0 && !collection_set(entry,"type",xrtValueInt(row->type))) ||
            (row->duration>=0 && !collection_set(entry,"duration",xrtValueFloat(row->duration))) ||
            (row->title && !collection_set_text(entry,"title",row->title)) ||
            (row->message && !collection_set_text(entry,"message",row->message)) ||
            !collection_set(entry,"clickable",xrtValueBool(row->clickable!=0)) ||
            !collection_set(entry,"progress",xrtValueFloat(row->progress)) ||
            !xrtValueArrayAppend(array,entry)) result=UID_ERROR;
        xrtValueRelease(entry);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

uid_toast_style uidToastStyle(const uid_document *document, uid_id id, float zoom) {
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) .FIELD=(float)uid_num(document,id,KEY,DEFAULT)*zoom,
#define COLOR(FIELD,KEY,LABEL,DEFAULT) .FIELD=(uint32_t)uid_num(document,id,KEY,DEFAULT),
#define CHOICE(FIELD,KEY,LABEL,DEFAULT,LIST) .FIELD=(int)uid_num(document,id,KEY,DEFAULT),
    uid_toast_style style={
        .metrics={.iSize=sizeof(xui_toast_metrics_t),UID_TOAST_METRICS(NUM)
            .iMaxVisible=(int)uid_num(document,id,"metrics.maxVisible",0)},
        .colors={.iSize=sizeof(xui_toast_colors_t),UID_TOAST_COLORS(COLOR)},
        .title=uid_text(document,id,"text.title",UID_TOAST_TITLE),
        .message=uid_text(document,id,"text.message",UID_TOAST_MESSAGE),
        .duration=uid_num(document,id,"behavior.duration",4),UID_TOAST_CHOICES(CHOICE)};
#undef CHOICE
#undef COLOR
#undef NUM
    style.metrics.fMinWidth=fmaxf(32,style.metrics.fMinWidth);
    style.metrics.fWidth=fmaxf(style.metrics.fMinWidth,style.metrics.fWidth);
    style.metrics.fMinHeight=fmaxf(24,style.metrics.fMinHeight);
    style.metrics.fProgressHeight=fminf(style.metrics.fMinHeight,style.metrics.fProgressHeight);
    return style;
}

uid_toast_row uidToastResolvedRow(const uid_toast_style *style, const uid_toast_queue *queue, int index) {
    uid_toast_row row=queue->count ? queue->rows[index] : (uid_toast_row){.type=-1,.duration=-1,.clickable=1,.progress=0.5};
    if (!row.title || !*row.title) row.title=(char*)style->title;
    if (!row.message || !*row.message) row.message=(char*)style->message;
    if (row.type<0) row.type=style->type;
    if (row.duration<0) row.duration=style->duration;
    return row;
}

void uidPopupLabelsClear(uid_popup_labels *labels) {
    for (int i=0;i<labels->count;++i) free(labels->items[i].text);
    labels->count=0;
}

int uidPopupLabelsRead(const char *json, uid_popup_labels *labels) {
    labels->count=0;
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_POPUP_LABEL_LIMIT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *entry=xrtValueArrayAt(array,i);
        uid_popup_label *item=&labels->items[labels->count++];
        *item=(uid_popup_label){.color=UID_POPUP_DEFAULT_COLOR};
        int present=0;
        if (xrtValueType(entry)!=XVALUE_OBJECT ||
            !chart_double(entry,"x",-8192,8192,&item->x,1) ||
            !chart_double(entry,"y",-8192,8192,&item->y,1) ||
            !chart_double(entry,"width",1,8192,&item->width,1) ||
            !chart_double(entry,"height",1,8192,&item->height,1) ||
            !chart_int(entry,"align",0,2,&item->align)) result=UID_INVALID;
        if (!result) result=collection_uint(get(entry,"color"),&item->color,&present);
        if (!result) result=collection_text(get(entry,"text"),&item->text);
    }
    xrtValueRelease(array);
    if (result) uidPopupLabelsClear(labels);
    return result;
}

static int write_popup_label(xvalue *entry, const uid_popup_label *item) {
    return collection_set_text(entry,"text",item->text ? item->text : "") &&
        collection_set(entry,"x",xrtValueFloat(item->x)) &&
        collection_set(entry,"y",xrtValueFloat(item->y)) &&
        collection_set(entry,"width",xrtValueFloat(item->width)) &&
        collection_set(entry,"height",xrtValueFloat(item->height)) &&
        collection_set(entry,"color",xrtValueInt(item->color)) &&
        collection_set(entry,"align",xrtValueInt(item->align));
}

int uidPopupLabelsWrite(const uid_popup_labels *labels, char **out) {
    *out=NULL;
    if (labels->count<0 || labels->count>UID_POPUP_LABEL_LIMIT) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<labels->count;++i) {
        xvalue *entry=xrtValueObject();
        if (!entry || !write_popup_label(entry,&labels->items[i]) || !xrtValueArrayAppend(array,entry))
            result=UID_ERROR;
        xrtValueRelease(entry);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidPopupHasChildren(const uid_document *document, uid_id node) {
    for (int i=0;i<document->count;++i)
        if (document->nodes[i].parent==node) return 1;
    return 0;
}

uint32_t uidPopupLabelFlags(int align) {
    static const uint32_t horizontal[]={XUI_TEXT_ALIGN_LEFT,XUI_TEXT_ALIGN_CENTER,XUI_TEXT_ALIGN_RIGHT};
    return horizontal[align] | XUI_TEXT_ALIGN_MIDDLE | XUI_TEXT_CLIP;
}

static int write_canvas_command(xvalue *array, const uid_canvas_command *command) {
    const uid_canvas_kind_info *info=uidCanvasKindInfo(command->kind);
    if (!info || (command->source && strlen(command->source)>UID_MAX_TEXT) ||
        (command->text && strlen(command->text)>UID_MAX_TEXT)) return UID_INVALID;
    xvalue *item=xrtValueObject();
    if (!item) return UID_ERROR;
    int result=collection_set_text(item,"kind",info->key) ? UID_OK : UID_ERROR;
    for (int i=0;result==UID_OK && i<UID_CANVAS_COORD_COUNT;++i) {
        if (!(info->coordinates&(1u<<i)) || (i==UID_CANVAS_WIDTH && !command->has_width)) continue;
        double value=command->coordinate[i];
        if (!isfinite(value) || value<canvas_coordinates[i].min || value>canvas_coordinates[i].max)
            result=UID_INVALID;
        else if (!collection_set(item,canvas_coordinates[i].key,xrtValueFloat(value))) result=UID_ERROR;
    }
    if (result==UID_OK && ((command->has_color && !collection_set(item,"color",xrtValueInt(command->color))) ||
        (command->has_flags && !collection_set(item,"flags",xrtValueInt(command->flags))) ||
        (command->kind==UID_CANVAS_IMAGE && command->source && !collection_set_text(item,"source",command->source)) ||
        (command->kind==UID_CANVAS_TEXT && command->text && !collection_set_text(item,"text",command->text)) ||
        !xrtValueArrayAppend(array,item))) result=UID_ERROR;
    xrtValueRelease(item);
    return result;
}

int uidCanvasCommandsWrite(const uid_canvas_commands *commands, char **out) {
    *out=NULL;
    if (commands->count<0 || commands->count>UID_CANVAS_MAX_COMMANDS) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;result==UID_OK && i<commands->count;++i) result=write_canvas_command(array,&commands->items[i]);
    if (result==UID_OK && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

uint32_t uidCanvasCommandColor(const uid_document *document, uid_id node, const uid_canvas_command *command) {
    if (command->has_color) return command->color;
    switch (command->kind) {
    case UID_CANVAS_CLEAR:
    case UID_CANVAS_CLEAR_RECT:
    case UID_CANVAS_IMAGE: return 0xFFFFFFFFu;
    case UID_CANVAS_RECT:
    case UID_CANVAS_CIRCLE:
    case UID_CANVAS_TRIANGLE: return (uint32_t)uid_num(document,node,"appearance.borderColor",0x9EB6D1FFu);
    default: return (uint32_t)uid_num(document,node,"appearance.penColor",0x317ED6FFu);
    }
}

float uidCanvasCommandWidth(const uid_document *document, uid_id node, const uid_canvas_command *command) {
    return (float)(command->has_width ? command->coordinate[UID_CANVAS_WIDTH] : uid_num(document,node,"metrics.penWidth",2));
}

uint32_t uidCanvasCommandFlags(const uid_canvas_command *command) {
    return command->has_flags ? command->flags : command->kind==UID_CANVAS_TEXT ? 272u : 0;
}

void uidCanvasCommandTranslate(uid_canvas_command *command, double dx, double dy) {
    const int vertices[]={UID_CANVAS_X,UID_CANVAS_X2,UID_CANVAS_X3};
    unsigned fields=uidCanvasKindInfo(command->kind)->coordinates;
    double delta[]={dx,dy};
    for (int axis=0;axis<2;++axis) {
        /* Every legal interval includes zero, so clamping preserves the shape. */
        for (int i=0;i<3;++i) {
            int field=vertices[i]+axis;
            if (!(fields&(1u<<field))) continue;
            double value=command->coordinate[field];
            delta[axis]=fmax(canvas_coordinates[field].min-value,
                fmin(canvas_coordinates[field].max-value,delta[axis]));
        }
        for (int i=0;i<3;++i) {
            int field=vertices[i]+axis;
            if (fields&(1u<<field)) command->coordinate[field]+=delta[axis];
        }
    }
}

void uidTableRowClear(uid_table_row *row) {
    for (int i = 0; i < row->count; ++i) free(row->cells[i].text);
    *row = (uid_table_row){0};
}

void uidTableRowsClear(uid_table_rows *rows) {
    for (int i = 0; i < rows->count; ++i) uidTableRowClear(&rows->items[i]);
    rows->count = 0;
}

const char *uidTableRowText(const uid_table_row *row, int column) {
    for (int i = 0; i < row->count; ++i)
        if (row->cells[i].column == column) return row->cells[i].text;
    return "";
}

int uidTableRowSetText(uid_table_row *row, int column, const char *text) {
    if (column < 1 || !text) return UID_INVALID;
    if (strlen(text) > UID_MAX_TEXT) return UID_LIMIT;
    int i = 0;
    while (i < row->count && row->cells[i].column != column) ++i;
    if (!*text) {
        if (i < row->count) {
            free(row->cells[i].text);
            --row->count;
            memmove(&row->cells[i], &row->cells[i+1], (size_t)(row->count-i)*sizeof(row->cells[0]));
        }
        return UID_OK;
    }
    if (i == UID_MAX_TABLE_COLUMNS) return UID_LIMIT;
    char *copy = uid_dup(text);
    if (!copy) return UID_ERROR;
    if (i == row->count) ++row->count;
    else free(row->cells[i].text);
    row->cells[i] = (uid_table_cell){column, copy};
    return UID_OK;
}

static int read_table_row(const xvalue *item, uid_table_row *row) {
    const xvalue *cells = get(item, "cells");
    int64 id;
    if (!xrtValueGetInt(get(item, "id"), &id) || id < 1 || id > INT32_MAX ||
        !cells || xrtValueType(cells) != XVALUE_ARRAY) return UID_INVALID;
    size_t count = xrtValueCount(cells);
    if (count > UID_MAX_TABLE_COLUMNS) return UID_LIMIT;
    row->id = (int)id;
    for (size_t i = 0; i < count; ++i) {
        const xvalue *cell = xrtValueArrayAt(cells, i);
        int64 column;
        char text[UID_MAX_TEXT + 1];
        if (!xrtValueGetInt(get(cell, "column"), &column) || column < 1 || column > INT32_MAX ||
            !string_copy(get(cell, "text"), text, sizeof(text)) || !*text ||
            *uidTableRowText(row, (int)column)) return UID_INVALID;
        int result = uidTableRowSetText(row, (int)column, text);
        if (result != UID_OK) return result;
    }
    return UID_OK;
}

int uidTableRowsRead(const char *json, uid_table_rows *out) {
    memset(out, 0, sizeof(*out));
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= UID_MAX_TABLE_ROWS ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        uid_table_row *row = &out->items[out->count++];
        result = read_table_row(xrtValueArrayAt(array, i), row);
        for (size_t j = 0; result == UID_OK && j < i; ++j)
            if (out->items[j].id == row->id) result = UID_CONFLICT;
    }
    xrtValueRelease(array);
    if (result != UID_OK) uidTableRowsClear(out);
    return result;
}

int uidTableRowsWrite(const uid_table_rows *rows, char **out) {
    *out = NULL;
    if (rows->count < 0 || rows->count > UID_MAX_TABLE_ROWS) return UID_LIMIT;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
    int result = UID_OK;
    for (int i = 0; result == UID_OK && i < rows->count; ++i) {
        const uid_table_row *row = &rows->items[i];
        if (row->id < 1 || row->count < 0 || row->count > UID_MAX_TABLE_COLUMNS) { result = UID_INVALID; break; }
        for (int j = 0; j < i; ++j) if (rows->items[j].id == row->id) result = UID_CONFLICT;
        xvalue *item = xrtValueObject();
        xvalue *cells = xrtValueArray();
        if (!item || !cells) result = UID_ERROR;
        for (int j = 0; result == UID_OK && j < row->count; ++j) {
            const uid_table_cell *cell = &row->cells[j];
            if (cell->column < 1 || !cell->text || !*cell->text || strlen(cell->text) > UID_MAX_TEXT) { result = UID_INVALID; break; }
            for (int k = 0; k < j; ++k) if (row->cells[k].column == cell->column) result = UID_CONFLICT;
            if (result != UID_OK) break;
            xvalue *value = xrtValueObject();
            if (!value || !xrtValueObjectSetNew(value, (xstrview){"column",6}, xrtValueInt(cell->column)) ||
                !xrtValueObjectSetNew(value, (xstrview){"text",4}, xrtValueString((xstrview){cell->text,strlen(cell->text)})) ||
                !xrtValueArrayAppend(cells, value)) result = UID_ERROR;
            xrtValueRelease(value);
        }
        if (result == UID_OK &&
            (!xrtValueObjectSetNew(item, (xstrview){"id",2}, xrtValueInt(row->id)) ||
             !xrtValueObjectSet(item, (xstrview){"cells",5}, cells) || !xrtValueArrayAppend(array, item))) result = UID_ERROR;
        xrtValueRelease(cells);
        xrtValueRelease(item);
    }
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidTableMergeContains(const uid_table_merge *merge, int row, int column) {
    return row >= merge->row && row < merge->row+merge->rows &&
        column >= merge->column && column < merge->column+merge->columns;
}

static int table_merges_valid(const uid_table_merges *merges) {
    if (merges->count < 0 || merges->count > UID_MAX_TABLE_MERGES) return UID_LIMIT;
    unsigned char used[UID_MAX_TABLE_ROWS][UID_MAX_TABLE_COLUMNS] = {{0}};
    for (int i = 0; i < merges->count; ++i) {
        const uid_table_merge *merge = &merges->items[i];
        if (merge->row < 0 || merge->row >= UID_MAX_TABLE_ROWS || merge->rows < 1 ||
            merge->rows > UID_MAX_TABLE_ROWS-merge->row || merge->column < 0 ||
            merge->column >= UID_MAX_TABLE_COLUMNS || merge->columns < 1 ||
            merge->columns > UID_MAX_TABLE_COLUMNS-merge->column ||
            (merge->rows == 1 && merge->columns == 1) || (merge->enabled != 0 && merge->enabled != 1)) return UID_INVALID;
        for (int j = 0; j < i; ++j)
            if (merges->items[j].row == merge->row && merges->items[j].column == merge->column) return UID_CONFLICT;
        if (!merge->enabled) continue;
        for (int r = merge->row; r < merge->row+merge->rows; ++r)
            for (int c = merge->column; c < merge->column+merge->columns; ++c)
                if (used[r][c]++) return UID_CONFLICT;
    }
    return UID_OK;
}

int uidTableMergesRead(const char *json, uid_table_merges *out) {
    out->count = 0;
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= UID_MAX_TABLE_MERGES ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        const xvalue *item = xrtValueArrayAt(array,i);
        int64 row,column,rows,columns;
        bool enabled;
        if (!xrtValueGetInt(get(item,"row"),&row) || row < 0 || row >= UID_MAX_TABLE_ROWS ||
            !xrtValueGetInt(get(item,"column"),&column) || column < 0 || column >= UID_MAX_TABLE_COLUMNS ||
            !xrtValueGetInt(get(item,"rows"),&rows) || rows < 1 || rows > UID_MAX_TABLE_ROWS ||
            !xrtValueGetInt(get(item,"columns"),&columns) || columns < 1 || columns > UID_MAX_TABLE_COLUMNS ||
            !xrtValueGetBool(get(item,"enabled"),&enabled)) { result = UID_INVALID; break; }
        out->items[out->count++] = (uid_table_merge){(int)row,(int)column,(int)rows,(int)columns,enabled};
    }
    if (result == UID_OK) result = table_merges_valid(out);
    if (result != UID_OK) out->count = 0;
    xrtValueRelease(array);
    return result;
}

int uidTableMergesWrite(const uid_table_merges *merges, char **out) {
    *out = NULL;
    int result = table_merges_valid(merges);
    if (result != UID_OK) return result;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
    for (int i = 0; result == UID_OK && i < merges->count; ++i) {
        const uid_table_merge *merge = &merges->items[i];
        xvalue *item = xrtValueObject();
        if (!item || !xrtValueObjectSetNew(item,(xstrview){"row",3},xrtValueInt(merge->row)) ||
            !xrtValueObjectSetNew(item,(xstrview){"column",6},xrtValueInt(merge->column)) ||
            !xrtValueObjectSetNew(item,(xstrview){"rows",4},xrtValueInt(merge->rows)) ||
            !xrtValueObjectSetNew(item,(xstrview){"columns",7},xrtValueInt(merge->columns)) ||
            !xrtValueObjectSetNew(item,(xstrview){"enabled",7},xrtValueBool(merge->enabled)) ||
            !xrtValueArrayAppend(array,item)) result = UID_ERROR;
        xrtValueRelease(item);
    }
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}

void uidSplitPanesClear(uid_split_panes *panes) {
    for (int i = 0; i < panes->count; ++i) free(panes->items[i].title);
    panes->count = 0;
}

static int split_pane_values_valid(const uid_split_pane *pane) {
    return pane->id > 0 && (pane->mode == UID_SPLIT_GROW || pane->mode == UID_SPLIT_FIXED) &&
        isfinite(pane->weight) && pane->weight > 0 && pane->weight <= 1000000 &&
        isfinite(pane->fixed) && pane->fixed >= 0 && pane->fixed <= 8192 &&
        isfinite(pane->minimum) && pane->minimum >= 0 && pane->minimum <= 8192 &&
        isfinite(pane->maximum) && pane->maximum >= 0 && pane->maximum <= 8192 &&
        (pane->maximum == 0 || pane->maximum >= pane->minimum);
}

int uidSplitPanesRead(const char *json, uid_split_panes *out) {
    *out = (uid_split_panes){0};
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= UID_MAX_SPLIT_PANES ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        const xvalue *item = xrtValueArrayAt(array, i);
        uid_split_pane pane = {0};
        int64 id, mode;
        char title[UID_MAX_TEXT + 1];
        if (!xrtValueGetInt(get(item, "id"), &id) || id < 1 || id > INT32_MAX ||
            !xrtValueGetInt(get(item, "mode"), &mode) || mode < UID_SPLIT_GROW || mode > UID_SPLIT_FIXED ||
            !string_copy(get(item, "title"), title, sizeof(title)) ||
            !number(get(item, "weight"), &pane.weight) || !number(get(item, "fixed"), &pane.fixed) ||
            !number(get(item, "minimum"), &pane.minimum) || !number(get(item, "maximum"), &pane.maximum)) {
            result = UID_INVALID;
            break;
        }
        pane.id = (int)id;
        pane.mode = (int)mode;
        if (!split_pane_values_valid(&pane)) result = UID_INVALID;
        else if (uidSplitPaneIndex(out, pane.id) >= 0) result = UID_CONFLICT;
        else if (!(pane.title = uid_dup(title))) result = UID_ERROR;
        else out->items[out->count++] = pane;
    }
    xrtValueRelease(array);
    if (result != UID_OK) uidSplitPanesClear(out);
    return result;
}

int uidSplitPanesWrite(const uid_split_panes *panes, char **out) {
    *out = NULL;
    if (panes->count < 0 || panes->count > UID_MAX_SPLIT_PANES) return UID_LIMIT;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
    int result = UID_OK;
    for (int i = 0; result == UID_OK && i < panes->count; ++i) {
        const uid_split_pane *pane = &panes->items[i];
        xvalue *item = xrtValueObject();
        if (!split_pane_values_valid(pane) || !pane->title || strlen(pane->title) > UID_MAX_TEXT ||
            uidSplitPaneIndex(panes, pane->id) != i) result = UID_INVALID;
        else if (!item ||
            !xrtValueObjectSetNew(item, (xstrview){"id", 2}, xrtValueInt(pane->id)) ||
            !xrtValueObjectSetNew(item, (xstrview){"mode", 4}, xrtValueInt(pane->mode)) ||
            !xrtValueObjectSetNew(item, (xstrview){"title", 5}, xrtValueString((xstrview){pane->title, strlen(pane->title)})) ||
            !xrtValueObjectSetNew(item, (xstrview){"weight", 6}, xrtValueFloat(pane->weight)) ||
            !xrtValueObjectSetNew(item, (xstrview){"fixed", 5}, xrtValueFloat(pane->fixed)) ||
            !xrtValueObjectSetNew(item, (xstrview){"minimum", 7}, xrtValueFloat(pane->minimum)) ||
            !xrtValueObjectSetNew(item, (xstrview){"maximum", 7}, xrtValueFloat(pane->maximum)) ||
            !xrtValueArrayAppend(array, item)) result = UID_ERROR;
        xrtValueRelease(item);
    }
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}
void uidListRowsClear(uid_list_rows *rows) {
    for (int i = 0; i < rows->count; ++i)
        free(rows->items[i].text);
    rows->count = 0;
}
int uidListRowsRead(const char *json, uid_list_rows *out) {
    *out = (uid_list_rows){0};
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= UID_MAX_LIST_ROWS ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        xvalue *item = xrtValueArrayAt(array, i);
        int64 id;
        bool enabled, selected;
        xvalue *selection = get(item, "selected");
        char text[UID_MAX_TEXT + 1];
        if (!xrtValueGetInt(get(item, "id"), &id) || id < 1 || id > INT32_MAX ||
            !xrtValueGetBool(get(item, "enabled"), &enabled) ||
            (selection && !xrtValueGetBool(selection, &selected)) ||
            !string_copy(get(item, "text"), text, sizeof(text))) {
            result = UID_INVALID;
            break;
        }
        for (int j = 0; j < out->count; ++j)
            if (out->items[j].id == id) result = UID_CONFLICT;
        if (result != UID_OK) break;
        char *copy = uid_dup(text);
        if (!copy) { result = UID_ERROR; break; }
        int state = selection ? (selected ? UID_LIST_SELECTED : UID_LIST_UNSELECTED) : UID_LIST_INHERIT;
        out->items[out->count++] = (uid_list_row){(int)id, enabled, copy, state};
    }
    xrtValueRelease(array);
    if (result != UID_OK) uidListRowsClear(out);
    return result;
}
int uidListRowsWrite(const uid_list_rows *rows, char **out) {
    *out = NULL;
    if (rows->count < 0 || rows->count > UID_MAX_LIST_ROWS) return UID_LIMIT;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
    int result = UID_OK;
    for (int i = 0; result == UID_OK && i < rows->count; ++i) {
        const uid_list_row *row = &rows->items[i];
        xvalue *item = xrtValueObject();
        if (!item || !row->text ||
            !xrtValueObjectSetNew(item, (xstrview){"id", 2}, xrtValueInt(row->id)) ||
            !xrtValueObjectSetNew(item, (xstrview){"text", 4}, xrtValueString((xstrview){row->text, strlen(row->text)})) ||
            !xrtValueObjectSetNew(item, (xstrview){"enabled", 7}, xrtValueBool(row->enabled != 0)) ||
            (row->selection != UID_LIST_INHERIT &&
             !xrtValueObjectSetNew(item, (xstrview){"selected", 8}, xrtValueBool(row->selection == UID_LIST_SELECTED))) ||
            !xrtValueArrayAppend(array, item))
            result = UID_ERROR;
        xrtValueRelease(item);
    }
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidListInitialSelection(const uid_list_rows *rows, int fallback, int multiple, int indices[UID_MAX_LIST_ROWS]) {
    int count = 0, explicit_selection = 0;
    for (int i = 0; i < rows->count; ++i) {
        const uid_list_row *row = &rows->items[i];
        explicit_selection |= row->selection != UID_LIST_INHERIT;
        if (row->selection != UID_LIST_SELECTED || !row->enabled) continue;
        if (!multiple) count = 0;
        indices[count++] = i;
    }
    if (!explicit_selection && fallback >= 0 && fallback < rows->count && rows->items[fallback].enabled)
        indices[count++] = fallback;
    return count;
}

int uidListMoveRow(uid_list_rows *rows, int from, int to, int initial) {
    if (from < 0 || to < 0 || from >= rows->count || to >= rows->count || from == to) return initial;
    uid_list_row moved = rows->items[from];
    if (from < to)
        memmove(&rows->items[from], &rows->items[from+1], (size_t)(to-from)*sizeof(moved));
    else
        memmove(&rows->items[to+1], &rows->items[to], (size_t)(from-to)*sizeof(moved));
    rows->items[to] = moved;
    if (initial == from) return to;
    if (initial > from && initial <= to) return initial-1;
    if (initial < from && initial >= to) return initial+1;
    return initial;
}
void uidTableColumnClear(uid_table_column *column) {
    free(column->title);
    free(column->key);
    *column = (uid_table_column){0};
}
void uidTableColumnsClear(uid_table_columns *columns) {
    for (int i = 0; i < columns->count; ++i) uidTableColumnClear(&columns->items[i]);
    columns->count = 0;
}
int uidTableEditorNumbersValid(const uid_table_editor_numbers *n) {
    return (!(n->present & UID_EDIT_MIN) || (n->minimum >= -1000000000.0 && n->minimum <= 1000000000.0)) &&
        (!(n->present & UID_EDIT_MAX) || (n->maximum >= -1000000000.0 && n->maximum <= 1000000000.0)) &&
        ((n->present & (UID_EDIT_MIN|UID_EDIT_MAX)) != (UID_EDIT_MIN|UID_EDIT_MAX) || n->minimum <= n->maximum) &&
        (!(n->present & UID_EDIT_STEP) || (n->step >= 0 && n->step <= 1000000000.0)) &&
        (!(n->present & UID_EDIT_PRECISION) || (n->precision >= -1 && n->precision <= 9));
}
static int read_editor_numbers(const xvalue *item, uid_table_editor_numbers *n) {
    if (xrtValueType(item) != XVALUE_OBJECT) return 0;
    const xvalue *value;
#define READ_NUMBER(KEY, MEMBER, BIT) \
    value=get(item,KEY); if(value) { if(!number(value,&n->MEMBER)) return 0; n->present|=BIT; }
    READ_NUMBER("minimum",minimum,UID_EDIT_MIN)
    READ_NUMBER("maximum",maximum,UID_EDIT_MAX)
    READ_NUMBER("step",step,UID_EDIT_STEP)
#undef READ_NUMBER
    value = get(item,"precision");
    if (value) {
        int64 precision;
        if (!xrtValueGetInt(value,&precision) || precision < -1 || precision > 9) return 0;
        n->precision=(int)precision;
        n->present|=UID_EDIT_PRECISION;
    }
    value = get(item,"nullable");
    if (value) {
        bool allowed;
        if (!xrtValueGetBool(value,&allowed)) return 0;
        n->nullable=allowed;
        n->present|=UID_EDIT_NULLABLE;
    }
    return uidTableEditorNumbersValid(n);
}
static int write_editor_numbers(xvalue *item, const uid_table_editor_numbers *n) {
#define WRITE_NUMBER(KEY, FLAG, VALUE) (!(n->present & FLAG) || xrtValueObjectSetNew(item,(xstrview){KEY,sizeof(KEY)-1},VALUE))
    return WRITE_NUMBER("minimum",UID_EDIT_MIN,xrtValueFloat(n->minimum)) &&
        WRITE_NUMBER("maximum",UID_EDIT_MAX,xrtValueFloat(n->maximum)) &&
        WRITE_NUMBER("step",UID_EDIT_STEP,xrtValueFloat(n->step)) &&
        WRITE_NUMBER("precision",UID_EDIT_PRECISION,xrtValueInt(n->precision)) &&
        WRITE_NUMBER("nullable",UID_EDIT_NULLABLE,xrtValueBool(n->nullable != 0));
#undef WRITE_NUMBER
}
static int write_column_editor(xvalue *item, const uid_table_editor_numbers *numbers) {
    if (!numbers->present) return 1;
    xvalue *editor = xrtValueObject();
    if (!editor || !write_editor_numbers(editor,numbers)) {
        xrtValueRelease(editor);
        return 0;
    }
    return xrtValueObjectSetNew(item,(xstrview){"editor",6},editor);
}
static int column_valid(const uid_table_column *column) {
    return column->id > 0 && column->title && strlen(column->title) <= UID_MAX_TEXT &&
        (!column->key || strlen(column->key) <= UID_MAX_TEXT) &&
        column->type >= 0 && column->type < UID_COLUMN_TYPES &&
        column->width >= 0 && column->width <= 65536 && column->align >= 0 && column->align <= 2 &&
        uidTableEditorNumbersValid(&column->editor) && !(column->editor.present & UID_EDIT_STEP) &&
        (!column->has_limits || (column->minimum >= 0 && column->minimum <= 65536 &&
            column->maximum >= 0 && column->maximum <= 65536 &&
            (column->maximum == 0 || column->maximum >= column->minimum)));
}
static int column_options(const xvalue *item, uid_table_column *column) {
    const xvalue *key = get(item,"key"), *hidden = get(item,"hidden"), *align = get(item,"align");
    const xvalue *minimum = get(item,"minimum"), *maximum = get(item,"maximum");
    bool hide = false;
    int64 align_value = 0;
    const xvalue *editor = get(item,"editor");
    if (editor && !read_editor_numbers(editor,&column->editor)) return UID_INVALID;
    if ((hidden && !xrtValueGetBool(hidden,&hide)) ||
        (align && (!xrtValueGetInt(align,&align_value) || align_value < 0 || align_value > 2))) return UID_INVALID;
    column->hidden = hide;
    column->align = (int)align_value;
    column->has_limits = minimum || maximum;
    column->minimum = 24;
    column->maximum = 2048;
    if ((minimum && !number(minimum,&column->minimum)) || (maximum && !number(maximum,&column->maximum))) return UID_INVALID;
    const char *names[] = {"background","textColor","gridColor"};
    uint32_t *colors[] = {&column->background,&column->text_color,&column->grid_color};
    for (int i = 0; i < 3; ++i) {
        const xvalue *value = get(item,names[i]);
        if (!value) continue;
        int64 color;
        if (!xrtValueGetInt(value,&color) || color < 0 || color > UINT32_MAX) return UID_INVALID;
        *colors[i] = (uint32_t)color;
        column->has_style = 1;
    }
    if (key) {
        char text[UID_MAX_TEXT+1];
        if (!string_copy(key,text,sizeof(text))) return UID_INVALID;
        if (*text && !(column->key = uid_dup(text))) return UID_ERROR;
    }
    return column_valid(column) ? UID_OK : UID_INVALID;
}
static xvalue *compact_number(double value) {
    return value>=INT32_MIN && value<=INT32_MAX && floor(value)==value ?
        xrtValueInt((int64)value) : xrtValueFloat(value);
}
int uidTableColumnsRead(const char *json, uid_table_columns *out) {
    *out = (uid_table_columns){0};
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= UID_MAX_TABLE_COLUMNS ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        xvalue *item = xrtValueArrayAt(array, i);
        int64 id, type;
        double width;
        bool resizable;
        char title[UID_MAX_TEXT + 1];
        if (!xrtValueGetInt(get(item, "id"), &id) || id < 1 || id > INT32_MAX ||
            !number(get(item,"width"),&width) ||
            !xrtValueGetInt(get(item, "type"), &type) || type < 0 || type >= UID_COLUMN_TYPES ||
            !xrtValueGetBool(get(item, "resizable"), &resizable) ||
            !string_copy(get(item, "title"), title, sizeof(title))) {
            result = UID_INVALID;
            break;
        }
        for (int j = 0; j < out->count; ++j)
            if (out->items[j].id == id) result = UID_CONFLICT;
        if (result != UID_OK) break;
        char *copy = uid_dup(title);
        if (!copy) { result = UID_ERROR; break; }
        uid_table_column *column = &out->items[out->count++];
        *column = (uid_table_column){.id=(int)id,.width=width,.type=(int)type,.resizable=resizable,.title=copy};
        result = column_options(item,column);
    }
    xrtValueRelease(array);
    if (result != UID_OK) uidTableColumnsClear(out);
    return result;
}
int uidTableColumnsWrite(const uid_table_columns *columns, char **out) {
    *out = NULL;
    if (columns->count < 0 || columns->count > UID_MAX_TABLE_COLUMNS) return UID_LIMIT;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
    int result = UID_OK;
    for (int i = 0; result == UID_OK && i < columns->count; ++i) {
        const uid_table_column *column = &columns->items[i];
        if (!column_valid(column)) { result = UID_INVALID; break; }
        for (int j = 0; j < i; ++j)
            if (columns->items[j].id == column->id) { result = UID_CONFLICT; break; }
        if (result != UID_OK) break;
        xvalue *item = xrtValueObject();
        if (!item ||
            !xrtValueObjectSetNew(item, (xstrview){"id", 2}, xrtValueInt(column->id)) ||
            !xrtValueObjectSetNew(item, (xstrview){"title", 5}, xrtValueString((xstrview){column->title, strlen(column->title)})) ||
            !xrtValueObjectSetNew(item, (xstrview){"width", 5}, compact_number(column->width)) ||
            !xrtValueObjectSetNew(item, (xstrview){"type", 4}, xrtValueInt(column->type)) ||
            !xrtValueObjectSetNew(item, (xstrview){"resizable", 9}, xrtValueBool(column->resizable != 0)) ||
            (column->key && *column->key && !xrtValueObjectSetNew(item,(xstrview){"key",3},xrtValueString((xstrview){column->key,strlen(column->key)}))) ||
            (column->hidden && !xrtValueObjectSetNew(item,(xstrview){"hidden",6},xrtValueBool(true))) ||
            (column->align && !xrtValueObjectSetNew(item,(xstrview){"align",5},xrtValueInt(column->align))) ||
            (column->has_limits && (!xrtValueObjectSetNew(item,(xstrview){"minimum",7},compact_number(column->minimum)) ||
                                    !xrtValueObjectSetNew(item,(xstrview){"maximum",7},compact_number(column->maximum)))) ||
            (column->has_style && (!xrtValueObjectSetNew(item,(xstrview){"background",10},xrtValueInt(column->background)) ||
                                   !xrtValueObjectSetNew(item,(xstrview){"textColor",9},xrtValueInt(column->text_color)) ||
                                   !xrtValueObjectSetNew(item,(xstrview){"gridColor",9},xrtValueInt(column->grid_color)))) ||
            !write_column_editor(item,&column->editor) || !xrtValueArrayAppend(array, item))
            result = UID_ERROR;
        xrtValueRelease(item);
    }
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}
static int dock_region_valid(uid_dock_region region) {
    return (region.mode==UID_DOCK_REGION_PORTION || region.mode==UID_DOCK_REGION_PIXEL) &&
        isfinite(region.size) && region.size>=0 &&
        region.size<=(region.mode==UID_DOCK_REGION_PORTION ? 1 : 8192);
}

int uidDockRegionsRead(const char *json, uid_dock_region regions[UID_DOCK_REGIONS]) {
    for (int i=0; i<UID_DOCK_REGIONS; ++i) regions[i]=(uid_dock_region){UID_DOCK_REGION_DEFAULT,0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_DOCK_REGIONS ? UID_OK : UID_LIMIT;
    for (size_t i=0; result==UID_OK && i<count; ++i) {
        xvalue *item=xrtValueArrayAt(array,i);
        uint64_t region,mode;
        double size;
        if (!integer(get(item,"region"),&region) || region>=UID_DOCK_REGIONS ||
            !integer(get(item,"mode"),&mode) || mode>1 ||
            !number(get(item,"size"),&size) || !dock_region_valid((uid_dock_region){(int)mode,size})) {
            result=UID_INVALID;
        } else if (regions[region].mode!=UID_DOCK_REGION_DEFAULT) {
            result=UID_CONFLICT;
        } else {
            regions[region]=(uid_dock_region){(int)mode,size};
        }
    }
    xrtValueRelease(array);
    return result;
}

int uidDockRegionsWrite(const uid_dock_region regions[UID_DOCK_REGIONS], char **out) {
    uid_builder json={0};
    const char *separator="";
    *out=NULL;
    uid_append(&json,"[");
    for (int i=0; i<UID_DOCK_REGIONS; ++i) {
        if (regions[i].mode==UID_DOCK_REGION_DEFAULT) continue;
        if (!dock_region_valid(regions[i])) { json.error=UID_INVALID; break; }
        uid_append(&json,"%s{\"region\":%d,\"mode\":%d,\"size\":%.17g}",separator,i,regions[i].mode,regions[i].size);
        separator=",";
    }
    uid_append(&json,"]");
    if (json.error) { free(json.text); return json.error; }
    *out=json.text;
    return UID_OK;
}

int uidDockTextRead(const char *json, uid_dock_text *text) {
    memset(text,0,sizeof(*text));
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_DOCK_TEXT_COUNT ? UID_OK : UID_LIMIT;
    unsigned seen=0;
    for (size_t i=0; result==UID_OK && i<count; ++i) {
        xvalue *item=xrtValueArrayAt(array,i);
        uint64_t id;
        if (!integer(get(item,"id"),&id) || id<1 || id>UID_DOCK_TEXT_COUNT ||
            !string_copy(get(item,"text"),text->items[id-1],sizeof(text->items[0]))) {
            result=UID_INVALID;
        } else if (seen&(1u<<(unsigned)id)) {
            result=UID_CONFLICT;
        } else {
            seen|=1u<<(unsigned)id;
        }
    }
    xrtValueRelease(array);
    return result;
}

int uidDockTextWrite(const uid_dock_text *text, char **out) {
    uid_builder json={0};
    const char *separator="";
    *out=NULL;
    uid_append(&json,"[");
    for (int i=0; i<UID_DOCK_TEXT_COUNT; ++i) {
        if (!*text->items[i]) continue;
        uid_append(&json,"%s{\"id\":%d,\"text\":",separator,i+1);
        uid_quote(&json,text->items[i]);
        uid_append(&json,"}");
        separator=",";
    }
    uid_append(&json,"]");
    if (json.error) { free(json.text); return json.error; }
    *out=json.text;
    return UID_OK;
}

void uidDockWindowClear(uid_dock_window *window) {
    free(window->title);
    free(window->pane);
    free(window->content);
    *window=(uid_dock_window){0};
}
void uidDockWindowsClear(uid_dock_windows *windows) {
    for (int i = 0; i < windows->count; ++i) uidDockWindowClear(&windows->items[i]);
    windows->count = 0;
}
uid_table_style uidTableStyleDefault(int row, int column) {
    return (uid_table_style){.row=row,.column=column,.type=-1,.row_span=1,.column_span=1};
}
uid_table_style *uidTableStyleFind(const uid_table_styles *styles, int row, int column) {
    for (int i = 0; i < styles->count; ++i)
        if (styles->items[i].row == row && styles->items[i].column == column) return &styles->items[i];
    return NULL;
}
void uidTableStylesRemove(uid_table_styles *styles, int index) {
    free(styles->items[index].tooltip);
    --styles->count;
    memmove(&styles->items[index],&styles->items[index+1],(size_t)(styles->count-index)*sizeof(*styles->items));
}
void uidTableStylesClear(uid_table_styles *styles) {
    for (int i = 0; i < styles->count; ++i) free(styles->items[i].tooltip);
    free(styles->items);
    *styles = (uid_table_styles){0};
}
int uidTableStylesAppend(uid_table_styles *styles, uid_table_style style) {
    if (styles->count >= UID_MAX_TABLE_ROWS * UID_MAX_TABLE_COLUMNS) return UID_LIMIT;
    if (uidTableStyleFind(styles,style.row,style.column)) return UID_CONFLICT;
    uid_table_style *items = realloc(styles->items,(size_t)(styles->count+1)*sizeof(*items));
    if (!items) return UID_ERROR;
    styles->items = items;
    styles->items[styles->count++] = style;
    return UID_OK;
}

static int optional_style_int(const xvalue *item, const char *key, int min, int max, int *out) {
    const xvalue *value = get(item,key);
    int64 parsed;
    if (!value) return 1;
    if (!xrtValueGetInt(value,&parsed) || parsed < min || parsed > max) return 0;
    *out = (int)parsed;
    return 1;
}
static int style_flag(const xvalue *item, const char *key, int *out) {
    const xvalue *value = get(item,key);
    bool parsed;
    if (!value) return 1;
    if (!xrtValueGetBool(value,&parsed)) return 0;
    *out = parsed;
    return 1;
}

int uidTreeFind(const uid_tree_items *tree, int id) {
    for (int i = 0; id >= 0 && i < tree->count; ++i)
        if (tree->items[i].id == id) return i;
    return -1;
}

int uidTreeDepth(const uid_tree_items *tree, int index) {
    int depth = 0;
    while ((index = uidTreeFind(tree,tree->items[index].parent)) >= 0) ++depth;
    return depth;
}

int uidTreeHasChildren(const uid_tree_items *tree, int id) {
    for (int i = 0; i < tree->count; ++i)
        if (tree->items[i].parent == id) return 1;
    return 0;
}

int uidTreeInitialVisible(const uid_tree_items *tree, int id) {
    int index=uidTreeFind(tree,id);
    if (index<0 || !tree->items[index].enabled) return 0;
    while (tree->items[index].parent>=0) {
        index=uidTreeFind(tree,tree->items[index].parent);
        if (index<0 || !tree->items[index].expanded) return 0;
    }
    return 1;
}

int uidTreeIsDescendant(const uid_tree_items *tree, int index, int ancestor) {
    for (int parent = tree->items[index].parent; parent >= 0; parent = tree->items[index].parent) {
        if (parent == ancestor) return 1;
        index = uidTreeFind(tree,parent);
        if (index < 0) break;
    }
    return 0;
}

void uidComboItemsClear(uid_combo_items *items)
{
    for (int i=0;i<items->count;++i) free((char*)items->items[i].sText);
    *items=(uid_combo_items){0};
}

int uidComboItemsRead(const char *json,uid_combo_items *items)
{
    *items=(uid_combo_items){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=XUI_COMBOBOX_ITEM_CAPACITY ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *record=xrtValueArrayAt(array,i);
        xui_combobox_item_t item={.iValue=(int)i,.bEnabled=1};
        if (xrtValueType(record)!=XVALUE_OBJECT ||
            !optional_style_int(record,"value",INT32_MIN,INT32_MAX,&item.iValue) ||
            !optional_style_int(record,"icon",INT32_MIN,INT32_MAX,&item.iIcon) ||
            !style_flag(record,"enabled",&item.bEnabled) || !style_flag(record,"separator",&item.bSeparator)) {
            result=UID_INVALID;
            break;
        }
        char label[UID_MAX_TEXT+1];
        if (!string_copy(get(record,"text"),label,sizeof(label))) { result=UID_INVALID; break; }
        item.sText=uid_dup(label);
        if (!item.sText) { result=UID_ERROR; break; }
        items->items[items->count++]=item;
    }
    xrtValueRelease(array);
    if (result) uidComboItemsClear(items);
    return result;
}

int uidComboItemsWrite(const uid_combo_items *items,char **out)
{
    *out=NULL;
    if (items->count<0 || items->count>XUI_COMBOBOX_ITEM_CAPACITY) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
#define PUT(KEY,VALUE) xrtValueObjectSetNew(record,(xstrview){KEY,sizeof(KEY)-1},VALUE)
    for (int i=0;!result && i<items->count;++i) {
        const xui_combobox_item_t *item=&items->items[i];
        xvalue *record=xrtValueObject();
        if (!item->sText || strlen(item->sText)>UID_MAX_TEXT) result=UID_INVALID;
        else if (!record || !collection_set_text(record,"text",item->sText) ||
            !PUT("value",xrtValueInt(item->iValue)) || !PUT("icon",xrtValueInt(item->iIcon)) ||
            !PUT("enabled",xrtValueBool(item->bEnabled!=0)) || !PUT("separator",xrtValueBool(item->bSeparator!=0)) ||
            !xrtValueArrayAppend(array,record)) result=UID_ERROR;
        xrtValueRelease(record);
    }
#undef PUT
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidComboItemsGet(const uid_document *document,uid_id id,uid_combo_items *items)
{
    uid_value value;
    *items=(uid_combo_items){0};
    int result=uidGetProperty(document,id,"data.items",&value);
    return result ? result : uidComboItemsRead(value.text,items);
}

int uidMessagesRead(const char *json,uid_messages *rows)
{
    *rows=(uid_messages){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_MESSAGE_LIMIT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *record=xrtValueArrayAt(array,i);
        char id[UID_MAX_TEXT+1],sender[UID_MAX_TEXT+1],time[UID_MAX_TEXT+1],text[UID_MAX_TEXT+1];
        xui_message_node_t row={.iType=XUI_MESSAGE_NODE_OTHER};
        if (!string_copy(get(record,"id"),id,sizeof(id)) ||
            !string_copy(get(record,"sender"),sender,sizeof(sender)) ||
            !string_copy(get(record,"time"),time,sizeof(time)) ||
            !string_copy(get(record,"text"),text,sizeof(text)) ||
            !optional_style_int(record,"type",XUI_MESSAGE_NODE_SELF,XUI_MESSAGE_NODE_AUXILIARY,&row.iType) ||
            !optional_style_int(record,"flags",INT32_MIN,INT32_MAX,&row.iFlags)) {
            result=UID_INVALID;
            break;
        }
        result=uidMessageRowSet(&row,id,sender,time,text);
        if (!result) rows->rows[rows->count++]=row;
    }
    xrtValueRelease(array);
    if (result) uidMessagesClear(rows);
    return result;
}

int uidMessagesWrite(const uid_messages *rows,char **out)
{
    *out=NULL;
    if (rows->count<0 || rows->count>UID_MESSAGE_LIMIT) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<rows->count;++i) {
        const xui_message_node_t *row=&rows->rows[i];
        xvalue *record=xrtValueObject();
        if (!record || !collection_set_text(record,"id",row->sId) ||
            !collection_set_text(record,"sender",row->sSender) || !collection_set_text(record,"time",row->sTime) ||
            !collection_set_text(record,"text",row->sText) ||
            !xrtValueObjectSetNew(record,(xstrview){"type",4},xrtValueInt(row->iType)) ||
            !xrtValueObjectSetNew(record,(xstrview){"flags",5},xrtValueInt(row->iFlags)) ||
            !xrtValueArrayAppend(array,record)) result=UID_ERROR;
        xrtValueRelease(record);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int timeline_color(const xvalue *record,uid_timeline_row *row)
{
    const xvalue *value=get(record,"color");
    if (!value) return 1;
    int64 parsed;
    if (!xrtValueGetInt(value,&parsed) || parsed<0 || parsed>UINT32_MAX) return 0;
    row->has_color=1;
    row->color=(uint32_t)parsed;
    return 1;
}

static int timeline_row(const xvalue *record,int part,uid_timeline_row *row)
{
    *row=uidTimelineDefaultRow(part);
    if (xrtValueType(record)!=XVALUE_OBJECT) return 0;
#define I(KEY,MIN,MAX,FIELD) optional_style_int(record,KEY,MIN,MAX,&row->FIELD)
    if (part==UID_TIMELINE_LAYERS) {
        const xvalue *height=get(record,"height");
        double h=0;
        if (height && (!number(height,&h) || h<0 || h>XUI_LAYOUT_UNBOUNDED)) return 0;
        row->height=(float)h;
        return I("id",1,INT32_MAX,id) && row->id>0 &&
            string_copy(get(record,"name"),row->text,XUI_TIMELINE_NAME_CAPACITY) && *row->text &&
            style_flag(record,"visible",&row->visible) && style_flag(record,"locked",&row->locked) &&
            timeline_color(record,row);
    }
    if (part==UID_TIMELINE_MENUS) {
        if (!I("command",1,INT32_MAX,id) || !string_copy(get(record,"text"),row->text,sizeof(row->text))) return 0;
        for (int i=0;i<UID_TIMELINE_MENU_COUNT;++i) if (uidTimelineMenu[i].command==row->id) return 1;
        return 0;
    }
    if (!I("layer",1,INT32_MAX,layer) || !row->layer) return 0;
    row->start=-1;
    if (!I(part==UID_TIMELINE_FRAMES ? "frame" : "start",0,INT32_MAX,start) || row->start<0) return 0;
    if (part==UID_TIMELINE_FRAMES) return I("type",XUI_TIMELINE_FRAME_EMPTY,XUI_TIMELINE_FRAME_BLANK_KEY,type);
    row->end=row->start;
    if (!I("end",0,INT32_MAX,end)) return 0;
    if (part==UID_TIMELINE_SELECTION) {
        row->end_layer=row->layer;
        return I("endLayer",1,INT32_MAX,end_layer) && style_flag(record,"selected",&row->selected);
    }
    const xvalue *label=get(record,"label"), *custom=get(record,"customType");
    return I("type",XUI_TIMELINE_SPAN_CUSTOM,XUI_TIMELINE_SPAN_HOLD,type) && timeline_color(record,row) &&
        (!label || string_copy(label,row->text,XUI_TIMELINE_LABEL_CAPACITY)) &&
        (!custom || string_copy(custom,row->custom,sizeof(row->custom)));
#undef I
}

int uidTimelineRead(const char *json,int part,uid_timeline_rows *rows)
{
    *rows=(uid_timeline_rows){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=(size_t)uidTimelinePartLimit(part) ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        uid_timeline_row row;
        if (!timeline_row(xrtValueArrayAt(array,i),part,&row)) { result=UID_INVALID; break; }
        if (part==UID_TIMELINE_LAYERS || part==UID_TIMELINE_MENUS) {
            for (int j=0;j<rows->count;++j)
                if (rows->items[j].id==row.id) { result=UID_CONFLICT; break; }
        }
        if (!result) result=uidTimelineRowAppend(rows,part,row);
    }
    xrtValueRelease(array);
    if (result) uidTimelineRowsClear(rows);
    return result;
}

static int timeline_write_row(xvalue *record,int part,const uid_timeline_row *row)
{
#define PUT(KEY,VALUE) xrtValueObjectSetNew(record,(xstrview){KEY,sizeof(KEY)-1},VALUE)
#define INT(KEY,FIELD) PUT(KEY,xrtValueInt(row->FIELD))
#define FLAG(KEY,FIELD) PUT(KEY,xrtValueBool(row->FIELD!=0))
#define TEXT(KEY,FIELD) collection_set_text(record,KEY,row->FIELD)
    if (part==UID_TIMELINE_LAYERS)
        return INT("id",id) && TEXT("name",text) && FLAG("visible",visible) && FLAG("locked",locked) &&
            PUT("height",xrtValueFloat(row->height)) && (!row->has_color || INT("color",color));
    if (part==UID_TIMELINE_MENUS) return INT("command",id) && TEXT("text",text);
    if (!INT("layer",layer)) return 0;
    if (part==UID_TIMELINE_FRAMES) return INT("frame",start) && INT("type",type);
    if (!INT("start",start) || !INT("end",end)) return 0;
    if (part==UID_TIMELINE_SELECTION) return INT("endLayer",end_layer) && FLAG("selected",selected);
    return INT("type",type) && TEXT("label",text) && TEXT("customType",custom) && (!row->has_color || INT("color",color));
#undef TEXT
#undef FLAG
#undef INT
#undef PUT
}

int uidTimelineWrite(const uid_timeline_rows *rows,int part,char **out)
{
    *out=NULL;
    if (rows->count<0 || rows->count>uidTimelinePartLimit(part)) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<rows->count;++i) {
        xvalue *record=xrtValueObject();
        if (!record || !timeline_write_row(record,part,&rows->items[i]) || !xrtValueArrayAppend(array,record))
            result=UID_ERROR;
        xrtValueRelease(record);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int code_field_read(const xvalue *value,const uid_code_field *field,uid_code_cell *cell)
{
    if (!value) return UID_OK;
    if (field->kind==UID_CODE_STRING) return collection_text(value,&cell->text);
    if (field->kind==UID_CODE_BOOL) {
        bool flag;
        if (!xrtValueGetBool(value,&flag)) return UID_INVALID;
        cell->number=flag;
        return UID_OK;
    }
    if (!number(value,&cell->number) || cell->number<field->min || cell->number>field->max ||
        (field->kind!=UID_CODE_FLOAT && floor(cell->number)!=cell->number)) return UID_INVALID;
    return UID_OK;
}

int uidCodeRowsRead(const char *json,int part,uid_code_rows *rows)
{
    *rows=(uid_code_rows){0};
    if (part<UID_CODE_MARKERS || part>=UID_CODE_PART_COUNT) return UID_INVALID;
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_CODE_ROW_LIMIT ? UID_OK : UID_LIMIT;
    const uid_code_part_desc *desc=&uidCodeParts[part];
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *item=xrtValueArrayAt(array,i);
        if (xrtValueType(item)!=XVALUE_OBJECT) { result=UID_INVALID; break; }
        result=uidCodeRowsAppend(rows,part);
        for (int j=0;!result && j<desc->count;++j)
            result=code_field_read(get(item,desc->fields[j].key),&desc->fields[j],&rows->items[i].cells[j]);
    }
    xrtValueRelease(array);
    if (result) uidCodeRowsClear(rows,part);
    return result;
}

static int code_field_write(xvalue *item,const uid_code_field *field,const uid_code_cell *cell)
{
    if (field->kind==UID_CODE_STRING) return collection_set_text(item,field->key,cell->text ? cell->text : "");
    if (field->kind==UID_CODE_BOOL) return collection_set(item,field->key,xrtValueBool(cell->number!=0));
    return collection_set(item,field->key,field->kind==UID_CODE_FLOAT ?
        xrtValueFloat(cell->number) : xrtValueInt((int64)cell->number));
}

int uidCodeRowsWrite(const uid_code_rows *rows,int part,char **out)
{
    *out=NULL;
    if (part<UID_CODE_MARKERS || part>=UID_CODE_PART_COUNT) return UID_INVALID;
    if (rows->count<0 || rows->count>UID_CODE_ROW_LIMIT) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    const uid_code_part_desc *desc=&uidCodeParts[part];
    int result=UID_OK;
    for (int i=0;!result && i<rows->count;++i) {
        xvalue *item=xrtValueObject();
        if (!item) { result=UID_ERROR; break; }
        for (int j=0;!result && j<desc->count;++j)
            if (!code_field_write(item,&desc->fields[j],&rows->items[i].cells[j])) result=UID_ERROR;
        if (!result && !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int bounded_game_number(const xvalue *item,const char *key,double *out,double min,double max,int integral)
{
    const xvalue *value=get(item,key);
    if (!value) return UID_OK;
    if (!number(value,out) || *out<min || *out>max || (integral && floor(*out)!=*out)) return UID_INVALID;
    return UID_OK;
}

int uidJoystickRead(const char *json,uid_joystick_input *input)
{
    *input=(uid_joystick_input){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *item=xrtValueArrayAt(array,i);
        double channel=-1,value=1;
        bool pressed=true;
        const xvalue *checked=get(item,"pressed");
        if (xrtValueType(item)!=XVALUE_OBJECT ||
            bounded_game_number(item,"channel",&channel,0,XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT-1,1) || channel<0 ||
            bounded_game_number(item,"value",&value,0,1,0) || (checked && !xrtValueGetBool(checked,&pressed))) {
            result=UID_INVALID;
            break;
        }
        unsigned bit=1u<<(int)channel;
        if (input->present&bit) { result=UID_CONFLICT; break; }
        input->present|=bit;
        if (pressed) input->pressed|=bit;
        input->values[(int)channel]=(float)value;
    }
    xrtValueRelease(array);
    return result;
}

int uidJoystickWrite(const uid_joystick_input *input,char **out)
{
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT;++i) {
        unsigned bit=1u<<i;
        if (!(input->present&bit)) continue;
        xvalue *item=xrtValueObject();
        if (!item || !collection_set(item,"channel",xrtValueInt(i)) ||
            !collection_set(item,"pressed",xrtValueBool((input->pressed&bit)!=0)) ||
            !collection_set(item,"value",xrtValueFloat(input->values[i])) || !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int read_inventory_row(const xvalue *item,int ordinal,uid_inventory_row *out)
{
    double index=ordinal;
    if (xrtValueType(item)!=XVALUE_OBJECT ||
        bounded_game_number(item,"index",&index,0,UID_INVENTORY_MAX_SLOTS-1,1)) return UID_INVALID;
    *out=uidInventoryDefaultRow((int)index);
    xui_inventory_slot_t *slot=&out->slot;
#define READ(KEY,FIELD,CAST,MIN,MAX,WHOLE) do { \
        double value=(FIELD); \
        if (bounded_game_number(item,KEY,&value,MIN,MAX,WHOLE)) return UID_INVALID; \
        (FIELD)=(CAST)value; \
    } while (0)
#define INT(FIELD,KEY,LABEL) READ(KEY,slot->FIELD,int,0,INT32_MAX,1);
    UID_INVENTORY_SLOT_INTS(INT)
#undef INT
#define COLOUR(FIELD,KEY,LABEL) READ(KEY,slot->FIELD,uint32_t,0,UINT32_MAX,1);
    UID_INVENTORY_SLOT_COLORS(COLOUR)
#undef COLOUR
#define RATE(FIELD,KEY,LABEL,MIN,MAX) READ(KEY,slot->FIELD,float,MIN,MAX,0);
    UID_INVENTORY_SLOT_RATES(RATE)
#undef RATE
#define CROP(FIELD,KEY,LABEL) READ(KEY,slot->tIconSrc.FIELD,int,0,32768,0);
    UID_INVENTORY_SLOT_CROP(CROP)
#undef CROP
    READ("flags",slot->iFlags,uint32_t,0,UINT32_MAX,1);
    READ("animationFlags",slot->iAnimationFlags,uint32_t,0,UINT32_MAX,1);
#undef READ
    const xvalue *text=get(item,"text"),*hotkey=get(item,"hotkey");
    if ((text && !string_copy(text,slot->sText,sizeof(slot->sText))) ||
        (hotkey && !string_copy(hotkey,slot->sHotkey,sizeof(slot->sHotkey)))) return UID_INVALID;
    return collection_text(get(item,"icon"),&out->icon);
}

int uidInventoryRead(const char *json,uid_inventory_rows *rows)
{
    *rows=(uid_inventory_rows){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_INVENTORY_MAX_RECORDS ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        uid_inventory_row row={0};
        result=read_inventory_row(xrtValueArrayAt(array,i),(int)i,&row);
        if (!result) result=uidInventoryAppend(rows,row);
        if (result) free(row.icon);
    }
    xrtValueRelease(array);
    if (result) uidInventoryClear(rows);
    return result;
}

static int write_inventory_row(xvalue *item,const uid_inventory_row *row)
{
    const xui_inventory_slot_t *slot=&row->slot;
#define INT(FIELD,KEY,LABEL) collection_set(item,KEY,xrtValueInt(slot->FIELD)) &&
#define RATE(FIELD,KEY,LABEL,MIN,MAX) collection_set(item,KEY,xrtValueFloat(slot->FIELD)) &&
#define CROP(FIELD,KEY,LABEL) collection_set(item,KEY,xrtValueInt(slot->tIconSrc.FIELD)) &&
    return collection_set(item,"index",xrtValueInt(row->index)) &&
        UID_INVENTORY_SLOT_INTS(INT) UID_INVENTORY_SLOT_COLORS(INT)
        UID_INVENTORY_SLOT_RATES(RATE) UID_INVENTORY_SLOT_CROP(CROP)
        collection_set(item,"flags",xrtValueInt(slot->iFlags)) &&
        collection_set(item,"animationFlags",xrtValueInt(slot->iAnimationFlags)) &&
        collection_set_text(item,"text",slot->sText) && collection_set_text(item,"hotkey",slot->sHotkey) &&
        (!row->icon || collection_set_text(item,"icon",row->icon));
#undef CROP
#undef RATE
#undef INT
}

int uidInventoryWrite(const uid_inventory_rows *rows,char **out)
{
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<rows->count;++i) {
        xvalue *item=xrtValueObject();
        if (!item || !write_inventory_row(item,&rows->items[i]) || !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidInventoryReadSelected(const char *json,uid_inventory_selected *rows)
{
    *rows=(uid_inventory_selected){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=UID_INVENTORY_MAX_RECORDS ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *item=xrtValueArrayAt(array,i);
        double index=-1;
        bool selected=true;
        const xvalue *flag=get(item,"selected");
        if (xrtValueType(item)!=XVALUE_OBJECT || bounded_game_number(item,"index",&index,0,UID_INVENTORY_MAX_SLOTS-1,1) ||
            index<0 || (flag && !xrtValueGetBool(flag,&selected))) result=UID_INVALID;
        else result=uidInventorySelect(rows,(int)index,selected);
    }
    xrtValueRelease(array);
    if (result) uidInventoryClearSelected(rows);
    return result;
}

int uidInventoryWriteSelected(const uid_inventory_selected *rows,char **out)
{
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<rows->count;++i) {
        xvalue *item=xrtValueObject();
        if (!item || !collection_set(item,"index",xrtValueInt(rows->items[i].index)) ||
            !collection_set(item,"selected",xrtValueBool(rows->items[i].selected!=0)) ||
            !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static void collect_tree(const uid_tree_items *tree, int parent, uid_tree_items *sorted) {
    for (int i = 0; i < tree->count; ++i) {
        if (tree->items[i].parent != parent) continue;
        sorted->items[sorted->count++] = tree->items[i];
        collect_tree(tree,tree->items[i].id,sorted);
    }
}

static int normalize_tree(uid_tree_items *tree) {
    if (tree->count < 0 || tree->count > UID_MAX_TREE_ITEMS) return UID_LIMIT;
    for (int i = 0; i < tree->count; ++i) {
        const uid_tree_item *item = &tree->items[i];
        if (item->id < 0 || !item->text || strlen(item->text) > UID_MAX_TEXT || item->parent < -1)
            return UID_INVALID;
        if (uidTreeFind(tree,item->id) != i) return UID_CONFLICT;
    }
    uid_tree_items sorted = {0};
    collect_tree(tree,-1,&sorted);
    if (sorted.count != tree->count) return UID_CONFLICT;
    *tree = sorted;
    return UID_OK;
}

int uidTreeMoveItem(uid_tree_items *tree, int id, int parent, int before) {
    int from = uidTreeFind(tree,id), parent_index = uidTreeFind(tree,parent);
    int to = before == -1 ? tree->count : uidTreeFind(tree,before);
    if (from < 0 || parent < -1 || (parent >= 0 && parent_index < 0) || to < 0) return UID_INVALID;
    if (parent == id || (parent_index >= 0 && uidTreeIsDescendant(tree,parent_index,id))) return UID_CONFLICT;
    if (to < tree->count && tree->items[to].parent != parent) return UID_INVALID;
    if (from == to) return UID_OK;
    uid_tree_item moving = tree->items[from];
    moving.parent = parent;
    if (from < to) {
        --to;
        memmove(tree->items + from,tree->items + from + 1,(size_t)(to - from) * sizeof(moving));
    } else {
        memmove(tree->items + to + 1,tree->items + to,(size_t)(from - to) * sizeof(moving));
    }
    tree->items[to] = moving;
    return normalize_tree(tree);
}

void uidTreeItemsClear(uid_tree_items *tree) {
    for (int i = 0; i < tree->count; ++i) free(tree->items[i].text);
    tree->count = 0;
}

int uidTreeItemsRead(const char *json, uid_tree_items *tree) {
    *tree = (uid_tree_items){0};
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= UID_MAX_TREE_ITEMS ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        const xvalue *value = xrtValueArrayAt(array,i);
        uid_tree_item item = {.id=-1,.parent=-1,.expanded=1,.enabled=1,.icon=1};
        char text[UID_MAX_TEXT + 1];
        if (!optional_style_int(value,"id",0,INT32_MAX,&item.id) || item.id < 0 ||
            !optional_style_int(value,"parent",-1,INT32_MAX,&item.parent) ||
            !style_flag(value,"expanded",&item.expanded) || !style_flag(value,"enabled",&item.enabled) ||
            !style_flag(value,"icon",&item.icon) || !style_flag(value,"checkbox",&item.checkbox) ||
            !style_flag(value,"checked",&item.checked) || !string_copy(get(value,"text"),text,sizeof(text))) {
            result = UID_INVALID;
            break;
        }
        item.text = uid_dup(text);
        if (!item.text) { result = UID_ERROR; break; }
        tree->items[tree->count++] = item;
    }
    xrtValueRelease(array);
    if (result == UID_OK) result = normalize_tree(tree);
    if (result != UID_OK) uidTreeItemsClear(tree);
    return result;
}

int uidTreeItemsWrite(const uid_tree_items *tree, char **out) {
    *out = NULL;
    uid_tree_items sorted = *tree;
    int result = normalize_tree(&sorted);
    if (result != UID_OK) return result;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
#define PUT(KEY, VALUE) xrtValueObjectSetNew(value,(xstrview){KEY,sizeof(KEY)-1},VALUE)
    for (int i = 0; result == UID_OK && i < sorted.count; ++i) {
        const uid_tree_item *item = &sorted.items[i];
        xvalue *value = xrtValueObject();
        if (!value || !PUT("id",xrtValueInt(item->id)) || !PUT("parent",xrtValueInt(item->parent)) ||
            !PUT("text",xrtValueString((xstrview){item->text,strlen(item->text)})) ||
            !PUT("expanded",xrtValueBool(item->expanded != 0)) || !PUT("enabled",xrtValueBool(item->enabled != 0)) ||
            !PUT("icon",xrtValueBool(item->icon != 0)) || !PUT("checkbox",xrtValueBool(item->checkbox != 0)) ||
            !PUT("checked",xrtValueBool(item->checked != 0)) || !xrtValueArrayAppend(array,value))
            result = UID_ERROR;
        xrtValueRelease(value);
    }
#undef PUT
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidCascaderItemsValid(const uid_tree_items *tree)
{
    if (tree->count<0 || tree->count>XUI_CASCADER_ITEM_CAPACITY) return UID_LIMIT;
    for (int i=0; i<tree->count; ++i) {
        const uid_tree_item *item=&tree->items[i];
        if (uidTreeDepth(tree,i)>=XUI_CASCADER_PATH_CAPACITY) return UID_LIMIT;
        if (item->leaf && uidTreeHasChildren(tree,item->id)) return UID_INVALID;
        for (int j=0; j<i; ++j)
            if (tree->items[j].parent==item->parent && tree->items[j].value==item->value)
                return UID_CONFLICT;
    }
    return UID_OK;
}

int uidCascaderItemsRead(const char *json,uid_tree_items *tree)
{
    *tree=(uid_tree_items){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=XUI_CASCADER_ITEM_CAPACITY ? UID_OK : UID_LIMIT;
    for (size_t i=0; result==UID_OK && i<count; ++i) {
        const xvalue *value=xrtValueArrayAt(array,i);
        uid_tree_item item={.id=-1,.parent=-1,.expanded=1,.enabled=1,.icon=1};
        char text[UID_MAX_TEXT+1];
        if (!optional_style_int(value,"id",0,INT32_MAX,&item.id) || item.id<0 ||
            !optional_style_int(value,"parent",-1,INT32_MAX,&item.parent) ||
            !optional_style_int(value,"value",INT32_MIN,INT32_MAX,&item.value) ||
            !style_flag(value,"enabled",&item.enabled) || !style_flag(value,"leaf",&item.leaf) ||
            !string_copy(get(value,"text"),text,sizeof(text))) {
            result=UID_INVALID;
            break;
        }
        item.text=uid_dup(text);
        if (!item.text) { result=UID_ERROR; break; }
        tree->items[tree->count++]=item;
    }
    xrtValueRelease(array);
    if (result==UID_OK) result=normalize_tree(tree);
    if (result==UID_OK) result=uidCascaderItemsValid(tree);
    if (result!=UID_OK) uidTreeItemsClear(tree);
    return result;
}

int uidCascaderItemsWrite(const uid_tree_items *tree,char **out)
{
    *out=NULL;
    uid_tree_items sorted=*tree;
    int result=normalize_tree(&sorted);
    if (result==UID_OK) result=uidCascaderItemsValid(&sorted);
    if (result!=UID_OK) return result;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
#define PUT(KEY,VALUE) xrtValueObjectSetNew(value,(xstrview){KEY,sizeof(KEY)-1},VALUE)
    for (int i=0; result==UID_OK && i<sorted.count; ++i) {
        const uid_tree_item *item=&sorted.items[i];
        xvalue *value=xrtValueObject();
        if (!value || !PUT("id",xrtValueInt(item->id)) || !PUT("parent",xrtValueInt(item->parent)) ||
            !PUT("text",xrtValueString((xstrview){item->text,strlen(item->text)})) ||
            !PUT("value",xrtValueInt(item->value)) || !PUT("enabled",xrtValueBool(item->enabled)) ||
            !PUT("leaf",xrtValueBool(item->leaf)) || !xrtValueArrayAppend(array,value)) result=UID_ERROR;
        xrtValueRelease(value);
    }
#undef PUT
    if (result==UID_OK && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidSectionLimit(int kind) {
    if (kind==UID_SECTION_CAROUSEL) return XUI_CAROUSEL_MAX_PAGES;
    return kind == UID_SECTION_TABS ? UID_MAX_TABS_PAGES : kind == UID_SECTION_ACCORDION ? UID_MAX_ACCORDION_SECTIONS : 0;
}

int uidSectionIndex(const uid_sections *sections, int id) {
    for (int i=0; i<sections->count; ++i)
        if (sections->items[i].id==id) return i;
    return -1;
}

void uidSectionsClear(uid_sections *sections) {
    for (int i=0; i<sections->count; ++i) {
        free(sections->items[i].title);
        free(sections->items[i].icon);
    }
    sections->count=0;
}

int uidSectionsRead(const char *json, int kind, uid_sections *sections) {
    *sections=(uid_sections){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count <= (size_t)uidSectionLimit(kind) ? UID_OK : UID_LIMIT;
    for (size_t i=0; result==UID_OK && i<count; ++i) {
        const xvalue *value=xrtValueArrayAt(array,i);
        uid_section item={.enabled=1};
        char title[UID_MAX_TEXT+1], icon[UID_MAX_TEXT+1]="";
        if (!optional_style_int(value,"id",1,INT32_MAX,&item.id) || !item.id ||
            !string_copy(get(value,"title"),title,sizeof(title)) || !style_flag(value,"enabled",&item.enabled)) {
            result=UID_INVALID;
            break;
        }
        if (uidSectionIndex(sections,item.id)>=0) { result=UID_CONFLICT; break; }
        if (kind==UID_SECTION_TABS) {
            const xvalue *source=get(value,"icon");
            if (!style_flag(value,"dirty",&item.dirty) ||
                (source && !string_copy(source,icon,sizeof(icon))) ||
                !chart_double(value,"iconX",INT32_MIN,INT32_MAX,&item.icon_x,0) ||
                !chart_double(value,"iconY",INT32_MIN,INT32_MAX,&item.icon_y,0) ||
                !chart_double(value,"iconWidth",0,INT32_MAX,&item.icon_width,0) ||
                !chart_double(value,"iconHeight",0,INT32_MAX,&item.icon_height,0)) {
                result=UID_INVALID;
                break;
            }
        } else if (kind==UID_SECTION_ACCORDION) {
            item.value=item.id;
            if (!style_flag(value,"expanded",&item.expanded) ||
                !optional_style_int(value,"value",INT32_MIN,INT32_MAX,&item.value)) {
                result=UID_INVALID;
                break;
            }
        }
        item.title=uid_dup(title);
        if (*icon) item.icon=uid_dup(icon);
        sections->items[sections->count++]=item;
        if (!item.title || (*icon && !item.icon)) result=UID_ERROR;
    }
    xrtValueRelease(array);
    if (result!=UID_OK) uidSectionsClear(sections);
    return result;
}

int uidSectionsWrite(const uid_sections *sections, int kind, char **out) {
    *out=NULL;
    if (sections->count<0 || sections->count>uidSectionLimit(kind)) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0; result==UID_OK && i<sections->count; ++i) {
        const uid_section *item=&sections->items[i];
        xvalue *value=xrtValueObject();
#define PUT(KEY, VALUE) xrtValueObjectSetNew(value,(xstrview){KEY,sizeof(KEY)-1},VALUE)
        if (!value || !item->title || !PUT("id",xrtValueInt(item->id)) ||
            !PUT("title",xrtValueString((xstrview){item->title,strlen(item->title)})) ||
            !PUT("enabled",xrtValueBool(item->enabled!=0))) result=UID_ERROR;
        if (result==UID_OK && kind==UID_SECTION_TABS &&
            (!PUT("dirty",xrtValueBool(item->dirty!=0)) ||
             (item->icon && !PUT("icon",xrtValueString((xstrview){item->icon,strlen(item->icon)}))) ||
             !PUT("iconX",compact_number(item->icon_x)) || !PUT("iconY",compact_number(item->icon_y)) ||
             !PUT("iconWidth",compact_number(item->icon_width)) || !PUT("iconHeight",compact_number(item->icon_height)))) result=UID_ERROR;
        if (result==UID_OK && kind==UID_SECTION_ACCORDION &&
            (!PUT("expanded",xrtValueBool(item->expanded!=0)) || !PUT("value",xrtValueInt(item->value)))) result=UID_ERROR;
#undef PUT
        if (result==UID_OK && !xrtValueArrayAppend(array,value)) result=UID_ERROR;
        xrtValueRelease(value);
    }
    if (result==UID_OK && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int read_table_style(const xvalue *item, int cells, uid_table_style *style) {
    *style = uidTableStyleDefault(0,0);
    if (!optional_style_int(item,"row",1,INT32_MAX,&style->row) || !style->row ||
        !style_flag(item,"disabled",&style->disabled)) return UID_INVALID;
    if (cells) {
        if (!optional_style_int(item,"column",1,INT32_MAX,&style->column) || !style->column ||
            !optional_style_int(item,"type",-1,UID_COLUMN_TYPES-1,&style->type) ||
            !optional_style_int(item,"rowSpan",1,UID_MAX_TABLE_ROWS,&style->row_span) ||
            !optional_style_int(item,"columnSpan",1,UID_MAX_TABLE_COLUMNS,&style->column_span) ||
            !style_flag(item,"editing",&style->editing) || !style_flag(item,"invalid",&style->invalid) ||
            !style_flag(item,"dirty",&style->dirty)) return UID_INVALID;
    } else {
        const xvalue *height = get(item,"height");
        if (!style_flag(item,"selected",&style->selected) || (height &&
            (!number(height,&style->height) || !(style->height >= 0 && style->height <= 65536)))) return UID_INVALID;
    }
    const char *names[] = {"background","textColor","gridColor"};
    uint32_t *colors[] = {&style->background,&style->text_color,&style->grid_color};
    for (int i = 0; i < 3; ++i) {
        const xvalue *value = get(item,names[i]);
        if (!value) continue;
        int64 input;
        if (!xrtValueGetInt(value,&input) || input < 0 || input > UINT32_MAX) return UID_INVALID;
        *colors[i] = (uint32_t)input;
        style->has_colors = 1;
    }
    const xvalue *tooltip = cells ? get(item,"tooltip") : NULL;
    if (tooltip) {
        char text[UID_MAX_TEXT+1];
        if (!string_copy(tooltip,text,sizeof(text))) return UID_INVALID;
        if (*text && !(style->tooltip = uid_dup(text))) return UID_ERROR;
    }
    return UID_OK;
}

int uidTableStylesRead(const char *json, int cells, uid_table_styles *out) {
    *out = (uid_table_styles){0};
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= (size_t)UID_MAX_TABLE_ROWS * (cells ? UID_MAX_TABLE_COLUMNS : 1) ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        uid_table_style style;
        result = read_table_style(xrtValueArrayAt(array,i),cells,&style);
        if (result == UID_OK) result = uidTableStylesAppend(out,style);
        if (result != UID_OK) free(style.tooltip);
    }
    xrtValueRelease(array);
    if (result != UID_OK) uidTableStylesClear(out);
    return result;
}

static int write_table_style(xvalue *item, const uid_table_style *style, int cells) {
#define STYLE_FIELD(KEY, VALUE) xrtValueObjectSetNew(item,(xstrview){KEY,sizeof(KEY)-1},VALUE)
#define OPTIONAL_INT(KEY, MEMBER, DEFAULT) (style->MEMBER == (DEFAULT) || STYLE_FIELD(KEY,xrtValueInt(style->MEMBER)))
#define OPTIONAL_FLAG(KEY, MEMBER) (!style->MEMBER || STYLE_FIELD(KEY,xrtValueBool(true)))
    if (!STYLE_FIELD("row",xrtValueInt(style->row)) || !OPTIONAL_FLAG("disabled",disabled)) return 0;
    if (cells) {
        if (!STYLE_FIELD("column",xrtValueInt(style->column)) || !OPTIONAL_INT("type",type,-1) ||
            !OPTIONAL_INT("rowSpan",row_span,1) || !OPTIONAL_INT("columnSpan",column_span,1) ||
            !OPTIONAL_FLAG("editing",editing) || !OPTIONAL_FLAG("invalid",invalid) || !OPTIONAL_FLAG("dirty",dirty) ||
            (style->tooltip && !STYLE_FIELD("tooltip",xrtValueString((xstrview){style->tooltip,strlen(style->tooltip)})))) return 0;
    } else if ((style->height && !STYLE_FIELD("height",compact_number(style->height))) || !OPTIONAL_FLAG("selected",selected)) return 0;
    return !style->has_colors || (STYLE_FIELD("background",xrtValueInt(style->background)) &&
        STYLE_FIELD("textColor",xrtValueInt(style->text_color)) && STYLE_FIELD("gridColor",xrtValueInt(style->grid_color)));
#undef OPTIONAL_FLAG
#undef OPTIONAL_INT
#undef STYLE_FIELD
}
int uidTableStylesWrite(const uid_table_styles *styles, int cells, char **out) {
    *out = NULL;
    if (styles->count < 0 || styles->count > UID_MAX_TABLE_ROWS * (cells ? UID_MAX_TABLE_COLUMNS : 1)) return UID_LIMIT;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
    int result = UID_OK;
    for (int i = 0; result == UID_OK && i < styles->count; ++i) {
        const uid_table_style *style = &styles->items[i];
        if (style->row <= 0 || (cells ? style->column <= 0 || style->type < -1 || style->type >= UID_COLUMN_TYPES ||
            style->row_span < 1 || style->row_span > UID_MAX_TABLE_ROWS || style->column_span < 1 ||
            style->column_span > UID_MAX_TABLE_COLUMNS || (style->tooltip && strlen(style->tooltip) > UID_MAX_TEXT) :
            style->column != 0 || !(style->height >= 0 && style->height <= 65536))) { result = UID_INVALID; break; }
        xvalue *item = xrtValueObject();
        if (!item || !write_table_style(item,style,cells) || !xrtValueArrayAppend(array,item)) result = UID_ERROR;
        xrtValueRelease(item);
    }
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}

void uidTableEditorRuleClear(uid_table_editor_rule *rule) {
    for (int i=0; i<rule->choice_count; ++i) free(rule->choices[i].text);
    free(rule->action);
    free(rule->filter);
    free(rule->format);
    free(rule->separator);
    *rule = (uid_table_editor_rule){.type=-1,.selected=-1};
}
int uidTableEditorRuleCopy(const uid_table_editor_rule *source,uid_table_editor_rule *out)
{
    uid_table_editor_rule copy=*source;
    copy.action=copy.filter=copy.format=copy.separator=NULL;
    copy.choice_count=0;
    const char *strings[]={source->action,source->filter,source->format,source->separator};
    char **locations[]={&copy.action,&copy.filter,&copy.format,&copy.separator};
    for (int i=0;i<4;++i) {
        if (strings[i] && !(*locations[i]=uid_dup(strings[i]))) {
            uidTableEditorRuleClear(&copy);
            return UID_ERROR;
        }
    }
    for (int i=0;i<source->choice_count;++i) {
        char *label=uid_dup(source->choices[i].text);
        if (!label) { uidTableEditorRuleClear(&copy); return UID_ERROR; }
        copy.choices[copy.choice_count++].text=label;
    }
    *out=copy;
    return UID_OK;
}

void uidTableEditorRulesClear(uid_table_editor_rules *rules) {
    for (int i=0; i<rules->count; ++i) uidTableEditorRuleClear(&rules->items[i]);
    rules->count=0;
}

int uidTableEditorRuleValid(const uid_table_editor_rule *rule) {
    const int64_t maxDate=INT64_C(315537897599999);
    return rule->row >= 0 && rule->column >= 0 && rule->type >= -1 && rule->type < UID_COLUMN_TYPES &&
        uidTableEditorNumbersValid(&rule->numbers) && rule->choice_count >= 0 &&
        rule->choice_count <= UID_MAX_TABLE_EDITOR_ITEMS && rule->palette_count >= 0 &&
        rule->palette_count <= UID_MAX_TABLE_EDITOR_ITEMS && rule->date_mode >= 0 && rule->date_mode <= 5 &&
        rule->selected >= -1 && rule->selected < UID_MAX_TABLE_EDITOR_ITEMS &&
        rule->date_minimum >= 0 && rule->date_minimum <= maxDate && rule->date_maximum >= 0 && rule->date_maximum <= maxDate &&
        ((rule->present & (UID_EDIT_DATE_MIN|UID_EDIT_DATE_MAX)) != (UID_EDIT_DATE_MIN|UID_EDIT_DATE_MAX) ||
            rule->date_minimum <= rule->date_maximum) && rule->span >= 0 && rule->span <= maxDate;
}

static int editor_read_arrays(const xvalue *item, uid_table_editor_rule *rule) {
    const xvalue *choices=get(item,"choices"), *palette=get(item,"palette");
    if ((choices && (xrtValueType(choices)!=XVALUE_ARRAY || xrtValueCount(choices)>UID_MAX_TABLE_EDITOR_ITEMS)) ||
        (palette && (xrtValueType(palette)!=XVALUE_ARRAY || xrtValueCount(palette)>UID_MAX_TABLE_EDITOR_ITEMS))) return UID_INVALID;
    size_t count=choices ? xrtValueCount(choices) : 0;
    for (size_t i=0; i<count; ++i) {
        const xvalue *choice=xrtValueArrayAt(choices,i);
        char text[UID_MAX_TEXT+1];
        int value=(int)i, enabled=1;
        if (!string_copy(get(choice,"text"),text,sizeof(text)) || !*text ||
            !optional_style_int(choice,"value",INT_MIN,INT_MAX,&value) || !style_flag(choice,"enabled",&enabled)) return UID_INVALID;
        char *copy=uid_dup(text);
        if (!copy) return UID_ERROR;
        rule->choices[rule->choice_count++]=(uid_table_editor_choice){copy,value,enabled};
    }
    count=palette ? xrtValueCount(palette) : 0;
    for (size_t i=0; i<count; ++i) {
        int64 color;
        if (!xrtValueGetInt(xrtValueArrayAt(palette,i),&color) || color<0 || color>UINT32_MAX) return UID_INVALID;
        rule->palette[rule->palette_count++]=(uint32_t)color;
    }
    return UID_OK;
}

static int editor_read_rule(const xvalue *item, uid_table_editor_rule *rule) {
    if (!read_editor_numbers(item,&rule->numbers) || !optional_style_int(item,"row",0,INT_MAX,&rule->row) ||
        !optional_style_int(item,"column",0,INT_MAX,&rule->column) ||
        !optional_style_int(item,"type",-1,UID_COLUMN_TYPES-1,&rule->type)) return UID_INVALID;
#define EDIT_FLAG(KEY, MEMBER, BIT) if (get(item,KEY)) { if (!style_flag(item,KEY,&rule->MEMBER)) return UID_INVALID; rule->present|=BIT; }
#define EDIT_INT(KEY, MEMBER, BIT) if (get(item,KEY)) { if (!optional_style_int(item,KEY,INT_MIN,INT_MAX,&rule->MEMBER)) return UID_INVALID; rule->present|=BIT; }
#define EDIT_TIME(KEY, MEMBER, BIT) if (get(item,KEY)) { int64 value; if (!xrtValueGetInt(get(item,KEY),&value)) return UID_INVALID; rule->MEMBER=value; rule->present|=BIT; }
    EDIT_FLAG("alpha",alpha,UID_EDIT_ALPHA)
    EDIT_INT("dateMode",date_mode,UID_EDIT_DATE_MODE)
    EDIT_FLAG("seconds",seconds,UID_EDIT_SECONDS)
    EDIT_TIME("dateMinimum",date_minimum,UID_EDIT_DATE_MIN)
    EDIT_TIME("dateMaximum",date_maximum,UID_EDIT_DATE_MAX)
    EDIT_TIME("span",span,UID_EDIT_SPAN)
    EDIT_INT("selected",selected,UID_EDIT_SELECTED)
    EDIT_FLAG("useValue",use_value,UID_EDIT_USE_VALUE)
    EDIT_INT("selectedValue",selected_value,UID_EDIT_SELECTED_VALUE)
#undef EDIT_FLAG
#undef EDIT_INT
#undef EDIT_TIME
    if (!uidTableEditorRuleValid(rule)) return UID_INVALID;
    const char *keys[]={"action","fileFilter","dateFormat","rangeSeparator"};
    char **strings[]={&rule->action,&rule->filter,&rule->format,&rule->separator};
    for (size_t i=0; i<sizeof(keys)/sizeof(*keys); ++i) {
        const xvalue *value=get(item,keys[i]);
        if (!value) continue;
        char text[UID_MAX_TEXT+1];
        if (!string_copy(value,text,sizeof(text))) return UID_INVALID;
        if (*text && !(*strings[i]=uid_dup(text))) return UID_ERROR;
    }
    return editor_read_arrays(item,rule);
}

int uidTableEditorRulesRead(const char *json, uid_table_editor_rules *rules) {
    rules->count=0;
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    const size_t count=xrtValueCount(array);
    int result=count <= UID_MAX_TABLE_EDITORS ? UID_OK : UID_LIMIT;
    for (size_t i=0; result==UID_OK && i<count; ++i) {
        uid_table_editor_rule *rule=&rules->items[rules->count++];
        *rule=(uid_table_editor_rule){.type=-1,.selected=-1};
        result=editor_read_rule(xrtValueArrayAt(array,i),rule);
    }
    xrtValueRelease(array);
    if (result!=UID_OK) uidTableEditorRulesClear(rules);
    return result;
}

static int editor_write_choices(xvalue *item, const uid_table_editor_rule *rule) {
    if (!rule->choice_count) return 1;
    xvalue *options=xrtValueArray();
    if (!options) return 0;
    int okay=1;
    for (int i=0; okay && i<rule->choice_count; ++i) {
        const uid_table_editor_choice *option=&rule->choices[i];
        xvalue *choice=xrtValueObject();
        okay=choice && option->text && *option->text && strlen(option->text)<=UID_MAX_TEXT &&
            xrtValueObjectSetNew(choice,(xstrview){"text",4},xrtValueString((xstrview){option->text,strlen(option->text)})) &&
            xrtValueObjectSetNew(choice,(xstrview){"value",5},xrtValueInt(option->value)) &&
            xrtValueObjectSetNew(choice,(xstrview){"enabled",7},xrtValueBool(option->enabled!=0)) &&
            xrtValueArrayAppend(options,choice);
        xrtValueRelease(choice);
    }
    if (!okay) { xrtValueRelease(options); return 0; }
    return xrtValueObjectSetNew(item,(xstrview){"choices",7},options);
}

static int editor_write_palette(xvalue *item, const uid_table_editor_rule *rule) {
    if (!rule->palette_count) return 1;
    xvalue *palette=xrtValueArray();
    if (!palette) return 0;
    for (int i=0; i<rule->palette_count; ++i) {
        xvalue *color=xrtValueInt(rule->palette[i]);
        const int okay=color && xrtValueArrayAppend(palette,color);
        xrtValueRelease(color);
        if (!okay) { xrtValueRelease(palette); return 0; }
    }
    return xrtValueObjectSetNew(item,(xstrview){"palette",7},palette);
}

static int editor_write_rule(xvalue *item, const uid_table_editor_rule *rule) {
#define PUT(KEY, VALUE) xrtValueObjectSetNew(item,(xstrview){KEY,sizeof(KEY)-1},VALUE)
#define SET(KEY, BIT, VALUE) (!(rule->present & BIT) || PUT(KEY,VALUE))
#define STRING(KEY, FIELD) (!rule->FIELD || (strlen(rule->FIELD)<=UID_MAX_TEXT && \
    PUT(KEY,xrtValueString((xstrview){rule->FIELD,strlen(rule->FIELD)}))))
    return PUT("row",xrtValueInt(rule->row)) && PUT("column",xrtValueInt(rule->column)) && PUT("type",xrtValueInt(rule->type)) &&
        write_editor_numbers(item,&rule->numbers) && SET("alpha",UID_EDIT_ALPHA,xrtValueBool(rule->alpha!=0)) &&
        SET("dateMode",UID_EDIT_DATE_MODE,xrtValueInt(rule->date_mode)) && SET("seconds",UID_EDIT_SECONDS,xrtValueBool(rule->seconds!=0)) &&
        SET("dateMinimum",UID_EDIT_DATE_MIN,xrtValueInt(rule->date_minimum)) && SET("dateMaximum",UID_EDIT_DATE_MAX,xrtValueInt(rule->date_maximum)) &&
        SET("span",UID_EDIT_SPAN,xrtValueInt(rule->span)) && SET("selected",UID_EDIT_SELECTED,xrtValueInt(rule->selected)) &&
        SET("useValue",UID_EDIT_USE_VALUE,xrtValueBool(rule->use_value!=0)) && SET("selectedValue",UID_EDIT_SELECTED_VALUE,xrtValueInt(rule->selected_value)) &&
        STRING("action",action) && STRING("fileFilter",filter) && STRING("dateFormat",format) && STRING("rangeSeparator",separator) &&
        editor_write_choices(item,rule) && editor_write_palette(item,rule);
#undef STRING
#undef SET
#undef PUT
}

int uidTableEditorRulesWrite(const uid_table_editor_rules *rules, char **out) {
    *out=NULL;
    if (rules->count<0 || rules->count>UID_MAX_TABLE_EDITORS) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0; result==UID_OK && i<rules->count; ++i) {
        const uid_table_editor_rule *rule=&rules->items[i];
        if (!uidTableEditorRuleValid(rule)) { result=UID_INVALID; break; }
        xvalue *item=xrtValueObject();
        if (!item || !editor_write_rule(item,rule) || !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    if (result==UID_OK && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static const char *const terminalPoints[]={"anchorLine","anchorColumn","endLine","endColumn"};

int uidTerminalRead(const char *json,int part,uid_terminal_edit *data)
{
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int limit=part==UID_TERMINAL_PALETTE ? UID_TERMINAL_COLORS_COUNT : part==UID_TERMINAL_SELECTION ? 1 : UID_TERMINAL_COMMANDS;
    int result=count<=(size_t)limit ? UID_OK : UID_LIMIT;
    unsigned char seen[UID_TERMINAL_COMMANDS]={0};
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *row=xrtValueArrayAt(array,i);
        if (xrtValueType(row)!=XVALUE_OBJECT) { result=UID_INVALID; break; }
        if (part==UID_TERMINAL_PALETTE) {
            int64 index,color;
            if (!xrtValueGetInt(get(row,"index"),&index) || index<0 || index>=UID_TERMINAL_COLORS_COUNT ||
                data->custom[index] || !xrtValueGetInt(get(row,"color"),&color) || color<0 || color>UINT32_MAX) {
                result=UID_INVALID; break;
            }
            data->custom[index]=1;
            data->colors[index]=(uint32_t)color;
        } else if (part==UID_TERMINAL_SELECTION) {
            for (int j=0;j<4;++j) {
                int64 point;
                if (!xrtValueGetInt(get(row,terminalPoints[j]),&point) || point<1 || point>UID_TERMINAL_COORD_LIMIT) {
                    result=UID_INVALID; break;
                }
                data->points[j]=(int)point-1;
            }
            data->selected=!result;
        } else {
            char command[24];
            if (!string_copy(get(row,"command"),command,sizeof(command))) { result=UID_INVALID; break; }
            int index=0;
            while (index<UID_TERMINAL_COMMANDS && strcmp(command,uidTerminalMenuKeys[index])) ++index;
            if (index==UID_TERMINAL_COMMANDS || seen[index] ||
                !string_copy(get(row,"text"),data->titles[index],sizeof(data->titles[index]))) {
                result=UID_INVALID; break;
            }
            seen[index]=1;
        }
    }
    xrtValueRelease(array);
    return result;
}

static int terminal_put_int(xvalue *item,const char *key,int64 value)
{
    return xrtValueObjectSetNew(item,(xstrview){key,strlen(key)},xrtValueInt(value));
}

int uidTerminalWrite(const uid_terminal_edit *data,int part,char **out)
{
    *out=NULL;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int count=part==UID_TERMINAL_PALETTE ? UID_TERMINAL_COLORS_COUNT :
              part==UID_TERMINAL_SELECTION ? data->selected : UID_TERMINAL_COMMANDS;
    int result=UID_OK;
    for (int i=0;!result && i<count;++i) {
        if ((part==UID_TERMINAL_PALETTE && !data->custom[i]) || (part==UID_TERMINAL_MENU && !data->titles[i][0])) continue;
        xvalue *row=xrtValueObject();
        int valid=row!=NULL;
        if (valid && part==UID_TERMINAL_PALETTE)
            valid=terminal_put_int(row,"index",i) && terminal_put_int(row,"color",data->colors[i]);
        else if (valid && part==UID_TERMINAL_SELECTION) {
            for (int j=0;valid && j<4;++j) valid=terminal_put_int(row,terminalPoints[j],data->points[j]+1);
        } else if (valid)
            valid=collection_set_text(row,"command",uidTerminalMenuKeys[i]) && collection_set_text(row,"text",data->titles[i]);
        if (!valid || !xrtValueArrayAppend(array,row)) result=UID_ERROR;
        xrtValueRelease(row);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int grid_text(const xvalue *item,const char *key,char *buffer,size_t capacity,int required)
{
    const xvalue *value=get(item,key);
    if (!value && !required) { buffer[0]=0; return 1; }
    return string_copy(value,buffer,capacity) && (!required || *buffer);
}

int uidGridDataRead(const char *json,uid_grid_data **out)
{
    *out=NULL;
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    uid_grid_data *data=calloc(1,sizeof(*data));
    if (!data) { xrtValueRelease(array); return UID_ERROR; }
    size_t count=xrtValueCount(array);
    int result=count<=XUI_PROPERTY_GRID_VISIBLE_CAPACITY ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *item=xrtValueArrayAt(array,i);
        if (xrtValueType(item)!=XVALUE_OBJECT) { result=UID_INVALID; break; }
        if (!get(item,"group")) continue;
        if (data->category_count>=XUI_PROPERTY_GRID_CATEGORY_CAPACITY) { result=UID_LIMIT; break; }
        uid_grid_category *category=&data->categories[data->category_count];
        category->expanded=1;
        if (!grid_text(item,"group",category->id,sizeof(category->id),1) ||
            uidGridCategoryIndex(data,category->id)>=0 ||
            !grid_text(item,"title",category->name,sizeof(category->name),1) ||
            !style_flag(item,"expanded",&category->expanded)) { result=UID_INVALID; break; }
        ++data->category_count;
    }
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *item=xrtValueArrayAt(array,i);
        if (get(item,"group")) continue;
        if (data->property_count>=XUI_PROPERTY_GRID_PROPERTY_CAPACITY) { result=UID_LIMIT; break; }
        uid_grid_property *p=&data->properties[data->property_count];
        char category[XUI_PROPERTY_GRID_ID_CAPACITY];
        if (!grid_text(item,"category",category,sizeof(category),1) ||
            (p->category=uidGridCategoryIndex(data,category))<0 ||
            !grid_text(item,"id",p->id,sizeof(p->id),1) || uidGridPropertyIndex(data,p->id)>=0 ||
            !grid_text(item,"name",p->name,sizeof(p->name),1) ||
            !grid_text(item,"description",p->description,sizeof(p->description),0) ||
            !grid_text(item,"value",p->value,sizeof(p->value),0) ||
            !grid_text(item,"default",p->initial,sizeof(p->initial),0) ||
            !optional_style_int(item,"type",0,UID_COLUMN_TYPES-1,&p->type) ||
            !optional_style_int(item,"flags",INT32_MIN,INT32_MAX,&p->flags)) { result=UID_INVALID; break; }
        p->editor=(uid_table_editor_rule){.type=-1,.selected=-1};
        const xvalue *editor=get(item,"editor");
        ++data->property_count;
        if (editor) result=xrtValueType(editor)==XVALUE_OBJECT ? editor_read_rule(editor,&p->editor) : UID_INVALID;
    }
    xrtValueRelease(array);
    if (result) uidGridDataDestroy(data);
    else *out=data;
    return result;
}

int uidGridDataWrite(const uid_grid_data *data,char **out)
{
    *out=NULL;
    if (!data || data->category_count<0 || data->category_count>XUI_PROPERTY_GRID_CATEGORY_CAPACITY ||
        data->property_count<0 || data->property_count>XUI_PROPERTY_GRID_PROPERTY_CAPACITY) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
#define TEXT(KEY,VALUE) collection_set_text(item,KEY,VALUE)
#define PUT(KEY,VALUE) xrtValueObjectSetNew(item,(xstrview){KEY,sizeof(KEY)-1},VALUE)
    for (int i=0;!result && i<data->category_count;++i) {
        const uid_grid_category *c=&data->categories[i];
        xvalue *item=xrtValueObject();
        if (!item || !TEXT("group",c->id) || !TEXT("title",c->name) ||
            !PUT("expanded",xrtValueBool(c->expanded!=0)) || !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(item);
    }
    for (int i=0;!result && i<data->property_count;++i) {
        const uid_grid_property *p=&data->properties[i];
        if (p->category<0 || p->category>=data->category_count || !uidTableEditorRuleValid(&p->editor)) {
            result=UID_INVALID;
            break;
        }
        xvalue *item=xrtValueObject();
        xvalue *editor=xrtValueObject();
        if (!item || !editor || !TEXT("category",data->categories[p->category].id) ||
            !TEXT("id",p->id) || !TEXT("name",p->name) || !TEXT("description",p->description) ||
            !TEXT("value",p->value) || !TEXT("default",p->initial) || !PUT("type",xrtValueInt(p->type)) ||
            !PUT("flags",xrtValueInt(p->flags)) || !editor_write_rule(editor,&p->editor) ||
            !xrtValueObjectSet(item,(xstrview){"editor",6},editor) || !xrtValueArrayAppend(array,item)) result=UID_ERROR;
        xrtValueRelease(editor);
        xrtValueRelease(item);
    }
#undef PUT
#undef TEXT
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

static int read_dock_window(const xvalue *item, uid_dock_window *window) {
    int64 id, region, side=0, state=0;
    bool active, closable, dockable=true;
    char title[UID_MAX_TEXT+1], pane[UID_MAX_TEXT+1]="", content[UID_MAX_TEXT+1]="";
    const xvalue *side_value=get(item,"side"), *state_value=get(item,"state");
    const xvalue *flag=get(item,"dockable"), *ratio=get(item,"ratio"), *bounds=get(item,"bounds");
    const xvalue *group=get(item,"pane"), *sample=get(item,"content");
    if (!xrtValueGetInt(get(item,"id"),&id) || id<1 || id>INT32_MAX ||
        !xrtValueGetInt(get(item,"region"),&region) || region<0 || region>=UID_DOCK_REGIONS ||
        !xrtValueGetBool(get(item,"active"),&active) || !xrtValueGetBool(get(item,"closable"),&closable) ||
        !string_copy(get(item,"title"),title,sizeof(title)) ||
        (side_value && (!xrtValueGetInt(side_value,&side) || side<0 || side>UID_DOCK_BOTTOM)) ||
        (state_value && (!xrtValueGetInt(state_value,&state) || state<0 || state>UID_DOCK_HIDDEN)) ||
        (flag && !xrtValueGetBool(flag,&dockable)) ||
        (ratio && (!number(ratio,&window->ratio) || window->ratio<0 || window->ratio>1)) ||
        (group && !string_copy(group,pane,sizeof(pane))) ||
        (sample && !string_copy(sample,content,sizeof(content)))) return UID_INVALID;
    if (bounds) {
        if (!number(get(bounds,"x"),&window->float_x) || fabs(window->float_x)>8192 ||
            !number(get(bounds,"y"),&window->float_y) || fabs(window->float_y)>8192 ||
            !number(get(bounds,"width"),&window->float_width) || window->float_width<80 || window->float_width>8192 ||
            !number(get(bounds,"height"),&window->float_height) || window->float_height<60 || window->float_height>8192)
            return UID_INVALID;
        window->has_bounds=1;
    }
    window->id=(int)id;
    window->region=(int)region;
    window->side=(int)side;
    window->state=(int)state;
    window->active=active;
    window->closable=closable;
    window->locked=!dockable;
    window->title=uid_dup(title);
    window->pane=*pane ? uid_dup(pane) : NULL;
    window->content=*content ? uid_dup(content) : NULL;
    return window->title && (!*pane || window->pane) && (!*content || window->content) ? UID_OK : UID_ERROR;
}

int uidDockWindowsRead(const char *json, uid_dock_windows *out) {
    *out = (uid_dock_windows){0};
    xvalue *array = collection(json);
    if (!array) return UID_INVALID;
    size_t count = xrtValueCount(array);
    int result = count <= UID_MAX_DOCK_WINDOWS ? UID_OK : UID_LIMIT;
    for (size_t i = 0; result == UID_OK && i < count; ++i) {
        uid_dock_window *window=&out->items[out->count++];
        result=read_dock_window(xrtValueArrayAt(array,i),window);
        for (int j=0; result==UID_OK && j+1<out->count; ++j)
            if (out->items[j].id==window->id) result=UID_CONFLICT;
    }
    xrtValueRelease(array);
    if (result != UID_OK) uidDockWindowsClear(out);
    return result;
}

static int write_dock_details(xvalue *item, const uid_dock_window *window) {
#define FIELD(OBJECT, KEY, VALUE) xrtValueObjectSetNew(OBJECT, (xstrview){KEY, sizeof(KEY)-1}, VALUE)
    if ((window->side && !FIELD(item,"side",xrtValueInt(window->side))) ||
        (window->state && !FIELD(item,"state",xrtValueInt(window->state))) ||
        (window->locked && !FIELD(item,"dockable",xrtValueBool(false))) ||
        (window->ratio && !FIELD(item,"ratio",xrtValueFloat(window->ratio))) ||
        (window->pane && !FIELD(item,"pane",xrtValueString((xstrview){window->pane,strlen(window->pane)}))) ||
        (window->content && !FIELD(item,"content",xrtValueString((xstrview){window->content,strlen(window->content)})))) return 0;
    if (!window->has_bounds) return 1;
    xvalue *bounds=xrtValueObject();
    int result=bounds && FIELD(bounds,"x",xrtValueFloat(window->float_x)) &&
        FIELD(bounds,"y",xrtValueFloat(window->float_y)) && FIELD(bounds,"width",xrtValueFloat(window->float_width)) &&
        FIELD(bounds,"height",xrtValueFloat(window->float_height)) &&
        xrtValueObjectSet(item,(xstrview){"bounds",6},bounds);
    xrtValueRelease(bounds);
#undef FIELD
    return result;
}

int uidDockWindowsWrite(const uid_dock_windows *windows, char **out) {
    *out = NULL;
    if (windows->count < 0 || windows->count > UID_MAX_DOCK_WINDOWS) return UID_LIMIT;
    xvalue *array = xrtValueArray();
    if (!array) return UID_ERROR;
    int result = UID_OK;
    for (int i = 0; result == UID_OK && i < windows->count; ++i) {
        const uid_dock_window *window = &windows->items[i];
        xvalue *item = xrtValueObject();
        if (!item || !window->title ||
            !xrtValueObjectSetNew(item, (xstrview){"id", 2}, xrtValueInt(window->id)) ||
            !xrtValueObjectSetNew(item, (xstrview){"title", 5}, xrtValueString((xstrview){window->title, strlen(window->title)})) ||
            !xrtValueObjectSetNew(item, (xstrview){"region", 6}, xrtValueInt(window->region)) ||
            !xrtValueObjectSetNew(item, (xstrview){"active", 6}, xrtValueBool(window->active != 0)) ||
            !xrtValueObjectSetNew(item, (xstrview){"closable", 8}, xrtValueBool(window->closable != 0)) ||
            !write_dock_details(item,window) ||
            !xrtValueArrayAppend(array, item))
            result = UID_ERROR;
        xrtValueRelease(item);
    }
    if (result == UID_OK && !(*out = serialize_collection(array))) result = UID_ERROR;
    xrtValueRelease(array);
    return result;
}
int uid_parse(uid_document *d, const char *text, size_t bytes) {
    xvalue *root = NULL, *nodes, *item, *props, *p, *bindings, *b, *v;
    uid_document temp = {0};
    uid_node_i *n;
    uint64_t version, k;
    int i, j, h, parents;
    char format[64], value[UID_MAX_TEXT + 1];
    int result = UID_INVALID;
    if (!d || !text || !bytes || bytes > UID_MAX_DOCUMENT_BYTES || !bounded_depth(text, bytes))
        return uid_fail(d ? d->context : NULL, UID_INVALID, "Invalid or oversized design document");
    root = xrtJsonParse((xstrview){text, bytes});
    if (!root)
        goto fail;
    if (!string_copy(get(root, "format"), format, sizeof(format)) ||
        strcmp(format, "xui.uidesign.component") || !integer(get(root, "version"), &version) ||
        version != 1) {
        uid_fail(d->context, UID_UNSUPPORTED,
                 "Expected UIDesign component format v1; legacy documents are not overwritten or "
                 "implicitly converted");
        result = UID_UNSUPPORTED;
        goto fail;
    }
    nodes = get(root, "nodes");
    if (!nodes || xrtValueType(nodes) != XVALUE_ARRAY || xrtValueCount(nodes) > UID_MAX_NODES)
        goto fail;
    temp.context = d->context;
    temp.count = (int)xrtValueCount(nodes);
    temp.nodes = calloc((size_t)temp.count + 1, sizeof(*temp.nodes));
    if (!temp.nodes) {
        result = UID_ERROR;
        goto fail;
    }
    for (i = 0; i < temp.count; ++i) {
        n = &temp.nodes[i];
        item = xrtValueArrayAt(nodes, i);
        if (!integer(get(item, "id"), &n->id) || !n->id ||
            !integer(get(item, "parent"), &n->parent) ||
            !string_copy(get(item, "type"), n->type, sizeof(n->type)) || !*n->type ||
            !string_copy(get(item, "name"), n->name, sizeof(n->name)) ||
            !uidIdentifierValid(n->name) ||
            !string_copy(get(item, "slot"), n->slot, sizeof(n->slot)) || !*n->slot)
            goto fail;
        if (n->id > temp.next_node)
            temp.next_node = n->id;
        for (j = 0; j < i; ++j)
            if (temp.nodes[j].id == n->id || !strcmp(temp.nodes[j].name, n->name))
                goto fail;
        props = get(item, "properties");
        if (!props || xrtValueType(props) != XVALUE_ARRAY ||
            xrtValueCount(props) > UID_MAX_PROPERTIES)
            goto fail;
        n->property_count = (int)xrtValueCount(props);
        n->properties = calloc((size_t)n->property_count + 1, sizeof(*n->properties));
        if (!n->properties) {
            result = UID_ERROR;
            goto fail;
        }
        for (j = 0; j < n->property_count; ++j) {
            uid_prop_i *q = &n->properties[j];
            const uid_property_desc *schema;
            p = xrtValueArrayAt(props, j);
            if (!string_copy(get(p, "id"), q->id, sizeof(q->id)) || !*q->id ||
                !strcmp(q->id, "name") || !integer(get(p, "kind"), &k) || k < UID_STRING ||
                k > UID_ARRAY)
                goto fail;
            for (h = 0; h < j; ++h)
                if (!strcmp(q->id, n->properties[h].id))
                    goto fail;
            q->value.kind = (int)k;
            v = get(p, "value");
            if (k == UID_STRING) {
                if (!string_copy(v, value, sizeof(value)))
                    goto fail;
                q->value.text = uid_dup(value);
                if (!q->value.text) {
                    result = UID_ERROR;
                    goto fail;
                }
            } else if (k == UID_ARRAY) {
                /* A saved XGE node can hold 128 properties with 1023 bytes each.
                 * JSON escapes can expand each byte to six in the source record. */
                size_t limit = !strcmp(q->id, "legacyNode") ? 1024u * 1024u : UID_MAX_ARRAY_BYTES;
                if (!v || xrtValueType(v) != XVALUE_ARRAY || !(q->value.text = serialize_array(v, limit)))
                    goto fail;
            } else {
                if (!number(v, &q->value.number) ||
                    (k == UID_BOOL && q->value.number != 0 && q->value.number != 1) ||
                    (k == UID_COLOR && (q->value.number < 0 || q->value.number > 4294967295.0 ||
                                        floor(q->value.number) != q->value.number)))
                    goto fail;
            }
            schema = uidFindProperty(d->context, n->type, q->id);
            if (schema && (schema->initial.kind != q->value.kind ||
                           (k != UID_STRING && k != UID_ARRAY && (q->value.number < schema->minimum ||
                            q->value.number > schema->maximum || !uid_choice_valid(schema, q->value.number)))))
                goto fail;
        }
        bindings = get(item, "bindings");
        if (!bindings || xrtValueType(bindings) != XVALUE_ARRAY ||
            xrtValueCount(bindings) > UID_MAX_EVENTS)
            goto fail;
        n->binding_count = (int)xrtValueCount(bindings);
        for (j = 0; j < n->binding_count; ++j) {
            b = xrtValueArrayAt(bindings, j);
            if (!string_copy(get(b, "event"), n->bindings[j].event_id, UID_ID_CAPACITY) ||
                !*n->bindings[j].event_id ||
                !string_copy(get(b, "handler"), n->bindings[j].handler, UID_ID_CAPACITY) ||
                !uidIdentifierValid(n->bindings[j].handler))
                goto fail;
            for (h = 0; h < j; ++h)
                if (!strcmp(n->bindings[j].event_id, n->bindings[h].event_id))
                    goto fail;
        }
    }
    for (i = 0; i < temp.count; ++i) {
        const uid_control_desc *schema;
        n = &temp.nodes[i];
        if ((i == 0 && n->parent) || (i > 0 && !n->parent))
            goto fail;
        schema = uidFindControl(d->context, n->type);
        if (schema &&
            ((i == 0 && !(schema->flags & UID_ROOT)) || (i > 0 && (schema->flags & UID_ROOT))))
            goto fail;
        if (i == 0)
            continue;
        const char *slot = n->slot;
        n = uid_node(&temp, n->parent);
        if (!n || !uid_parent_slot_valid(&temp, n, slot))
            goto fail;
        schema = uidFindControl(d->context, n->type);
        if (schema && !(schema->flags & UID_CONTAINER))
            goto fail;
        parents = 0;
        for (; n; n = uid_node(&temp, n->parent))
            if (++parents > temp.count)
                goto fail;
    }
    for (i = 0; i < temp.count; ++i) {
        n = &temp.nodes[i];
        for (j = 0; j < n->property_count; ++j) {
            const uid_property_desc *schema =
                uidFindProperty(d->context, n->type, n->properties[j].id);
            if (schema && schema->validate) {
                ++d->context->callbacks;
                result = schema->validate(&temp, n->id, &n->properties[j].value, schema->user);
                --d->context->callbacks;
                if (result)
                    goto fail;
                result = UID_INVALID;
            }
        }
    }
    uid_clear_nodes(d);
    d->nodes = temp.nodes;
    d->count = temp.count;
    if (d->next_node < temp.next_node)
        d->next_node = temp.next_node;
    temp.nodes = NULL;
    temp.count = 0;
    xrtValueRelease(root);
    return UID_OK;
fail:
    uid_clear_nodes(&temp);
    if (root)
        xrtValueRelease(root);
    return result == UID_INVALID
               ? uid_fail(
                     d->context, result,
                     "Malformed document: check ids, names, tree, types, properties and limits")
               : result;
}

void uidBreadcrumbItemsClear(uid_breadcrumb_items *items)
{
    for (int i=0;i<items->count;++i) free((char*)items->items[i].sText);
    items->count=0;
}

int uidBreadcrumbItemsRead(const char *json,uid_breadcrumb_items *items)
{
    *items=(uid_breadcrumb_items){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=XUI_BREADCRUMB_MAX_ITEMS ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        const xvalue *row=xrtValueArrayAt(array,i);
        char text[UID_MAX_TEXT+1];
        xui_breadcrumb_item_t item={.bClickable=1};
        if (!string_copy(get(row,"text"),text,sizeof(text)) ||
            !style_flag(row,"clickable",&item.bClickable) ||
            !optional_style_int(row,"value",INT32_MIN,INT32_MAX,&item.iValue)) {
            result=UID_INVALID;
            break;
        }
        item.sText=uid_dup(text);
        if (!item.sText) { result=UID_ERROR; break; }
        items->items[items->count++]=item;
    }
    xrtValueRelease(array);
    if (result) uidBreadcrumbItemsClear(items);
    return result;
}

int uidBreadcrumbItemsGet(const uid_document *document,uid_id id,uid_breadcrumb_items *items)
{
    *items=(uid_breadcrumb_items){0};
    uid_value value;
    int result=uidGetProperty(document,id,"data.items",&value);
    return result ? result : uidBreadcrumbItemsRead(value.text,items);
}

int uidBreadcrumbItemsWrite(const uid_breadcrumb_items *items,char **out)
{
    *out=NULL;
    if (items->count<0 || items->count>XUI_BREADCRUMB_MAX_ITEMS) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<items->count;++i) {
        const xui_breadcrumb_item_t *item=&items->items[i];
        xvalue *row=xrtValueObject();
        if (!row || !item->sText ||
            !xrtValueObjectSetNew(row,(xstrview){"text",4},xrtValueString((xstrview){item->sText,strlen(item->sText)})) ||
            !xrtValueObjectSetNew(row,(xstrview){"clickable",9},xrtValueBool(item->bClickable!=0)) ||
            !xrtValueObjectSetNew(row,(xstrview){"value",5},xrtValueInt(item->iValue)) ||
            !xrtValueArrayAppend(array,row)) result=UID_ERROR;
        xrtValueRelease(row);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidColorPaletteRead(const char *json,uid_color_palette *palette)
{
    *palette=(uid_color_palette){0};
    xvalue *array=collection(json);
    if (!array) return UID_INVALID;
    size_t count=xrtValueCount(array);
    int result=count<=XUI_COLOR_PICKER_PALETTE_CAPACITY ? UID_OK : UID_LIMIT;
    for (size_t i=0;!result && i<count;++i) {
        int64 color;
        if (!xrtValueGetInt(xrtValueArrayAt(array,i),&color) || color<0 || color>UINT32_MAX) result=UID_INVALID;
        else palette->colors[palette->count++]=(uint32_t)color;
    }
    xrtValueRelease(array);
    return result;
}

int uidColorPaletteWrite(const uid_color_palette *palette,char **out)
{
    *out=NULL;
    if (palette->count<0 || palette->count>XUI_COLOR_PICKER_PALETTE_CAPACITY) return UID_LIMIT;
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    int result=UID_OK;
    for (int i=0;!result && i<palette->count;++i) {
        xvalue *color=xrtValueInt(palette->colors[i]);
        if (!color || !xrtValueArrayAppend(array,color)) result=UID_ERROR;
        xrtValueRelease(color);
    }
    if (!result && !(*out=serialize_collection(array))) result=UID_ERROR;
    xrtValueRelease(array);
    return result;
}

int uidColorPaletteGet(const uid_document *document,uid_id id,uid_color_palette *palette)
{
    uid_value value;
    int result=uidGetProperty(document,id,"data.palette",&value);
    return result ? result : uidColorPaletteRead(value.text,palette);
}

#include "designer/form_assets.h"
#include "designer/uid/uid_display_fields.h"
#include "designer/uid/uid_canvas.h"
#include "designer/uid/uid_bar.h"
#include "designer/uid/uid_button.h"
#include "designer/uid/uid_input_fields.h"
#include "designer/uid/uid_layout.h"
#include "designer/uid/uid_property_grid.h"
#include "designer/uid/uid_selection.h"
#include "platform/path.h"
#include "app_xrt.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static char* rebasePath(const char* from, const char* to, const char* source)
{
    char* absolute=xidePathResolve(from,source);
    char* relative=absolute ? xidePathRelative(to,absolute) : NULL;
    free(absolute);
    return relative;
}

static int rebasePages(uid_document* document, uid_id node, const char* from, const char* to, int* changed)
{
    uid_sections pages;
    int result=uidSectionsGet(document,node,UID_SECTION_TABS,&pages);
    int updated=0;
    for (int i=0; result==UID_OK && i<pages.count; ++i) {
        char** source=&pages.items[i].icon;
        if (!*source || xrtPathIsAbs(*source)) continue;
        char* relative=rebasePath(from,to,*source);
        if (!relative) { result=UID_ERROR; break; }
        if (strcmp(relative,*source)) {
            free(*source);
            *source=relative;
            updated=1;
        } else free(relative);
    }
    if (result==UID_OK && updated) {
        char* json=NULL;
        result=uidSectionsWrite(&pages,UID_SECTION_TABS,&json);
        if (result==UID_OK) result=uidSetProperty(document,node,"pages",uidArray(json));
        uidFree(json);
        if (result==UID_OK) *changed=1;
    }
    uidSectionsClear(&pages);
    return result;
}

static int rebaseSource(uid_document* document, uid_id node, const char* key, const char* from, const char* to, int* changed)
{
    uid_value source;
    int result=uidGetProperty(document,node,key,&source);
    if (result!=UID_OK || !*source.text || xrtPathIsAbs(source.text)) return result;
    char* relative=rebasePath(from,to,source.text);
    if (!relative) return UID_ERROR;
    if (strcmp(relative,source.text)) {
        result=uidSetProperty(document,node,key,uidString(relative));
        if (result==UID_OK) *changed=1;
    }
    free(relative);
    return result;
}

static int rebaseCanvas(uid_document* document, uid_id node, const char* from, const char* to, int* changed)
{
    uid_value value;
    int result=uidGetProperty(document,node,"data.commands",&value);
    if (result!=UID_OK) return result;
    uid_canvas_commands commands;
    if ((result=uidCanvasCommandsRead(value.text,&commands))!=UID_OK) return result;
    int updated=0;
    for (int i=0;result==UID_OK && i<commands.count;++i) {
        char** source=&commands.items[i].source;
        if (!*source || xrtPathIsAbs(*source)) continue;
        char* relative=rebasePath(from,to,*source);
        if (!relative) { result=UID_ERROR; break; }
        if (strcmp(relative,*source)) {
            free(*source);
            *source=relative;
            updated=1;
        } else free(relative);
    }
    if (result==UID_OK && updated) {
        char* json=NULL;
        result=uidCanvasCommandsWrite(&commands,&json);
        if (result==UID_OK) result=uidSetProperty(document,node,"data.commands",uidArray(json));
        uidFree(json);
        if (result==UID_OK) *changed=1;
    }
    uidCanvasCommandsClear(&commands);
    return result;
}

static int rebaseToolbar(uid_document* document, uid_id node, const char* from, const char* to, int* changed)
{
    uid_value value;
    int result=uidGetProperty(document,node,"data.items",&value);
    if (result) return result;
    uid_bar_items items;
    if ((result=uidBarItemsRead(value.text,UID_BAR_TOOLBAR,&items))) return result;
    int updated=0;
    for (int i=0;!result && i<items.count;++i) {
        char** icon=&items.items[i].icon;
        if (!*icon || xrtPathIsAbs(*icon)) continue;
        char* relative=rebasePath(from,to,*icon);
        if (!relative) { result=UID_ERROR; break; }
        if (strcmp(relative,*icon)) {
            free(*icon);
            *icon=relative;
            updated=1;
        } else free(relative);
    }
    if (!result && updated) {
        char* json=NULL;
        result=uidBarItemsWrite(&items,UID_BAR_TOOLBAR,&json);
        if (!result) result=uidSetProperty(document,node,"data.items",uidArray(json));
        uidFree(json);
        if (!result) *changed=1;
    }
    uidBarItemsClear(&items);
    return result;
}

static int rebaseInventory(uid_document *document,uid_id node,const char *from,const char *to,int *changed)
{
    uid_value value;
    int result=uidGetProperty(document,node,"data.slots",&value);
    if (result) return result;
    uid_inventory_rows rows={0};
    result=uidInventoryRead(value.text,&rows);
    int updated=0;
    for (int i=0;!result && i<rows.count;++i) {
        char **icon=&rows.items[i].icon;
        if (!*icon || xrtPathIsAbs(*icon)) continue;
        char *relative=rebasePath(from,to,*icon);
        if (!relative) { result=UID_ERROR; break; }
        if (strcmp(relative,*icon)) {
            free(*icon);
            *icon=relative;
            updated=1;
        } else free(relative);
    }
    if (!result && updated) {
        char *json=NULL;
        result=uidInventoryWrite(&rows,&json);
        if (!result) result=uidSetProperty(document,node,"data.slots",uidArray(json));
        uidFree(json);
        if (!result) *changed=1;
    }
    uidInventoryClear(&rows);
    return result;
}

static int rebaseButton(uid_document *document,uid_id node,const char *from,const char *to,int *changed)
{
    int result=rebaseSource(document,node,"data.iconSource",from,to,changed);
    if (!result) result=rebaseSource(document,node,"data.badgeSource",from,to,changed);
    if (result) return result;
    uid_button_patches patches;
    result=uidButtonPatchesGet(document,node,&patches);
    int updated=0;
    for (int i=0;!result && i<UID_BUTTON_STATES;++i) {
        char **source=&patches.items[i].source;
        if (!*source || !**source || xrtPathIsAbs(*source)) continue;
        char *relative=rebasePath(from,to,*source);
        if (!relative) { result=UID_ERROR; break; }
        if (strcmp(relative,*source)) {
            free(*source);
            *source=relative;
            updated=1;
        } else free(relative);
    }
    if (!result && updated) {
        char *json=NULL;
        result=uidButtonPatchesWrite(&patches,&json);
        if (!result) result=uidSetProperty(document,node,"data.statePatches",uidArray(json));
        uidFree(json);
        if (!result) *changed=1;
    }
    uidButtonPatchesClear(&patches);
    return result;
}

static int rebaseInputDecorations(uid_document *document,uid_id node,const char *from,const char *to,int *changed)
{
    if (!uidLayoutHas(document,node,"data.decorations")) return UID_OK;
    uid_input_decorations decorations;
    int result=uidInputDecorationsGet(document,node,&decorations);
    int updated=0;
    for (int i=0;!result && i<decorations.count;++i) {
        char **source=&decorations.rows[i].source;
        if (!*source || !**source || xrtPathIsAbs(*source)) continue;
        char *relative=rebasePath(from,to,*source);
        if (!relative) { result=UID_ERROR; break; }
        if (strcmp(relative,*source)) {
            free(*source);
            *source=relative;
            updated=1;
        } else free(relative);
    }
    if (!result && updated) {
        char *json=NULL;
        result=uidInputDecorationsWrite(&decorations,&json);
        if (!result) result=uidSetProperty(document,node,"data.decorations",uidArray(json));
        uidFree(json);
        if (!result) *changed=1;
    }
    uidInputDecorationsClear(&decorations);
    return result;
}

static int assetKind(int kind)
{
    return kind==UID_COLUMN_FILE || kind==UID_COLUMN_IMAGE;
}

static int hasReferenceScheme(const char *source)
{
    const unsigned char *next=(const unsigned char*)source;
    if (!isalpha(*next)) return 0;
    do { ++next; } while (isalnum(*next) || *next=='+' || *next=='-' || *next=='.');
    return *next==':';
}

static int rebaseAssetValue(const char *source,const char *from,const char *to,size_t limit,char **out)
{
    *out=NULL;
    if (!source || !*source || xrtPathIsAbs(source) || hasReferenceScheme(source)) return UID_OK;
    char *absolute=xidePathResolve(from,source);
    if (!absolute) return UID_ERROR;
    /* File and image cells can also carry application-defined values. */
    if (!xidePathExists(absolute) || xidePathIsDirectory(absolute)) { free(absolute); return UID_OK; }
    char *relative=xidePathRelative(to,absolute);
    free(absolute);
    if (!relative) return UID_ERROR;
    if (strlen(relative)>limit) { free(relative); return UID_LIMIT; }
    if (strcmp(relative,source)) *out=relative;
    else free(relative);
    return UID_OK;
}

static int rebaseTableRows(uid_document *document,uid_id node,const char *from,const char *to,int *changed)
{
    if (!uidLayoutHas(document,node,"rows")) return UID_OK;
    uid_table_columns columns={0};
    uid_table_styles styles={0};
    uid_table_rows *rows=calloc(1,sizeof(*rows));
    if (!rows) return UID_ERROR;
    uid_value value;
    int result=uidGetProperty(document,node,"columns",&value);
    if (!result) result=uidTableColumnsRead(value.text,&columns);
    if (!result) result=uidGetProperty(document,node,"cellStyles",&value);
    if (!result) result=uidTableStylesRead(value.text,1,&styles);
    if (!result) result=uidGetProperty(document,node,"rows",&value);
    if (!result) result=uidTableRowsRead(value.text,rows);
    int updated=0;
    for (int i=0;!result && i<rows->count;++i) {
        uid_table_row *row=&rows->items[i];
        for (int j=0;!result && j<row->count;++j) {
            uid_table_cell *cell=&row->cells[j];
            int column=0;
            while (column<columns.count && columns.items[column].id!=cell->column) ++column;
            if (column==columns.count) continue;
            const uid_table_style *style=uidTableStyleFind(&styles,row->id,cell->column);
            int kind=style && style->type>=0 ? style->type : columns.items[column].type;
            if (!assetKind(kind)) continue;
            char *relative;
            result=rebaseAssetValue(cell->text,from,to,UID_MAX_TEXT,&relative);
            if (relative) {
                free(cell->text);
                cell->text=relative;
                updated=1;
            }
        }
    }
    if (!result && updated) {
        char *json=NULL;
        result=uidTableRowsWrite(rows,&json);
        if (!result) result=uidSetProperty(document,node,"rows",uidArray(json));
        uidFree(json);
        if (!result) *changed=1;
    }
    uidTableRowsClear(rows);
    free(rows);
    uidTableStylesClear(&styles);
    uidTableColumnsClear(&columns);
    return result;
}

static int rebaseGridProperties(uid_document *document,uid_id node,const char *from,const char *to,int *changed)
{
    if (!uidLayoutHas(document,node,"data.properties")) return UID_OK;
    uid_grid_data *data;
    int result=uidGridDataGet(document,node,&data);
    if (result) return result;
    int updated=0;
    for (int i=0;!result && i<data->property_count;++i) {
        uid_grid_property *property=&data->properties[i];
        if (!assetKind(property->type)) continue;
        char *paths[]={property->value,property->initial};
        for (size_t j=0;!result && j<sizeof(paths)/sizeof(*paths);++j) {
            char *relative;
            result=rebaseAssetValue(paths[j],from,to,sizeof(property->value)-1,&relative);
            if (relative) {
                strcpy(paths[j],relative);
                free(relative);
                updated=1;
            }
        }
    }
    if (!result && updated) {
        char *json=NULL;
        result=uidGridDataWrite(data,&json);
        if (!result) result=uidSetProperty(document,node,"data.properties",uidArray(json));
        uidFree(json);
        if (!result) *changed=1;
    }
    uidGridDataDestroy(data);
    return result;
}

int xideFormRebaseAssets(uid_document* document, const char* from, const char* to, int* changed)
{
    *changed=0;
    if (!from || !to) return UID_OK;
    char* fromDir=xidePathDirectory(from);
    char* toDir=xidePathDirectory(to);
    int result=fromDir && toDir ? UID_OK : UID_ERROR;
    if (result==UID_OK && !xidePathLexicalEqual(fromDir,toDir)) {
        for (int i=0; result==UID_OK && i<uidNodeCount(document); ++i) {
            uid_node_info node;
            result=uidNodeAt(document,i,&node);
            int selection=result==UID_OK ? uidSelectionKind(node.type) : 0;
            uid_value font;
            if (result==UID_OK && uidGetProperty(document,node.id,"font.path",&font)==UID_OK && *font.text)
                result=rebaseSource(document,node.id,"font.path",fromDir,toDir,changed);
            if (result==UID_OK && !strcmp(node.type,"xui.button"))
                result=rebaseButton(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && uidInputKind(node.type)==UID_INPUT_SINGLE)
                result=rebaseInputDecorations(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.tabs"))
                result=rebasePages(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && (!strcmp(node.type,"xui.window") || !strcmp(node.type,"xui.panel") ||
                !strcmp(node.type,"xui.qrCode") || !strcmp(node.type,"xui.msgTip") || !strcmp(node.type,"xui.msgBox")))
                result=rebaseSource(document,node.id,"data.iconSource",fromDir,toDir,changed);
            else if (result==UID_OK && selection && selection!=UID_SELECTION_CARD)
                result=rebaseSource(document,node.id,"data.indicatorSource",fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.messageList"))
                result=rebaseSource(document,node.id,"data.sourcePath",fromDir,toDir,changed);
            else if (result==UID_OK && (!strcmp(node.type,"xui.tableView") || !strcmp(node.type,"xui.tableGrid")))
                result=rebaseTableRows(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.propertyGrid"))
                result=rebaseGridProperties(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.breadcrumb"))
                result=rebaseSource(document,node.id,uidArtworkFields(UID_ARTWORK_BREADCRUMB)->source,fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.image"))
                result=rebaseSource(document,node.id,uidArtworkFields(UID_ARTWORK_IMAGE)->source,fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.canvas"))
                result=rebaseCanvas(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.virtualJoystick")) {
                for (int part=UID_ARTWORK_JOYSTICK_BASE;!result && part<=UID_ARTWORK_JOYSTICK_RIPPLE;++part)
                    result=rebaseSource(document,node.id,uidArtworkFields(part)->source,fromDir,toDir,changed);
            } else if (result==UID_OK && !strcmp(node.type,"xui.inventoryGrid"))
                result=rebaseInventory(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && uidBarKind(node.type)==UID_BAR_TOOLBAR)
                result=rebaseToolbar(document,node.id,fromDir,toDir,changed);
            else if (result==UID_OK && !strcmp(node.type,"xui.progress")) {
                result=rebaseSource(document,node.id,uidArtworkFields(UID_ARTWORK_TRACK)->source,fromDir,toDir,changed);
                if (result==UID_OK)
                    result=rebaseSource(document,node.id,uidArtworkFields(UID_ARTWORK_FILL)->source,fromDir,toDir,changed);
            }
        }
    }
    free(fromDir);
    free(toDir);
    return result;
}

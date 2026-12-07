#include "uid_file_dialog.h"
#include "uid_internal.h"
#include <math.h>
#include <string.h>

uid_file_dialog_style uidFileDialogStyle(const uid_document *document,uid_id id)
{
#define METRIC(FIELD,KEY,LABEL,DEFAULT,MIN,MAX) .FIELD=(float)uid_num(document,id,KEY,DEFAULT),
#define COLOR(FIELD,KEY,LABEL,DEFAULT) .FIELD=(uint32_t)uid_num(document,id,KEY,DEFAULT),
    return (uid_file_dialog_style){
        UID_FILE_DIALOG_METRICS(METRIC)
        .colors={UID_FILE_DIALOG_COLORS(COLOR)},
        .title=uid_text(document,id,"text.title",UID_FILE_DIALOG_TITLE),
        .directory=uid_text(document,id,"text.initialDir","."),
        .name=uid_text(document,id,"text.fileName",""),
        .mode=(int)uid_num(document,id,"behavior.mode",1),
        .showRoots=uid_num(document,id,"behavior.showRoots",1)!=0,
        .pathEdit=uid_num(document,id,"behavior.pathEditMode",0)!=0,
        .modal=uid_num(document,id,"behavior.modal",1)!=0,
        .selectedFilter=(int)uid_num(document,id,"data.selectedFilter",0),
        .hoverEntry=(int)uid_num(document,id,"data.hoverEntry",1)};
#undef COLOR
#undef METRIC
}

typedef struct uid_file_preview_layout {
    xui_rect_t outer, chrome, client, path, roots, entries, name, filter, buttons[4];
    int row, inset, kind, nameWidth, sizeWidth;
} uid_file_preview_layout;

static xui_rect_t preview_rect(int x,int y,int w,int h)
{
    return (xui_rect_t){x,y,w>0 ? w : 0,h>0 ? h : 0};
}

static uid_file_preview_layout preview_layout(xui_rect_t bounds,const uid_file_dialog_style *style)
{
    uid_file_preview_layout layout={0};
    int margin=style->modal ? 4 : 0;
    int x=bounds.fX+margin,y=bounds.fY+margin,w=bounds.fW-2*margin,h=bounds.fH-2*margin;
    float scale=fmaxf(0.35f,fminf((float)w/style->width,(float)h/style->height));
    int chrome=(int)fminf(30,h*0.22f);
    int pad=(int)fminf(style->padding*scale,fminf(w*0.12f,h*0.10f));
    int toolbar=(int)fminf(h*0.24f,fmaxf(20,style->toolbar*scale));
    int footer=(int)fminf(h*0.32f,fmaxf(42,style->footer*scale));
    int sidebar=style->showRoots ? (int)fminf(w*0.35f,style->sidebar*scale) : 0;
    int gap=(int)fminf(w*0.05f,style->buttonGap*scale);
    int button=(int)fminf(w*0.23f,fmaxf(25,style->buttonWidth*scale));
    int buttonH=(int)fminf(footer/2,fmaxf(16,style->buttonHeight*scale));
    int contentW=w-2*pad, top=y+chrome+pad, bottom=y+h-pad;
    int listY=top+toolbar+gap,listH=bottom-footer-gap-listY;
    int entryX=x+pad+(sidebar>0 ? sidebar+gap : 0), entryW=x+w-pad-entryX;
    layout.outer=preview_rect(x,y,w,h);
    layout.chrome=preview_rect(x,y,w,chrome);
    layout.client=preview_rect(x+1,y+chrome,w-2,h-chrome-1);
    layout.inset=(int)fmaxf(3,scale*7);
    layout.row=(int)fmaxf(16,style->row*scale);
    layout.kind=(int)fminf(entryW*0.18f,52*scale);
    layout.sizeWidth=(int)fminf(entryW*0.20f,90*scale);
    layout.nameWidth=(int)fmaxf(0,entryW-layout.kind-layout.sizeWidth*2);
    layout.buttons[UID_FILE_UP]=preview_rect(x+pad,top,button,toolbar);
    layout.buttons[UID_FILE_REFRESH]=preview_rect(x+pad+button+gap,top,button,toolbar);
    int pathX=x+pad+2*(button+gap);
    layout.path=preview_rect(pathX,top,x+w-pad-pathX,toolbar);
    layout.roots=preview_rect(x+pad,listY,sidebar,listH);
    layout.entries=preview_rect(entryX,listY,entryW,listH);
    int fieldsY=bottom-footer;
    int filterW=style->mode==XUI_FILE_DIALOG_MODE_SELECT_FOLDER ? 0 : contentW*2/5;
    layout.name=preview_rect(x+pad,fieldsY,contentW-filterW-(filterW ? gap : 0),footer/2);
    layout.filter=preview_rect(x+w-pad-filterW,fieldsY,filterW,footer/2);
    layout.buttons[UID_FILE_OK]=preview_rect(x+w-pad-2*button-gap,bottom-buttonH,button,buttonH);
    layout.buttons[UID_FILE_CANCEL]=preview_rect(x+w-pad-button,bottom-buttonH,button,buttonH);
    return layout;
}

static int contains(xui_rect_t rect,float x,float y)
{
    return x>=rect.fX && x<rect.fX+rect.fW && y>=rect.fY && y<rect.fY+rect.fH;
}

static xui_rect_t visible_row(xui_rect_t list,int row,int height)
{
    if (row<0 || row>=list.fH/height) return (xui_rect_t){0};
    return preview_rect(list.fX,list.fY+row*height,list.fW,height);
}

static int field_label_width(xui_rect_t field,const char *label)
{
    return (int)fminf(field.fW*0.40f,10+strlen(label)*8);
}

static int filter_index(const uid_file_rows *filters,int selected)
{
    if (!filters->count) return -1;
    return selected>=0 && selected<filters->count ? selected : 0;
}

int uidFileDialogHit(xui_rect_t bounds,const uid_file_dialog_style *style,const uid_file_data *data,
                     float x,float y,int *part,int *index)
{
    if (bounds.fW<50 || bounds.fH<48) return 0;
    uid_file_preview_layout layout=preview_layout(bounds,style);
    if (contains(layout.filter,x,y)) {
        const char *label=uidFileDialogCaption(data,UID_FILE_TYPE,style->mode);
        if (x<layout.filter.fX+field_label_width(layout.filter,label)) {
            *part=UID_FILE_CAPTIONS;
            *index=UID_FILE_TYPE;
        } else {
            *part=UID_FILE_FILTERS;
            *index=filter_index(&data->parts[UID_FILE_FILTERS],style->selectedFilter);
        }
        return 1;
    }
    for (int i=0;i<4;++i) if (contains(layout.buttons[i],x,y)) {
        *part=UID_FILE_CAPTIONS;
        *index=i;
        return 1;
    }
    int path=contains(layout.path,x,y);
    if (path || contains(layout.name,x,y)) {
        int caption=path ? UID_FILE_PATH : style->mode==XUI_FILE_DIALOG_MODE_SELECT_FOLDER ? UID_FILE_FOLDER : UID_FILE_NAME;
        xui_rect_t field=path ? layout.path : layout.name;
        const char *label=uidFileDialogCaption(data,caption,style->mode);
        if (x<field.fX+field_label_width(field,label)) {
            *part=UID_FILE_CAPTIONS;
            *index=caption;
        } else {
            *part=path ? UID_FILE_INITIAL_DIR : UID_FILE_INITIAL_NAME;
            *index=-1;
        }
        return 1;
    }
    if (contains(layout.roots,x,y)) {
        *part=UID_FILE_ROOTS;
        *index=(int)(y-layout.roots.fY)/layout.row;
        if (!contains(visible_row(layout.roots,*index,layout.row),x,y)) return 0;
    } else if (contains(layout.entries,x,y)) {
        *part=UID_FILE_ENTRIES;
        *index=(int)(y-layout.entries.fY)/layout.row-1;
        if (!contains(visible_row(layout.entries,*index+1,layout.row),x,y)) return 0;
    } else return 0;
    return *index>=0 && *index<data->parts[*part].count;
}

typedef struct file_dialog_paint {
    xui_proxy_t proxy;
    xui_draw_context draw;
    xui_font font;
    int result;
} file_dialog_paint;

static void box(file_dialog_paint *p,xui_rect_t rect,uint32_t fill,uint32_t border)
{
    if (p->result || rect.fW<=0 || rect.fH<=0) return;
    if (fill&0xffu) p->result=p->proxy.drawRectFill(&p->proxy,p->draw,rect,fill);
    if (!p->result && (border&0xffu)) p->result=p->proxy.drawRectStroke(&p->proxy,p->draw,rect,1,border);
}

static void text(file_dialog_paint *p,xui_rect_t rect,const char *caption,uint32_t color,int inset)
{
    if (p->result || !p->font || !caption || !*caption || rect.fW<=inset*2 || rect.fH<=0) return;
    rect.fX+=inset;
    rect.fW-=inset*2;
    const xui_text_item_t item={.iSize=sizeof(item),.pFont=p->font,.sText=caption,.iTextSize=-1,.iFlags=XUI_TEXT_SHAPE_DEFAULT};
    p->result=p->proxy.drawText(&p->proxy,p->draw,&item,rect,color,
        (inset ? XUI_TEXT_ALIGN_LEFT : XUI_TEXT_ALIGN_CENTER)|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP);
}

static const char *kind_text(const char *kind)
{
    if (!kind || !_stricmp(kind,"file")) return "FILE";
    if (!_stricmp(kind,"dir") || !_stricmp(kind,"directory") || !_stricmp(kind,"folder")) return "DIR";
    if (!_stricmp(kind,"image")) return "IMG";
    if (!_stricmp(kind,"script")) return "SRC";
    if (!_stricmp(kind,"doc") || !_stricmp(kind,"document")) return "DOC";
    return kind;
}

static void entry_row(file_dialog_paint *p,uid_file_preview_layout layout,int row,const uid_file_row *entry,
                      const uid_file_dialog_style *style)
{
    xui_rect_t area=visible_row(layout.entries,row,layout.row);
    if (!area.fH) return;
    uint32_t fill=row==0 ? style->colors.header : entry->selected ? style->colors.selected :
        row-1==style->hoverEntry ? style->colors.hover : 0;
    box(p,area,fill,0);
    const char *const captions[]={row ? kind_text(entry->detail) : "类型",row ? entry->text : "名称",
        row ? entry->size : "大小",row ? entry->modified : "修改时间"};
    const int widths[]={layout.kind,layout.nameWidth,layout.sizeWidth,layout.sizeWidth};
    for (int i=0;i<4;++i) {
        uint32_t color=row==0 ? style->colors.muted : !entry->enabled ? style->colors.disabledText :
            i==1 ? style->colors.text : style->colors.muted;
        area.fW=widths[i];
        text(p,area,captions[i],color,layout.inset);
        area.fX+=area.fW;
    }
}

static void field(file_dialog_paint *p,xui_rect_t rect,const char *label,const char *value,int inset,
                  uint32_t color,uint32_t fill,const uid_file_dialog_style *style)
{
    box(p,rect,fill,style->colors.border);
    int labelWidth=field_label_width(rect,label);
    text(p,preview_rect(rect.fX,rect.fY,labelWidth,rect.fH),label,style->colors.muted,inset);
    text(p,preview_rect(rect.fX+labelWidth,rect.fY,rect.fW-labelWidth,rect.fH),value,color,inset);
}

int uidFileDialogPaint(xui_widget widget,xui_draw_context draw,xui_font font,const uid_file_dialog_style *style,
                       const uid_file_data *data)
{
    file_dialog_paint p={.draw=draw,.font=font};
    if (xuiGetProxy(xuiWidgetGetContext(widget),&p.proxy)!=XUI_OK ||
        !p.proxy.drawText || !p.proxy.drawRectFill || !p.proxy.drawRectStroke) return UID_OK;
    xui_rect_t bounds=xuiWidgetGetContentRect(widget);
    if (bounds.fW<50 || bounds.fH<48) return UID_OK;
    uid_file_preview_layout layout=preview_layout(bounds,style);
    box(&p,bounds,style->colors.background,0);
    box(&p,layout.client,style->colors.client,0);
    box(&p,layout.chrome,style->colors.header,0);
    text(&p,layout.chrome,style->title,style->colors.text,layout.inset);
    box(&p,layout.outer,0,style->colors.border);
    box(&p,layout.roots,style->colors.sidebar,style->colors.border);
    box(&p,layout.entries,style->colors.list,style->colors.border);
    const uid_file_rows *roots=&data->parts[UID_FILE_ROOTS],*entries=&data->parts[UID_FILE_ENTRIES];
    const char *directory=style->directory;
    if (!*directory || !strcmp(directory,".")) {
        for (int i=0;i<roots->count;++i) {
            const uid_file_row *row=&roots->items[i];
            if (row->selected && row->enabled && row->detail) { directory=row->detail; break; }
        }
    }
    for (int i=0;i<roots->count;++i) {
        const uid_file_row *row=&roots->items[i];
        xui_rect_t rect=visible_row(layout.roots,i,layout.row);
        if (!rect.fW || !rect.fH) break;
        if (row->selected) box(&p,rect,style->colors.selected,0);
        text(&p,rect,row->text,row->enabled ? style->colors.text : style->colors.disabledText,layout.inset);
    }
    entry_row(&p,layout,0,NULL,style);
    const char *name=style->name;
    for (int i=0;i<entries->count;++i) {
        const uid_file_row *row=&entries->items[i];
        entry_row(&p,layout,i+1,row,style);
        if (!*name && row->selected) name=row->text;
    }
    for (int i=0;i<4;++i) {
        box(&p,layout.buttons[i],style->colors.button,style->colors.border);
        text(&p,layout.buttons[i],uidFileDialogCaption(data,i,style->mode),style->colors.text,0);
    }
    const uid_file_rows *filters=&data->parts[UID_FILE_FILTERS];
    int selected=filter_index(filters,style->selectedFilter);
    const char *filter=selected>=0 ? filters->items[selected].text : "All Files (*.*)";
    int nameIndex=style->mode==XUI_FILE_DIALOG_MODE_SELECT_FOLDER ? UID_FILE_FOLDER : UID_FILE_NAME;
    field(&p,layout.path,uidFileDialogCaption(data,UID_FILE_PATH,style->mode),directory,layout.inset,
          style->pathEdit ? style->colors.text : style->colors.muted,
          style->pathEdit ? style->colors.input : style->colors.header,style);
    field(&p,layout.name,uidFileDialogCaption(data,nameIndex,style->mode),name,layout.inset,
          style->colors.text,style->colors.input,style);
    field(&p,layout.filter,uidFileDialogCaption(data,UID_FILE_TYPE,style->mode),filter,layout.inset,
          style->colors.text,style->colors.input,style);
    return p.result;
}

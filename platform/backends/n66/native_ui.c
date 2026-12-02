/* N66 LVGL v8/RGB565 adapter. Font inheritance and card construction reuse
 * the N67/Canopus v8 implementation; exact entries live in firmware.h. */
#include <stdint.h>
#include "firmware.h"
#include "layout.h"
#include "../n67/style_map.h"
#define FN(a,t) ((t)(uintptr_t)(a))
static void raw(void *o,unsigned p,unsigned v,unsigned s)
{if(o)FN(FW_RAW_STYLE_PROP,void (*)(void *,unsigned,unsigned,unsigned))(o,p,v,s);}
static unsigned color(unsigned rgb)
{return ((rgb>>8)&0xf800u)|((rgb>>5)&0x7e0u)|((rgb>>3)&0x1fu);}
void *tt_n66_font(int pixels)
{
    static void *fonts[4];
    static const int sizes[]={16,18,20,24};
    if(pixels<=0)return 0;
    unsigned slot=pixels<=18?0:pixels<=22?1:pixels<=28?2:3;
    if(!fonts[slot])fonts[slot]=FN(FW_FONT_CREATE,void *(*)(const char *,int16_t,int16_t))("MiSans-Regular",sizes[slot],0);
    return fonts[slot];
}
void tt_n66_text_font(void *o,void *f,unsigned s){if(f)raw(o,87,(uintptr_t)f,s);}
void *tt_n66_style_font(uint32_t style){(void)style;return tt_n66_font(22);}
void *tt_n66_label(void *parent)
{
    if(!parent)return 0;
    void *font=tt_n66_font(22);
    if(!font)return 0;
    tt_n66_text_font(parent,font,0);
    void *label=FN(FW_RAW_LABEL_CREATE,void *(*)(void *))(parent);
    tt_n66_text_font(label,font,0);
    return label;
}
void tt_n66_style_prop(void *o,unsigned p,unsigned v,unsigned s)
{
    unsigned target,kind;
    if(n67_map_p67_style(p,&target,&kind))return;
    if(kind==2)v=color(((v&255u)<<16)|(v&0xff00u)|((v>>16)&255u));
    raw(o,target,v,s);
}
void tt_n66_bg_color(void *o,unsigned rgb,unsigned selector)
{raw(o,32,color(rgb),selector);}
int tt_n66_style_apply(void *o,unsigned style,unsigned part,unsigned state)
{
    (void)style;(void)part;
    tt_n66_text_font(o,tt_n66_font(24),state);
    return 0;
}
static void unpad(void *o)
{
    for(unsigned p=16;p<=19;p++)raw(o,p,0,0);
    raw(o,50,0,0);
}
static void lock_card(void *o)
{
    /* Cards stay fixed, but v8 needs a vertical scroll chain to reach the
     * containing viewport when a drag starts on the card or its text. */
    FN(FW_LV_OBJ_CLEAR_FLAG,void (*)(void *,unsigned))(o,FW_OBJ_FLAG_SCROLLABLE|FW_OBJ_FLAG_SCROLL_ELASTIC|FW_OBJ_FLAG_SCROLL_CHAIN);
    FN(FW_LV_OBJ_ADD_FLAG,void (*)(void *,unsigned))(o,FW_OBJ_FLAG_SCROLL_CHAIN_VER);
    FN(FW_LV_OBJ_SET_SCROLL_DIR,void (*)(void *,unsigned))(o,0);
}
void *tt_n66_content(void *parent)
{
    if(!parent)return 0;
    tt_n66_text_font(parent,tt_n66_font(22),0);
    void *o=FN(FW_LV_OBJ_CREATE,void *(*)(void *))(parent);
    if(!o)return 0;
    unpad(o);raw(o,33,0,0);raw(o,11,0,0);
    raw(o,16,TT_CARD_TOP,0);raw(o,17,32,0);
    FN(FW_LV_OBJ_ADD_FLAG,void (*)(void *,unsigned))(o,FW_OBJ_FLAG_SCROLLABLE|FW_OBJ_FLAG_CLICKABLE);
    FN(FW_LV_OBJ_SET_SCROLLBAR_MODE,void (*)(void *,unsigned))(o,FW_SCROLLBAR_OFF);
    FN(FW_LV_OBJ_SET_SCROLL_DIR,void (*)(void *,unsigned))(o,FW_DIR_VER);
    FN(FW_LV_OBJ_CLEAR_FLAG,void (*)(void *,unsigned))(o,FW_OBJ_FLAG_SCROLL_ELASTIC|FW_OBJ_FLAG_SCROLL_CHAIN);
    return o;
}
void *tt_n66_row(void *parent,const char *title,const char *value,uint8_t trailing)
{
    (void)trailing;
    if(!parent)return 0;
    void *o=FN(FW_LV_OBJ_CREATE,void *(*)(void *))(parent);
    if(!o)return 0;
    unpad(o);raw(o,11,12,0);raw(o,32,color(0x242424),0);raw(o,33,255,0);
    FN(FW_LVX_OBJECT_SET_SIZE,void (*)(void *,int,int))(o,TT_ROW_WIDTH,value?TT_ROW_HEIGHT:TT_ROW_HEIGHT_COMPACT);
    lock_card(o);
    FN(FW_LV_OBJ_ADD_FLAG,void (*)(void *,unsigned))(o,FW_OBJ_FLAG_CLICKABLE);
    const char *texts[]={title,value};
    for(unsigned i=0;i<2;i++)if(texts[i]){
        void *l=tt_n66_label(o);
        if(!l)continue;
        tt_n66_text_font(l,tt_n66_font(i?18:24),0);
        FN(FW_LVX_LABEL_SET_TEXT,void (*)(void *,const char *))(l,texts[i]);
        raw(l,1,TT_ROW_WIDTH-16,0);raw(l,85,color(i?0xa0a0a0:0xffffff),0);
        lock_card(l);
        FN(FW_LV_OBJ_CLEAR_FLAG,void (*)(void *,unsigned))(l,FW_OBJ_FLAG_CLICKABLE);
        FN(FW_LVX_OBJECT_ALIGN,void (*)(void *,unsigned,int,int))(l,1,8,i?56:10);
    }
    return o;
}
unsigned tt_n66_event_code(unsigned event)
{return event?(*(const uint8_t *)(uintptr_t)(event+8)&0x7fu):0;}
unsigned tt_n66_event_user_data(unsigned event)
{return event?*(const uint32_t *)(uintptr_t)(event+12):0;}
int tt_n66_back(void)
{FN(FW_PAGE_FINISH,void (*)(unsigned))(0);return 0;}
void tt_n66_width(void *o,int width){raw(o,1,(unsigned)width,0);}

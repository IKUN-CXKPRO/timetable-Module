/* N67 LVGL v8 ABI adapter for the shared 10 Pro pages.
 * Font inheritance and v8 style handling follow Canopus's v8 Manager;
 * property mapping follows Minecraft's N67 style bridge (AGPL-3.0-only).
 */
#include <stdint.h>
#include "firmware.h"
#include "style_map.h"
#define FN(a,t) ((t)(uintptr_t)(a))
#define STYLE_RAW UINT32_C(0x0c242e8b)
static void raw(void *o,unsigned p,unsigned v,unsigned s)
{ FN(STYLE_RAW,void (*)(void *,unsigned,unsigned,unsigned))(o,p,v,s); }
void *tt_n67_font(int pixels)
{
    static void *fonts[4];
    static const int sizes[]={18,22,24,32};
    if(pixels<=0)return 0;
    unsigned slot=pixels<=20?0:pixels<=22?1:pixels<=28?2:3;
    if(!fonts[slot])fonts[slot]=FN(0x0c2665f1,void *(*)(const char *,int16_t,int16_t))("MiSans-Regular",sizes[slot],0);
    return fonts[slot];
}
void tt_n67_text_font(void *o,void *f,unsigned s){if(o&&f)raw(o,87,(uintptr_t)f,s);}
void *tt_n67_style_font(uint32_t style){(void)style;return tt_n67_font(22);}
void *tt_n67_label(void *parent)
{
    if(!parent)return 0;
    void *font=tt_n67_font(22);
    if(!font)return 0; /* v8 label construction requires an inherited font. */
    tt_n67_text_font(parent,font,0);
    void *label=FN(0x0c25ebbd,void *(*)(void *))(parent);
    tt_n67_text_font(label,font,0);
    return label;
}
void tt_n67_style_prop(void *o,unsigned p,unsigned v,unsigned s)
{
    unsigned target,kind;
    if(n67_map_p67_style(p,&target,&kind))return;
    if(kind==2)v=0xff000000u|((v&255u)<<16)|(v&0xff00u)|((v>>16)&255u);
    raw(o,target,v,s);
}
void tt_n67_bg_color(void *o,unsigned rgb,unsigned selector)
{if(o)raw(o,32,0xff000000u|(rgb&0xffffffu),selector);}
int tt_n67_style_apply(void *o,unsigned style,unsigned part,unsigned state)
{
    (void)part;
    /* N67's native zoom picker uses the same compact three-row treatment as
     * 10 Pro.  The old adapter inherited a 32 px manager font, making the
     * wheel rows too tall and pushing the masks out of alignment. */
    tt_n67_text_font(o,tt_n67_font(24),state);
    if (style==1) {
        raw(o,85,0xffffffffu,state);
        raw(o,86,255u,state);
        raw(o,91,2u,state);
    }
    return 0;
}
static void unpad(void *o)
{
    for(unsigned p=16;p<=19;p++)raw(o,p,0,0);
    raw(o,50,0,0);
}
void *tt_n67_content(void *parent)
{
    if(!parent)return 0;
    void *o=FN(FW_LV_OBJ_CREATE,void *(*)(void *))(parent);
    if(!o)return 0;
    unpad(o);raw(o,33,0,0);raw(o,11,0,0);
    raw(o,16,8,0);raw(o,17,32,0);
    FN(FW_LV_OBJ_SET_SCROLLBAR_MODE,void (*)(void *,unsigned))(o,FW_SCROLLBAR_OFF);
    return o;
}
void *tt_n67_row(void *parent,const char *title,const char *value,uint8_t trailing)
{
    (void)trailing;
    if(!parent)return 0;
    void *o=FN(FW_LV_OBJ_CREATE,void *(*)(void *))(parent);
    if(!o)return 0;
    unpad(o);raw(o,11,12,0);raw(o,32,0xff242424u,0);raw(o,33,255,0);
    /* Match the 10 Pro card rhythm while leaving 4 px side margins on N67.
     * The 104 px two-line card prevents the date card subtitle from being
     * clipped by the v8 label line box. */
    FN(FW_LVX_OBJECT_SET_SIZE,void (*)(void *,int,int))(o,328,value?104:72);
    FN(FW_LV_OBJ_CLEAR_FLAG,void (*)(void *,unsigned))(o,FW_OBJ_FLAG_SCROLLABLE);
    FN(FW_LV_OBJ_ADD_FLAG,void (*)(void *,unsigned))(o,FW_OBJ_FLAG_CLICKABLE);
    const char *texts[]={title,value};
    for(unsigned i=0;i<2;i++)if(texts[i]){
        void *l=tt_n67_label(o);
        if(!l)continue;
        tt_n67_text_font(l,tt_n67_font(i?22:24),0);
        FN(FW_LVX_LABEL_SET_TEXT,void (*)(void *,const char *))(l,texts[i]);
        raw(l,1,304,0);raw(l,85,i?0xffa0a0a0u:0xffffffffu,0);
        FN(FW_LV_OBJ_CLEAR_FLAG,void (*)(void *,unsigned))(l,FW_OBJ_FLAG_CLICKABLE|FW_OBJ_FLAG_SCROLLABLE);
        FN(FW_LVX_OBJECT_ALIGN,void (*)(void *,unsigned,int,int))(l,1,12,i?52:14);
    }
    return o;
}
unsigned tt_n67_event_code(unsigned event)
{return event?(*(const uint8_t *)(uintptr_t)(event+8)&0x7fu):0;}
unsigned tt_n67_event_user_data(unsigned event)
{return event?*(const uint32_t *)(uintptr_t)(event+12):0;}
int tt_n67_back(void)
{FN(FW_PAGE_FINISH,void (*)(unsigned))(0);return 0;}
void tt_n67_width(void *o,int width){raw(o,1,(unsigned)width,0);}

/* Publish the same layout-change event as MC's N67 launcher adapter; retain order. */
void *tt_n67_launcher_add(unsigned app_id)
{
    FN(0x0c2a47a1,void (*)(unsigned))(app_id);
    FN(0x0c43466d,int (*)(unsigned,const void *,unsigned))(0x10000,0,1);
    return (void *)(uintptr_t)app_id;
}

/* Field writes match native settings time/date construction. */
void tt_n67_picker_visible(void *object,int count)
{if(object&&count>0&&count<32)*(int16_t *)((uint8_t *)object+0x2d8)=(int16_t)count;}
void tt_n67_picker_mode(void *object,int mode)
{if(object)*((uint8_t *)object+0x2da)=(uint8_t)mode;}
void tt_n67_text_align(void *object,unsigned value,unsigned selector)
{raw(object,91,value,selector);}
void tt_n67_text_opacity(void *object,unsigned value,unsigned selector)
{raw(object,86,value,selector);}
static int same(const char *a,const char *b)
{while(*a&&*a==*b){a++;b++;}return *a==*b;}
void tt_n67_image_source(void *object,const char *path)
{
    if(!object||!path)return;
    if(same(path,"/resource/app/settings/icon/time_top2.bin"))path="S:/system/image/common/icon/time_top2.bin";
    else if(same(path,"/resource/app/settings/icon/time_bottom2.bin"))path="S:/system/image/common/icon/time_bottom2.bin";
    FN(0x0c2617d9,void (*)(void *,const char *))(object,path);
}
void tt_n67_button_source(void *object,const char *path)
{
    if(!object||!path)return;
    if(same(path,"/resource/app/common/icon/confirm.bin"))path="S:/system/image/settings/confirm.bin";
    FN(0x0c43da97,void (*)(void *,const char *))(object,path);
}

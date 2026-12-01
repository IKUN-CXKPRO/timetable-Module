/* Shared course reminder preferences; native cards use the common UI backend. */
#include <stdint.h>
#include "firmware.h"
#include "layout.h"
#include "course_table.h"
#include "ui.h"
static unsigned s_kind,s_dirty,s_pending;
static void *s_root,*s_content,*s_timer;
static tt_course_settings s_options;
static uint16_t s_custom=20;
static int s_error;
void tt_course_options_open(unsigned kind){s_kind=kind;}
static int selected(unsigned n){for(unsigned i=0;i<s_options.count;i++)if(s_options.times[i]==n)return 1;return 0;}
static void refresh(void);
static void on_option(unsigned index)
{
    if(index==999){tt_ui_back();return;}
    s_error=0;
    if(s_kind==0){
        if(index==0)s_options.reminder_on=!s_options.reminder_on;
        else if(index>=1 && index<=9){s_error=tt_course_settings_toggle(&s_options,tt_reminder_presets[index-1]);}
        else if(index>=100 && index<100+s_options.count){s_error=tt_course_settings_toggle(&s_options,s_options.times[index-100]);}
        else if(index==20){s_kind=3;s_dirty=1;return;}
        else return;
    }else if(s_kind==1){if(index)return;s_options.alarm_on=!s_options.alarm_on;}
    else if(s_kind==2){if(index)return;s_options.countdown_on=!s_options.countdown_on;}
    else{
        if(index==0)s_custom=(s_custom>10075)?10080:s_custom+5;
        else if(index==1)s_custom=s_custom<5?0:s_custom-5;
        else if(index==2)s_custom=(s_custom>10020)?10080:s_custom+60;
        else if(index==3)s_custom=s_custom<60?0:s_custom-60;
        else if(index==4){s_error=tt_course_settings_toggle(&s_options,s_custom);s_kind=0;}
        else return;
        if(index!=4){s_dirty=1;return;}
    }
    if(!s_error)s_pending=1;s_dirty=1;
}
static void *add(void *prev,const char *title,const char *sub,unsigned index,int checked)
{
    void *row=tt_ui_row(s_content,title,sub,index);
    if(row){
        if(checked)tt_ui_highlight_card(row);
        if(prev)((void (*)(void *,void *,unsigned,int,int))(uintptr_t)FW_LV_OBJ_ALIGN_TO)(row,prev,TT_ALIGN_OUT_BOTTOM_MID,0,TT_ROW_GAP);
        else ((void (*)(void *,unsigned,int,int))(uintptr_t)FW_LVX_OBJECT_ALIGN)(row,TT_ALIGN_TOP_MID,0,TT_CARD_TOP);
    }return row?row:prev;
}
static void render_options(void)
{
    static const char *titles[]={"开始时","5分钟前","10分钟前","15分钟前","30分钟前","1小时前","1天前","2天前","1周前"};
    void *prev=0;tt_ui_set_handler(on_option);
    if(s_error)prev=add(prev,"保存失败","请重新选择后重试",998,0);
    if(s_kind==0){
        prev=add(prev,"提醒开关",tt_ui_switch_text(s_options.reminder_on),0,s_options.reminder_on);
        for(unsigned i=0;i<9;i++)prev=add(prev,titles[i],selected(tt_reminder_presets[i])?"已选 · 点击取消":"未选 · 点击选择",i+1,selected(tt_reminder_presets[i]));
        for(unsigned i=0;i<s_options.count;i++){
            int preset=0;for(unsigned j=0;j<9;j++)if(tt_reminder_presets[j]==s_options.times[i])preset=1;
            if(!preset){tt_schedule d={0};d.remind_enabled=1;d.remind_min=s_options.times[i];prev=add(prev,tt_ui_remind_summary(&d),"自定义 · 点击取消",100+i,1);}
        }
        prev=add(prev,"自定义","调整提前分钟数",20,0);
    }else if(s_kind==1)prev=add(prev,"闹钟提醒",tt_ui_switch_text(s_options.alarm_on),0,s_options.alarm_on);
    else if(s_kind==2)prev=add(prev,"倒计时提醒",tt_ui_switch_text(s_options.countdown_on),0,s_options.countdown_on);
    else{
        tt_schedule d={0};d.remind_enabled=1;d.remind_min=s_custom;
        prev=add(prev,"自定义提醒",tt_ui_remind_summary(&d),998,0);
        prev=add(prev,"增加 5 分钟",0,0,0);prev=add(prev,"减少 5 分钟",0,1,0);
        prev=add(prev,"增加 1 小时",0,2,0);prev=add(prev,"减少 1 小时",0,3,0);
        prev=add(prev,"选择 / 取消此时间",0,4,selected(s_custom));
    }
    if(s_kind!=1 && s_kind!=2)
        prev=add(prev,"原生日程兼容性","单次提醒，扩展仅保存",998,0);
    (void)add(prev,"完成","返回设置",999,0);
}
static void refresh(void)
{
    if(!s_root)return;
    if(s_content)((void (*)(void *))(uintptr_t)FW_LVX_OBJECT_DELETE)(s_content);
    s_content=tt_ui_content_create(s_root);if(!s_content)return;
    ((void (*)(void *,int,int))(uintptr_t)FW_LVX_OBJECT_SET_SIZE)(s_content,TT_CONTENT_WIDTH,TT_CONTENT_HEIGHT);
    ((void (*)(void *,unsigned,int,int))(uintptr_t)FW_LVX_OBJECT_ALIGN)(s_content,TT_ALIGN_TOP_MID,0,TT_CONTENT_TOP);
    render_options();
}
static void save_pending(void)
{
    if(s_pending){s_pending=0;s_error=tt_course_settings_save(&s_options);}
}
static void tick(void *unused)
{
    (void)unused;
    save_pending();
    if(s_dirty){s_dirty=0;refresh();}
}
int32_t tt_options_on_create(uint32_t p,uint32_t root,uint32_t data)
{
    static tt_course_table tbl;(void)p;(void)data;
    if(!root)return -1;s_root=(void *)(uintptr_t)root;s_content=0;s_error=0;s_pending=0;s_dirty=0;
    tt_course_table_load(&tbl);s_options=tbl.settings;
    ((void *(*)(void *,const char *,unsigned,void *,void *))(uintptr_t)FW_LVX_PAGE_TITLE_CREATE)(s_root,s_kind==0?"提醒时间":s_kind==1?"闹钟提醒":"倒计时提醒",0,0,0);
    refresh();
    if(!s_timer)s_timer=((void *(*)(void *,unsigned,unsigned))(uintptr_t)FW_LV_TIMER_CREATE)((void *)tick,100,0);
    return 0;
}
int32_t tt_options_on_signal(uint32_t p,uint32_t e,uint32_t d){(void)p;(void)e;(void)d;return 0;}
int32_t tt_options_on_resume(uint32_t p){(void)p;return 0;}
int32_t tt_options_on_pause(uint32_t p){(void)p;save_pending();return 0;}
void tt_options_stop_timer(void){
    save_pending();
    if(s_timer)((void (*)(void *))(uintptr_t)FW_LV_TIMER_DELETE)(s_timer);
    s_timer=0;s_root=0;s_content=0;s_dirty=0;
}
int32_t tt_options_on_destroy(uint32_t p){(void)p;return 0;}
int32_t tt_options_on_ui_destroy(uint32_t p){(void)p;tt_options_stop_timer();return 0;}

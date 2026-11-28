/* Native synchronization page, using the shared Chaos-derived card components. */
#include "sync.h"
#include "ui.h"
#include "layout.h"

typedef void *(*title_fn)(void *,const char *,uint32_t,void *,void *);
typedef void (*size_fn)(void *,int32_t,int32_t);
typedef void (*align_fn)(void *,uint32_t,int32_t,int32_t);
typedef void (*align_to_fn)(void *,void *,uint32_t,int32_t,int32_t);
static void *root_obj,*content,*timer;
static uint32_t last_status,last_revision,active;
enum { ROW_STATUS, ROW_RECEIVE };
static void render(void);
static void on_sync_row(uint32_t row){
    if(row!=ROW_RECEIVE||!active)return;
    if(tt_sync_receiving())tt_sync_cancel();
    else tt_sync_start();
    render();
}

static void render(void){
    if(!root_obj)return;
    if(content)((void (*)(void *))(uintptr_t)FW_LVX_OBJECT_DELETE)(content);
    content=tt_ui_content_create(root_obj);
    if(!content)return;
    ((size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE)(content,TT_CONTENT_WIDTH,TT_CONTENT_HEIGHT);
    ((align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN)(content,TT_ALIGN_TOP_MID,0,TT_CONTENT_TOP);
    tt_ui_set_handler(on_sync_row);
    last_status=tt_sync_status();last_revision=tt_sync_revision();
    void *previous=tt_ui_row(content,"插件连接",tt_sync_status_text(),ROW_STATUS);
    if(previous)((align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN)(previous,TT_ALIGN_TOP_MID,0,TT_CARD_TOP);
    if(last_status==TT_SYNC_UNSUPPORTED)return;
    uint32_t receiving=tt_sync_receiving();
    void *row=tt_ui_row(content,receiving?"取消接收":"接收课表",
        receiving?"正在接收，点击停止":last_revision?"课表已接收，点击重新接收":"点击后允许插件同步课表",ROW_RECEIVE);
    if(row&&previous)((align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO)(row,previous,TT_ALIGN_OUT_BOTTOM_MID,0,TT_ROW_GAP);
}
#if TT_SYNC_AVAILABLE
static void tick(void *unused){
    (void)unused;
    if(active&&root_obj&&(last_status!=tt_sync_status()||last_revision!=tt_sync_revision()))render();
}
#endif
void tt_sync_ui_stop_timer(void){
#if TT_SYNC_AVAILABLE
    if(timer)((void (*)(void *))(uintptr_t)FW_LV_TIMER_DELETE)(timer);
#endif
    timer=0;active=0;
}
int32_t tt_sync_on_create(uint32_t p,uint32_t root,uint32_t data){
    (void)p;(void)data;
    if(!root)return -1;
    root_obj=(void *)(uintptr_t)root;content=0;active=1;
    ((title_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE)(root_obj,"同步",0,0,0);
    render();
#if TT_SYNC_AVAILABLE
    if(!timer)timer=((void *(*)(void *,uint32_t,uint32_t))(uintptr_t)FW_LV_TIMER_CREATE)((void *)tick,500,0);
#endif
    return 0;
}
int32_t tt_sync_on_resume(uint32_t p){(void)p;active=1;render();return 0;}
int32_t tt_sync_on_pause(uint32_t p){(void)p;active=0;return 0;}
int32_t tt_sync_on_destroy(uint32_t p){(void)p;return 0;}
int32_t tt_sync_on_ui_destroy(uint32_t p){
    (void)p;tt_sync_ui_stop_timer();root_obj=content=0;return 0;
}
int32_t tt_sync_on_signal(uint32_t p,uint32_t event,uint32_t payload){(void)p;(void)event;(void)payload;return 0;}

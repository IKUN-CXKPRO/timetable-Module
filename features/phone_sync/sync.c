#include "sync.h"
#include "firmware.h"
#include "course_table.h"
#include "notification.h"

static volatile uint32_t revision;
#if TT_SYNC_AVAILABLE
#include "chaos_connect.h"
extern int chaos_bridge_start(void);
extern int chaos_bridge_prepare_unload(void);
static volatile uint32_t flags;
static uint32_t start_requested,stopping,start_error;

/* Once reception is explicitly enabled, all five plugin permissions remain
 * open. No confirmation mailbox or persisted Chaos config. */
uint32_t chaos_connect_plugin_policy(void){return 0;}
uint32_t chaos_connect_plugin_mask(void){return 31;}
uint32_t chaos_connect_android_policy(void){return 1;}
uint32_t chaos_connect_android_mask(void){return 0;}
uint32_t chaos_connect_policy(void){return 0;}
uint32_t chaos_connect_take_decision(uint32_t token){(void)token;return 1;}
void chaos_connect_state(uint32_t value,uint32_t token){(void)token;flags=value;}
void chaos_connect_log(const char *message){(void)message;} /* No flash logging. */
uint32_t chaos_connect_now_ms(void){
    struct {int64_t sec;int32_t nsec;} ts={0,0};
    if(((int (*)(int,void *))(uintptr_t)FW_CLOCK_GETTIME)(1,&ts))return 0;
    return (uint32_t)((uint64_t)ts.sec*1000u)+(uint32_t)ts.nsec/1000000u;
}
void tt_sync_start(void){
    if(stopping||start_requested)return;
    chaos_bridge_set_enabled(1);
    start_error=chaos_bridge_start()!=0;
    start_requested=!start_error;
    if(start_error){chaos_bridge_set_enabled(0);tt_notify_plugin_sync_failed();}
}
void tt_sync_cancel(void){
    if(start_requested)tt_notify_plugin_sync_cancelled();
    chaos_bridge_set_enabled(0);
    start_requested=0;start_error=0;flags=0;
}
uint32_t tt_sync_receiving(void){return start_requested&&!stopping;}
int tt_sync_prepare_unload(void){stopping=1;return chaos_bridge_prepare_unload();}
uint32_t tt_sync_status(void){
    if(stopping)return TT_SYNC_STOPPING;
    if(start_error)return TT_SYNC_ERROR;
    if(!start_requested)return TT_SYNC_IDLE;
    if(!chaos_bridge_enabled())return TT_SYNC_STARTING;
    return (flags&1u)&&((flags>>6)&7u)==2u?TT_SYNC_CONNECTED:TT_SYNC_WAITING;
}
#else
void tt_sync_start(void){}
void tt_sync_cancel(void){}
uint32_t tt_sync_receiving(void){return 0;}
int tt_sync_prepare_unload(void){return 0;}
uint32_t tt_sync_status(void){return TT_SYNC_UNSUPPORTED;}
#endif
const char *tt_sync_status_text(void){
    switch(tt_sync_status()){
    case TT_SYNC_CONNECTED:return "插件已连接";
    case TT_SYNC_IDLE:return "未开启接收";
    case TT_SYNC_WAITING:return "插件未连接";
    case TT_SYNC_STARTING:return "同步服务启动中";
    case TT_SYNC_ERROR:return "同步服务启动失败";
    case TT_SYNC_STOPPING:return "同步服务已停止";
    default:return "此固件暂不支持插件同步";
    }
}
uint32_t tt_sync_revision(void){return revision;}
void tt_sync_file_committed(const char *path){
    const char *expected=TT_COURSE_JSON_PATH;
    while(*path&&*path==*expected){path++;expected++;}
    if(!*path&&!*expected){revision++;tt_notify_plugin_sync_success();}
}

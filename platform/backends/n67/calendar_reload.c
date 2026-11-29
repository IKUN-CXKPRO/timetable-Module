/* N67 counterpart of the shared calendar reload, using its exact v8 layout.
 * The native startup load_from_db / set_calendar_info_cb supply the layout,
 * native nanopb owns decoding, LVGL list owns nodes, stock reminders own IDs.
 */
#include <stdint.h>
#include "calendar_abi.h"
typedef struct {uint32_t offset,first,last;} list;
typedef struct {uint16_t count,pad;uint32_t items,reserved;} message;
#define FN(a,t) ((t)(uintptr_t)(a))
static void release_node(uint32_t p,int strings)
{
    uint32_t *item=(void *)(uintptr_t)p;
    if(strings){
        uint64_t alarm=*(uint64_t *)(uintptr_t)(p+32);
        if(alarm>=6)FN(CAL_CANCEL,void (*)(uint64_t))(alarm);
        for(unsigned i=0;i<3;i++)if(item[i])FN(CAL_FREE,void (*)(void *))((void *)(uintptr_t)item[i]);
    }
    FN(CAL_FREE,void (*)(void *))((void *)(uintptr_t)p);
}
int tt_platform_calendar_reload(const uint8_t *data,uint32_t len)
{
    list *live=(void *)(uintptr_t)CAL_LIST,staged={live->offset,0,0};
    message decoded={0};uint32_t stream[4]={0};
    /* The N67 calendar list is initialized by the firmware with a 48-byte
     * payload.  The protobuf item itself is 28 bytes; the extra four bytes
     * are native calendar bookkeeping before the intrusive links.  Checking
     * this value avoids writing a replacement list with the wrong stride,
     * which made the database commit succeed but returned -31 on refresh. */
    if(live->offset!=48u)return -1;
    FN(CAL_PB_STREAM,void (*)(void *,const void *,uint32_t))(stream,data,len);
    if(!FN(CAL_PB_DECODE,int (*)(void *,const void *,void *))(stream,(void *)(uintptr_t)CAL_PB_FIELDS,&decoded))return -1;
    for(unsigned i=0;i<decoded.count;i++){
        uint8_t *item=FN(CAL_LIST_APPEND,void *(*)(void *))(&staged);
        if(!item){
            for(uint32_t p=staged.first;p;){uint32_t next=*(uint32_t *)(uintptr_t)(p+staged.offset+4);release_node(p,0);p=next;}
            FN(CAL_PB_RELEASE,void (*)(const void *,void *))((void *)(uintptr_t)CAL_PB_FIELDS,&decoded);
            return -1;
        }
        const uint8_t *source=(void *)(uintptr_t)(decoded.items+28u*i);
        for(unsigned j=0;j<44;j++)item[j]=j<28?source[j]:0;
        *(uint32_t *)(void *)(item+32)=5;item[40]=1;
    }
    for(uint32_t p=live->first;p;){uint32_t next=*(uint32_t *)(uintptr_t)(p+live->offset+4);release_node(p,1);p=next;}
    live->first=staged.first;live->last=staged.last;
    *(volatile uint8_t *)(uintptr_t)CAL_LOADED=1;
    uint32_t node=staged.first;
    for(unsigned i=0;i<decoded.count;i++){
        uint32_t *source=(void *)(uintptr_t)(decoded.items+28u*i);
        source[0]=source[1]=source[2]=0;
        FN(CAL_REGISTER,void (*)(void *))((void *)(uintptr_t)node);
        node=*(uint32_t *)(uintptr_t)(node+staged.offset+4);
    }
    FN(CAL_PB_RELEASE,void (*)(const void *,void *))((void *)(uintptr_t)CAL_PB_FIELDS,&decoded);
    FN(CAL_EVENT_PUBLISH,void (*)(unsigned,const void *,unsigned))(CAL_DATA_CHANGED_EVENT,0,1);
    FN(CAL_UI_REFRESH,void (*)(void))();
    return 0;
}

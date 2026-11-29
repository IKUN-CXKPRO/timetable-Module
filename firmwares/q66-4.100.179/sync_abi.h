/* Exact q66 4.100.179 AP; native RX takes five direct-payload arguments. */
#ifndef TT_SYNC_ABI_H
#define TT_SYNC_ABI_H
#define L2_RX 0x0c98d4c1u
#define L2_SEND 0x0c98d7f1u
#define L2_SESSION 0x0c98e331u
#define L2_CRYPTO 0x0c98ad35u
#define L2_CONNECTIONS 0x200a5000u
#define L2_RX_BUFFERED 0x00000000u
#define L2_BUFFER_DATA_OFFSET 0x00000011u
#define L2_BUFFER_CAPACITY_OFFSET 0x0000000cu
/* Native SAR submit at 0x0c98ca84 reads connection +0x52. */
#define L2_MTU_OFFSET 0x00000052u
#define L2_TIMER 0x0c3abc89u
#define L2_TIMER_DELETE 0x0c3abdd9u
#define OWNER_LOOP 0x200c3050u
#define BT_LOOP 0x200d9430u
#define TIMER_INIT 0x0c3f089du
#define TIMER_START 0x0c3f09d7u
#define TIMER_SIZE 0x00000058u
#define UV_CLOSE 0x0c3ea64du
#define FW_OPEN ((uintptr_t)0x0c342c1du)
#define FW_CLOSE ((uintptr_t)0x0c33818du)
#define FW_READ ((uintptr_t)0x0c33d74du)
#define FW_WRITE ((uintptr_t)0x0c33dc17u)
#define FW_LSEEK ((uintptr_t)0x0c33d4d9u)
#define FW_OPENDIR ((uintptr_t)0x0c351511u)
#define FW_READDIR ((uintptr_t)0x0c3494bbu)
#define FW_CLOSEDIR ((uintptr_t)0x0c34cc91u)
#define FW_REMOVE ((uintptr_t)0x0c3496e7u)
#define FW_MKDIR ((uintptr_t)0x0c33d52du)
#define FW_RENAME ((uintptr_t)0x0c33d765u)
#define FW_STAT ((uintptr_t)0x0c33e8f5u)
#define FW_ERRNO ((uintptr_t)0x0c349489u)
#define FW_FSYNC ((uintptr_t)0x0c33dc2fu)
#endif

/* Exact N67 3.1.190, direct five-argument RX. */
#ifndef TT_SYNC_ABI_H
#define TT_SYNC_ABI_H
#define L2_RX 0x0c54c5f5u
#define L2_SEND 0x0c54c845u
#define L2_SESSION 0x0c54d4adu
#define L2_CRYPTO 0x0c54a165u
#define L2_CONNECTIONS 0x200aef40u
#define L2_RX_BUFFERED 0x00000000u
#define L2_MTU_OFFSET 0x0000004au
#define L2_TIMER 0x0c25a289u
#define L2_TIMER_DELETE 0x0c258699u
#define OWNER_LOOP 0x200c8d8cu
#define BT_LOOP 0x200d548cu
#define TIMER_INIT 0x0c11993du
#define TIMER_START 0x0c119a75u
#define TIMER_SIZE 0x00000058u
#define UV_CLOSE 0x0c1161e9u
#define FW_OPEN ((uintptr_t)0x0c37e30du)
#define FW_CLOSE ((uintptr_t)0x0c37dba5u)
#define FW_READ ((uintptr_t)0x0c37f459u)
#define FW_WRITE ((uintptr_t)0x0c37f0fdu)
#define FW_LSEEK ((uintptr_t)0x0c37e1f5u)
#define FW_MKDIR ((uintptr_t)0x0c37e249u)
#define FW_RENAME ((uintptr_t)0x0c37f491u)
#define FW_FSYNC ((uintptr_t)0x0c37fe21u)
#define FW_ERRNO ((uintptr_t)0x0c0e4121u)
#define FW_OPENDIR ((uintptr_t)0x0c0e4139u)
#define FW_READDIR ((uintptr_t)0x0c0e4199u)
#define FW_CLOSEDIR ((uintptr_t)0x0c0e4171u)
#define FW_REMOVE ((uintptr_t)0x0c0e4a71u)
#define FW_STAT ((uintptr_t)0x0c37fc57u)
#define FW_STAT_SIZE_OFFSET 24u
#endif

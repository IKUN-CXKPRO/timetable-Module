/* Exact p67 / 3.101.043; imported from Chaos supervisor/bridge.
 * uv_close from Canopus exact target private_abi.uv_close.json. */
#ifndef TT_SYNC_ABI_H
#define TT_SYNC_ABI_H
#define L2_RX 0x0c7d6e6du
#define L2_SEND 0x0c7d719du
#define L2_SESSION 0x0c7d7e95u
#define L2_CRYPTO 0x0c7d46a5u
#define L2_MTU_OFFSET 0x52u
#define L2_CONNECTIONS 0x200e16b8u
#define L2_TIMER 0x0c587ed1u
#define L2_TIMER_DELETE 0x0c588129u
#define OWNER_LOOP 0x20125700u
#define BT_LOOP 0x201259e4u
#define TIMER_INIT 0x0c2e3995u
#define TIMER_START 0x0c2e3b85u
#define TIMER_SIZE 136u
#define FW_OPEN        ((uintptr_t)0x0C1D0A29u)
#define FW_CLOSE       ((uintptr_t)0x0C1B9D81u)
#define FW_READ        ((uintptr_t)0x0C1D129Du)
#define FW_WRITE       ((uintptr_t)0x0C1D2641u)
#define FW_LSEEK       ((uintptr_t)0x0C1D0525u)
#define FW_OPENDIR     ((uintptr_t)0x0C1E4529u)
#define FW_READDIR     ((uintptr_t)0x0C1E4591u)
#define FW_CLOSEDIR    ((uintptr_t)0x0C1E4565u)
#define FW_REMOVE      ((uintptr_t)0x0C1EABE1u)
#define FW_MKDIR       ((uintptr_t)0x0C1D05E9u)
#define FW_RENAME      ((uintptr_t)0x0C1D12E9u)
#define FW_STAT        ((uintptr_t)0x0C1D1E9Du)
#define FW_ERRNO       ((uintptr_t)0x0C1E45BDu)

#define FW_FSYNC ((uintptr_t)0x0C1D2A7Du)
#define UV_CLOSE 0x0C2DB875u
#endif

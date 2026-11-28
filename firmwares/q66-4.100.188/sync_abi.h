/* Exact q66 / 4.100.188 (d8c517e3...499e325).
 * Recovered from this image; Canopus .179 and Chaos .043 provide semantics,
 * not addresses. See connect-abi.md and symbols/connect.json. */
#ifndef TT_SYNC_ABI_H
#define TT_SYNC_ABI_H
#define L2_RX 0x0c99873du
#define L2_SEND 0x0c998a9du
#define L2_SESSION 0x0c999635u
#define L2_CRYPTO 0x0c995c71u
#define L2_CONNECTIONS 0x200a5238u
/* .188 SAR callback: (handle, channel, opcode, buffer, offset, length).
 * Native buffer payload begins at +17; its capacity is uint16 at +12. */
#define L2_RX_BUFFERED 1
#define L2_BUFFER_DATA_OFFSET 17u
#define L2_BUFFER_CAPACITY_OFFSET 12u
#define L2_MTU_OFFSET 0x6cu
#define L2_TIMER 0x0c3ac7b9u
#define L2_TIMER_DELETE 0x0c3ac909u
#define OWNER_LOOP 0x200c3920u
#define BT_LOOP 0x200da578u
#define TIMER_INIT 0x0c3f12c5u
#define TIMER_START 0x0c3f13ffu
#define TIMER_SIZE 88u
#define UV_CLOSE 0x0c3eb075u
#define FW_OPEN        ((uintptr_t)0x0c342c95u)
#define FW_CLOSE       ((uintptr_t)0x0c33822du)
#define FW_READ        ((uintptr_t)0x0c33d7c5u)
#define FW_WRITE       ((uintptr_t)0x0c33dc8fu)
#define FW_LSEEK       ((uintptr_t)0x0c33d551u)
#define FW_OPENDIR     ((uintptr_t)0x0c351749u)
#define FW_READDIR     ((uintptr_t)0x0c34956bu)
#define FW_CLOSEDIR    ((uintptr_t)0x0c34cd41u)
#define FW_REMOVE      ((uintptr_t)0x0c349797u)
#define FW_MKDIR       ((uintptr_t)0x0c33d5a5u)
#define FW_RENAME      ((uintptr_t)0x0c33dce1u)
#define FW_STAT        ((uintptr_t)0x0c33e96du)
#define FW_ERRNO       ((uintptr_t)0x0c349539u)
#define FW_FSYNC       ((uintptr_t)0x0c33dca7u)
#endif

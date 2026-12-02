/* Exact N66 3.1.35, direct five-argument RX. */
#ifndef TT_SYNC_ABI_H
#define TT_SYNC_ABI_H
#define L2_RX 0x0c5594a5u
#define L2_SEND 0x0c5596f5u
#define L2_SESSION 0x0c55a325u
#define L2_CRYPTO 0x0c557015u
#define L2_CONNECTIONS 0x2007c680u
#define L2_RX_BUFFERED 0x00000000u
#define L2_MTU_OFFSET 0x0000004au
#define L2_TIMER 0x0c28bcddu
#define L2_TIMER_DELETE 0x0c28b9c5u
#define OWNER_LOOP 0x20098cfcu
/* Native SAR timer producer 0x0c3cfd68 loads this loop; the
 * miwear_bluetooth frontend loop at 0x200852e8 is a different task. */
#define BT_LOOP 0x200ac580u
#define TIMER_INIT 0x0c1d7175u
#define TIMER_START 0x0c1d72adu
#define TIMER_SIZE 0x00000058u
#define UV_CLOSE 0x0c1d31a9u
#define FW_OPEN 0x0c394421u
#define FW_CLOSE 0x0c3903ddu
#define FW_READ 0x0c3935e7u
#define FW_WRITE 0x0c39361fu
#define FW_LSEEK 0x0c39343du
#define FW_MKDIR 0x0c3915edu
#define FW_RENAME 0x0c391af5u
#define FW_FSYNC 0x0c393661u
#define FW_ERRNO 0x0c15f0b9u
#define FW_OPENDIR 0x0c15f0d1u
#define FW_READDIR 0x0c15f131u
#define FW_CLOSEDIR 0x0c15f109u
#define FW_REMOVE 0x0c15f7fbu
#define FW_STAT 0x0c3920b3u
#define FW_STAT_SIZE_OFFSET 24u
#endif

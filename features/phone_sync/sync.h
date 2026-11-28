/* TimetableConnect service, derived from ChaosConnect. */
#ifndef TT_PHONE_SYNC_H
#define TT_PHONE_SYNC_H
#include <stdint.h>
enum { TT_SYNC_UNSUPPORTED, TT_SYNC_STARTING, TT_SYNC_WAITING,
       TT_SYNC_CONNECTED, TT_SYNC_ERROR, TT_SYNC_STOPPING, TT_SYNC_IDLE };
void tt_sync_start(void); /* UI thread, only from the receive-card action. */
void tt_sync_cancel(void); /* Immediately gate traffic; owner cleans transactions. */
uint32_t tt_sync_receiving(void);
int tt_sync_prepare_unload(void); /* UI thread; -16 until both owners retire. */
uint32_t tt_sync_status(void);
const char *tt_sync_status_text(void);
uint32_t tt_sync_revision(void); /* Successful course-file publications. */
void tt_sync_file_committed(const char *path);
#endif

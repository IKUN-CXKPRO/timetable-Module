#ifndef TT_NOTIFICATION_H
#define TT_NOTIFICATION_H
/* Calls from workers enqueue only. Delivery runs on our UI timer. */
void tt_notify_plugin_sync_success(void);
void tt_notify_calendar_write_success(void);
int tt_notify_start(void); /* UI owner only, after application registration. */
void tt_notify_stop(void); /* UI owner only, before module unload. */
#endif

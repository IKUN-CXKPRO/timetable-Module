/* Exact .188 AP; see symbols/notification.json. */
#ifndef TT_NOTIFICATION_ABI_H
#define TT_NOTIFICATION_ABI_H
#define NOTIFY_INSERT UINT32_C(0x0c8fac81)
#define NOTIFY_MESSAGE_SIZE 96u
#define NOTIFY_REMINDER_OFFSET 88u
#define NOTIFY_CONTEXT_OFFSET 92u
/* .188 reminder consumer reads +21, unlike .139/.179's 16-byte context. */
#define NOTIFY_CONTEXT_SIZE 24u
#endif

#ifndef TT_COURSE_SETTINGS_H
#define TT_COURSE_SETTINGS_H
#include <stdint.h>
#define TT_REMINDER_LIMIT 10u
#define TT_REMINDER_MAX_MINUTES 10080u
#define TT_REMINDER_PRESET_COUNT 9u
extern const uint16_t tt_reminder_presets[TT_REMINDER_PRESET_COUNT];
typedef struct {
    uint16_t times[TT_REMINDER_LIMIT];
    uint8_t count, reminder_on, alarm_on, countdown_on;
} tt_course_settings;
void tt_course_settings_default(tt_course_settings *settings);
int tt_course_settings_toggle(tt_course_settings *settings, uint16_t minutes);
int tt_course_settings_save(const tt_course_settings *settings);
#endif

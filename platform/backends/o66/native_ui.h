#ifndef TIMETABLE_O66_NATIVE_UI_H
#define TIMETABLE_O66_NATIVE_UI_H
#include <stdint.h>
void *tt_o66_font(int pixels);
void *tt_o66_style_font(uint32_t style);
int tt_o66_style_apply(void *object, uint32_t style, uint32_t part, uint32_t state);
void tt_o66_content_prepare(void *object);
void tt_o66_row_prepare(void *object);
#endif

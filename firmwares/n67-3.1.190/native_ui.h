#ifndef TT_N67_NATIVE_UI_H
#define TT_N67_NATIVE_UI_H
#include <stdint.h>
/* Keep the date and its interaction hint within the 304 px subtitle. */
#define TT_HOME_DATE_HINT " · 换日/长按选日"
void *tt_n67_font(int pixels);
void *tt_n67_style_font(uint32_t style);
void tt_n67_text_font(void *object, void *font, unsigned selector);
void *tt_n67_label(void *parent);
void *tt_n67_content(void *parent);
void *tt_n67_row(void *parent, const char *title, const char *value, uint8_t trailing);
void tt_n67_style_prop(void *object, unsigned property, unsigned value, unsigned selector);
void tt_n67_bg_color(void *object, unsigned rgb, unsigned selector);
int tt_n67_style_apply(void *object, unsigned style, unsigned part, unsigned state);
unsigned tt_n67_event_code(unsigned event);
unsigned tt_n67_event_user_data(unsigned event);
void tt_n67_picker_visible(void *object, int count);
void tt_n67_picker_mode(void *object, int mode);
void tt_n67_text_align(void *object, unsigned value, unsigned selector);
void tt_n67_text_opacity(void *object, unsigned value, unsigned selector);
void tt_n67_image_source(void *object, const char *path);
void tt_n67_button_source(void *object, const char *path);
int tt_n67_back(void);
void *tt_n67_launcher_add(unsigned app_id);
void tt_n67_width(void *object, int width);
#endif

#ifndef TT_N66_NATIVE_UI_H
#define TT_N66_NATIVE_UI_H
#include <stdint.h>
#define TT_HOME_DATE_HINT "\n点按换日/长按选日"
void *tt_n66_font(int pixels);
void *tt_n66_style_font(uint32_t style);
void tt_n66_text_font(void *object,void *font,unsigned selector);
void *tt_n66_label(void *parent);
void *tt_n66_content(void *parent);
void *tt_n66_row(void *parent,const char *title,const char *value,uint8_t trailing);
void tt_n66_style_prop(void *object,unsigned property,unsigned value,unsigned selector);
void tt_n66_bg_color(void *object,unsigned rgb,unsigned selector);
int tt_n66_style_apply(void *object,unsigned style,unsigned part,unsigned state);
unsigned tt_n66_event_code(unsigned event);
unsigned tt_n66_event_user_data(unsigned event);
int tt_n66_back(void);
void tt_n66_width(void *object,int width);
#endif

/* Run the production course expansion/sync function with fixed clock and
 * calendar writer seams. No firmware APIs or physical database are invoked. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "course_table.h"
#include "calendar_store.h"

static cal_item written[20];
static int written_count, write_result;
void tt_clock_today(uint16_t *y, uint8_t *m, uint8_t *d) { *y=2026; *m=11; *d=30; }
uint32_t cal_at(uint32_t y,uint32_t m,uint32_t d,uint32_t h,uint32_t min) {
    (void)y;return ((m*32+d)*24+h)*3600+min*60;
}
int cal_sync_batch(const cal_item *items,int count) {
    assert(count<=20);written_count=count;
    for(int i=0;i<count;i++)written[i]=items[i];
    return write_result;
}
static void course(tt_course_table *t,int i,const char *title,int day,int period) {
    tt_course *c=&t->courses[i];
    strcpy(c->name,title);c->day=day;c->from=c->to=period;c->weeks_mask=1;
}
int main(void) {
    tt_course_table t={0};
    tt_course_settings_default(&t.settings);
    t.start_year=2026;t.start_month=11;t.start_day=30;t.total_weeks=2;
    t.period_count=3;
    t.periods[0]=(tt_period_time){1,8,0,8,40};
    t.periods[1]=(tt_period_time){2,10,0,11,30};
    t.periods[2]=(tt_period_time){3,14,30,16,0};
    /* Deliberately shuffled input, including a course on the next day. */
    t.course_count=5;
    course(&t,0,"English",1,2);course(&t,1,"Tomorrow",2,1);
    course(&t,2,"Morning",1,1);course(&t,3,"Information",1,3);
    course(&t,4,"Same time",1,2);
    assert(tt_course_sync_to_calendar(&t)==5);
    assert(written_count==5);
    assert(!strcmp(written[0].title,"Tomorrow"));
    assert(!strcmp(written[1].title,"Information"));
    assert(!strcmp(written[2].title,"English"));
    assert(!strcmp(written[3].title,"Same time"));
    assert(!strcmp(written[4].title,"Morning"));
    for(int i=1;i<written_count;i++)assert(written[i-1].start>=written[i].start);
    /* Native calendar reverses database order within the displayed day. */
    assert(written[4].start<written[2].start && written[2].start<written[1].start);
    assert(written[1].end==cal_at(2026,11,30,16,0));
    assert(written[1].field7==10);
    t.settings.count=3;t.settings.times[0]=0;t.settings.times[1]=5;t.settings.times[2]=10;
    t.settings.alarm_on=1;t.settings.countdown_on=1;
    assert(tt_course_sync_to_calendar(&t)==5);
    assert(written[0].has_options && written[0].options.count==3);
    assert(written[0].options.alarm_on && written[0].options.countdown_on);
    assert(written[0].field7==0);
    write_result=-1;assert(tt_course_sync_to_calendar(&t)==-2);
    write_result=0;t.course_count=0;
    assert(tt_course_sync_to_calendar(&t)==0 && written_count==0);
    assert(tt_course_sync_to_calendar(0)==-1);
    puts("PASS calendar sync: shuffled courses, descending timestamps across days, stable ties, end/reminder fields, empty batch and write failure");
    return 0;
}

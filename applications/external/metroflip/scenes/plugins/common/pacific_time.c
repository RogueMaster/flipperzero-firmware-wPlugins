#include "pacific_time.h"

#include <stdbool.h>

void pacific_time(uint32_t timestamp, DateTime* date) {
    timestamp -= 8 * 3600; // standard time
    datetime_timestamp_to_datetime(timestamp, date);

    // Summer time starts at 2:00 on the second Sunday of March, and ends at 1:00 standard time on
    // the first Sunday of November
    if(date->month < 3 || date->month > 11) return;
    bool march = date->month == 3;
    bool summer = !march && date->month != 11;
    if(!summer) {
        int last_sunday =
            date->day - date->weekday % 7; // of this month, 0 or less before the first
        int change = march ? 8 : 1;
        bool today = date->weekday == 7 && date->day < change + 7;
        bool changed = last_sunday >= change && !(today && date->hour < (march ? 2 : 1));
        summer = changed == march;
    }
    if(summer) datetime_timestamp_to_datetime(timestamp + 3600, date);
}

/* FM-1 battery display, control-task only. The platform already averages ADC.
 * Use the board's stock thresholds and 4-count hysteresis, not a fictional
 * calibrated percentage or charging status. 255 means no measurement. */
#ifndef CT_BATTERY_H
#define CT_BATTERY_H
#include <stdint.h>
static uint8_t ct_battery_update(uint16_t raw,uint8_t previous){
    static const uint16_t thresholds[3]={531,561,591};
    static const uint8_t fills[4]={0,33,67,100};
    if(!raw)return 255;
    unsigned level;
    if(previous>100)level=(raw>=531)+(raw>=561)+(raw>=591);
    else {
        level=previous==100?3:previous>=67?2:previous>=33?1:0;
        while(level<3&&raw>=thresholds[level]+4)++level;
        while(level>0&&raw<thresholds[level-1]-4)--level;
    }
    return fills[level];
}
#endif

#pragma once
#include <time.h>
#ifdef ARDUINO
#include "ClockConfig.hpp"
#endif

namespace readout {
struct Line {
    char clock[9] = "--:--:--";
    char date[11] = "--/--/----";
    void set(const tm &local) {
        strftime(clock,sizeof(clock),"%H:%M:%S",&local);
        unsigned fmt=0;
#ifdef ARDUINO
        fmt=clockcfg::dateformat;
#endif
        if(fmt==2) strftime(date,sizeof(date),"%Y-%m-%d",&local);
        else if(fmt==1) strftime(date,sizeof(date),"%m/%d/%Y",&local);
        else strftime(date,sizeof(date),"%d/%m/%Y",&local);
    }
};

// Five-bit rows for the header numerals, colon, slash and waiting dash.
constexpr unsigned char glyphs[][7] = {
    {14,17,17,17,17,17,14}, {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14},
    {0,0,4,0,4,0,0}, {1,1,2,4,8,16,16}, {0,0,0,14,0,0,0}
};
}

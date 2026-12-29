#pragma once
#include <stdint.h>
#include <string.h>
#include <time.h>

namespace zones {
struct Change { int32_t since; int16_t minutes; };
struct Zone { const char *name; uint16_t first, count; };
}
#include "ZoneData.hpp"

namespace zones {
inline const Zone *find(const char *name) {
    if (!name) return nullptr;
    for (const auto &zone : table)
        if (!strcmp(name, zone.name)) return &zone;
    return nullptr;
}

inline int offset(const Zone &zone, time_t utc) {
    unsigned i = zone.first + zone.count - 1;
    while (i > zone.first && utc < changes[i].since) --i;
    return changes[i].minutes * 60;
}

// Only the display task updates the schedule. Ignore results from old connections.
struct Lookup {
    bool busy=false, stale=false, waiting=false, complete=false;
    uint32_t last=0, interval=0;
    void connect() {
        stale=busy;
        waiting=true;
        complete=false;
        interval=0;
    }
    bool start(uint32_t now) {
        if (busy || !waiting || now-last < interval) return false;
        busy=true;
        stale=false;
        last=now;
        return true;
    }
    bool finish(bool success) {
        busy=false;
        if (stale) return false;
        complete=true;
        waiting=!success;
        interval=600000;
        return success;
    }
};
}

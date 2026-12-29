#pragma once
#include <atomic>
#include <esp_sntp.h>
#include "ClockFace.hpp"
#include "AutoZone.hpp"

namespace live {
constexpr uint32_t syncIntervalMs=10u*60u*1000u;
static std::atomic<bool> synced{false};
static std::atomic<bool> received{false};
static uint32_t lastSyncMs=0;

inline bool next(bool online, tm &local) {
    static bool wasOnline = false;
    static time_t previous = 0;
    if (online && !wasOnline) {
        sntp_set_sync_interval(syncIntervalMs);
        sntp_set_time_sync_notification_cb([](timeval *) { received = true; });
        const char *zone = clockcfg::timezone ? clockcfg::timezone : scene::sydney;
        const char *ntp = clockcfg::ntp ? clockcfg::ntp : "au.pool.ntp.org";
        configTzTime(zone, ntp, "pool.ntp.org", "time.google.com");
        Serial.printf("Time requesting NTP, interval %u seconds\n",sntp_get_sync_interval()/1000u);
    }
    const bool connected=online && !wasOnline;
    wasOnline = online;
    if (received.exchange(false)) {
        lastSyncMs=millis();
        synced=true;
        Serial.println("Time synchronized via NTP");
    }
    autozone::tick(online,connected,synced.load());
    if (!synced.load()) return false;
    // The system clock keeps ticking after Wi-Fi drops.
    const time_t now = time(nullptr);
    if (now == previous && !autozone::changed) return false;
    autozone::localTime(now,local);
    previous = now;
    return true;
}
}

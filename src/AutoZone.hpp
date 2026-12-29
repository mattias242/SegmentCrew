#pragma once
#include <atomic>
// Arduino ships a conflicting esp_crt_bundle.h. Use the bundled IDF trust store.
extern "C" esp_err_t esp_crt_bundle_attach(void *conf);
#include <esp_http_client.h>
#include <cJSON.h>
#include "ClockConfig.hpp"
#include "Zones.hpp"

namespace autozone {
static const zones::Zone *active=nullptr;
static zones::Lookup lookup;
static bool changed=false;

inline void localTime(time_t utc, tm &local) {
    if (!active) {
        localtime_r(&utc,&local); // Manual POSIX TZ or Sydney
        return;
    }
    time_t adjusted=utc+zones::offset(*active,utc);
    gmtime_r(&adjusted,&local);
}

struct Response {
    char bytes[256]={};
    size_t size=0;
    bool overflow=false;
};

inline esp_err_t collect(esp_http_client_event_t *event) {
    if (event->event_id==HTTP_EVENT_ON_DATA) {
        auto &r=*static_cast<Response *>(event->user_data);
        if (size_t(event->data_len)>=sizeof(r.bytes)-r.size) r.overflow=true;
        else {
            memcpy(r.bytes+r.size,event->data,event->data_len);
            r.size+=event->data_len;
        }
    }
    return ESP_OK;
}

inline const zones::Zone *request() {
    Response r;
    esp_http_client_config_t cfg={};
    cfg.url="https://ipwho.is/?fields=success,timezone.id";
    cfg.timeout_ms=5000;
    cfg.disable_auto_redirect=true;
    cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.event_handler=collect;
    cfg.user_data=&r;
    auto client=esp_http_client_init(&cfg);
    if (!client) return nullptr;
    bool ok=esp_http_client_perform(client)==ESP_OK &&
            esp_http_client_get_status_code(client)==200 && !r.overflow;
    esp_http_client_cleanup(client);
    if (!ok) return nullptr;
    auto root=cJSON_ParseWithOpts(r.bytes,nullptr,true);
    if (!root) return nullptr;
    auto tz=cJSON_GetObjectItemCaseSensitive(root,"timezone");
    auto id=cJSON_GetObjectItemCaseSensitive(tz,"id");
    const zones::Zone *zone=nullptr;
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"success")) && cJSON_IsString(id))
        zone=zones::find(id->valuestring);
    cJSON_Delete(root);
    return zone;
}

// TLS and DNS run off the display loop. Publish only pointers into the static table.
static const zones::Zone *result=nullptr;
static std::atomic<bool> ready{false};
inline void worker(void *) {
    result=request();
    ready=true;
    vTaskDelete(nullptr);
}

inline void tick(bool online, bool connected, bool synced) {
    changed=false;
    if (clockcfg::timezone) return;
    if (connected) lookup.connect();
    if (ready.exchange(false)) {
        bool valid=lookup.finish(online && result);
        if (!lookup.stale && online) {
            const auto *next=valid ? result : nullptr;
            changed=next!=active;
            active=next;
            if (active) Serial.printf("Zone detected via Wi-Fi %s\n",active->name);
            else Serial.println("Zone lookup failed, using Sydney fallback");
        }
    }
    if (online && synced && lookup.start(millis())) {
        if (xTaskCreate(worker,"zone",8192,nullptr,1,nullptr)!=pdPASS) {
            lookup.finish(false);
            changed=active!=nullptr;
            active=nullptr;
            Serial.println("Zone task unavailable, using Sydney fallback");
        }
    }
}
}

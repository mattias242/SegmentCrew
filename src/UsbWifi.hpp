#pragma once
#include "PhoneProfiles.hpp"

// One line per acknowledgement, below the ESP32 UART buffer size.
// Hex preserves UTF-8, spaces and delimiters. It provides no encryption.
namespace usbwifi {
inline int nibble(char c) {
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    return -1;
}

template<size_t N>
bool decode(const char *s, size_t len, char (&out)[N]) {
    if (len%2 || len/2 >= N) return false;
    for (size_t i=0;i<len;i+=2) {
        int hi=nibble(s[i]), lo=nibble(s[i+1]);
        if (hi<0 || lo<0 || !(hi || lo)) return false;
        out[i/2]=char(hi*16+lo);
    }
    out[len/2]=0;
    return true;
}

struct Batch {
    phone::Profiles pending{};
    unsigned expected=0;
    bool replace=false;
    void clear() { pending=phone::Profiles{}; expected=0; replace=false; }
    bool add(const char *data) {
        if (pending.count>=expected) return false;
        const char *sep=strchr(data,':');
        phone::Entry e{};
        if (!sep || sep==data || !decode(data,sep-data,e.ssid) ||
            !decode(sep+1,strlen(sep+1),e.password)) return false;
        size_t n=strlen(e.password);
        if (n && n<8) return false;
        if (n==64) for (size_t i=0;i<n;++i) {
            char c=e.password[i];
            if (nibble(c)<0 && !(c>='A' && c<='F')) return false;
        }
        for (unsigned i=0;i<pending.count;++i)
            if (!strcmp(e.ssid,pending.entries[i].ssid)) return false;
        pending.entries[pending.count++]=e;
        return true;
    }
    // New list first. Never evict an unlisted profile silently.
    bool finish(const phone::Profiles &saved) {
        if (!expected || pending.count!=expected) return false;
        if (!replace) for (unsigned i=0;i<saved.count;++i) {
            unsigned j=0;
            while (j<pending.count && strcmp(saved.entries[i].ssid,pending.entries[j].ssid)) ++j;
            if (j<pending.count) continue;
            if (j==phone::Profiles::capacity) return false;
            pending.entries[pending.count++]=saved.entries[i];
        }
        return pending.valid();
    }
};

struct Session {
    Batch batch;
    bool ready=false;
    void reset() { batch.clear(); ready=false; }
    template<class Store>
    const char *command(const char *line,const phone::Profiles &saved,Store store) {
        if (!strcmp(line,"SCW1 HELLO")) {
            reset();
            ready=true;
            return "SCW1 READY";
        }
        if (!ready) return nullptr;
        if (!strncmp(line,"SCW1 BEGIN ",11) && strlen(line)==13 &&
            (line[11]=='M' || line[11]=='R') && line[12]>='1' && line[12]<='8') {
            batch.clear();
            batch.replace=line[11]=='R';
            batch.expected=line[12]-'0';
            return "SCW1 OK";
        }
        if (!strncmp(line,"SCW1 ADD ",9) && batch.add(line+9)) return "SCW1 OK";
        const char *reply="SCW1 INVALID";
        if (!strcmp(line,"SCW1 SAVE") && batch.expected && batch.pending.count==batch.expected) {
            if (!batch.finish(saved)) reply="SCW1 FULL";
            else reply=store(batch.pending) ? "SCW1 SAVED" : "SCW1 STORAGE";
        }
        reset();
        return reply;
    }
};

#ifdef ARDUINO
inline bool store(const phone::Profiles &profiles) {
    Preferences prefs;
    return prefs.begin("crew-wifi",false) &&
        prefs.putBytes("profiles",&profiles,sizeof(profiles))==sizeof(profiles);
}

inline void tick() {
    static Session session;
    static uint32_t activity;
    static char line[212];
    static size_t used=0;
    if ((used || session.ready) && millis()-activity>15000) {
        session.reset();
        memset(line,0,sizeof(line));
        used=0;
    }
    for (unsigned i=0;i<sizeof(line) && Serial.available();++i) {
        int c=Serial.read();
        activity=millis();
        if (c=='\n') {
            if (used>=sizeof(line)) session.reset();
            else {
                auto reply=session.command(line,phone::profiles,store);
                if (reply) {
                    Serial.println(reply);
                    if (!strcmp(reply,"SCW1 SAVED")) {
                        Serial.flush();
                        ESP.restart();
                    }
                }
            }
            memset(line,0,sizeof(line));
            used=0;
        } else if (c<=0 || used>=sizeof(line)-1) used=sizeof(line);
        else line[used++]=char(c);
    }
}
#endif
}

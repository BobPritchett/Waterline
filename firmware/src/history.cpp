#include "history.h"
#include "forecast.h"

#ifndef WATERLINE_HISTORY_HOST_TEST
#include <esp_crc.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#endif
#include <memory>
#include <new>
#include <stddef.h>
#include <string.h>

namespace {

// Guard the journal against a single bad network-time update. A new clock
// or a jump has to agree with elapsed device time before we use it.
struct JournalClock {
    time_t previous=0;
    uint32_t checked=0, since=0;
    bool stable=false;
    bool accept(time_t utc,uint32_t ms){
        if(utc<1735689600LL || utc>=4102444800LL){ // 2025 through 2099
            previous=0;stable=false;
            return false;
        }
        time_t drift=utc-previous-time_t((ms-checked)/1000);
        if(!previous || drift>2 || drift< -2){
            since=ms;stable=false;
        }
        previous=utc;checked=ms;
        if(ms-since>=3000)stable=true;
        return stable;
    }
};

bool validTemp(float t) {
    return t >= -50 && t <= 150;
}

struct Observation {
    uint32_t ms;
    float water;
};

forecast::Learner* learner=nullptr;

// All ages use unsigned elapsed milliseconds. Wall time can step at NTP
// sync, and millis() wraps during normal unattended use.
struct Trend {
    Observation last{};
    bool known = false;
    Observation points[100];  // retain one trend point per ~30 s
    int count = 0;
    float target;
    int mode;
    char source[16];
    int eta = -1;
    bool stalled = false;
    float etaTarget=NAN;
    bool nearTarget=false,estimated=false;

    void resetRun() {
        count = 0;
        eta = -1;
        stalled = false;
        etaTarget=NAN;
        nearTarget=estimated=false;
    }

    void observe(const Body& b, uint32_t at, bool master, const Panel* panel=nullptr, int index=-1) {
        if (!b.active || !validTemp(b.temp)) {
            resetRun();
            return;
        }
        last = {at, b.temp};
        known = true;
        if (!validTemp(b.target) || b.temp >= b.target || (b.heatMode != 1 && b.heatMode != 4)) {
            resetRun();
            return;
        }
        if (count && (b.target != target || b.heatMode != mode || strcmp(b.source, source)
                      || at == points[count-1].ms || at - points[count-1].ms > 90000))
            resetRun();
        target = b.target;
        mode = b.heatMode;
        memcpy(source, b.source, sizeof(source));
        // Control and readback can sample in rapid succession. Preserve the
        // whole warning window while still updating the dial on every sample.
        if (count && at - points[count-1].ms < 28000) return;
        int drop = count == 100 ? 1 : 0;
        while (drop < count && at - points[drop].ms > 2700000) ++drop;
        if (drop) {
            count -= drop;
            memmove(points, points + drop, count * sizeof(*points));
        }
        points[count++] = last;
        eta = -1;

        // The warning compares to the last sample at or before 15 minutes
        // ago. The fit independently needs a rise inside the recent window.
        int recent = 0;
        while (at - points[recent].ms > 900000) ++recent;
        int baseline = recent - (at - points[recent].ms < 900000);
        stalled = master && baseline >= 0 && b.temp <= points[baseline].water;
        float slope=fit(recent);
        if (panel && learner && index>=0) {
            auto estimate=learner->predict(index,panel->fahrenheit(b.temp),panel->fahrenheit(panel->air),
                panel->fahrenheit(b.target),slope*(panel->celsius ? 108.f : 60.f),
                (at-points[0].ms)/1000.f,stalled,b.temp>points[0].water);
            etaTarget=estimate.goal;
            estimated=estimate.learned;
            nearTarget=estimate.nearTarget;
            if (nearTarget) stalled=false;
            eta=estimate.seconds;
        } else if (slope > 0) {
            float seconds = (b.target - b.temp) / slope;
            if (seconds >= 1 && seconds <= 86400) eta = lroundf(seconds);
        }
    }

    float fit(int recent) const {
        const uint32_t at=last.ms;
        if (count < 6 || at - points[0].ms < 300000 ||
            last.water <= points[0].water || last.water <= points[recent].water) return 0;
        // Regress on seconds relative to this observation to avoid epoch
        // precision loss. A flat, negative or very slow fit has no ETA.
        float x = 0, y = 0, xx = 0, xy = 0;
        for (int i = 0; i < count; ++i) {
            float dt = -float(at - points[i].ms) / 1000;
            float dy = points[i].water - last.water;
            x += dt;
            y += dy;
            xx += dt * dt;
            xy += dt * dy;
        }
        return (count * xy - x * y) / (count * xx - x * x);
    }

    void display(Body& b, uint32_t now) {
        uint32_t age = now - last.ms;
        if (age > 900000) known = false;
        b.recent = known ? last.water : NAN;
        b.ageSec = known ? int(age / 1000) : -1;
        b.etaSec = eta > int(age / 1000) ? eta - int(age / 1000) : -1;
        b.stalled = stalled;
        b.nearTarget=nearTarget;
        b.etaTarget=etaTarget;
        b.estimated=estimated;
    }
};

struct PanelTrend {
    Trend modes[2];
    bool seen = false, celsius = false;
    uint32_t previous = 0;
    char identity[65] = {};

    bool update(Panel& p, uint32_t ms, bool master, int panel=-1) {
        bool fresh = p.result == PanelResult::Ok && ms - p.sampledMs <= 90000;
        if (fresh && (p.celsius != celsius || strcmp(p.identity, identity))) {
            seen = false;
            celsius = p.celsius;
            memcpy(identity, p.identity, sizeof(identity));
            for (auto& mode : modes) {
                mode.known = false;
                mode.resetRun();
            }
        }
        bool added = fresh && (!seen || p.sampledMs != previous);
        if (added) {
            seen = true;
            previous = p.sampledMs;
        }
        for (int i = 0; i < 2; ++i) {
            if (!fresh && (ms-p.sampledMs>90000 ||
                    (p.result!=PanelResult::Tcp && p.result!=PanelResult::Timeout)))
                modes[i].resetRun();
            if (added) {
                int index=panel<0 ? -1 : 2*panel+i;
                if (index>=0 && learner)
                    learner->profile[index].bind(forecast::Metadata::tag(p,panel==1 && !master));
                modes[i].observe(p.body[i],p.sampledMs,master,&p,index);
            }
            modes[i].display(p.body[i], ms);
        }
        return added;
    }
};

// One journal slot is programmed once, with two completed minutes. Keep
// native units and distinct observations for all four modes. A missing
// probe, inactive mode or unavailable panel is never carried forward.
constexpr int16_t Missing = INT16_MIN;
struct Minute {
    uint32_t utc; // UTC minute since epoch
    int16_t water[4], air[2]; // tenths
    uint8_t second[2], present, celsius;

    forecast::Reading reading(int mode,const forecast::Metadata& metadata) const {
        int panel=mode/2;
        auto value=[&](int16_t t) -> float {
            if (t==Missing || !(present & (1<<panel))) return NAN;
            return celsius & (1<<panel) ? t*0.18f+32 : t*0.1f;
        };
        return {utc*60+second[panel],value(water[mode]),value(air[panel]),
                metadata.target(mode),metadata.demand(mode),metadata.site[panel]};
    }

    void capture(int panel, const Panel& p, uint8_t secondOfMinute) {
        auto encode = [](float t) -> int16_t {
            return validTemp(t) ? int16_t(lroundf(t * 10)) : Missing;
        };
        present |= 1 << panel;
        if (p.celsius) celsius |= 1 << panel;
        second[panel] = secondOfMinute;
        air[panel] = encode(p.air);
        for (int i = 0; i < 2; ++i) {
            const Body& b = p.body[i];
            water[2 * panel + i] = b.active ? encode(b.temp) : Missing;
        }
    }

    void show(int body, HistoryPoint& point) const {
        int panel = body == 2;
        if (!(present & (1 << panel))) return;
        auto fahrenheit = [&](int16_t value) -> float {
            if (value == Missing) return NAN;
            return celsius & (1 << panel) ? value * 0.18f + 32 : value * 0.1f;
        };
        point.therapy = panel && water[3] != Missing;
        point.water = fahrenheit(water[body + point.therapy]);
        point.air = fahrenheit(air[panel]);
    }
};

constexpr uint32_t Magic = 0x31474C57; // WLG1
constexpr int SectorSize = 4096;
constexpr int PartitionSize = 2 * 1024 * 1024;
struct Block {
    uint32_t magic;
    Minute rows[2];
    forecast::Metadata metadata[2];
    uint32_t checksum;

    uint32_t crc() const {
        return esp_crc32_le(0, reinterpret_cast<const uint8_t*>(this), offsetof(Block, checksum));
    }
    bool valid() const {
        return magic == Magic && rows[0].utc && rows[0].utc < rows[1].utc && checksum == crc();
    }
    bool erased() const {
        const auto* bytes = reinterpret_cast<const uint8_t*>(this);
        for (unsigned i = 0; i < sizeof(*this); ++i)
            if (bytes[i] != 0xff) return false;
        return true;
    }
};
static_assert(sizeof(Block) == 64, "journal layout");
constexpr int Slots = PartitionSize / sizeof(Block);
constexpr int PerSector = SectorSize / sizeof(Block);

// Sorted RAM ring. Only advance into a later minute, including after a
// reboot or a backward time correction. Omit completely offline minutes.
struct Log {
    Minute* rows = nullptr;
    forecast::Metadata* meta = nullptr;
    forecast::Learner* training = nullptr;
    int capacity = 0, count = 0, start = 0;
    uint32_t retired = 0;
    int nextSlot = 0, pending = 0;
    const esp_partition_t* flash = nullptr;
    bool used[PartitionSize / SectorSize] = {};

    Minute& at(int i) { return rows[(start + i) % capacity]; }
    forecast::Metadata& metadata(int i) { return meta[(start+i)%capacity]; }

    void append(const Minute& row,forecast::Metadata data={}) {
        if (count == capacity) {
            ++retired;
            start = (start + 1) % capacity;
            --count;
        }
        if (meta) metadata(count)=data;
        at(count++) = row;
    }

    void learn(int index) {
        if (!training || !meta) return;
        // Process Therapy before clearing an inactive Filtration run.
        for (int mode=3;mode>=0;--mode) {
            auto r=at(index).reading(mode,metadata(index));
            const auto& filtration=training->profile[2];
            training->profile[mode].observe(r,mode==3 && filtration.site==r.site ? &filtration.run : nullptr);
        }
    }

    int lowerBound(uint32_t minute) {
        int lo = 0, hi = count;
        while (lo < hi) {
            int mid = lo + (hi - lo) / 2;
            if (at(mid).utc < minute) lo = mid + 1;
            else hi = mid;
        }
        return lo;
    }

    // Recover without a hot metadata sector. A torn write fails its CRC
    // and its slot is skipped. Never initialize an unrelated data image.
    bool recover(const Block* image, int slots) {
        int latest = -1;
        bool recognized = true, blank = true;
        for (int i = 0; i < slots; ++i) {
            const Block& block = image[i];
            if (block.erased()) continue;
            blank = false;
            used[i / PerSector] = true;
            if (block.valid()) {
                if (latest < 0 || block.rows[1].utc > image[latest].rows[1].utc) latest = i;
            } else if ((block.magic & Magic) != Magic) {
                // A torn program or erase can leave some intended zeroes
                // at one. Other headers could be an unrelated image.
                recognized = false;
            }
        }
        nextSlot = (latest + 1) % slots;
        for (int n = 0; n < slots; ++n) {
            const Block& block = image[(nextSlot + n) % slots];
            if (!block.valid()) continue;
            for (int i=0;i<2;++i) {
                const auto& row=block.rows[i];
                if (!count || row.utc > at(count-1).utc) {
                    append(row,block.metadata[i]);
                    learn(count-1);
                }
            }
        }
        // At sector boundaries the writer reclaims the entire oldest
        // sector. Within a sector it may only program untouched slots.
        if (latest < 0 && !image[0].erased()) nextSlot = 1;
        while (nextSlot % PerSector && !image[nextSlot].erased())
            nextSlot = (nextSlot + 1) % slots;
        return recognized && (blank || latest >= 0 || image[0].magic == Magic);
    }

    bool flush() {
        Block block{};
        block.magic = Magic;
        block.rows[0] = at(count-2);
        block.rows[1] = at(count-1);
        if (meta) {
            block.metadata[0]=metadata(count-2);
            block.metadata[1]=metadata(count-1);
        }
        block.checksum = block.crc();
        size_t offset = nextSlot * sizeof(Block);
        int sector = nextSlot / PerSector;
        if (nextSlot % PerSector == 0 && used[sector] &&
            esp_partition_erase_range(flash, offset, SectorSize) != ESP_OK) return false;
        Block check;
        if (esp_partition_write(flash, offset, &block, sizeof(block)) != ESP_OK ||
            esp_partition_read(flash, offset, &check, sizeof(check)) != ESP_OK ||
            memcmp(&block, &check, sizeof(block))) return false;
        used[sector] = true;
        nextSlot = (nextSlot + 1) % Slots;
        return true;
    }

    bool advance(uint32_t minute) {
        // A backward correction may discard only uncommitted future rows.
        bool changed=false;
        while(pending && minute<at(count-1).utc){
            --pending;--count;changed=true;
        }
        if (pending == 2 && minute > at(count-1).utc) {
            if (flash && !flush()) flash = nullptr;
            learn(count-2);
            learn(count-1);
            pending = 0;
        }
        return changed;
    }

    bool capture(uint32_t minute, uint8_t second, int panel, const Panel& p, bool extraPool=false) {
        if (!rows || !minute) return false;
        if (!count || minute > at(count-1).utc) {
            Minute row{};
            row.utc = minute;
            append(row);
            ++pending;
        }
        Minute& row = at(count-1);
        if (!pending || row.utc != minute || row.present & (1 << panel)) return false;
        row.capture(panel, p, second);
        if (meta) metadata(count-1).capture(panel,p,extraPool);
        return true;
    }
};

PanelTrend trends[2];
Log logbook;
// Only the last two minutes can still change or be dropped on clock correction.
// Freeze those and follow the committed rows as older slots are reused.
struct HistorySnapshot {
    uint32_t retired;
    int committed, count;
    Minute rows[2];
    forecast::Metadata meta[2];
} snapshot{};
HistoryPoint* points = nullptr;
HistoryDay view{};
constexpr int MaxMinutes = 1500; // 25 h fallback day
constexpr int MaxDays = 47; // 65,536 minutes plus partial local days
uint32_t dayStart[MaxDays], dayEnd[MaxDays];
int days = 0, cachedDay = -1, cachedBody = -1;
bool datesChanged = true;
int recovered = 0;

} // namespace

bool beginHistory() {
    constexpr int caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    points = static_cast<HistoryPoint*>(heap_caps_malloc(MaxMinutes * sizeof(HistoryPoint), caps));
    if (!points) return false;
    logbook.capacity = 2 * Slots;
    logbook.rows = static_cast<Minute*>(heap_caps_malloc(logbook.capacity * sizeof(Minute), caps));
    if (!logbook.rows) return false;
    // Leave the existing log and live trend fit operational even when PSRAM
    // cannot hold the optional predictor. No heap allocations in the hot path.
    logbook.meta=static_cast<forecast::Metadata*>(heap_caps_malloc(logbook.capacity*sizeof(forecast::Metadata),caps));
    if (logbook.meta) {
        void* memory=heap_caps_malloc(sizeof(forecast::Learner),caps);
        if (memory) learner=logbook.training=new (memory) forecast::Learner{};
    }
    const auto* flash = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        static_cast<esp_partition_subtype_t>(0x40), "waterlog");
    if (!flash || flash->size != PartitionSize || flash->encrypted) return false;
    const void* image = nullptr;
    esp_partition_mmap_handle_t handle;
    if (esp_partition_mmap(flash, 0, PartitionSize, ESP_PARTITION_MMAP_DATA, &image, &handle) != ESP_OK)
        return false;
    bool ok = logbook.recover(static_cast<const Block*>(image), Slots);
    recovered = logbook.count;
    esp_partition_munmap(handle);
    if (ok) logbook.flash = flash;
    return ok;
}

bool historyWritable() {
    return logbook.flash != nullptr;
}

int recoveredMinutes() { return recovered; }
int heatingSamples(int mode) {
    return learner && mode>=0 && mode<4 ? learner->profile[mode].count : 0;
}
int beginHistoryExport() {
    snapshot.retired=logbook.retired;
    snapshot.count=logbook.count;
    snapshot.committed=logbook.count-logbook.pending;
    for(int i=0;i<logbook.pending;++i){
        snapshot.rows[i]=logbook.at(snapshot.committed+i);
        snapshot.meta[i]=logbook.meta?logbook.metadata(snapshot.committed+i):forecast::Metadata{};
    }
    return snapshot.count;
}
HistoryRead historySample(int offset,uint32_t& utcMinute,int mode,float& waterF,float& airF,float& targetF,int& demand) {
    if (offset<0 || offset>=snapshot.count || mode<0 || mode>=4) return HistoryRead::Missing;
    int tail=offset-snapshot.committed;
    uint32_t skipped=logbook.retired-snapshot.retired;
    if(tail<0 && uint32_t(offset)<skipped) return HistoryRead::Overwritten;
    int index=tail<0 ? offset-int(skipped) : 0;
    const auto& row=tail>=0 ? snapshot.rows[tail] : logbook.at(index);
    if (!(row.present & (1<<(mode/2)))) return HistoryRead::Missing;
    const auto r=row.reading(mode,tail>=0 ? snapshot.meta[tail] :
                             logbook.meta ? logbook.metadata(index) : forecast::Metadata{});
    utcMinute=row.utc;
    waterF=r.water;
    airF=r.air;
    targetF=r.target;
    demand=r.demand;
    return HistoryRead::Present;
}

bool historyTimeValid(time_t utc,uint32_t ms){
    static JournalClock clock;
    return clock.accept(utc,ms);
}

void updateHistory(Model& model, uint32_t ms, time_t utc) {
    uint32_t minute = utc > 0 ? uint32_t(utc / 60) : 0;
    if (minute && logbook.advance(minute)) {datesChanged=true;cachedDay=-1;}
    for (int i = 0; i < 2; ++i) {
        Panel& p = model.panels[i];
        if (!trends[i].update(p, ms, i == 1 && !model.extraPool,i) || !minute) continue;
        time_t observed = utc - (ms - p.sampledMs) / 1000;
        // Do not backfill stale data when the clock first becomes valid.
        if (observed / 60 == minute && logbook.capture(minute, observed % 60, i, p,i==1 && model.extraPool)) {
            datesChanged = true;
            cachedDay = -1;
        }
    }
}

int historyDays() {
    if (!datesChanged) return days;
    datesChanged = false;
    days = 0;
    // Jump to the preceding day with data, omitting outages. Local
    // boundaries use mktime, not 86400-second subtraction.
    int end = logbook.count;
    while (end && days < MaxDays) {
        time_t stamp = time_t(logbook.at(end-1).utc) * 60;
        struct tm local{};
        if (!localtime_r(&stamp, &local)) break;
        local.tm_hour = local.tm_min = local.tm_sec = 0;
        local.tm_isdst = -1;
        time_t midnight = mktime(&local);
        if (midnight < 0 || midnight > stamp) break;
        dayStart[days] = midnight / 60;
        dayEnd[days] = stamp / 60 + 1;
        end = logbook.lowerBound(dayStart[days++]);
    }
    return days;
}

const HistoryDay& historyDay(int daysBack, int body) {
    static const HistoryDay empty{};
    if (body < 0 || body > 2 || daysBack < 0 || daysBack >= historyDays()) return empty;
    if (daysBack == cachedDay && body == cachedBody) return view;
    cachedBody = body;
    cachedDay = daysBack;
    view.points = points;
    view.count = 0;
    int i = logbook.lowerBound(dayStart[daysBack]);
    uint32_t minute = logbook.at(i).utc;
    while (minute < dayEnd[daysBack] && view.count < MaxMinutes) {
        time_t stamp = time_t(minute) * 60;
        struct tm local{};
        localtime_r(&stamp, &local);
        if (!view.count) strftime(view.date, sizeof(view.date), "%b %d, %Y", &local);
        HistoryPoint& point = points[view.count++];
        point = {uint16_t(local.tm_hour * 60 + local.tm_min), NAN, NAN, false};
        if (i < logbook.count && logbook.at(i).utc == minute)
            logbook.at(i++).show(body, point);
        ++minute;
    }
    return view;
}

#include "../test/history.inc"

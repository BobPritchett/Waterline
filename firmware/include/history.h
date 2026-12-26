#pragma once
#include "model.h"

// Call on the UI thread, after configuring TZ. Only pass the live model.
bool beginHistory();
bool historyTimeValid(time_t utc,uint32_t ms);
void updateHistory(Model& model, uint32_t ms, time_t utc);
bool historyWritable();
int recoveredMinutes();
// Mode slots are pool, shared spa, separate filtration (or second pool), therapy.
int heatingSamples(int mode);
// One UI-thread transfer at a time. Offsets stay relative to its start.
int beginHistoryExport();
enum class HistoryRead { Missing, Present, Overwritten };
HistoryRead historySample(int offset,uint32_t& utcMinute,int mode,float& waterF,float& airF,float& targetF,int& demand);
bool historyTests();  // Synthetic data only, no flash access

struct HistoryPoint {
    uint16_t minute;       // Local minute of day. May repeat at the DST transition.
    float water, air;      // Fahrenheit, NAN for missing readings
    bool therapy;          // Master Spa uses Therapy instead of Filtration
};
struct HistoryDay {
    char date[16];
    int count;
    const HistoryPoint* points;  // Oldest first, includes gaps between samples
};

// Index 0 is the most recent day with data. The view is valid until the
// next historyDay call. Bodies are Pool, Pool Spa, Master Spa, in that order.
int historyDays();
const HistoryDay& historyDay(int daysBack, int body);

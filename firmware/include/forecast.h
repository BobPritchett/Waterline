#pragma once
#include "model.h"
#include <algorithm>

// All forecasting is observational and expressed in degrees Fahrenheit. None
// of these values are inputs to the control worker.
namespace forecast {

// These eight bytes occupy one half of WLG1's previously zeroed reserved
// field. Keep the original temperatures, units, timestamps and CRC in place.
struct Metadata {
    uint8_t set[4];  // zero for legacy. 66 target codes per demand state
    uint16_t site[2]; // local model invalidation tag only, never authorization

    static uint16_t tag(const Panel& p, bool extraPool) {
        uint32_t h=extraPool ? 0u : 2166136261u;
        for (char ch : p.identity) {
            if (!ch) break;
            h=(h^uint8_t(ch))*16777619u;
        }
        return uint16_t(h%65535+1);
    }
    void capture(int panel, const Panel& p, bool extraPool) {
        site[panel]=tag(p,extraPool);
        for (int i=0;i<2;++i) {
            const auto& b=p.body[i];
            float target=p.fahrenheit(b.target);
            int value=target>=39.5f && target<104.5f ? int(lroundf(target))-39 : 66;
            int state=b.heatMode<0 ? 0 : (b.heatMode==1 || b.heatMode==4 ? 2 : 1);
            set[2*panel+i]=uint8_t(value+66*state);
        }
    }
    float target(int mode) const {
        int t=set[mode]%66;
        return !t ? NAN : float(t+39);
    }
    int demand(int mode) const { return !set[mode] ? -1 : (set[mode]-1)/66-1; }
};
static_assert(sizeof(Metadata)==8,"WLG1 metadata");

struct Reading {
    uint32_t sec;
    float water,air,target;
    int demand;
    uint16_t site;
};

struct Rate {
    float perMinute;
    int8_t water,air;
    bool legacy;
};
struct Peak {
    float water,air;
    uint32_t observed;
    bool legacy,reached;
};
struct Run {
    uint32_t last=0,anchorAt=0,peakAt=0;
    float first=0,anchor=0,peak=0,target=0;
    unsigned peakSamples=0,targetSamples=0;
    bool counted=false;
};

struct Profile {
    static constexpr int Capacity=256, PeakCount=24;
    Rate rates[Capacity]{};
    Peak peaks[PeakCount]{};
    int count=0, next=0, tops=0, nextTop=0;
    uint16_t site=0;
    Run run;

    void bind(uint16_t tag) {
        if (!tag || site==tag) return;
        // Legacy minutes can seed the first paired controller. On a later
        // configuration change discard the prior controller's profile.
        if (site) count=next=tops=nextTop=0;
        site=tag;
        run={};
    }
    void savePeak(const Reading& r,bool reached) {
        if (!run.counted) {
            nextTop=(nextTop+1)%PeakCount;
            if (tops<PeakCount) ++tops;
            run.counted=true;
        }
        auto& peak=peaks[(nextTop+PeakCount-1)%PeakCount];
        peak={reached ? r.target : run.peak,r.air,r.sec,!r.site,reached};
    }
    void observe(const Reading& r,const Run* preceding=nullptr) {
        bind(r.site);
        bool legacy=!r.site;
        float w=r.water;
        bool valid=w>=35 && w<=110 && r.air>=-50 && r.air<=150;
        // Demand can switch off at setpoint. Require two readings on a
        // continuing warm-up before retiring a lower cold-weather estimate.
        if (valid && !legacy && r.target==run.target && w>=r.target && w<=r.target+2 &&
            run.last && r.sec>run.last && r.sec-run.last<=150 && w-run.first>=2) {
            run.last=r.sec;
            if (++run.targetSamples>=2) {
                savePeak(r,true);
                run={};
            }
            return;
        }
        run.targetSamples=0;
        if (!valid || (!legacy && (r.demand!=1 || !isfinite(r.target) || w>=r.target))) {
            run={};
            return;
        }
        // A long gap, a fresh request, or cooling water breaks continuity.
        // Neither a stop nor the end of the journal is evidence of a ceiling.
        if (!run.last || r.sec<=run.last || r.sec-run.last>150 ||
            (!legacy && r.target!=run.target) || w<run.peak-1.5f) {
            run={};
            run.last=run.anchorAt=run.peakAt=r.sec;
            run.first=run.anchor=run.peak=w;
            // Therapy usually starts just before the plateau. Transfer only
            // the warm-up's starting temperature, not its filtration rate.
            if (!legacy && preceding && preceding->last && !preceding->counted &&
                preceding->target==r.target && r.sec>preceding->last &&
                r.sec-preceding->last<=150 && fabsf(preceding->peak-w)<=2)
                run.first=preceding->first;
            run.target=r.target;
            run.peakSamples=1;
            return;
        }
        run.last=r.sec;
        if (w>run.peak) {
            run.peak=w;
            run.peakAt=r.sec;
            run.peakSamples=1;
        } else if (w>=run.peak-0.25f) ++run.peakSamples;

        // An initial pipe flush can move many degrees in the first minute.
        // Use multi-minute traversals between five-degree band boundaries.
        float minutes=(r.sec-run.anchorAt)/60.f;
        float rise=w-run.anchor;
        float rate=rise/minutes;
        if (rate>1.8f) {
            run.first=run.anchor=w;
            run.anchorAt=r.sec;
        } else if (minutes>=3 && rise>=2 &&
                   (int(w/5)!=int(run.anchor/5) || minutes>=12)) {
            if (!legacy || (rise>=3 && rate>=0.2f)) {
                rates[next]={rate,int8_t((run.anchor+w)/10),int8_t(floorf(r.air/10)),legacy};
                next=(next+1)%Capacity;
                if (count<Capacity) ++count;
            }
            run.anchor=w;
            run.anchorAt=r.sec;
        }
        // Allow a slow-heating pool to establish a new anchor. Don't include
        // hours of pre-existing filtration in a new heating ramp.
        if (minutes>60 && rise<2) {
            run.anchor=w;
            run.anchorAt=r.sec;
        }
        // Learn a sustained plateau once per run, never a single highest
        // sample. A later, higher sustained plateau replaces this one.
        if (run.peak-run.first>= (legacy ? 8 : 3) && run.peakSamples>=3 &&
            r.sec-run.peakAt>=450 && (legacy ? run.peak>=95 : run.peak>=r.target-4)) {
            savePeak(r,false);
        }
    }
};

struct Estimate {
    float goal=NAN;
    int seconds=-1;
    bool nearTarget=false, learned=false;
};

struct Learner {
    Profile profile[4];
    struct Weighted { float value,weight; } scratch[Profile::Capacity];

    float median(int count) {
        if (!count) return NAN;
        std::sort(scratch,scratch+count,[](const Weighted& a,const Weighted& b){return a.value<b.value;});
        float half=0;
        for (int i=0;i<count;++i) half+=scratch[i].weight/2;
        for (int i=0;i<count;++i) if ((half-=scratch[i].weight)<=0) return scratch[i].value;
        return scratch[count-1].value;
    }
    float rate(const Profile& p, int band, float air) {
        int n=0;
        if (!isfinite(air)) return NAN;
        for (int i=0;i<p.count;++i) {
            auto& s=p.rates[i];
            int dw=abs(int(s.water)-band);
            int da=abs(int(s.air)-int(floorf(air/10)));
            if (dw>2 || da>2) continue;
            float weight=(s.legacy ? 1.f : 3.f)/((1+4*dw*dw)*(1+da*da));
            scratch[n++]={s.perMinute,weight};
        }
        return median(n);
    }
    float limit(int mode,float target,float air) {
        if (!isfinite(air)) return target;
        int n=0;
        uint32_t reachedAt=0;
        auto gather=[&](const Profile& p) {
            for (int i=0;i<p.tops;++i) {
                const auto& s=p.peaks[i];
                float delta=fabsf(s.air-air);
                if (delta>10 || s.water<target-4 || (s.reached && s.water<target)) continue;
                if (s.reached && s.observed>reachedAt) reachedAt=s.observed;
                scratch[n++]={s.water,(s.legacy ? 1.f : 3.f)/(1+delta/10)};
            }
        };
        gather(profile[mode]);
        // These modes see the same water, including when the final few
        // degrees happen in Therapy. Keep their measured rates separate.
        bool paired=mode>=2 && profile[2].site==profile[3].site;
        if (paired) gather(profile[mode==2 ? 3 : 2]);
        if (reachedAt) {
            int later=0;
            auto after=[&](const Profile& p) {
                for (int i=0;i<p.tops;++i) {
                    const auto& s=p.peaks[i];
                    if (!s.reached && s.observed>reachedAt && fabsf(s.air-air)<=10 &&
                        s.water>=target-4 && s.water<target) ++later;
                }
            };
            after(profile[mode]);
            if (paired) after(profile[mode==2 ? 3 : 2]);
            if (later<2) return target;
        }
        return n>=2 ? fminf(target,median(n)) : target;
    }
    Estimate predict(int mode,float water,float air,float target,float live,float elapsed,
                     bool stalled,bool rose) {
        Estimate result;
        if (!(water>=32 && water<target && target<=105)) return result;
        result.goal=limit(mode,target,air);
        result.learned=result.goal<target;
        result.nearTarget=water>=result.goal || (stalled && rose && water>=target-4);
        if (result.nearTarget || stalled) return result;
        float minutes=0;
        float weight=fminf(.75f,elapsed/1200.f);
        for (float t=water;t<result.goal;) {
            int band=int(t/5);
            float end=fminf(result.goal,(band+1)*5.f);
            float historical=rate(profile[mode],band,air);
            float pace=live;
            if (historical>0) {
                result.learned=true;
                pace=live>0 ? historical*(1-weight)+live*weight : historical;
            }
            if (!(pace>0)) return result;
            minutes+=(end-t)/pace;
            t=end;
        }
        if (minutes>0 && minutes<=1440) result.seconds=int(lroundf(minutes*60));
        return result;
    }
};
} // namespace forecast

// Read-only replay of the production journal, trend logic and forecaster.
// Build with the firmware/include directory on the include path. No hardware,
// credentials, panel transport or live commands are used.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <vector>

#define WATERLINE_HISTORY_HOST_TEST
#ifdef _WIN32
static tm* localtime_r(const time_t* t,tm* out){return localtime_s(out,t) ? nullptr : out;}
#endif
static uint32_t esp_crc32_le(uint32_t crc,const uint8_t* bytes,size_t count) {
    crc=~crc;
    while(count--) {
        crc^=*bytes++;
        for(int i=0;i<8;++i) crc=(crc>>1)^((crc&1) ? 0xedb88320u : 0u);
    }
    return ~crc;
}

// Stand-ins for the ESP-specific partition and PSRAM calls.
constexpr int ESP_OK=0, MALLOC_CAP_SPIRAM=1, MALLOC_CAP_8BIT=2;
constexpr int ESP_PARTITION_TYPE_DATA=1,ESP_PARTITION_MMAP_DATA=0;
using esp_partition_mmap_handle_t=int;
using esp_partition_subtype_t=int;
struct esp_partition_t { size_t size; bool encrypted; };
static esp_partition_t storage{2*1024*1024,false};
static std::vector<unsigned char> memory(storage.size,255);
void* heap_caps_malloc(size_t n,int){return calloc(1,n);}
auto esp_partition_find_first(int,int,const char*){return &storage;}
int esp_partition_mmap(const esp_partition_t*,size_t,size_t,int,const void** dst,int*) {
    *dst=memory.data(); return ESP_OK;
}
void esp_partition_munmap(int){}
int esp_partition_erase_range(const esp_partition_t*,size_t,size_t){return -1;}
int esp_partition_read(const esp_partition_t*,size_t offset,void* dst,size_t n) {
    assert(offset+n<=memory.size());
    memcpy(dst,memory.data()+offset,n);return ESP_OK;
}
int esp_partition_write(const esp_partition_t*,size_t offset,const void* src,size_t n) {
    assert(offset+n<=memory.size());
    memcpy(memory.data()+offset,src,n);return ESP_OK;
}

#include "../src/history.cpp"

int main(int argc,char** argv) {
    assert(historyTests());
    if (argc!=1 && argc!=6) {
        puts("Optional arguments: waterlog.bin waterF airF targetF modeIndex");
        return 1;
    }
    if (argc==6) {
        FILE* f=fopen(argv[1],"rb");
        if(!f || fread(memory.data(),1,memory.size(),f)!=memory.size() || fgetc(f)!=EOF)return 2;
        fclose(f);
        if(!beginHistory() || !logbook.count)return 3;
        int mode=atoi(argv[5]);
        if(mode<0 || mode>3)return 4;
        auto x=learner->predict(mode,float(atof(argv[2])),float(atof(argv[3])),float(atof(argv[4])),0,0,false,false);
        printf("Recovered %d rows, rates %d %d %d %d, plateaus %d. Forecast %.1f in %.1f minutes, near=%d\n",
            logbook.count,heatingSamples(0),heatingSamples(1),heatingSamples(2),heatingSamples(3),
            learner->profile[mode].tops,x.goal,x.seconds/60.,x.nearTarget);
        return 0;
    }
    assert(beginHistory());
    {
        // Original journal records have zeros in all metadata bytes.
        // Ordinary schedules and one reading at a peak must not set a cap.
        forecast::Learner old;
        auto& spa=old.profile[2];
        for(uint32_t i=0;i<120;++i)
            spa.observe({60*(i+1),85+float(i%2),38,NAN,-1,0});
        assert(!spa.count && !spa.tops);
        for(uint32_t run=0;run<3;++run) {
            for(uint32_t i=0;i<(run ? 60u : 43u);++i)
                spa.observe({9000+run*7200+i*60,fminf(101,80+i*.5f),38,NAN,-1,0});
            assert(spa.tops==int(run));
            auto forecast=old.predict(2,80,40,104,0,0,false,false);
            assert(forecast.learned && forecast.goal==(run==2 ? 101 : 104));
        }
        // Pairing the original installation preserves inferred statistics.
        spa.bind(77);
        assert(old.predict(2,80,40,104,0,0,false,false).goal==101);
        spa.bind(78);
        assert(old.predict(2,80,40,104,0,0,false,false).seconds==-1);
    }
    {
        // All setpoints and each demand state round-trip without collision.
        forecast::Metadata codes{};
        Panel item;
        for(int t=40;t<=104;++t) for(int status : {-1,0,1,4}) {
            item.body[0].target=float(t);
            item.body[0].heatMode=status;
            codes.capture(0,item,false);
            assert(codes.target(0)==t && codes.demand(0)==(status==4 ? 1 : status));
            assert(!isfinite(codes.target(1)) && codes.demand(1)==-1);
        }
    }
    Panel p{};
    p.result=PanelResult::Ok;
    p.air=40;
    strcpy(p.identity,"synthetic");
    Body& b=p.body[0];
    b.target=104;
    b.heatMode=1;
    b.active=true;
    // Two observed warm-ups with sustained demand and similar plateaus.
    for (int run=0;run<2;++run) {
        for (int t=0;t<60;++t) {
            b.temp=fminf(101,80+t*0.5f);
            int minute=30000000+run*120+t;
            logbook.advance(minute);
            assert(logbook.capture(minute,0,1,p));
        }
        logbook.advance(30000060+run*120);
    }
    assert(heatingSamples(2)>0 && heatingSamples(1)==0);
    assert(learner->profile[2].tops==2);
    assert(beginHistoryExport()==120);
    uint32_t stamp; float water,air,target; int demand;
    assert(historySample(0,stamp,2,water,air,target,demand)==HistoryRead::Present);
    assert(stamp==30000000 && water==80 && air==40 && target==104 && demand==1);
    assert(historySample(0,stamp,1,water,air,target,demand)==HistoryRead::Missing);
    int samples=heatingSamples(2);
    // Replay from fake flash. All original rows, demand and rates must survive.
    free(points);free(logbook.rows);free(logbook.meta);free(learner);
    logbook=Log{};learner=nullptr;
    assert(beginHistory() && recoveredMinutes()==120 && heatingSamples(2)==samples);
    assert(learner->profile[2].tops==2);
    auto x=learner->predict(2,80,40,104,0,0,false,false);
    assert(x.goal==101 && x.seconds==42*60 && x.learned);
    auto live=learner->predict(2,80,40,104,1,900,false,false);
    assert(live.seconds==24*60);
    auto hot=learner->predict(2,80,80,104,0,0,false,false);
    assert(hot.goal==104 && hot.seconds==-1);
    auto other=learner->predict(1,80,40,104,0,0,false,false);
    assert(other.seconds==-1 && !other.learned);
    auto cold=learner->predict(2,80,40,104,0,900,true,false);
    assert(!cold.nearTarget && cold.seconds==-1);
    auto near=learner->predict(2,101,40,104,0,0,false,false);
    assert(near.nearTarget && near.seconds==-1);
    PanelTrend trend;
    b.temp=80;p.sampledMs=1000;
    trend.update(p,p.sampledMs,true,1);
    assert(b.etaTarget==101 && b.etaSec==42*60 && b.estimated && b.target==104);
    p.result=PanelResult::Timeout;
    trend.update(p,11000,true,1);
    assert(trend.modes[0].count==1);
    p.result=PanelResult::Ok;
    p.sampledMs=20000;b.temp=101;
    trend.update(p,p.sampledMs,true,1);
    p.sampledMs=38000;
    trend.update(p,p.sampledMs,true,1);
    assert(b.nearTarget && b.target==104);
    strcpy(p.identity,"different");p.sampledMs=48000;
    trend.update(p,p.sampledMs,true,1);
    assert(heatingSamples(2)==0 && !b.nearTarget);
    // When jets start four degrees below the target, the last one degree
    // of warming can still train the plateau for the combined spa.
    p.body[1]=p.body[0];
    for (int run=0;run<3;++run) {
        for (int t=0;t<36;++t) {
            int mode=t>20;
            p.body[1-mode].active=false;
            Body& active=p.body[mode];
            active.active=true;
            active.temp=fminf(run==2 ? 104 : 101,90+t*0.5f);
            active.heatMode=active.temp>=104 ? 0 : 1;
            int minute=30000400+run*120+t;
            logbook.advance(minute);
            assert(logbook.capture(minute,0,1,p));
        }
        logbook.advance(30000436+run*120);
        assert(learner->profile[3].tops==run+1);
        assert(learner->limit(2,104,40)==(run==1 ? 101 : 104));
        assert(learner->limit(3,104,40)==(run==1 ? 101 : 104));
    }
    // Start a full 45-day download. Continue adding samples during the
    // transfer. Even the pending tail must reflect the original snapshot.
    const int count=logbook.capacity;
    assert(count==65536);
    logbook.pending=0;
    for(int i=0;i<count;++i){
        Minute row{};
        row.utc=31000000+i;
        row.present=3;
        row.water[2]=800+i%200;
        logbook.append(row);
    }
    logbook.pending=2;
    assert(beginHistoryExport()==count);
    logbook.at(count-1).water[2]=0;
    logbook.pending=0;
    for(int i=0;i<count;++i){
        assert(historySample(i,stamp,2,water,air,target,demand)==HistoryRead::Present);
        assert(stamp==31000000u+i && lroundf(water*10)==800+i%200);
        if(i%512==0){
            Minute next{};next.utc=31000000+count+i;
            logbook.append(next);
        }
    }
    assert(historySample(0,stamp,2,water,air,target,demand)==HistoryRead::Overwritten);
    puts("Forecast, journal and full 65,536-minute rolling export tests passed");
}

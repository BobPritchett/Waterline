#pragma once
#include "events.h"
#include <stddef.h>
#include <string.h>

namespace diagnostic {
struct Record {
    static constexpr uint32_t tag=0x31454c57; // WLE1
    uint32_t magic=tag, sequence=0, utc=0, uptime=0;
    int32_t a=0,b=0;
    int16_t c=0;
    EventKind kind=EventKind::Boot;
    int8_t role=-1;
    uint32_t check=0;
    uint32_t crc() const {
        const auto* bytes=reinterpret_cast<const unsigned char*>(this);
        uint32_t n=~0u;
        for(size_t i=0;i<offsetof(Record,check);++i){
            n^=bytes[i];
            for(int j=0;j<8;++j)n=(n>>1)^((0u-(n&1u))&0xedb88320u);
        }
        return ~n;
    }
    bool valid()const{return magic==tag && sequence && check==crc();}
    bool blank()const{
        const auto* bytes=reinterpret_cast<const unsigned char*>(this);
        for(size_t i=0;i<sizeof(*this);++i)if(bytes[i]!=255)return false;
        return true;
    }
};
static_assert(sizeof(Record)==32,"Event format");
// The UI loop is the only reader and writer. Other tasks use a small queue.
// No persistent head pointer or hot sector. A power cut can tear one record.
template<int Sectors> struct Store {
    static constexpr int per=4096/sizeof(Record), slots=per*Sectors;
    int head=0, count=0;
    uint32_t seq=0;
    uint8_t used[Sectors]{};
    bool dirty[Sectors]{};
    bool recover(const Record* data){
        *this={};
        bool any=false;
        for(int i=0;i<slots;++i){
            const auto& r=data[i];
            if(r.blank())continue;
            any=true;
            dirty[i/per]=true;
            if(!r.valid()){
                // Reject non-Waterline data, including unrelated partitions.
                if((r.magic&Record::tag)!=Record::tag)return false;
                continue;
            }
            ++count;
            ++used[i/per];
            if(r.sequence>seq){seq=r.sequence;head=(i+1)%slots;}
        }
        if(any && !count && data[0].magic!=Record::tag)return false;
        if(!count && any)head=1;
        while(head%per && !data[head].blank())head=(head+1)%slots;
        return true;
    }
    template<class Flash> bool append(Flash& flash,Record r){
        if(seq==UINT32_MAX)return false;
        int sector=head/per;
        if(head%per==0 && dirty[sector]){
            if(!flash.erase(sector))return false;
            count-=used[sector];
            used[sector]=0;
        }
        r.sequence=seq+1;
        r.check=r.crc();
        Record readback;
        if(!flash.put(head,r) || !flash.get(head,readback) ||
           memcmp(&r,&readback,sizeof(r)))return false;
        ++seq; ++count; ++used[sector]; dirty[sector]=true;
        head=(head+1)%slots;
        return true;
    }
};
}

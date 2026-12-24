#pragma once
#include "model.h"
#include <stdio.h>
#include <string.h>

namespace waterline {
inline constexpr const char* poolNames[]={"Pool","Main Pool","Front Pool","Rear Pool","Guest Pool","Lap Pool","Indoor Pool","Outdoor Pool"};
inline constexpr const char* spaNames[]={"Spa","Pool Spa","Master Spa","Primary Spa","Front Spa","Rear Spa","Guest Spa","Indoor Spa","Outdoor Spa"};

// Restrict input to glyphs available on the dial. Raw property names never
// change a controller binding, even if two systems share a name.
inline bool normalizeName(char (&out)[33],const char* src,bool title=false){
    int len=0;
    bool space=false;
    out[0]=0;
    for(;*src;src++){
        unsigned char c=*src;
        if(c==' '){space=len!=0;continue;}
        if(c<32 || c>126 || len+int(space)>=16)return false;
        if(title && (space||!len) && c>='a' && c<='z')c-=32;
        if(space)out[len++]=' ';
        space=false;
        out[len++]=char(c);
    }
    out[len]=0;
    return len && strcasecmp(out,"Settings") && strcasecmp(out,"Help");
}
inline bool uniqueNames(const char (&names)[3][33],const bool (&present)[3]){
    for(int i=0;i<3;i++)if(present[i]){
        if(!names[i][0])return false;
        for(int j=0;j<i;j++)if(present[j]&&!strcasecmp(names[i],names[j]))return false;
    }
    return true;
}
inline void suggestNames(Model& m){
    const char* fallback[]={"Pool","Pool Spa",m.extraPool?"Lap Pool":m.present[1]?"Master Spa":"Spa"};
    for(int i=0;i<3;i++){
        auto& dst=m.defaultNames[i];
        if(!m.present[i]){dst[0]=0;continue;}
        if(!normalizeName(dst,m.panels[i==2].property,true) || (i==1 && strlen(dst)>12))
            strcpy(dst,fallback[i]);
        else if(i==1)strcat(dst," Spa");
        for(int n=1;;n++){
            bool dup=false;
            for(int j=0;j<i;j++)if(m.present[j]&&!strcasecmp(dst,m.defaultNames[j]))dup=true;
            if(!dup)break;
            if(n==1)strcpy(dst,fallback[i]);
            else snprintf(dst,sizeof(dst),"%s %d",fallback[i],n);
        }
    }
}
} // namespace waterline

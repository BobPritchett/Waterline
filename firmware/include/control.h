#pragma once
#include "model.h"
#include <string.h>
#include <stdio.h>

namespace waterline {
inline constexpr const char* colors[]={
    "BLUER","GREENR","REDR","WHITER","MAGNTAR","SAMMOD","PARTY","ROMAN","CARIB","AMERCA","SSET","ROYAL"
};
inline int colorNumber(const char* v){
    for(int i=0;i<12;i++) if(!strcmp(v,colors[i]))return i;
    return -1;
}
inline void resultText(char (&text)[32],Intent c){
    using A=Control;
    static const char* const names[]={"Blue","Green","Red","White","Magenta","SAm",
        "Party","Romance","Caribbean","American","Sunset","Royal"};
    const char* note="Check Pentair app";
    switch(c.action){
    case A::Start: note=c.view==2?"Filtration on":c.view?"Spa on":"Heat enabled";break;
    case A::Stop: note=c.view?"Spa stopped":"Heat off";break;
    case A::SetTarget: snprintf(text,sizeof(text),"Set to %d°",c.value);return;
    case A::JetsOn: note="Therapy on";break;
    case A::JetsOff: note="Filtration on";break;
    case A::AirOn: note="Air on";break;
    case A::AirOff: note="Air off";break;
    case A::Color: case A::Restore:
        if(c.value==-1){note="Lights off";break;}
        if(c.value>=0 && c.value<12){
            snprintf(text,sizeof(text),c.action==A::Restore?"Restored %s":"Light set to %s",names[c.value]);
            return;
        }
        break;
    default:break;
    }
    snprintf(text,sizeof(text),"%s",note);
}

inline bool targetOK(float t){return t>=40 && t<=104 && t==int(t);}
// Stop and Jets-off may wait out one in-flight panel read. All actions
// still require matching controller state and a same-connection preflight.
inline bool timely(Control action,uint32_t age){
    return age<(action==Control::Stop || action==Control::JetsOff?15000u:6000u);
}
inline bool isColor(Control a){return a==Control::Color || a==Control::Restore;}
// An unrecognized program is distinct from a known, powered-off circuit.
inline int lightSelection(const Circuit& light){
    if(!light.known)return -2;
    if(!light.on)return -1;
    return light.color>=0 && light.color<12?light.color:-2;
}
inline int modeOf(int view,const Panel& p){
    return view==1 || (view==2 && p.body[1].active);
}
inline bool sameState(const Panel& a,const Panel& b,int view,Control action){
    if(view<0 || view>2 || !a.controllable || !b.controllable || a.celsius || b.celsius ||
       !a.identity[0] || strcmp(a.identity,b.identity))return false;
    if(isColor(action)){
        const auto &x=a.lights[view!=0], &y=b.lights[view!=0];
        return x.known && y.known && x.on==y.on && x.color==y.color && !strcmp(x.id,y.id);
    }
    for(int i=0;i<2;i++){
        const auto &x=a.body[i], &y=b.body[i];
        // A pool-only panel has no spa telemetry (including no numeric target).
        if(!view && i==1 && !x.id[0] && !y.id[0] && !x.active && !y.active &&
           !x.filter.known && !y.filter.known)continue;
        if(x.active!=y.active || x.mode!=y.mode || x.target!=y.target || x.gas!=y.gas ||
           strcmp(x.id,y.id) || x.filter.known!=y.filter.known ||
           strcmp(x.source,y.source) || strcmp(x.filter.id,y.filter.id)) return false;
    }
    return a.blowerOn==b.blowerOn && a.blower.known==b.blower.known &&
           !strcmp(a.blower.id,b.blower.id);
}

// Each step has a fixed destination and a closed vocabulary. No caller can
// supply object IDs, attribute names or strings from the network or the UI.
enum class Step { Denied, Done, Body, Filter, Air, Light, LightPower };
struct Change {
    Step step=Step::Denied;
    int index=0, mode=0, target=0;
    bool on=false;
    int color=-1;
};
inline Change nextChange(const Panel& p,Intent c){
    using A=Control;
    if(!p.controllable || p.celsius || c.view<0 || c.view>2)return {};
    int i=modeOf(c.view,p);
    const auto& current=p.body[i];
    if(isColor(c.action)){
        const auto& light=p.lights[c.view!=0];
        if(!light.known || c.value < -1 || c.value>=12)return {};
        if(lightSelection(light)==c.value)return {Step::Done};
        if(!light.on || c.value==-1)return {Step::LightPower,c.view!=0,0,0,c.value!=-1};
        if(lightSelection(light)<0)return {};
        return {Step::Light,c.view!=0,0,0,false,c.value};
    }
    if(c.view==0 && p.body[1].active)return {};
    bool master=c.view==2;
    switch(c.action){
    case A::AirOn: case A::AirOff:{
        bool on=c.action==A::AirOn;
        if(!c.view || !p.blower.known || (on && (!p.spaFlow || !p.body[1].active)))return {};
        if(p.blowerOn==on)return {Step::Done};
        return {Step::Air,0,0,0,on};
    }
    case A::Stop:
        if(c.view==0){
            if(current.mode==1)return {Step::Done};
            if(current.mode!=2 || !current.gas)return {};
            return {Step::Body,0,1};
        }
        if(!p.blower.known)return {};
        if(master){
            // The controller retains both mode selections independently. Disarm
            // Filtration before ending Therapy so it cannot resume heating on
            // a schedule. Never write the Filtration circuit during Stop.
            for(const auto& b:p.body)
                if(b.mode!=1 && (b.mode!=2 || !b.gas))return {};
            if(p.blowerOn)return {Step::Air,0,0,0,false};
            for(int j=0;j<2;j++)if(p.body[j].mode==2)return {Step::Body,j,1};
            if(p.body[1].active)return {Step::Filter,1,0,0,false};
            return {Step::Done};
        }
        if(!current.active)return {};
        if(p.blowerOn)return {Step::Air,0,0,0,false};
        return {Step::Filter,i,0,0,false};
    case A::SetTarget:
        if(!current.active || !targetOK(c.value) || !current.gas || current.mode!=2)return {};
        if(current.target==c.value)return {Step::Done};
        return {Step::Body,i,0,c.value};
    case A::Start: case A::JetsOn: case A::JetsOff:{
        int dest=c.view==1;
        int target=c.value, mode=2;
        if(c.action==A::Start){
            if((master && p.body[1].active) || (c.view==1 && current.active) ||
               !targetOK(target))return {};
            // Do not start Filtration with an unverified standby heat mode.
            // The transition and subsequent Stop both rely on that mapping.
            if(master && (!p.body[1].gas || (p.body[1].mode!=1 && p.body[1].mode!=2)))return {};
            if(c.view && (!p.blower.known || p.blowerOn))return {};
        }else{
            dest=c.action==A::JetsOn;
            if(!master || !current.active || i==dest || !p.blower.known ||
               !targetOK(current.target) || !current.gas)return {};
            if(p.blowerOn){
                if(dest)return {};
                return {Step::Air,0,0,0,false};
            }
            mode=current.mode;
            target=int(current.target);
        }
        const auto& body=p.body[dest];
        if(!body.gas || (body.mode!=1 && body.mode!=2) || (mode!=1 && mode!=2))return {};
        if(body.target!=target || body.mode!=mode)
            return {Step::Body,dest,body.mode!=mode?mode:0,body.target!=target?target:0};
        if(!body.active)return {Step::Filter,dest,0,0,true};
        return {Step::Done};
    }
    default:return {};
    }
}

// Validate the observed effect of exactly one step. A transition to the other
// circuit is left to IntelliCenter, including valve sequencing and cooldown.
inline bool applied(const Panel& before,const Panel& after,const Change& change){
    if(!after.controllable || strcmp(before.identity,after.identity))return false;
    int i=change.index;
    switch(change.step){
    case Step::Body:{
        const Body &b=after.body[i], &old=before.body[i];
        return b.mode==(change.mode?change.mode:old.mode) &&
               b.target==(change.target?change.target:old.target) &&
               b.active==old.active && b.gas;
    }
    case Step::Filter:
        return after.body[i].active==change.on && (!change.on ||
            (!after.body[1-i].active && after.body[i].mode==before.body[i].mode &&
             after.body[i].target==before.body[i].target));
    case Step::Light:
        return after.lights[i].known && after.lights[i].on && after.lights[i].color==change.color;
    case Step::LightPower:
        return after.lights[i].known && after.lights[i].on==change.on &&
               (!change.on || lightSelection(after.lights[i])>=0);
    case Step::Air:return after.blower.known && after.blowerOn==change.on;
    default:return false;
    }
}

inline bool readyForJets(const Panel& p,int target){
    const Body& b=p.body[0];
    return p.controllable && !p.celsius && b.active && !p.body[1].active &&
           b.gas && b.mode==2 && b.enabled && targetOK(target) && b.target==target &&
           isfinite(b.temp) && b.temp>=target-4;
}
} // namespace waterline

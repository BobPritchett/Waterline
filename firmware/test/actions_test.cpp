// Run the production worker's sequence logic against two in-memory controllers.
// No board library, LAN transport or saved credentials are linked here.
#include "../include/control.h"
#include "../include/events.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <vector>

using namespace waterline;
using IPAddress=uint32_t;
enum class Dispatch { Blocked, NoChange, Sent, Uncertain, Rejected, Unavailable };
static std::atomic<bool> simulating{false}, submitting{false};
static std::atomic<bool> cancelRequested{false};
static std::atomic<uint32_t> epoch{1};
static uint32_t now=100,writeEpoch=1;
static uint32_t millis(){return now;}
static void delay(uint32_t n){now+=n;}
static bool elapsed(uint32_t current,uint32_t deadline){return int32_t(current-deadline)>=0;}
static int requests=0;
static int uxQueueMessagesWaiting(int){return 0;}
static struct {bool isConnected(){return true;}} WiFi;
static bool allowed(){return writeEpoch==epoch.load() && !simulating.load();}
static bool autoAllowed(){return allowed() && !cancelRequested.load() && !submitting.load();}
static int identify(int,const char* id){return strcmp(id,"master")==0?1:0;}
static int layoutHint(const Panel& p){return identify(0,p.identity);}

struct Fixture {
    Model state;
    Panel wire[2];
    std::vector<Change> sent;
    bool online=true,trying=false;
    int pendingRole=-1;
    struct {int site=0;} saved;
    uint32_t pollAt=0;
    bool loseAck=false, reject=false, interrupt=false, externalTarget=false, scheduled=false;
    int unavailableAt=-1;
    bool cancelAtCheck=false;
    uint32_t latency=0;
    void publish(){}
    PanelResult readPanel(IPAddress ip,Panel& p){
        p=wire[ip-1];
        return PanelResult::Ok;
    }
    Dispatch sendStep(IPAddress ip,const Panel& expected,Intent i,uint32_t began,bool automatic,
                      Change& c,bool(*permit)()){
        Panel& p=wire[ip-1];
        delay(latency);
        if(int(sent.size())==unavailableAt)return Dispatch::Unavailable;
        if(cancelAtCheck)cancelRequested=true;
        if(millis()-began>15000 || !permit() || !sameState(expected,p,i.view,i.action) ||
           (automatic && i.action==Control::JetsOn && !readyForJets(p,int(expected.body[0].target))))
            return Dispatch::Blocked;
        c=nextChange(p,i);
        if(reject)return Dispatch::Rejected;
        Body& b=p.body[c.index];
        switch(c.step){
            case Step::Body:
                if(c.mode)b.mode=c.mode;
                if(c.target)b.target=float(c.target);
                b.enabled=b.mode==2;
                break;
            case Step::Filter:
                b.active=c.on;
                if(c.on)p.body[1-c.index].active=false;
                if(!c.on && c.index==1 && scheduled)p.body[0].active=true;
                p.spaFlow=false;
                break;
            case Step::Air:p.blowerOn=c.on;break;
            case Step::Light:p.lights[c.index].color=c.color;break;
            case Step::LightPower:p.lights[c.index].on=c.on;break;
            case Step::Done:return Dispatch::NoChange;
            default:return Dispatch::Blocked;
        }
        sent.push_back(c);
        if(interrupt)++epoch;
        if(externalTarget)p.body[1].target=99;
        return loseAck?Dispatch::Uncertain:Dispatch::Sent;
    }
#include "../src/actions.inc"
    Fixture(){
        state.hasIP=true;
        writeEpoch=epoch.load();
        for(int i=0;i<2;i++){
            address[i]=1+i;
            Panel& p=wire[i];
            strcpy(p.identity,i?"master":"shared");
            p.result=PanelResult::Ok;
            p.controllable=p.blower.known=true;
            for(auto& b:p.body){
                b.mode=1;b.gas=true;b.temp=90;b.target=95;
                strcpy(b.source,"H0001");
            }
            strcpy(p.body[0].id,"B0001");
            strcpy(p.body[1].id,"B0002");
        }
        tick();
    }
    void tick(){
        for(int i=0;i<2;i++){
            state.panels[i]=wire[i];
            state.panels[i].sampledMs=millis();
        }
        afterPoll();
    }
};

int main(){
    using A=Control;
    Intent start{A::Start,2,104},air{A::AirOn,2};
    Fixture t;
    auto& p=t.wire[1];
    assert(t.sent.empty());
    t.perform(start);
    assert(t.state.warming && t.sent.size()==2 && p.body[0].active && !p.body[1].active);
    t.perform(air);
    assert(t.state.airQueued && t.sent.size()==2);
    p.body[0].temp=99;t.tick();
    assert(t.sent.size()==2);
    p.body[0].temp=100;t.tick();
    assert(t.sent.size()==4 && !p.body[0].active && p.body[1].active &&
           p.body[1].target==104 && p.body[1].enabled && !p.blowerOn);
    t.tick();
    assert(t.sent.size()==4 && !p.blowerOn);
    p.spaFlow=true;t.tick();t.tick();
    assert(t.sent.size()==5 && p.blowerOn && !t.state.airQueued);
    const Intent stop{A::Stop,2};
    t.scheduled=true;
    t.latency=5400; // Four verified stages together exceed the old shared budget.
    t.perform(stop);
    assert(t.sent.size()==9 && !p.body[1].active && !p.blowerOn && p.body[0].active &&
           !p.body[0].enabled && !p.body[1].enabled && t.state.controlResult==1 &&
           t.sent[5].step==Step::Air && t.sent[6].step==Step::Body && t.sent[6].index==0 &&
           t.sent[7].step==Step::Body && t.sent[7].index==1 &&
           t.sent[8].step==Step::Filter && t.sent[8].index==1 && !t.sent[8].on);
    t.tick();assert(t.sent.size()==9);

    Fixture filtration;
    filtration.perform(start);
    filtration.perform(stop);
    assert(filtration.wire[1].body[0].active && !filtration.wire[1].body[0].enabled &&
           !filtration.state.warming && filtration.sent.size()==3 &&
           filtration.sent.back().step==Step::Body);
    Fixture idle;
    for(auto& b:idle.wire[1].body){b.mode=2;b.enabled=true;}
    idle.tick();idle.perform(stop);
    assert(idle.sent.size()==2 && !idle.wire[1].body[0].enabled && !idle.wire[1].body[1].enabled);
    Fixture unknown;
    unknown.wire[1].body[1].gas=false;unknown.tick();unknown.perform(start);
    assert(unknown.sent.empty() && !unknown.state.warming && unknown.state.controlResult==2);
    Fixture competing;
    for(auto& b:competing.wire[1].body){b.mode=2;b.enabled=true;}
    competing.wire[1].body[1].active=true;competing.externalTarget=true;
    competing.tick();competing.perform(stop);
    assert(competing.sent.size()==1 && competing.state.controlResult==2 &&
           competing.state.panels[1].result==PanelResult::Searching &&
           competing.wire[1].body[1].active);

    Fixture early;
    early.perform(start);
    early.perform({A::JetsOn,2});early.perform({A::JetsOff,2});
    assert(!early.state.warming && early.wire[1].body[0].active);
    early.wire[1].body[0].temp=100;early.tick();
    assert(!early.wire[1].body[1].active);
    early.perform({A::JetsOn,2});
    early.wire[1].body[1].temp=100;
    early.wire[1].body[0].temp=90;early.tick();
    early.perform({A::JetsOff,2});
    early.wire[1].body[0].temp=100;early.tick();
    assert(!early.state.warming && early.wire[1].body[0].active);

    Fixture lost;
    lost.loseAck=true;
    lost.perform(start);
    lost.tick();lost.tick();
    assert(lost.sent.size()==1 && !lost.state.warming && lost.state.controlResult==2);
    Fixture drop;
    drop.interrupt=true;
    drop.perform(start);
    drop.tick();drop.tick();
    assert(drop.sent.size()==1 && !drop.state.warming && !drop.wire[1].body[0].active);
    Fixture app;
    app.perform(start);app.perform(air);
    app.wire[1].body[0].target=100;
    app.wire[1].body[0].temp=100;
    app.tick();
    assert(app.sent.size()==2 && !app.state.warming && !app.state.airQueued);
    Fixture reconnect;
    reconnect.perform(start);reconnect.perform(air);
    ++epoch;
    reconnect.wire[1].body[0].temp=100;
    reconnect.tick();reconnect.tick();
    assert(reconnect.sent.size()==2 && !reconnect.state.warming && !reconnect.state.airQueued);
    Fixture boot;
    boot.wire[1]=reconnect.wire[1];boot.tick();
    assert(boot.sent.empty());
    for(auto result:{PanelResult::Tcp,PanelResult::Timeout,PanelResult::Disconnected}){
        Fixture transient;
        transient.perform(start);transient.perform(air);
        assert(!transient.fastPollNeeded());
        transient.wire[1].body[0].temp=94;
        transient.wire[1].result=result;
        transient.tick();
        assert(transient.pausedJets && transient.state.warming && !transient.state.airQueued);
        now+=240000;
        transient.tick();
        assert(transient.pausedJets && transient.sent.size()==2 && !transient.fastPollNeeded());
        transient.wire[1].result=PanelResult::Ok;
        transient.wire[1].body[0].temp=99;
        transient.tick();
        assert(!transient.pausedJets && transient.state.warming && transient.fastPollNeeded());
        transient.wire[1].body[0].temp=100;
        transient.tick();transient.tick();
        assert(transient.sent.size()==4 && transient.wire[1].body[1].active);
        assert(!transient.fastPollNeeded());
    }
    for(int changed=0;changed<10;changed++){
        auto savedTime=now;
        now=UINT32_MAX-3000; // the deadline can straddle a millis() wrap
        Fixture gap;
        gap.perform(start);gap.perform(air);
        ++epoch;
        gap.linkInterrupted();
        gap.state.generation=epoch.load();
        now+=changed==1?300000:299999;
        auto& master=gap.wire[1];
        master.body[0].temp=101;
        switch(changed){
        case 2: master.body[0].target=103;break;
        case 3: master.body[1].mode=2;break;
        case 4: master.body[0].mode=1;break;
        case 5: strcpy(master.identity,"unknown");break;
        case 6: master.result=PanelResult::Ambiguous;break;
        case 7: master.body[0].active=false;master.body[1].active=true;break;
        case 8: master.blowerOn=true;break;
        case 9: gap.cancelSession();break;
        }
        gap.tick();gap.tick();
        assert(!gap.state.airQueued && !gap.state.warming && gap.sent.size()==(changed?2:4));
        now=savedTime;
    }
    for(int step:{0,1}){
        Fixture preflight;
        preflight.perform(start);
        preflight.wire[1].body[0].temp=100;
        preflight.unavailableAt=2+step;
        preflight.tick();
        assert(preflight.state.warming==!step && preflight.sent.size()==size_t(2+step));
        preflight.unavailableAt=-1;
        preflight.tick();preflight.tick();
        assert(preflight.sent.size()==(step?3:4) && !preflight.state.warming);
    }
    Fixture withdraw;
    withdraw.perform(start);
    withdraw.cancelAtCheck=true;
    withdraw.wire[1].body[0].temp=101;
    withdraw.tick();cancelRequested=false;withdraw.tick();
    assert(!withdraw.state.warming && withdraw.sent.size()==2);
    Fixture uncertainJets;
    uncertainJets.perform(start);
    uncertainJets.loseAck=true;
    uncertainJets.wire[1].body[0].temp=100;
    uncertainJets.tick();uncertainJets.loseAck=false;uncertainJets.tick();
    assert(!uncertainJets.state.warming && uncertainJets.sent.size()==3);
    Fixture shared;
    shared.perform({A::Start,0,89});
    assert(shared.wire[0].body[0].active && shared.wire[0].body[0].enabled);
    shared.perform({A::Start,1,104});
    assert(shared.wire[0].body[1].active && !shared.wire[0].body[0].active);
    shared.perform({A::Stop,1});
    assert(!shared.wire[0].body[1].active && !shared.wire[0].body[0].active &&
           shared.wire[0].body[0].enabled && shared.wire[0].body[0].target==89);

    Fixture lights;
    auto& lamp=lights.wire[1].lights[1];
    lamp.known=true;lamp.color=1;
    lights.tick();lights.perform({A::Color,2,0});
    assert(lights.sent.size()==2 && lights.sent.front().step==Step::LightPower &&
           lights.sent.back().step==Step::Light && lamp.on && lamp.color==0);
    lights.tick();
    assert(lights.state.canRestore[2] && lights.state.restoreColor[2]==-1);
    lights.perform({A::Restore,2});
    assert(!lamp.on && lights.sent.size()==3 && !lights.state.canRestore[2]);
    lamp.on=true;lamp.color=2;lights.tick();
    lights.perform({A::Color,2,-1});lights.tick();
    assert(!lamp.on && lights.state.canRestore[2] && lights.state.restoreColor[2]==2);
    lights.perform({A::Restore,2});
    assert(lamp.on && lamp.color==2 && lights.sent.size()==5 && !lights.state.canRestore[2]);
    lights.perform({A::Color,2,0});lamp.on=false;lights.tick();
    assert(!lights.state.canRestore[2]);
    Fixture uncertain;
    uncertain.wire[1].lights[1]=lamp;
    uncertain.loseAck=true;uncertain.tick();uncertain.perform({A::Color,2,3});
    assert(uncertain.sent.size()==1 && uncertain.state.controlResult==2);

    Fixture accessories;
    auto& light=accessories.wire[1].lights[1];
    light.known=light.on=true;light.color=3;
    accessories.tick();accessories.perform(start);accessories.perform(air);
    accessories.loseAck=true;
    accessories.perform({A::Color,2,0});
    assert(accessories.state.controlResult==1 && accessories.state.canRestore[2] &&
           accessories.state.restoreColor[2]==3 && accessories.state.warming && accessories.state.airQueued);
    accessories.reject=true;
    accessories.perform({A::Color,2,1});
    assert(accessories.state.controlResult==2 && accessories.state.warming && accessories.state.airQueued);
    accessories.reject=accessories.loseAck=false;
    accessories.wire[1].body[0].temp=100;
    accessories.tick();
    assert(accessories.wire[1].body[1].active && accessories.state.airQueued);
    accessories.wire[1].spaFlow=true;
    accessories.reject=true;accessories.tick();
    accessories.reject=false;accessories.tick();
    assert(!accessories.state.airQueued && !accessories.wire[1].blowerOn);

    Fixture estate;
    auto& pool=estate.wire[1];
    estate.state.extraPool=true;
    pool.body[1]=Body{};pool.blower.known=false;
    pool.lights[0].known=true;pool.lights[0].color=2;
    estate.tick();estate.perform({A::Start,2,89});
    assert(pool.body[0].active && pool.body[0].enabled && pool.body[0].target==89 &&
           !estate.wire[0].body[0].active && !estate.state.warming);
    estate.perform({A::Color,2,2});estate.tick();
    assert(pool.lights[0].on && estate.state.canRestore[2] && !estate.state.canRestore[0]);
    estate.perform({A::Restore,2});
    assert(!pool.lights[0].on);
    estate.perform(stop);
    assert(!pool.body[0].enabled && pool.body[0].active);
    auto count=estate.sent.size();
    estate.perform({A::JetsOn,2});estate.perform({A::AirOn,2});
    assert(estate.sent.size()==count);
    estate.state.present[2]=false;estate.perform({A::Start,2,89});
    assert(estate.sent.size()==count);
    puts("Simulated worker sequences passed");
}

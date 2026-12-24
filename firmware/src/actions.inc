// Network worker only. No session, intent, queued accessory or write is stored
// in flash. The controller owns physical sequencing, timers and schedules.
uint32_t address[2]{}, feedbackUntil=0, sessionEpoch=0;
int lastColor[3]={-1,-1,-1}, standbyMode=-1;
float standbyTarget=NAN;
int sessionTarget=0;
bool autoJets=false, inTherapy=false;
uint32_t airDeadline=0;
char source[16]{}, sessionId[65]{};

void message(const char* text){
    snprintf(state.feedback,sizeof(state.feedback),"%s",text);
    feedbackUntil=millis()+4800;
}
void cancelSession(){
    sessionTarget=0;
    autoJets=inTherapy=state.warming=state.airQueued=false;
    airDeadline=0;
}
void failedIntent(Intent intent){
    if(intent.view!=2 || waterline::isColor(intent.action))return;
    if(intent.action==Control::AirOn || intent.action==Control::AirOff){
        // A failed automatic Air attempt must never be replayed.
        state.airQueued=false;
        airDeadline=0;
    }else cancelSession();
}
void forget(){
    cancelSession();
    for(int i=0;i<3;i++)state.canRestore[i]=false;
}
bool ready(int role){
    auto& p=state.panels[role];
    return online && !state.setup && !trying && pendingRole<0 && address[role] &&
           state.hasIP && p.result==PanelResult::Ok && p.controllable &&
           identify(saved.site,p.identity)==role && layoutHint(p)==role &&
           millis()-p.sampledMs<=45000 && !simulating.load();
}

bool execute(Intent intent,bool automatic=false){
    using namespace waterline;
    using A=Control;
    // The display slot chooses the bound panel. A second independent pool
    // has slot 2 but must use the pool-only control policy on that panel.
    const int slot=intent.view, role=slot==2;
    const int v=role && state.extraPool?0:slot;
    intent.view=v;
    auto& p=state.panels[role];
    if(slot<0 || slot>2 || !state.present[slot] || !ready(role) || !allowed())return false;
    if(intent.action==A::Restore){
        if(!state.canRestore[slot] || lightSelection(p.lights[v!=0])!=lastColor[slot])return false;
        intent.value=state.restoreColor[slot];
    }
    if(v==2 && intent.action==A::AirOff && state.airQueued && !p.blowerOn){
        state.airQueued=false;
        message("Air cancelled");
        return true;
    }
    if(v==2 && intent.action==A::AirOn && state.warming && !p.body[1].active &&
       p.blower.known && !p.blowerOn && sessionTarget){
        state.airQueued=true;
        message("Air queued");
        return true;
    }
    // A newly active Filtration reading may lag the last Therapy reading.
    // Respect a manual stop at temperature, even if that first sample is cold.
    const bool earlyStop=v==2 && intent.action==A::JetsOff && sessionTarget &&
        isfinite(p.body[1].temp) && p.body[1].temp<sessionTarget-4;
    int original=lightSelection(p.lights[v!=0]);
    state.busy=true;
    state.feedback[0]=0;
    publish();
    uint32_t began=millis();
    bool done=false;
    unsigned issued=0;
    // Longest sequence: blower, both heat modes, Therapy circuit. Distinct
    // body objects can each be written once, never twice to the same one.
    for(int k=0;k<4 && !done;k++){
        auto planned=nextChange(p,intent);
        unsigned bit=1u<<(2*int(planned.step)+planned.index);
        if(issued & bit)break;
        issued |= bit;
        Change change;
        // Stop can require four distinct changes. Give each a bounded
        // budget, with a fresh same-connection check before every write.
        uint32_t stepStart=intent.action==A::Stop?millis():began;
        Dispatch sent=sendStep(IPAddress(address[role]),p,intent,stepStart,automatic,change,allowed);
        if(sent==Dispatch::Blocked)break;
        if(sent==Dispatch::NoChange){done=true;break;}
        if(sent==Dispatch::Rejected)break;
        // Even an acknowledgement is not proof of the result. Read back after
        // the command. Only READS can be repeated, never the write.
        Panel next;
        bool verified=false;
        for(int attempt=0;attempt<3 && millis()-stepStart<15500;attempt++){
            delay(attempt?650:300);
            if(!WiFi.isConnected())break;
            auto result=readPanel(IPAddress(address[role]),next);
            if(result!=PanelResult::Ok || identify(saved.site,next.identity)!=role ||
               layoutHint(next)!=role){
                p.result=result==PanelResult::Ok?PanelResult::Ambiguous:result;
                break;
            }
            next.result=PanelResult::Ok;
            next.sampledMs=millis();
            if(applied(p,next,change)){verified=true;break;}
        }
        // A lost acknowledgement may be resolved by independent readback
        // for a terminal light/Air change. Never continue a sequence on it.
        const bool accessory=isColor(intent.action) || intent.action==A::AirOn || intent.action==A::AirOff;
        bool resolved=verified && accessory && sent==Dispatch::Uncertain &&
                      nextChange(next,intent).step==Step::Done;
        if(!verified || (sent!=Dispatch::Sent && !resolved) || !allowed()){
            if(p.result==PanelResult::Ok)p.result=PanelResult::Searching;
            break;
        }
        // Do not continue a sequence across a competing mode/target change.
        bool stoppingMaster=v==2 && intent.action==A::Stop;
        bool more=stoppingMaster ||
            (change.step==Step::Air && (intent.action==A::Stop || intent.action==A::JetsOff))
            || (change.step==Step::LightPower && change.on)
            || (change.step==Step::Body && (intent.action==A::Start || intent.action==A::JetsOn ||
                intent.action==A::JetsOff));
        if(more){
            Panel expected=p;
            if(change.step==Step::Air)expected.blowerOn=false;
            if(change.step==Step::Body){
                auto& b=expected.body[change.index];
                const auto& actual=next.body[change.index];
                b.target=actual.target;
                b.mode=actual.mode;
                if(change.mode)strcpy(b.source,actual.source);
            }
            if(change.step==Step::Filter){
                // Only a final Therapy stop reaches here. A scheduled
                // Filtration circuit is allowed to resume on its own.
                expected.body[1].active=false;
                expected.body[0].active=next.body[0].active;
            }
            if(change.step==Step::LightPower){
                auto& light=expected.lights[change.index];
                light.on=true;
                light.color=next.lights[change.index].color;
            }
            if(!sameState(expected,next,v,intent.action)){
                p.result=PanelResult::Searching;
                break;
            }
        }
        p=next;
        done=!more || nextChange(p,intent).step==Step::Done;
    }
    state.busy=false;
    pollAt=millis()+1000;
    if(!done)return false;
    if(isColor(intent.action)){
        if(!state.canRestore[slot])state.restoreColor[slot]=original;
        lastColor[slot]=intent.value;
        state.canRestore[slot]=state.restoreColor[slot]>=-1 && state.restoreColor[slot]!=lastColor[slot];
    }else if(v==2){
        if(intent.action==A::Stop)cancelSession();
        if(intent.action==A::Start){
            cancelSession();
            sessionEpoch=writeEpoch;
            sessionTarget=intent.value;
            standbyMode=p.body[1].mode;
            standbyTarget=p.body[1].target;
            strcpy(sessionId,p.identity);
            strcpy(source,p.body[0].source);
            state.warming=autoJets=true;
        }
        if(intent.action==A::SetTarget && sessionTarget)sessionTarget=intent.value;
        if(intent.action==A::JetsOn){
            inTherapy=true;
            state.warming=autoJets=false;
            if(state.airQueued)airDeadline=millis()+60000;
        }
        if(intent.action==A::JetsOff && sessionTarget){
            inTherapy=false;
            state.airQueued=false;
            standbyMode=p.body[1].mode;
            standbyTarget=p.body[1].target;
            const float temp=p.body[0].temp;
            state.warming=autoJets=earlyStop && isfinite(temp) && temp<sessionTarget-4;
            airDeadline=0;
        }
        if(intent.action==A::AirOn || intent.action==A::AirOff)state.airQueued=false;
    }
    char result[32];
    resultText(result,intent);
    message(result);
    return true;
}
void perform(Intent intent,bool automatic=false){
    bool success=execute(intent,automatic);
    if(!success){
        failedIntent(intent);
        state.busy=false;
        message("Check Pentair app");
        pollAt=millis();
    }
    state.controlResult=success?1:2;
    state.lastView=intent.view;
    ++state.completed;
    publish();
}
void afterPoll(){
    for(int i=0;i<3;i++){
        const Panel& p=state.panels[i==2];
        const auto& light=p.lights[i==1 || (i==2 && !state.extraPool)];
        if(!state.present[i] || !ready(i==2) || waterline::lightSelection(light)!=lastColor[i])state.canRestore[i]=false;
    }
    if(!sessionTarget)return;
    auto& p=state.panels[1];
    const auto& b=p.body[inTherapy];
    if(state.extraPool || !state.present[2] || !ready(1) || sessionEpoch!=epoch.load() || strcmp(sessionId,p.identity) ||
       !b.active || !b.enabled || !b.gas || b.mode!=2 || b.target!=sessionTarget || strcmp(b.source,source) ||
       (autoJets && (p.body[1].target!=standbyTarget || p.body[1].mode!=standbyMode)) ||
       (state.airQueued && p.blowerOn)){
        cancelSession();
        return;
    }
    if(uxQueueMessagesWaiting(requests) || submitting.load())return;
    writeEpoch=sessionEpoch;
    if(autoJets && waterline::readyForJets(p,sessionTarget)){
        autoJets=false;
        perform({Control::JetsOn,2},true);
    }else if(inTherapy && state.airQueued){
        if(elapsed(millis(),airDeadline)){state.airQueued=false;message("Air queue expired");}
        else if(p.spaFlow)perform({Control::AirOn,2},true);
    }
}

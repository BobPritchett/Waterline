// Pure command policy tests shared by the desktop runner and boot checks.
static bool controlTests(){
    using namespace waterline;
    using A=Control;
    using S=Step;
    char feedback[32];
    resultText(feedback,{A::Restore,2,3});
    if(strcmp(feedback,"Restored White"))return false;
    resultText(feedback,{A::Color,0,0});
    if(strcmp(feedback,"Light set to Blue"))return false;
    resultText(feedback,{A::Color,2,-1});
    if(strcmp(feedback,"Lights off"))return false;
    Panel p;
    p.controllable=true;
    strcpy(p.identity,"example");
    p.blower.known=true;
    for(auto& b:p.body){
        b.gas=b.enabled=true;
        b.target=104;
        b.mode=2;
    }
    auto& f=p.body[0];auto& t=p.body[1];
    auto plan=[&](A a,int view=2,int value=104){return nextChange(p,{a,view,value});};
    if(plan(A::Start).step!=S::Filter || plan(A::Start).index!=0 ||
       plan(A::Start,1).index!=1 || plan(A::JetsOn).step!=S::Denied ||
       plan(A::Start,0,105).step!=S::Denied || plan(A::Start,2,39).step!=S::Denied ||
       plan(A::Start,-1).step!=S::Denied)return false;
    f.active=true;
    f.temp=99;
    if(readyForJets(p,104) || plan(A::JetsOn,1).step!=S::Denied ||
       plan(A::AirOn).step!=S::Denied || plan(A::Stop,0).mode!=1 ||
       plan(A::SetTarget,2,101).target!=101)return false;
    f.temp=100;
    if(!readyForJets(p,104) || readyForJets(p,103))return false;
    f.temp=NAN;
    if(readyForJets(p,104))return false;
    t.target=101;t.mode=1;
    auto prep=plan(A::JetsOn);
    if(prep.step!=S::Body || prep.mode!=2 || prep.target!=104 || prep.index!=1)return false;
    Panel before=p;
    t.target=104;t.mode=2;
    if(!applied(before,p,prep) || sameState(before,p,2,A::JetsOn))return false;
    auto jets=plan(A::JetsOn);
    if(jets.step!=S::Filter || !jets.on || jets.index!=1)return false;
    before=p;
    f.active=false;t.active=true;
    if(!applied(before,p,jets) || plan(A::Start,0).step!=S::Denied ||
       plan(A::AirOn).step!=S::Denied || plan(A::Stop,0).step!=S::Denied)return false;
    p.spaFlow=true;
    if(plan(A::AirOn).step!=S::Air || plan(A::AirOn,0).step!=S::Denied)return false;
    p.blowerOn=true;
    if(plan(A::Stop).step!=S::Air || plan(A::JetsOff).step!=S::Air)return false;
    p.blowerOn=false;
    if(plan(A::Stop).step!=S::Body || plan(A::Stop).index!=0 || plan(A::Stop).mode!=1 ||
       plan(A::Stop,1).step!=S::Filter || plan(A::Stop,1).index!=1 || plan(A::JetsOff).index!=0 ||
       !plan(A::JetsOff).on || plan(A::Start).step!=S::Denied)return false;
    t.gas=false;
    if(plan(A::SetTarget).step!=S::Denied || plan(A::JetsOff).step!=S::Denied ||
       plan(A::Stop).step!=S::Denied)return false;
    t.gas=true;f.mode=1;
    if(plan(A::Stop).step!=S::Body || plan(A::Stop).index!=1 || plan(A::Stop).mode!=1)return false;
    t.mode=1;
    if(plan(A::Stop).step!=S::Filter || plan(A::Stop).index!=1 || plan(A::Stop).on)return false;
    t.active=false;f.active=true;
    if(plan(A::Stop).step!=S::Done)return false;
    auto& light=p.lights[1];
    light.known=true;light.color=1;
    if(plan(A::Color,2,0).step!=S::LightPower || !plan(A::Color,2,0).on ||
       plan(A::Color,2,-1).step!=S::Done || plan(A::Color,2,-2).step!=S::Denied)return false;
    before=p;
    auto power=plan(A::Color,2,0);
    light.on=true;
    if(!applied(before,p,power) || sameState(before,p,2,A::Color) ||
       plan(A::Restore,2,-1).step!=S::LightPower || plan(A::Restore,2,-1).on ||
       plan(A::Color,2,0).step!=S::Light || plan(A::Restore,2,1).step!=S::Done ||
       plan(A::Color,2,12).step!=S::Denied || plan(A::Color,0,0).step!=S::Denied)return false;
    for(int i=0;i<12;i++)if(colorNumber(colors[i])!=i)return false;
    p.celsius=true;
    if(plan(A::Stop).step!=S::Denied)return false;
    p.celsius=false;p.controllable=false;
    return plan(A::Stop).step==S::Denied && plan(A::AirOn).step==S::Denied;
}

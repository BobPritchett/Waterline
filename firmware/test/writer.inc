#include "control.inc"
namespace {
struct Sink final:Transport {
    char reply[146]{};
    int count=0;
    const char *obj="", *key="", *value="";
    bool reject=false;
    Result request(const char* b,size_t n) override {
        ++count;
        JsonDocument doc;
        if(n<2 || b[n-2]!='\r' || b[n-1]!='\n' || deserializeJson(doc,b,n))return Result::Invalid;
        auto list=doc["objectList"].as<JsonArrayConst>();
        const char* id=doc["messageID"]|"";
        if(doc.size()!=3 || doc["command"]!="SetParamList" || strlen(id)!=36 ||
           list.size()!=1 || list[0].size()!=2 || list[0]["objnam"]!=obj ||
           list[0]["params"].size()!=1 || list[0]["params"][key]!=value)return Result::Invalid;
        snprintf(reply,sizeof(reply),R"({"messageID":"other","response":200}{"messageID":"%s","response":%d})",id,reject?500:200);
        return Result::Ok;
    }
    Result receive(uint8_t* bytes,size_t& n) override {
        if(!*reply || strlen(reply)>n)return Result::Disconnected;
        n=strlen(reply);memcpy(bytes,reply,n);reply[0]=0;
        return Result::Ok;
    }
};
bool writerTests(){
    using namespace waterline;
    Sink sink;
    Panel p;
    p.controllable=true;
    strcpy(p.identity,"synthetic");
    auto& f=p.body[0];
    f.mode=2;f.target=104;f.enabled=f.gas=f.active=true;f.temp=99;
    strcpy(f.id,"B0001");
    auto& t=p.body[1];
    t.mode=2;t.target=104;t.gas=true;
    strcpy(t.filter.id,"C0002");
    p.blower.known=true;
    strcpy(p.blower.id,"C0003");
    strcpy(p.lights[1].id,"C0004");
    p.lights[1].known=p.lights[1].on=true;p.lights[1].color=1;
    Change change;
    Intent jets{Control::JetsOn,2};
    Panel other=p;
    strcpy(other.identity,"other");
    auto allow=[](){return true;};
    if(checkedStep(sink,p,other,jets,millis(),false,change,allow)!=Dispatch::Blocked ||
       checkedStep(sink,p,p,jets,millis(),true,change,allow)!=Dispatch::Blocked ||
       checkedStep(sink,p,p,jets,millis(),false,change,[](){return false;})!=Dispatch::Blocked ||
       checkedStep(sink,p,p,jets,millis()-16000,false,change,allow)!=Dispatch::Blocked || sink.count)return false;
    f.temp=100;
    sink.obj="C0002";sink.key="STATUS";sink.value="ON";
    if(checkedStep(sink,p,p,jets,millis(),true,change,allow)!=Dispatch::Sent)return false;
    sink.obj="B0001";sink.key="LOTMP";sink.value="102";
    if(issue(sink,p,nextChange(p,{Control::SetTarget,2,102}))!=Dispatch::Sent)return false;
    sink.key="MODE";sink.value="1";
    if(issue(sink,p,nextChange(p,{Control::Stop,0}))!=Dispatch::Sent)return false;
    sink.obj="C0004";sink.key="ACT";sink.value="BLUER";
    if(issue(sink,p,nextChange(p,{Control::Color,2,0}))!=Dispatch::Sent)return false;
    sink.key="STATUS";sink.value="OFF";
    if(checkedStep(sink,p,p,{Control::Color,2,-1},millis(),false,change,allow)!=Dispatch::Sent)return false;
    p.lights[1].on=false;
    sink.value="ON";
    if(checkedStep(sink,p,p,{Control::Color,2,0},millis(),false,change,allow)!=Dispatch::Sent)return false;
    if(issue(sink,p,{Step::Light,1,0,0,false,0})!=Dispatch::Blocked)return false;
    sink.obj="C0003";sink.key="STATUS";sink.value="OFF";
    p.blowerOn=true;
    sink.reject=true;
    return issue(sink,p,nextChange(p,{Control::AirOff,2}))==Dispatch::Uncertain && sink.count==7;
}
}

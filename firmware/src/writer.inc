// Compiled inside panel.cpp so only this translation unit can use the socket.
// A caller selects an intent. It never supplies fields or wire payloads.
using namespace waterline;
Dispatch issue(Transport& transport,const Panel& p,const Change& change){
    JsonDocument doc;
    char id[37];
    messageId(id);
    doc["command"]="SetParamList";
    doc["messageID"]=id;
    auto item=doc["objectList"].to<JsonArray>().add<JsonObject>();
    auto params=item["params"].to<JsonObject>();
    const char* object=nullptr;
    if(change.index<0 || change.index>1)return Dispatch::Blocked;
    const auto& body=p.body[change.index];
    switch(change.step){
    case Step::Body:
        object=body.id;
        if(change.mode){
            if(change.mode!=1 && change.mode!=2)return Dispatch::Blocked;
            params["MODE"]=change.mode==1?"1":"2";
        }
        if(change.target){
            if(!targetOK(change.target))return Dispatch::Blocked;
            params["LOTMP"]=String(change.target);
        }
        break;
    case Step::Air:
        object=p.blower.id;
        params["STATUS"]=change.on?"ON":"OFF";
        break;
    case Step::Filter:
        object=body.filter.id;
        params["STATUS"]=change.on?"ON":"OFF";
        break;
    case Step::LightPower:
        if(!p.lights[change.index].known || p.lights[change.index].on==change.on)
            return Dispatch::Blocked;
        object=p.lights[change.index].id;
        params["STATUS"]=change.on?"ON":"OFF";
        break;
    case Step::Light:
        if(lightSelection(p.lights[change.index])<0 || change.color<0 || change.color>=12)
            return Dispatch::Blocked;
        object=p.lights[change.index].id;
        params["ACT"]=colors[change.color];
        break;
    default:return Dispatch::Blocked;
    }
    if(!object || !validId(object) || !params.size())return Dispatch::Blocked;
    item["objnam"]=object;
    char line[300];
    if(doc.overflowed() || measureJson(doc)+2>sizeof(line))return Dispatch::Blocked;
    auto len=serializeJson(doc,line,sizeof(line));
    memcpy(line+len,"\r\n",2);
    if(transport.request(line,len+2)!=Result::Ok)return Dispatch::Uncertain;
    StreamReader stream{transport};
    stream.budget=32768;
    Psram ram;
    JsonDocument ack(&ram);
    for(int i=0;i<12;i++){
        if(deserializeJson(ack,stream,DeserializationOption::NestingLimit(8)) ||
           stream.status!=Result::Ok)break;
        JsonObjectConst obj=ack.as<JsonObjectConst>();
        if(!same(field(obj,"messageID"),id))continue;
        auto code=obj["response"];
        if(same(field(obj,"response"),"200") || (code.is<int>() && code.as<int>()==200))
            return Dispatch::Sent;
        return Dispatch::Rejected;
    }
    return Dispatch::Uncertain;
}

// Revalidate the entire controller and all relevant mode selections on the
// very same connection as the write. No retry on any ambiguous result.
Dispatch checkedStep(Transport& socket,const Panel& expected,const Panel& p,
                     Intent intent,uint32_t began,bool automatic,Change& change,
                     bool (*allowed)()){
    if(!sameState(expected,p,intent.view,intent.action))return Dispatch::Blocked;
    if(automatic && intent.action==Control::JetsOn &&
       !readyForJets(p,int(expected.body[0].target)))return Dispatch::Blocked;
    change=nextChange(p,intent);
    if(change.step==Step::Denied)return Dispatch::Blocked;
    if(change.step==Step::Done)return Dispatch::NoChange;
    if(millis()-began>15000 || !allowed())return Dispatch::Blocked;
    return issue(socket,p,change);
}

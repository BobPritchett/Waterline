// Included by panel.cpp so the device runs the same request and response
// paths against a fake transport, with no Wi-Fi or panel dependency.
namespace {
constexpr char inventoryRows[] = R"([
    {"objnam":"P0001","params":{"OBJTYP":"PANEL"}},
    {"objnam":"C0003","params":{"OBJTYP":"CIRCUIT","SUBTYP":"LIGHT"}},
    {"objnam":"U0001","params":{"OBJTYP":"PERMIT"}},
    {"objnam":"B0002","params":{"OBJTYP":"BODY","SUBTYP":"SPA"}},
    {"objnam":"F0001","params":{"OBJTYP":"FILTER"}},
    {"objnam":"B0001","params":{"OBJTYP":"BODY","SUBTYP":"POOL"}},
    {"objnam":"C0002","params":{"OBJTYP":"CIRCUIT","SUBTYP":"SPA"}},
    {"objnam":"bad!!","params":{"OBJTYP":"BODY"}},
    {"objnam":"C0001","params":{"OBJTYP":"CIRCUIT","SUBTYP":"POOL"}},
    {"objnam":"R0001","params":{"OBJTYP":"PRESS"}},
    {"objnam":"S0001","params":{"OBJTYP":"SYSTEM"}},
    {"objnam":"A0001","params":{"OBJTYP":"SENSE","SUBTYP":"AIR"}},
    {"objnam":"M0001","params":{"OBJTYP":"PUMP"}}
]})";
constexpr char values[] = R"([
    {"objnam":"B0002","params":{"SNAME":"Spa","STATUS":"OFF","MODE":"1","TEMP":"89","LOTMP":"104","FILTER":"C0002"}},
    {"objnam":"B0001","params":{"SNAME":"Pool","STATUS":"ON","MODE":"2","TEMP":"84.5","LOTMP":"89","HTMODE":"4","HTSRC":"H0001","FILTER":"C0001"}},
    {"objnam":"S0001","params":{"MODE":"ENGLISH","PROPNAME":"Garden pool"}},
    {"objnam":"C0003","params":{"SNAME":"Café","STATUS":"ON","USE":"BLUER"}},
    {"objnam":"C0001","params":{"SNAME":"One","STATUS":"ON"}},
    {"objnam":"C0002","params":{"SNAME":"Two","STATUS":"OFF"}},
    {"objnam":"A0001","params":{"PROBE":"81","STATUS":"OK"}},
    {"objnam":"M0001","params":{"RPM":"2400","GPM":"GPM","PWR":"816"}},
    {"objnam":"F0001","params":{"PSI":"PSI"}},
    {"objnam":"R0001","params":{}}
]})";

struct Fixture final : Transport {
    int pass = 0;
    char last[37]{}, header[192]{};
    const char* cursor = "";
    const char* payload = "";
    int repeats = 0;
    enum Case { Normal, Changed, Partial, InvalidCode, Closed, TimedOut } fault = Normal;

    Result request(const char* bytes, size_t n) override {
        Psram ram;
        JsonDocument doc(&ram);
        if (n < 2 || bytes[n-2] != '\r' || bytes[n-1] != '\n' || deserializeJson(doc, bytes, n))
            return Result::Invalid;
        auto id = doc["messageID"] | "";
        auto list = doc["objectList"].as<JsonArrayConst>();
        if (doc.size() != 4 || doc["command"] != "GetParamList" || doc["condition"] != "" ||
            strlen(id) != 36 || same(last, id) || list.size() != (pass == 1 ? 10 : 1))
            return Result::Invalid;
        strlcpy(last, id, sizeof(last));
        for (JsonObjectConst item : list) {
            auto key = field(item, "objnam");
            if (item.size() != 2 || same(key, "U0001") || same(key, "bad!!") ||
                !item["keys"].is<JsonArrayConst>()) return Result::Invalid;
        }
        if (pass == 0 && (list[0]["objnam"] != "ALL" || list[0]["keys"].size() != 2 ||
                          list[0]["keys"][0] != "OBJTYP" || list[0]["keys"][1] != "SUBTYP"))
            return Result::Invalid;
        // Concatenate an unrelated response and a matching response, without
        // a terminating newline. The latter gets split inside a UTF-8 name.
        snprintf(header, sizeof(header),
                 R"({"messageID":"other"}{"messageID":"%s","command":"SendParamList","response":%s,"objectList":[)",
                 id, fault == InvalidCode ? "500" : pass ? "200" : "\"200\"");
        cursor = header;
        if (pass == 0) {
            repeats = fault == Normal ? 768 : 0;
            payload = inventoryRows + 1;
        } else if (pass == 1) payload = values + 1;
        else if (fault == Partial) payload = "]}";
        else if (fault == Changed) payload = R"({"objnam":"P0001","params":{"PANID":"7","SNAME":"Other"}}]})";
        else payload = R"({"objnam":"P0001","params":{"PANID":"7","SNAME":"Test"}}]})";
        ++pass;
        return Result::Ok;
    }

    Result receive(uint8_t* bytes, size_t& n) override {
        if (fault == TimedOut) return Result::Timeout;
        if (!*cursor && repeats > 0) {
            --repeats;
            cursor = R"({"objnam":"U0002","params":{"OBJTYP":"PERMIT"}},)";
        }
        if (!*cursor) {
            if (fault == Closed || !*payload) return Result::Disconnected;
            cursor = payload;
            payload = "";
        }
        size_t i = 0;
        while (i < n && *cursor) {
            bytes[i++] = *cursor++;
            if (pass == 2) break;
        }
        n = i;
        return Result::Ok;
    }
};
} // namespace

bool accessoryTests(){
    Snapshot snapshot;
    auto add=[&](Device d, const char* params){
        JsonDocument doc;
        return !deserializeJson(doc,params) && snapshot.consume(d,doc.as<JsonObjectConst>());
    };
    if(!add({Water,"B0002","SPA"}, R"({"STATUS":"ON","FILTER":"C0002"})") ||
       !add({Pump,"M0001","VSF"}, R"({"RPM":"2395"})") ||
       !add({Pump,"M0002","VSF"}, R"({"RPM":"1200"})") ||
       mbedtls_sha256_starts(&snapshot.hash.ctx,0) ||
       !add({CircuitKind,"C0002","SPA"}, R"({"SNAME":"Therapy","STATUS":"ON"})") ||
       !add({CircuitKind,"C0003","GENERIC"}, R"({"SNAME":"Air Blower","STATUS":"ON"})") ||
       !add({PumpLink,"L0001",""},R"({"PARENT":"M0001","CIRCUIT":"C0002","SELECT":"RPM","SPEED":"2400"})"))
        return false;
    snapshot.finishAccessories();
    if(!snapshot.panel.spaFlow || !snapshot.panel.blowerOn)return false;
    snapshot.panel.body[1].active=false;
    snapshot.finishAccessories();
    if(snapshot.panel.spaFlow)return false;
    snapshot.panel.body[1].active=true;
    snapshot.spaLinks=0;
    if(!add({PumpLink,"L0002",""},R"({"PARENT":"M0002","CIRCUIT":"C0002","SELECT":"RPM","SPEED":"2400"})") ||
       !add({CircuitKind,"C0004","GENERIC"}, R"({"SNAME":"Blower","STATUS":"ON"})"))return false;
    snapshot.finishAccessories();
    return !snapshot.panel.spaFlow && !snapshot.panel.blowerOn;
}

#include "writer.inc"
bool panelTests() {
    if(!accessoryTests() || !controlTests() || !writerTests()) return false;
    Panel panel;
    auto run = [&](Fixture::Case fault) {
        Fixture transport;
        transport.fault = fault;
        return sample(transport, panel);
    };
    constexpr char expected[] = "54e760c4785316497b2033dd5decff79a8afc934c36a5e47bc5ecd0cdf831c2d";
    if (run(Fixture::Normal) != Result::Ok || !same(panel.property,"Garden pool") || !same(panel.identity, expected) ||
        !panel.body[0].active || !panel.body[0].enabled || panel.body[0].heatMode != 4 ||
        panel.body[0].temp != 84.5f || panel.body[1].active || panel.body[1].enabled ||
        !isnan(panel.body[1].temp) || panel.body[1].target != 104 || panel.air != 81 ||
        panel.count != 8) return false;
    Inventory cache;
    auto monitored = [&](uint32_t ip,bool reused,Fixture::Case fault){
        Fixture transport;
        transport.pass=reused?1:0;
        transport.fault=fault;
        return sample(transport,panel,&cache,ip);
    };
    if(monitored(1,false,Fixture::Normal)!=Result::Ok || cache.count!=11 ||
       !cache.valid(1,cache.obtained+299999) || cache.valid(1,cache.obtained+300000) ||
       monitored(1,true,Fixture::Normal)!=Result::Ok || !same(panel.identity,expected) ||
       monitored(1,true,Fixture::Changed)!=Result::Ok || same(panel.identity,expected) ||
       monitored(2,false,Fixture::Normal)!=Result::Ok ||
       monitored(2,true,Fixture::Partial)!=Result::Invalid || cache.count ||
       monitored(2,false,Fixture::Normal)!=Result::Ok)return false;
    return run(Fixture::Closed) == Result::Disconnected && run(Fixture::TimedOut) == Result::Timeout &&
           run(Fixture::Partial) == Result::Invalid && run(Fixture::InvalidCode) == Result::Invalid &&
           same(panel.identity, expected) && run(Fixture::Changed) == Result::Ok &&
           !same(panel.identity, expected);
}

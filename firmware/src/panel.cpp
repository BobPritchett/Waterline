#include "panel.h"
#include "control.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <fcntl.h>
#include <lwip/sockets.h>
#include <mbedtls/sha256.h>
#include <algorithm>
#include <unistd.h>
#include <new>

namespace {
using Result = PanelResult;
constexpr size_t MaxBytes = 512000;
constexpr size_t BatchSize = 10;
constexpr size_t MaxDevices = 512;
constexpr uint32_t MaxMs = 9000;

struct Psram : ArduinoJson::Allocator {
    static constexpr uint32_t caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    void* allocate(size_t n) override { return heap_caps_malloc(n, caps); }
    void deallocate(void* p) override { heap_caps_free(p); }
    void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, caps); }
};

struct Transport {
    virtual Result request(const char* bytes, size_t n) = 0;
    virtual Result receive(uint8_t* bytes, size_t& n) = 0;
};

class Connection final : public Transport {
    int fd = -1;
    const uint32_t start = millis();

    Result waitReady(bool writing, uint32_t limit) {
        uint32_t elapsed = millis() - start;
        if (elapsed >= limit) return Result::Timeout;
        long remaining = limit - elapsed;
        timeval t{remaining / 1000, 1000 * (remaining % 1000)};
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        int r = select(fd + 1, writing ? nullptr : &fds, writing ? &fds : nullptr, nullptr, &t);
        if (r == 0) return Result::Timeout;
        return r < 0 ? Result::Disconnected : Result::Ok;
    }

public:
    ~Connection() { if (fd >= 0) close(fd); }

    Result open(IPAddress ip) {
        // Only private IPv4 LAN targets supplied by the discovery worker.
        if (!(ip[0] == 10 || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) ||
              (ip[0] == 192 && ip[1] == 168))) return Result::Tcp;
        fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (fd < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) return Result::Tcp;
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(6681);
        address.sin_addr.s_addr = static_cast<uint32_t>(ip);
        if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0)
            return Result::Ok;
        if (errno != EINPROGRESS) return Result::Tcp;
        // Connection failure is distinct from timing out on panel data.
        if (waitReady(true, 3000) != Result::Ok) return Result::Tcp;
        int error = 0;
        socklen_t size = sizeof(error);
        return getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && !error
                   ? Result::Ok : Result::Tcp;
    }

    Result request(const char* bytes, size_t n) override {
        while (n) {
            Result status = waitReady(true, MaxMs);
            if (status != Result::Ok) return status;
            int sent = send(fd, bytes, n, 0);
            if (sent < 0 && errno == EAGAIN) continue;
            if (sent <= 0) return Result::Disconnected;
            bytes += sent;
            n -= sent;
        }
        return Result::Ok;
    }

    Result receive(uint8_t* bytes, size_t& n) override {
        for (;;) {
            Result status = waitReady(false, MaxMs);
            if (status != Result::Ok) return status;
            int got = recv(fd, bytes, n, 0);
            if (got < 0 && errno == EAGAIN) continue;
            if (got <= 0) return Result::Disconnected;
            n = got;
            return Result::Ok;
        }
    }
};

// deserializeJson consumes exactly one object, including when the next
// object follows it without a newline. Keep any over-read bytes for later.
struct StreamReader {
    Transport& transport;
    uint8_t buffer[1460];
    size_t pos = 0, size = 0, budget = 0;
    Result status = Result::Ok;

    int read() {
        if (status != Result::Ok) return -1;
        if (!budget) {
            status = Result::Invalid;
            return -1;
        }
        --budget;
        if (pos == size) {
            pos = 0;
            size = sizeof(buffer);
            status = transport.receive(buffer, size);
            if (status != Result::Ok) return -1;
        }
        return buffer[pos++];
    }
};

// Ordering also puts all fingerprinted rows in lexicographic type order.
enum Kind { System, Water, Pump, Sense, Pressure, Filter, CircuitKind, Light, Controller, PumpLink, Heater, All };
struct Fields { const char *type, *keys; };
constexpr Fields fields[] = {
    {"SYSTEM", R"(["MODE","SERVICE","PROPNAME"])"},
    {"BODY", R"(["SNAME","STATUS","FILTER","TEMP","LOTMP","HTSRC","HTMODE","MODE"])"},
    {"PUMP", R"(["SNAME","RPM","GPM","PWR"])"},
    {"SENSE", R"(["SNAME","STATUS","PROBE"])"},
    {"PRESS", R"(["PSI"])"},
    {"FILTER", R"(["PSI"])"},
    {"CIRCUIT", R"(["SNAME","STATUS","USE"])"},
    {"LIGHT", R"(["SNAME","STATUS","USE"])"},
    {"PANEL", R"(["PANID","SNAME"])"},
    {"PMPCIRC", R"(["PARENT","CIRCUIT","SELECT","SPEED"])"},
    {"HEATER", R"(["BODY"])"},
    {"ALL", R"(["OBJTYP","SUBTYP"])"}
};

struct Device {
    Kind kind;
    char id[6], sub[32];
};

// The cache only skips the ALL query. Telemetry, fingerprinted names and
// links are still read on every connection. Never share a list between IPs.
struct Inventory {
    Device* devices=nullptr;
    size_t count=0;
    uint32_t address=0, obtained=0;
    ~Inventory(){heap_caps_free(devices);}
    bool valid(uint32_t ip,uint32_t now) const {
        return count && address==ip && now-obtained<300000;
    }
    void save(const Device* list,size_t n,uint32_t ip,uint32_t now){
        if(!devices)devices=static_cast<Device*>(heap_caps_malloc(sizeof(Device)*MaxDevices,Psram::caps));
        if(!devices)return;
        std::copy_n(list,n,devices);
        count=n;
        address=ip;
        obtained=now;
    }
};
Inventory inventories[2];

bool same(const char* a, const char* b) { return strcmp(a, b) == 0; }

// Only accept strings, dropping the panel's unsupported-key placeholders.
const char* field(JsonObjectConst p, const char* key) {
    JsonString s = p[key].as<JsonString>();
    if (s.isNull() || s.size() != strlen(s.c_str()) || same(s.c_str(), key)) return "";
    return s.c_str();
}

bool validId(const char* id) {
    if (strlen(id) != 5) return false;
    for (; *id; ++id)
        if (!(*id >= '0' && *id <= '9') && !(*id >= 'A' && *id <= 'Z') &&
            !(*id >= 'a' && *id <= 'z') && *id != '_') return false;
    return true;
}

float number(const char* s, float low = -50, float high = 150) {
    char* end;
    float v = strtof(s, &end);
    return end != s && !*end && isfinite(v) && v >= low && v <= high ? v : NAN;
}

struct Fingerprint {
    mbedtls_sha256_context ctx;

    Fingerprint() { mbedtls_sha256_init(&ctx); }
    ~Fingerprint() { mbedtls_sha256_free(&ctx); }

    bool row(const Device& d, const char* link, const char* name) {
        // kind TAB id [TAB subtype] TAB PANID-or-FILTER TAB name LF.
        // CIRCUIT has no link field. The full UTF-8 name is significant.
        const char* values[] = {fields[d.kind].type, d.id, d.kind == Controller ? nullptr : d.sub,
                                link, name};
        bool first = true;
        for (auto s : values) {
            if (!s) continue;
            for (auto c = s; *c; ++c) if (uint8_t(*c) < 32) return false;
            if (!first && !update("\t")) return false;
            first = false;
            if (!update(s)) return false;
        }
        return update("\n");
    }

    bool update(const char* s) {
        return mbedtls_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(s), strlen(s)) == 0;
    }

    bool finish(char* out) {
        uint8_t digest[32];
        if (mbedtls_sha256_finish(&ctx, digest) != 0) return false;
        for (unsigned i = 0; i < sizeof(digest); ++i) snprintf(out + i * 2, 3, "%02x", digest[i]);
        return true;
    }
};

struct Snapshot {
    Panel panel;
    bool system = false, bodies[2]{}, controller = false, circuit = false;
    char filter[2][6]{};
    struct Motor { char id[6]; float rpm, gpm; } motors[16]{};
    int motorCount=0, blowers=0, spaLinks=0;
    int lightCount[2]{}, gasCount[2]{};
    bool automatic=false;
    bool spaCircuit=false, blower=false, flow=false;
    Fingerprint hash;

    void finishAccessories(){
        // Running filtration alone cannot satisfy a spa assignment, even when
        // both modes share a pump. Ignore duplicate or incomplete assignments.
        panel.spaFlow=panel.body[1].active && spaCircuit && spaLinks==1 && flow;
        panel.blowerOn=blowers==1 && blower;
        panel.blower.known &= blowers==1;
        panel.controllable=automatic && !panel.celsius &&
            !(panel.body[0].active && panel.body[1].active);
        for(int i=0;i<2;i++){
            panel.lights[i].known &= lightCount[i]==1;
            auto& b=panel.body[i];
            b.gas &= gasCount[i]==1;
            if(!bodies[i])continue;
            panel.controllable &= b.filter.known && b.active==b.filter.on;
        }
    }

    template <typename... Args>
    void equipment(const char* format, Args... args) {
        if (panel.count >= int(sizeof(panel.equipment) / sizeof(panel.equipment[0]))) return;
        auto& line = panel.equipment[panel.count++];
        snprintf(line, sizeof(line), format, args...);
    }

    bool body(const Device& d, JsonObjectConst p, const char* name, const char* status) {
        int index = same(d.sub, "POOL") ? 0 : same(d.sub, "SPA") ? 1 : -1;
        if (index < 0 || bodies[index] || !(same(status, "ON") || same(status, "OFF"))) return false;
        bodies[index] = true;
        Body& b = panel.body[index];
        strcpy(b.id,d.id);
        const char* heat=field(p,"MODE");
        b.mode=same(heat,"1")?1:same(heat,"2")?2:-1;
        const char* link = field(p, "FILTER");
        if (validId(link)) strcpy(filter[index], link);
        b.active = same(status, "ON");
        if (b.active) b.temp = number(field(p, "TEMP"));
        b.target = number(field(p, "LOTMP"));
        const char* mode = field(p, "HTMODE");
        if (mode[0] >= '0' && mode[0] <= '9' && !mode[1]) b.heatMode = mode[0] - '0';
        strlcpy(b.source, field(p, "HTSRC"), sizeof(b.source));
        b.enabled = !same(field(p, "MODE"), "1") && *b.source && !same(b.source, "00000");
        strlcpy(b.name, name[0] ? name : d.sub, sizeof(b.name));
        if (isfinite(b.target))
            equipment("%.15s %s target %.0f°", b.name, status, panel.fahrenheit(b.target));
        else equipment("%.24s %s", b.name, status);
        return hash.row(d, link, name);
    }

    bool consume(const Device& d, JsonObjectConst p) {
        auto name = field(p, "SNAME"), status = field(p, "STATUS");
        auto label = *name ? name : d.id;
        switch (d.kind) {
        case System: {
            auto units = field(p, "MODE");
            if (system || !(same(units, "ENGLISH") || same(units, "METRIC"))) return false;
            system = true;
            strlcpy(panel.property,field(p,"PROPNAME"),sizeof(panel.property));
            automatic=same(field(p,"SERVICE"),"AUTO");
            panel.celsius = same(units, "METRIC");
            break;
        }
        case Water:
            return body(d, p, name, status);
        case Controller:
            controller = true;
            return hash.row(d, field(p, "PANID"), name);
        case Heater:{
            if(!same(d.sub,"GENERIC"))break;
            const char* list=field(p,"BODY");
            for(int i=0;i<2;i++){
                auto& b=panel.body[i];
                if(!validId(b.id))continue;
                const char* at=strstr(list,b.id);
                if(!at || (at!=list && at[-1]!=' ') || (at[5] && at[5]!=' '))continue;
                ++gasCount[i];
                b.gas=same(b.source,d.id) || (b.mode==1 && (!*b.source || same(b.source,"00000")));
            }
            break;
        }
        case Pump: {
            float rpm = number(field(p, "RPM"), 0, 10000);
            float flow = number(field(p, "GPM"), 0, 2000);
            float power = number(field(p, "PWR"), 0, 30000);
            if(motorCount<16){
                Motor& m=motors[motorCount++];
                strcpy(m.id,d.id);
                m.rpm=rpm;
                m.gpm=flow;
            }
            if (isfinite(rpm)) equipment("%.18s %g RPM", label, rpm);
            if (isfinite(flow)) equipment("%.18s %g GPM", label, flow);
            if (isfinite(power)) equipment("%.18s %g W", label, power);
            break;
        }
        case PumpLink: {
            if(!filter[1][0] || !same(field(p,"CIRCUIT"),filter[1]))break;
            ++spaLinks;
            auto select=field(p,"SELECT");
            float speed=number(field(p,"SPEED"),1,10000);
            for(int i=0;i<motorCount;i++){
                const Motor& m=motors[i];
                if(!same(m.id,field(p,"PARENT")))continue;
                float measured=same(select,"RPM")?m.rpm:same(select,"GPM")?m.gpm:NAN;
                flow=measured>0 && fabsf(measured-speed)<=speed*0.05f;
            }
            break;
        }
        case Sense: {
            float probe = number(field(p, "PROBE"));
            if (same(status, "OK") && isfinite(probe)) {
                if (same(d.sub, "AIR")) panel.air = probe;
                if (!same(d.sub, "POOL") || panel.body[0].active || panel.body[1].active)
                    equipment("%.20s %.0f°", *name ? name : d.sub, panel.fahrenheit(probe));
            } else if (*status && !same(status, "OK")) equipment("%.18s %.12s", label, status);
            break;
        }
        case Pressure:
        case Filter: {
            float pressure = number(field(p, "PSI"), 0);
            if (isfinite(pressure)) equipment("Filter %g PSI", pressure);
            break;
        }
        case CircuitKind:
        case Light: {
            if (d.kind == CircuitKind) {
                circuit = true;
                if (!hash.row(d, nullptr, name)) return false;
                auto bind=[&](::Circuit& dest){
                    strcpy(dest.id,d.id);
                    dest.known=same(status,"ON") || same(status,"OFF");
                    dest.on=same(status,"ON");
                };
                for(int i=0;i<2;i++)
                    if(same(d.id,filter[i]) && same(d.sub,i?"SPA":"POOL"))bind(panel.body[i].filter);
                if(same(d.sub,"INTELLI") && d.id[0]!='X' && strcasestr(name,"light")){
                    int which=strcasestr(name,"spa")?1:strcasestr(name,"pool")?0:-1;
                    if(which>=0){
                        ++lightCount[which];
                        bind(panel.lights[which]);
                        panel.lights[which].color=waterline::colorNumber(field(p,"USE"));
                    }
                }
                if(same(d.id,filter[1]) && same(d.sub,"SPA"))spaCircuit=same(status,"ON");
                if(d.id[0]!='X' && !strcasecmp(d.sub,"GENERIC") &&
                   (!strcasecmp(name,"Air Blower") || !strcasecmp(name,"Blower"))){
                    ++blowers;
                    bind(panel.blower);
                    blower=same(status,"ON");
                }
            }
            if (!same(status, "ON") && !same(status, "OFF")) break;
            if (same(d.id, filter[0]) || same(d.id, filter[1])) {
                equipment("Filter %.18s %s", label, status);
                break;
            }
            if (d.id[0] == 'X' || same(d.sub, "ALL")) break;
            bool light = d.kind == Light || strcasestr(name, "light");
            for (auto token : {"INTELLI", "GLOW", "MAGIC", "LIGHT", "COLOR", "LITBR"})
                light |= strcasestr(d.sub, token) != nullptr;
            if (light) equipment("%.16s %s %.12s", label, status, field(p, "USE"));
            else if (same(status, "ON") && !same(d.sub, "FRZ")) equipment("%.23s ON", label);
            break;
        }
        default:
            return false;
        }
        return true;
    }
};

void messageId(char* id) {
    uint8_t bytes[16];
    esp_fill_random(bytes, sizeof(bytes));
    bytes[6] = (bytes[6] & 15) | 64;
    bytes[8] = (bytes[8] & 63) | 128;
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) *id++ = '-';
        snprintf(id, 3, "%02x", bytes[i]);
        id += 2;
    }
}

struct Session {
    StreamReader reader;
    Psram ram;
    JsonDocument reply{&ram};
    Device devices[MaxDevices];
    char packet[2048];
    size_t count = 0;
    Snapshot snapshot;
    const uint32_t start = millis();

    explicit Session(Transport& transport) : reader{transport} {}

    // The read path can only construct GetParamList with fixed literal keys.
    Result query(const Device* batch, size_t n) {
        char id[37];
        messageId(id);
        int length = snprintf(packet, sizeof(packet),
            "{\"command\":\"GetParamList\",\"messageID\":\"%s\",\"condition\":\"\",\"objectList\":[", id);
        for (size_t i = 0; i < n; ++i) {
            int size = snprintf(packet + length, sizeof(packet) - length,
                "%s{\"objnam\":\"%s\",\"keys\":%s}", i ? "," : "", batch[i].id, fields[batch[i].kind].keys);
            if (size <= 0 || size_t(size + length + 4) >= sizeof(packet)) return Result::Invalid;
            length += size;
        }
        memcpy(packet + length, "]}\r\n", 4);
        auto status = reader.transport.request(packet, length + 4);
        if (status != Result::Ok) return status;
        reader.budget = MaxBytes;
        for (int skipped = 0; skipped < 32; ++skipped) {
            auto error = deserializeJson(reply, reader, DeserializationOption::NestingLimit(8));
            if (reader.status != Result::Ok) return reader.status;
            if (error == DeserializationError::NoMemory) return Result::Memory;
            if (error || !reply.is<JsonObject>()) return Result::Invalid;
            if (millis() - start >= MaxMs) return Result::Timeout;
            JsonObjectConst obj = reply.as<JsonObjectConst>();
            if (!same(field(obj, "messageID"), id)) continue;
            auto code = obj["response"];
            if (!same(field(obj, "command"), "SendParamList") ||
                !(same(field(obj, "response"), "200") || (code.is<int>() && code.as<int>() == 200)) ||
                !obj["objectList"].is<JsonArrayConst>()) return Result::Invalid;
            return Result::Ok;
        }
        return Result::Invalid;
    }

    bool inventory() {
        for (JsonObjectConst row : reply["objectList"].as<JsonArrayConst>()) {
            auto p = row["params"].as<JsonObjectConst>();
            auto id = field(row, "objnam"), kind = field(p, "OBJTYP");
            if (!validId(id)) continue;
            for (int k = 0; k < All; ++k) {
                if (!same(kind, fields[k].type)) continue;
                auto sub = field(p, "SUBTYP");
                if (count == MaxDevices || strlen(sub) >= sizeof(Device::sub)) return false;
                for (size_t i = 0; i < count; ++i) if (same(devices[i].id, id)) return false;
                Device& d = devices[count++];
                d.kind = Kind(k);
                strcpy(d.id, id);
                strcpy(d.sub, sub);
                break;
            }
        }
        std::sort(devices, devices + count, [](const Device& a, const Device& b) {
            return a.kind == b.kind ? strcmp(a.id, b.id) < 0 : a.kind < b.kind;
        });
        return count > 0;
    }

    bool consume(const Device* batch, size_t n) {
        JsonObjectConst params[BatchSize];
        for (JsonObjectConst row : reply["objectList"].as<JsonArrayConst>()) {
            auto id = field(row, "objnam");
            for (size_t i = 0; i < n; ++i) {
                if (!same(id, batch[i].id)) continue;
                if (!params[i].isNull()) return false;
                params[i] = row["params"].as<JsonObjectConst>();
                if (params[i].isNull()) return false;
                break;
            }
        }
        for (size_t i = 0; i < n; ++i)
            if (params[i].isNull() || !snapshot.consume(batch[i], params[i])) return false;
        return true;
    }

    Result read(Panel& out, Inventory* cache, uint32_t ip) {
        bool reuse=cache && cache->valid(ip,start);
        if(reuse){
            count=cache->count;
            std::copy_n(cache->devices,count,devices);
        }else{
            const Device all{All, "ALL", ""};
            auto status = query(&all, 1);
            if (status != Result::Ok) return status;
            if (!inventory()) return Result::Invalid;
        }
        if (mbedtls_sha256_starts(&snapshot.hash.ctx, 0)) return Result::Invalid;
        for (size_t i = 0; i < count; i += BatchSize) {
            size_t n = std::min(BatchSize, count - i);
            auto status = query(devices + i, n);
            if (status != Result::Ok) return status;
            if (!consume(devices + i, n)) return Result::Invalid;
        }
        if (!snapshot.system || !snapshot.bodies[0] ||
            !snapshot.controller || !snapshot.circuit || !snapshot.hash.finish(snapshot.panel.identity))
            return Result::Invalid;
        snapshot.finishAccessories();
        out = snapshot.panel;
        if(cache && !reuse)cache->save(devices,count,ip,start);
        return Result::Ok;
    }
};

Result sample(Transport& transport, Panel& out, Inventory* cache=nullptr, uint32_t ip=0) {
    Psram ram;
    void* storage = ram.allocate(sizeof(Session));
    if (!storage) return Result::Memory;
    auto session = new(storage) Session(transport);
    auto result = session->read(out,cache,ip);
    if(cache && result!=Result::Ok)cache->count=0;
    session->~Session();
    ram.deallocate(storage);
    return result;
}
#include "writer.inc"
} // namespace

Dispatch sendStep(IPAddress ip,const Panel& expected,Intent intent,uint32_t began,
                  bool automatic,waterline::Change& change,bool (*allowed)()){
    Connection socket;
    Panel p;
    auto result=socket.open(ip);
    if(result==Result::Ok)result=sample(socket,p);
    // Distinguish an interrupted preflight *before* any possible command
    // from a blocked state check or an ambiguous acknowledgement.
    if(result==Result::Tcp || result==Result::Timeout || result==Result::Disconnected)
        return Dispatch::Unavailable;
    if(result!=Result::Ok)return Dispatch::Blocked;
    return checkedStep(socket,expected,p,intent,began,automatic,change,allowed);
}

PanelResult readPanel(IPAddress ip, Panel& out) {
    Connection socket;
    auto status = socket.open(ip);
    return status == PanelResult::Ok ? sample(socket, out) : status;
}

PanelResult monitorPanel(IPAddress ip, Panel& out, int role){
    if(role<0 || role>1)return readPanel(ip,out);
    Connection socket;
    auto result=socket.open(ip);
    if(result==Result::Ok)return sample(socket,out,&inventories[role],uint32_t(ip));
    inventories[role].count=0;
    return result;
}

void invalidateInventories(int role){
    for(int i=0;i<2;++i)if(role<0 || i==role)inventories[i].count=0;
}

#include "../test/panel_fixture.h"

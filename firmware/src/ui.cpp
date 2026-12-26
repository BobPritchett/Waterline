#include "ui.h"
#include "waterline_bold.h"
#include "gesture.h"

#include <algorithm>
#include <iterator>
#include <esp_heap_caps.h>
#include "control.h"
#include "names.h"
#include "demo.h"
#include "history.h"

namespace {
constexpr const char* names[] = {"Pool", "Pool Spa", "Master Spa"};
using Color = uint32_t;
constexpr Color bg = 0x061322, ink = 0xF4FBFF, muted = 0xB1C8DE;
constexpr Color water = 0x72DCFF, amber = 0xFFCA77, warm = 0xFFAB98;
constexpr Color mint = 0x60DFD2, line = 0x29465F, focus = 0x145889;

struct Palette {
  const char* name;
  int size;
  Color colors[4];
};
constexpr Palette lights[] = {
    {"Blue", 1, {0x448AFF}},
    {"Green", 1, {0x24D880}},
    {"Red", 1, {0xFF4545}},
    {"White", 1, {0xF8FBFF}},
    {"Magenta", 1, {0xFA4ABD}},
    {"SAm", 4, {0xF4F9FF, 0xEB45BE, 0x388AFF, 0x26D484}},
    {"Party", 4, {0xF14F50, 0xFFCC45, 0x45EDBF, 0x6C78FF}},
    {"Romance", 3, {0xF28DCB, 0xAA7EEA, 0x8AB6FF}},
    {"Caribbean", 2, {0x36E7B3, 0x2593FF}},
    {"American", 3, {0xFF4349, 0xFFFAFF, 0x397CFF}},
    {"California Sunset", 3, {0xFF9A40, 0xF54B3B, 0xDA4ED2}},
    {"Royal", 3, {0x3393FC, 0x13CB84, 0xCB45EF}},
};
constexpr Palette holdRing = {"", 3, {0xFF5845, 0xFF8470, 0xFA393F}};
constexpr Palette heatRing = {"", 4, {0xFF4F50, 0xFF5248, 0x318BFF, 0x35BAFF}};
enum Page { Home, Menu, Help, Colors, Brightness, Speed, Edit, Graph, List,
            Equipment, Rename, Network, ChangeWifi, Diagnostics, HeatTo, About, Video };
constexpr int settingsView = 3, helpView = 4;
constexpr int diagnosticsPages = 4;
constexpr uint32_t transitionMs = 700;
constexpr int restorePosition = 1 + std::size(lights);
constexpr int speeds[] = {1, 60, 300};
constexpr const char* settings[] = {
    "Daily log", "Equipment", "Network", "Brightness", "Enter Demo", "About", "Back"};
constexpr const char* demoSettings[] = {
    "Daily log", "Equipment", "Network", "Brightness", "Demo speed", "Exit Demo", "About", "Back"};

// Bind direct interaction to what was last drawn. Never reinterpret an old
// Stop, adjustment or light choice after a mode or connection change.
struct Binding {
  char identity[65]{};
  Body body[2];
  Circuit light, blower;
  bool warming, queued, flow, blowerOn, restore;
  int view, mode, previous;
  uint32_t generation;
};

// A poll can reverse the meaning of a click or tap while the user's hand
// is moving. Keep each direct control stable for a short reaction interval.
// A deliberate turn to a different dial starts with its own fresh bindings.
struct ToggleGuard {
  Control last = Control::None;
  uint32_t changedAt = 0;
  bool changed = false;
  void observe(Control next, uint32_t now, bool newView) {
    if (newView) changed=false;
    else if (last!=next) { changed=true; changedAt=now; }
    else if (now-changedAt>=transitionMs) changed=false;
    last=next;
  }
  bool accepts(Control action, uint32_t now) const {
    return action==last && (!changed || now-changedAt>=transitionMs);
  }
};

struct State {
  Page page = Home;
  int selected = 2, utility = 0, liveSelection = 2;
  int pos = 0, draft = 0, daysBack = 0, cursor = -1;
  int brightness = 100, liveBrightness = 100;
  bool demo = false, started = false, cancelShown = false;
  int idlePercent = 100;
  bool shown = false, idleGuard = false;
  Demo sim;
  char aliases[3][33]{};
  uint32_t lastMs = 0, toastMs = 0, idleSince = 0, idleSlot = 0, returnedAt = 0;
  char toast[36]{};
  Binding binding{};
  int guardedView = -1;
  ToggleGuard power, air, jets;
  int view() const { return utility ? utility : selected; }
  void open(Page p, int position = 0) {
    page = p;
    utility = 0;
    pos = position;
    daysBack = 0;
    cursor = -1;
    toast[0] = 0;
  }
  void select(int id) {
    open(Home);
    if (id >= settingsView) utility = id;
    else selected = id;
  }
  void notify(const char* text) {
    snprintf(toast, sizeof(toast), "%s", text);
    toastMs = lastMs;
  }
  void wake() {
    idleSince = lastMs;
    idleSlot = 0;
    idlePercent = 100;
  }
} ui;

int clampInt(int value, int lo, int hi) {
  return std::max(lo, std::min(hi, value));
}

int wrap(int n, int count) {
  return (n % count + count) % count;
}

bool present(const Model& m, int i) {
  return ui.demo || m.present[i];
}
bool spaView(const Model& m, int i) {
  return i == 1 || (i == 2 && (ui.demo || !m.extraPool));
}

int startTemp(const Model& m,int i){
  if(ui.demo)return ui.sim.defaults[i];
  return waterline::targetOK(m.heatTo[i]) ? m.heatTo[i] : spaView(m,i)?104:89;
}
int aboutRow(){return ui.demo?int(std::size(demoSettings))-2:int(std::size(settings))-2;}

const char* defaultName(const Model& m, int i) {
  if (!ui.demo && m.defaultNames[i][0]) return m.defaultNames[i];
  if (i == 2 && !spaView(m,i)) return "Pool 2";
  return names[i];
}

const char* nameOf(const Model& m, int i) {
  const char* alias = ui.demo ? ui.aliases[i] : m.names[i];
  return *alias ? alias : defaultName(m,i);
}

struct Views {
  int ids[5], count = 0;
  explicit Views(const Model& m) {
    for (int i : {2,1,0}) if (present(m,i)) ids[count++] = i;
    ids[count++] = settingsView;
    ids[count++] = helpView;
  }
  int next(int turn) const {
    int k = 0;
    while (k < count && ids[k] != ui.view()) ++k;
    return ids[wrap(k + turn, count)];
  }
  int body(int step) const {
    int n=count-2;
    if (!n) return ui.selected;
    int k=0;
    while (k<n && ids[k]!=ui.selected) ++k;
    return ids[wrap(k+step,n)];
  }
};

bool fresh(const Panel& p) {
  return p.result == PanelResult::Ok && ui.lastMs - p.sampledMs < 30000;
}

const char* connectionNote(const Panel& p,uint32_t now) {
  if (p.result==PanelResult::Ambiguous) return "Check equipment";
  const uint32_t age=now-p.sampledMs;
  if (!p.identity[0] && age<90000) return "Connecting...";
  if (age<30000) return "Last reading";
  if (age<90000) return "Updating...";
  if (age<180000) return "Reconnecting...";
  return "Connection lost";
}

struct LiveView {
  const Model& m;
  int i = ui.selected;
  const Panel& p = m.panels[i == 2];
  const bool spa = spaView(m,i), master = spa && i == 2;
  const int role = spa ? i : 0;
  const bool online = m.associated && m.hasIP && fresh(p);
  const int mode = master ? (p.body[1].active || (!p.body[0].active &&
                       p.body[0].mode != 2 && p.body[1].mode == 2)) : role;
  const Body& b = p.body[mode];
  const Circuit& light = p.lights[spa];
  const bool warming = master && m.warming;
  const bool queued = master && m.airQueued;
  const bool paused = !i && m.present[1] && p.body[1].active;
  const bool on = master ? p.body[1].active || p.body[0].mode == 2 || p.body[1].mode == 2 :
                  spa ? b.active : b.mode == 2;

  Control powerAction() const { return on ? Control::Stop : Control::Start; }
  Control airAction() const { return queued || p.blowerOn ? Control::AirOff : Control::AirOn; }
  Control jetsAction() const { return mode ? Control::JetsOff : Control::JetsOn; }
  void observeActions() const {
    bool newView=ui.guardedView!=i;
    ui.guardedView=i;
    bool usable=ready() && !paused;
    ui.power.observe(usable ? powerAction() : Control::None,ui.lastMs,newView);
    ui.air.observe(usable && on && spa ? airAction() : Control::None,ui.lastMs,newView);
    ui.jets.observe(usable && on && master ? jetsAction() : Control::None,ui.lastMs,newView);
  }

  bool ready() const {
    return online && !ui.demo && !m.setup && !m.busy && m.present[i] &&
           ui.lastMs - p.sampledMs <= 45000 && !p.celsius && p.controllable && p.identity[0];
  }
  bool allows(Control action, int value = 0) const {
    if (!ready()) return false;
    if (waterline::isColor(action)) {
      if (action == Control::Restore && !m.canRestore[i]) return false;
      return light.known && waterline::nextChange(p,{action,role,value}).step!=waterline::Step::Denied;
    }
    if (paused) return false;
    if (action == Control::Start && on) return false;
    if (action != Control::Start && !on) return false;
    if (action == Control::AirOn && warming && !mode)
      return p.blower.known && !p.blowerOn && !queued;
    if (action == Control::AirOff && queued) return true;
    if (action == Control::SetTarget && !isfinite(b.target)) return false;
    return waterline::nextChange(p,{action,role,value}).step != waterline::Step::Denied;
  }

  Binding capture() const {
    Binding c{};
    memcpy(c.identity, p.identity, sizeof(c.identity));
    c.view = i;
    c.mode = mode;
    for (int j = 0; j < 2; ++j) c.body[j] = p.body[j];
    c.light = light;
    c.blower = p.blower;
    c.blowerOn = p.blowerOn;
    c.flow = p.spaFlow;
    c.warming = warming;
    c.queued = queued;
    c.restore = m.canRestore[i];
    c.previous = m.restoreColor[i];
    c.generation = m.generation;
    return c;
  }

  bool matches(const Binding& c, Control action) const {
    if (!ui.shown || !ready() || c.view != i || c.generation != m.generation ||
        strcmp(c.identity,p.identity)) return false;
    if (waterline::isColor(action)) {
      return light.known && c.light.known && !strcmp(c.light.id,light.id) &&
             c.light.color == light.color && c.light.on == light.on &&
             c.restore == m.canRestore[i] && c.previous == m.restoreColor[i];
    }
    if (mode != c.mode) return false;
    for (int j = 0; j < 2; ++j) {
      const Body& old = c.body[j];
      const Body& cur = p.body[j];
      if (old.active != cur.active || strcmp(old.id, cur.id) || strcmp(old.source, cur.source) ||
          strcmp(old.filter.id, cur.filter.id) || old.gas != cur.gas ||
          old.enabled != cur.enabled || old.mode != cur.mode ||
          (old.target != cur.target && !(isnan(old.target) && isnan(cur.target)))) return false;
    }
    return !spa || (c.flow == p.spaFlow && c.queued == queued && c.warming == warming &&
                  !strcmp(c.blower.id, p.blower.id) && c.blower.known == p.blower.known &&
                  c.blower.on == p.blower.on && c.blowerOn == p.blowerOn);
  }
};

bool validColor(int n) { return n >= 0 && n < int(std::size(lights)); }
const char* colorName(int n) { return validColor(n) ? lights[n].name : "Off"; }
int appliedLight(const Model& m) {
  if (ui.demo) return ui.sim.body[ui.selected].light;
  const LiveView v{m};
  return v.online ? waterline::lightSelection(v.light) : -2;
}
int preview(const Model& m) {
  if (ui.pos != restorePosition) return ui.pos - 1;
  if (ui.demo) return ui.sim.body[ui.selected].original;
  return m.canRestore[ui.selected] ? m.restoreColor[ui.selected] : -1;
}

void startDemo() {
  static auto* samples = static_cast<Demo::Sample*>(heap_caps_malloc(
      Demo::capacity * sizeof(Demo::Sample), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  ui.liveSelection = ui.selected;
  ui.liveBrightness = ui.brightness;
  ui.demo = true;
  memset(ui.aliases,0,sizeof(ui.aliases));
  ui.sim.start(12 * 60, samples);
  ui.select(2);
}

void exitDemo(const Model& m) {
  ui.demo = false;
  ui.brightness = ui.liveBrightness;
  ui.sim = Demo{};
  ui.select(m.present[ui.liveSelection] ? ui.liveSelection : Views(m).ids[0]);
}

struct Options {
  const char* items[16]{};
  int count = 0, phone = -1;
  void add(const char* value) {
    for (int j=0;j<count;++j) if (!strcasecmp(items[j],value)) return;
    if (count < int(std::size(items))) items[count++] = value;
  }
  explicit Options(const Model& m) {
    int i = ui.selected;
    if (spaView(m,i)) for (auto s : waterline::spaNames) add(s);
    else for (auto s : waterline::poolNames) add(s);
    int presets=count;
    add(defaultName(m,i));
    if (count!=presets) std::rotate(items,items+presets,items+count);
    add(nameOf(m,i));
    // A custom alias can itself be "Custom on phone". Reserve a distinct
    // action index, independently of the list of names.
    if (!ui.demo) {
      phone=count;
      items[count++]="Custom on phone";
      for (int j=0;j<phone;++j)
        if (!strcasecmp(items[j],"Custom on phone")) items[phone]="Edit on phone...";
    }
  }
};

void saveName(const Model& m, UiOutput& out) {
  const Options choices(m);
  int i = ui.selected;
  if (ui.pos >= choices.count) return ui.open(Equipment);
  if (!ui.demo && ui.pos == choices.phone) {
    if (!m.busy && !m.setup) out.editNames = true;
    return ui.open(Home);
  }
  const char* value = choices.items[ui.pos];
  for (int j=0;j<3;++j) {
    if (j != i && present(m,j) && !strcasecmp(nameOf(m,j),value))
      return ui.notify("Name already used");
  }
  if (strcasecmp(nameOf(m,i),value)) {
    if (ui.demo) snprintf(ui.aliases[i],sizeof(ui.aliases[i]),"%s",value);
    else {
      out.renameView = i;
      snprintf(out.rename,sizeof(out.rename),"%s",value);
    }
  }
  ui.open(Home);
}

void choose(const Model& m) {
  if (ui.pos==aboutRow()) return ui.open(About);
  switch (ui.pos) {
    case 0: return ui.open(Graph);
    case 1: return ui.open(Equipment);
    case 2: return ui.open(Network);
    case 3: return ui.open(Brightness,ui.brightness/25-1);
    case 4:
      if (ui.demo) return ui.open(Speed,ui.sim.speed==300 ? 2 : ui.sim.speed==60 ? 1 : 0);
      if (!m.busy) startDemo();
      return;
    case 5: if (ui.demo) return exitDemo(m); break;
  }
  ui.open(Home);
}

struct HelpText {
  const char* lines[96]{};
  char headings[3][36]{};
  char temps[3][32]{};
  int count = 0;
  int rowY(int row,int offset) const {
    constexpr int top[]={63,97,127,150,172};
    if(!offset)return top[row];
    int y=offset==1?68:72;
    for(int k=offset+1;k<=offset+row;++k){
      if(k==count-1)return 172;
      bool heading=lines[k][0]=='#' || lines[k-1][0]=='#';
      y+=k==2?29:heading?26:22;
    }
    return y;
  }
  void add(std::initializer_list<const char*> set) {
    for (auto text : set) if (count < int(std::size(lines))) lines[count++] = text;
  }
  explicit HelpText(const Model& m) {
    add({"Back","Watch video","#Using the dial","Turn to pick a screen.","Press to start or stop.",
         "#Temperature","Tap the temperature,","turn to set the target,","then press to save."});
    int spas=0;
    for (int i : {2,1,0}) {
      if (!present(m,i)) continue;
      snprintf(headings[i],sizeof(headings[i]),"#%s",nameOf(m,i));
      snprintf(temps[i],sizeof(temps[i]),"Starts at %d°.",startTemp(m,i));
      add({headings[i],temps[i]});
      if (!spaView(m,i)) add({"Stopping heat leaves","filtration on schedule."});
      else if (i==2)
        add({"Filtration heats first.","Jets start 4° below","the target. Tap Jets","to start them early.",
             "Tap a spray to stop","the jets. Air waits","until jets are on."});
      else add({"Shared pool heating","pauses until you stop."});
      if (spaView(m,i)) ++spas;
    }
    add({"#Lights","Filled means on.","Tap Lights and turn","to preview. Press to",
         "apply or tap Back","to cancel."});
    if (spas) add({"The base matches","the lights while","the spa runs."});
    add({"#Starting target","Settings, Equipment,","then tap Heat to.","Turn and press to save.",
         "#Daily log","Open Settings, then","Daily log. Turn for days.","Tap for minutes.",
         "#Equipment names","In Settings, choose","Equipment, then tap","Rename. Turn to pick.","Press to save."});
    if (!ui.demo) add({"Choose Custom for","phone entry.","#Change Wi-Fi","Open Network in",
         "Settings. Turn to","Change Wi-Fi, then","press. Continue to","setup on the phone.",
         "#Device health","Open Network, tap","the status, then turn","to the last page.",
         "#Heat estimates","The time estimates","when water will be","near the target.",
         "Cold weather can","limit the peak.",
         "#Reconnecting","Auto jets can wait","up to five minutes.","Tap Cancel jets to",
         "clear that request.","Use the Pentair app","to stop heat offline."});
    if (spas) add({"#Idle display","The active spa returns","after 15 seconds."});
    if (spas>1) add({"Two active spas","alternate every 15s."});
    add({"Back"});
  }
};

// Return true when an idle transition changed what the button means.
bool idle(const Model& m) {
  int running[2], count=0;
  for (int i : {2,1}) {
    if (!present(m,i) || !spaView(m,i)) continue;
    const LiveView v{m,i};
    bool recent=v.p.identity[0] && ui.lastMs-v.p.sampledMs<90000 &&
                v.p.result!=PanelResult::Ambiguous;
    if (ui.demo ? ui.sim.body[i].on : recent && v.on) running[count++] = i;
  }
  uint32_t age = ui.lastMs - ui.idleSince;
  uint32_t slot = age / 15000;
  bool inPage = ui.page != Home || ui.utility;
  bool changed = false;
  if (count && slot > ui.idleSlot) {
    int at = -1;
    for (int j=0;j<count;++j) if (running[j] == ui.selected) at = j;
    int turns = int(slot-ui.idleSlot) - (inPage || at<0 ? 1 : 0);
    int next = running[(std::max(0,at)+turns)%count];
    changed = inPage || next != ui.selected;
    if (changed) ui.select(next);
    ui.idleSlot = slot;
  } else if (!count && inPage && age >= (ui.page==Graph || ui.page==List ? 60000u : 15000u)) {
    bool help = ui.page==Help || ui.page==Video || ui.page==About || ui.utility==helpView;
    ui.open(Home);
    if (help) {
      for (int i : {0,2}) {
        if (!present(m,i) || spaView(m,i)) continue;
        const LiveView v{m,i};
        if (ui.demo ? ui.sim.body[i].on : v.online && v.on) { ui.selected=i; break; }
      }
    }
    changed = true;
  }
  ui.idlePercent=100;
  if (!count && age>=30000) {
    ui.idlePercent=50;
    for(int i : {0,2}) {
      if (!present(m,i) || spaView(m,i)) continue;
      const LiveView pool{m,i};
      if (ui.demo ? ui.sim.body[i].on : pool.online && pool.on)
        ui.idlePercent=70;
    }
  }
  return changed;
}

void sendAction(const LiveView& v, Control action, UiOutput& out, int value=0) {
  if (!v.matches(ui.binding,action)) return ui.notify("Check status");
  const ToggleGuard* guard = action==Control::Start || action==Control::Stop ? &ui.power :
      action==Control::AirOn || action==Control::AirOff ? &ui.air :
      action==Control::JetsOn || action==Control::JetsOff ? &ui.jets : nullptr;
  if (guard && !guard->accepts(action,ui.lastMs)) return ui.notify("State changed");
  if (!v.allows(action,value)) return ui.notify("Unavailable");
  out.intent={action,v.i,value};
}

void press(const Model& m, UiOutput& out) {
  const int i = ui.selected;
  const LiveView v{m};
  switch (ui.page) {
    case Home:
      if (ui.utility==settingsView) return ui.open(Menu);
      if (ui.utility==helpView) return ui.open(Help);
      if (ui.demo ? ui.sim.paused(i) : v.online && v.paused) return ui.select(1);
      if (ui.demo) return ui.sim.toggle(i);
      return sendAction(v,v.powerAction(),out,v.on ? 0 : startTemp(m,i));
    case Menu: return choose(m);
    case Edit:
      ui.open(Home);
      if (ui.demo) return ui.sim.adjust(i,ui.draft);
      if (ui.draft != v.b.target) sendAction(v,Control::SetTarget,out,ui.draft);
      return;
    case Colors: {
      const int choice = preview(m);
      const bool restore = ui.pos == restorePosition;
      ui.open(Home);
      if (ui.demo) { ui.sim.body[i].light=choice; return; }
      if (restore && !m.canRestore[i]) return ui.notify("No saved color");
      if (choice != appliedLight(m))
        sendAction(v,restore ? Control::Restore : Control::Color,out,choice);
      return;
    }
    case Equipment: {
      const Options choices(m);
      ui.open(Rename);
      for (int j=0;j<choices.count;++j)
        if (j!=choices.phone && !strcasecmp(choices.items[j],nameOf(m,i))) ui.pos=j;
      return;
    }
    case Rename: return saveName(m,out);
    case HeatTo:
      if(ui.demo)ui.sim.defaults[i]=ui.draft;
      else {out.defaultView=i;out.defaultTarget=ui.draft;}
      return ui.open(Equipment);
    case About: return ui.open(Menu,aboutRow());
    case Video: return ui.open(Help);
    case Brightness: ui.brightness=(ui.pos+1)*25; break;
    case Speed: ui.sim.speed=speeds[ui.pos]; break;
    case Network:
      if (!ui.pos) return ui.open(Menu,2);
      return ui.open(ChangeWifi);
    case ChangeWifi:
      if (!ui.pos) return ui.open(Network);
      if (ui.demo) { ui.open(Network); return ui.notify("Demo only"); }
      if (m.busy || m.setup) return ui.open(Network);
      out.startSetup=true;
      break;
    case Diagnostics: return ui.open(Network);
    case Help: case Graph: case List: break;
  }
  ui.open(Home);
}

void touch(const Model& m, int x, int y, UiOutput& out) {
  const int i=ui.selected;
  const LiveView v{m};
  auto hit=[&](int cx,int cy,int w,int h=17){return abs(cx-x)<=w && abs(cy-y)<=h;};
  // Physical dials have no external pager. These arrows allow access to
  // every body from Equipment and Daily log, including the attached spa.
  if ((ui.page==Equipment || ui.page==Graph || ui.page==List) && Views(m).count>3 &&
      hit(120,ui.page==Equipment?65:37,89,14) && abs(x-120)>=40) {
    ui.selected=Views(m).body(x<120?-1:1);
    ui.open(ui.page==Equipment?Equipment:Graph);
    return;
  }
  switch (ui.page) {
    case Network: case ChangeWifi:
      if (hit(120,135,65,15)) {
        if (ui.page==Network) ui.open(Menu,2);
        else ui.open(Network);
      } else if (!ui.demo && ui.page==Network && hit(120,86,82,27)) ui.open(Diagnostics);
      return;
    case Diagnostics:
      if (y>=183) ui.open(Network);
      return;
    case Help: {
      HelpText page(m);
      if ((!ui.pos && hit(120,page.rowY(0,0),40,15)) ||
          (ui.pos==page.count-5 && hit(120,page.rowY(4,ui.pos),40,15))) ui.open(Home);
      else if(ui.pos<=1 && hit(120,page.rowY(1-ui.pos,ui.pos),60,15)) ui.open(Video);
      return;
    }
    case Video:
      if(hit(120,207,44))ui.open(Help);
      return;
    case About:
      if(hit(120,192,44))ui.open(Menu,aboutRow());
      return;
    case Equipment:
      if (hit(65,158,41,15)) return press(m,out);
      if (hit(163,158,54,15)) {
        ui.draft=startTemp(m,i);
        return ui.open(HeatTo);
      }
      if (hit(120,192,43)) ui.open(Home);
      return;
    case HeatTo:
      if (hit(120,192,43)) ui.open(Equipment);
      else if(abs(y-109)<24 && abs(x-120)>60)
        ui.draft=clampInt(ui.draft+(x>120?1:-1),40,104);
      return;
    case Rename:
      if (hit(120,187,45)) ui.open(Equipment);
      return;
    case Graph: case List:
      if (y>=195) ui.open(Home);
      else ui.page=ui.page==Graph ? List : Graph;
      return;
    case Menu: return;
    case Edit: case Colors: case Brightness: case Speed:
      if (hit(120,192,43,19)) ui.open(Home);
      else if (abs(y-109)<24 && abs(x-120)>60) {
        int step=x>120 ? 1 : -1;
        if (ui.page==Edit) ui.draft=clampInt(ui.draft+step,40,104);
        else if (ui.page==Colors) ui.pos=clampInt(ui.pos+step,0,restorePosition);
      }
      return;
    case Home: break;
  }
  if (ui.utility) return;
  if (!ui.demo && !v.online) {
    if (v.warming && ui.cancelShown && hit(120,188,61,16)) out.cancelJets=true;
    return;
  }
  const auto& b=ui.sim.body[i];
  const bool active=ui.demo ? b.on && !ui.sim.paused(i) : v.on && !v.paused;
  if (active && v.spa && hit(81,168,35,20)) {
    if (ui.demo) return ui.sim.air(i);
    return sendAction(v,v.airAction(),out);
  }
  if (active ? hit(v.spa ? 158 : 120,168,39,20) : hit(120,187,44,18)) {
    if (!ui.demo && (!v.matches(ui.binding,Control::Color) || !v.light.known))
      return ui.notify("Light unavailable");
    ui.open(Colors,std::max(0,appliedLight(m)+1));
  } else if (active && v.master && y>=59 && y<=122 &&
             (x<70 || ((ui.demo ? b.jets : v.p.spaFlow) && x>178))) {
    if (ui.demo) return ui.sim.jets(i);
    sendAction(v,v.jetsAction(),out);
  } else if (active && hit(120,88,57,30)) {
    if (!ui.demo && (!v.matches(ui.binding,Control::SetTarget) ||
        !v.allows(Control::SetTarget,startTemp(m,i)))) return ui.notify("Target unavailable");
    ui.draft=ui.demo ? b.target : clampInt(lroundf(v.b.target),40,104);
    ui.open(Edit);
  }
}

void turnDial(const Model& m, int turn) {
  int upper=0;
  switch (ui.page) {
    case Home: return ui.select(Views(m).next(turn));
    case Menu: upper=int(ui.demo ? std::size(demoSettings) : std::size(settings))-1; break;
    case Colors: upper=restorePosition; break;
    case Edit: case HeatTo: ui.draft=clampInt(ui.draft+turn,40,104); return;
    case Video: return;
    case About: upper=2; break;
    case Speed: upper=int(std::size(speeds))-1; break;
    case Brightness: upper=3; break;
    case Rename: upper=Options(m).count-1; break;
    case Help: upper=HelpText(m).count-5; break;
    case Equipment:
      upper=ui.demo ? 0 : m.panels[ui.selected==2].count;
      break;
    case Network: case ChangeWifi: upper=1; break;
    case Diagnostics: upper=diagnosticsPages-1; break;
    case Graph: {
      const int days=ui.demo ? ui.sim.days() : historyDays();
      ui.daysBack=clampInt(ui.daysBack-turn,0,std::max(0,days-1));
      ui.cursor=-1;
      return;
    }
    case List:
      if (ui.cursor>=0) ui.cursor=std::max(0,ui.cursor+turn);
      return;
  }
  ui.pos=clampInt(ui.pos+turn,0,upper);
}

void input(const Model& m, int turn, bool push, int x, int y, uint32_t ms, UiOutput& out) {
  const uint32_t elapsed=ms-ui.lastMs;
  ui.lastMs=ms;
  if (!ui.started) { ui.started=true; ui.wake(); }
  if (ui.demo) ui.sim.advance(uint64_t(elapsed)*ui.sim.speed);
  if (m.setup || (!present(m,ui.selected) && !ui.utility && ui.page==Home)) {
    ui.select(Views(m).ids[0]);
    ui.wake();
    ui.shown=false;
    return;
  }
  if (ui.idleGuard && ms-ui.returnedAt>=transitionMs) ui.idleGuard=false;
  if (idle(m)) {
    ui.idleGuard=true;
    ui.returnedAt=ms;
  }
  if (ms-ui.toastMs>2400) ui.toast[0]=0;
  if (!ui.demo && (ui.page==Edit || ui.page==Colors)) {
    if (!LiveView{m}.matches(ui.binding,ui.page==Colors ? Control::Color : Control::SetTarget)) {
      ui.open(Home);
      return ui.notify("State changed");
    }
  }
  if (!turn && !push && x<0) return;
  bool transition=ui.idleGuard;
  ui.wake();
  ui.toast[0]=0;
  if (transition) return;
  // Never apply a click and a turn together, or allow a menu selection to
  // fall through and become a press on the dial it just opened.
  if (turn) turnDial(m,turn);
  else if (push) press(m,out);
  else touch(m,x,y,out);
}

Color blend(Color a, Color b, int weight) {
  const uint32_t rb = ((a & 0xFF00FF) * (256 - weight) + (b & 0xFF00FF) * weight) >> 8;
  const uint32_t g = ((a & 0xFF00) * (256 - weight) + (b & 0xFF00) * weight) >> 8;
  return (rb & 0xFF00FF) | (g & 0xFF00);
}

Color sample(const Palette& palette, int phase) {
  int t = ((phase & 4095) * palette.size) >> 4;
  int i = t >> 8;
  return blend(palette.colors[i], palette.colors[(i + 1) % palette.size], t & 255);
}

void frame(LGFX_Sprite& s, const Palette* palette=nullptr) {
  s.fillScreen(bg);
  if (palette) {
    const int offset = palette == &heatRing ? (ui.lastMs % 7540) * 4096 / 7540 : 0;
    for (int a=0;a<360;a+=4)
      s.fillArc(120,120,118,109,a,a+4,sample(*palette,a*4096/360-offset));
  } else s.fillArc(120,120,115,113,0,360,Color(0x1d384b));
  int outer=palette ? 104 : 108;
  for (int i=0;i<60;++i) {
    const float a=i*(6.2831853f/60);
    const float x=cosf(a), y=sinf(a);
    const int inner=outer-(i%5 ? 1 : 4);
    s.drawLine(120+lroundf(x*inner),120+lroundf(y*inner),
               120+lroundf(x*outer),120+lroundf(y*outer),i%5 ? line : Color(0x4a6479));
  }
}

enum Face { Small, Plain, Strong, Large, Number, Caption };
void label(LGFX_Sprite& s, int x, int y, const char* text, Color color = ink,
           Face face = Plain, int limit = 176) {
  switch (face) {
    case Small: s.setFont(&fonts::DejaVu12); break;
    case Caption: s.setFont(&fonts::Font2); break;
    case Plain: s.setFont(&fonts::DejaVu18); break;
    case Strong: s.setFont(&waterline_bold::Strong); break;
    case Large: s.setFont(&waterline_bold::Large); break;
    case Number: s.setFont(&waterline_bold::Numbers); break;
  }
  // The bundled fonts contain only printable ASCII. Draw the degree glyph
  // separately so it also works in a sentence, with no missing-glyph box.
  if (auto mark = strstr(text, "°")) {
    char left[64];
    size_t n = std::min(size_t(mark-text), sizeof(left)-1);
    memcpy(left,text,n);
    left[n]=0;
    const char* right = mark + strlen("°");
    s.setTextSize(1);
    int span = s.textWidth(left) + 8 + s.textWidth(right);
    float scale = std::min(1.f, float(limit)/std::max(span,1));
    s.setTextSize(scale);
    int a=s.textWidth(left), b=s.textWidth(right), gap=std::max(6,int(8*scale));
    int start=x-(a+gap+b)/2;
    s.setTextColor(color);
    s.drawString(left,start+a/2,y);
    s.drawCircle(start+a+gap/2,y-(face==Small?4:6),2,color);
    if (*right) s.drawString(right,start+a+gap+b/2,y);
    return;
  }
  s.setTextSize(1);
  int width = s.textWidth(text);
  float scale = face == Number ? 1.24f : 1.f;
  if (width * scale > limit) scale = float(limit) / width;
  if (scale != 1.f) s.setTextSize(scale);
  s.setTextColor(color);
  s.drawString(text, x, y);
}

void title(LGFX_Sprite& s,const char* text,int y=43) {
  char upper[40];
  snprintf(upper,sizeof(upper),"%s",text);
  for (char& c : upper) if (c>='a' && c<='z') c-='a'-'A';
  label(s,120,y,upper,ink,Strong,128);
}

void arrows(LGFX_Sprite& s,int y,int distance,bool left,bool right) {
  for (int k : {-1,1}) if (k<0 ? left : right) {
    int x=120+k*distance;
    s.drawLine(x-k*5,y-6,x,y,water);
    s.drawLine(x-k*5,y+6,x,y,water);
  }
}

void button(LGFX_Sprite& s,int x,int y,int w,const char* name,bool on=false,bool queued=false) {
  s.fillRoundRect(x-w/2,y-15,w,30,15,on ? mint : Color(0x102C40));
  if (!on) s.drawRoundRect(x-w/2,y-15,w,30,15,Color(0x42748A));
  if (queued) {
    s.drawCircle(x-17,y,5,mint);
    s.drawFastVLine(x-17,y-3,4,mint);
    s.drawLine(x-17,y,x-14,y+1,mint);
  }
  label(s,x+(queued?8:0),y,name,on ? Color(0x073544) : ink,Strong,w-(queued?32:11));
}

void pager(LGFX_Sprite& s, int pos, int count, int y) {
  for (int i = 0; i < count; ++i) {
    int x = 120 + (2 * i - count + 1) * 7;
    if (i == pos) s.fillRoundRect(x - 5, y - 2, 10, 5, 2, water);
    else s.fillCircle(x, y, 2, Color(0x54728B));
  }
}

void temperature(LGFX_Sprite& s, int y, float value, Color color, int limit=104) {
  if (!isfinite(value)) return label(s,120,y,"--",color,Number,limit);
  char text[12];
  snprintf(text,sizeof(text),"%.0f",value);
  label(s,120,y,text,color,Number,limit);
  int right=120+s.textWidth(text)/2;
  s.drawCircle(right+5,y-15,4,color);
  s.drawCircle(right+5,y-15,3,color);
}

void timeOfDay(char* dest, int minute) {
  snprintf(dest, 6, "%02d:%02d", minute / 60 % 24, minute % 60);
}

void arrival(char (&lineText)[48], int target, int hour, int minute) {
  hour%=24;
  snprintf(lineText,48,"%d° at ~%d:%02d %s",target,hour%12?hour%12:12,minute,hour<12?"am":"pm");
}

void ageText(char* dest, int seconds) {
  if (seconds < 60) snprintf(dest, 16, "%ds", seconds);
  else if (seconds < 3600) snprintf(dest, 16, "%dm", seconds / 60);
  else if (seconds < 86400) snprintf(dest, 16, "%dh", seconds / 3600);
  else snprintf(dest, 16, "%dd", seconds / 86400);
}

const char* panelStatus(const Panel& p) {
  switch (p.result) {
    case PanelResult::Ok: return fresh(p) ? "Online" : "Stale data";
    case PanelResult::Tcp: return "TCP 6681 failed";
    case PanelResult::Timeout: return "Reply timeout";
    case PanelResult::Invalid: return "Invalid reply";
    case PanelResult::Disconnected: return "Disconnected";
    case PanelResult::Memory: return "Low memory";
    case PanelResult::Ambiguous: return "Identity unclear";
    case PanelResult::Searching: return "Searching";
  }
  return "Unknown";
}

void spray(LGFX_Sprite& s, bool jets, bool air, uint32_t ms);

void heatLine(char (&lineText)[48], const Panel& p, const Body& b, bool holding,time_t now=0) {
  bool heat = b.heatMode == 1 || b.heatMode == 4;
  float target = p.fahrenheit(b.target);
  if (!b.active) strcpy(lineText,"Inactive");
  else if (holding) snprintf(lineText,48,"Holding %.0f°",target);
  else if (b.nearTarget && isfinite(target)) snprintf(lineText,48,"Near target (%.0f°)",target);
  else if (heat && isfinite(target)) {
    if (now && b.etaSec>0 && !b.stalled && isfinite(b.temp)) {
      // Calculate the arrival instant first, so local midnight and DST
      // transitions use the offset at arrival. Round to the next minute.
      time_t finish=((now+b.etaSec+59)/60)*60;
      tm local{};
      if(localtime_r(&finish,&local))
        return arrival(lineText,lroundf(target),local.tm_hour,local.tm_min);
    }
    snprintf(lineText,48,"Heating to %.0f°",target);
  } else strcpy(lineText, heat ? "Heat requested" : b.heatMode==9 ? "Cooling" :
                b.heatMode<0 ? "Demand unknown" : b.enabled ? "Heat idle" : "Heat off");
}

void spray(LGFX_Sprite& s, bool jets, bool blower, uint32_t ms) {
  for (int side : {-1, 1}) {
    if (jets) for (int k = -2; k <= 2; ++k) {
      const int phase = (ms + 181 * (k + 2)) % 790;
      const int x = 120 + side * (94 - 26 * phase / 790);
      const int y = 90 + k * (1600 + phase) / 790;
      s.drawLine(120 + side * 95, 90 + k * 2, x, y, blend(water, bg, phase / 5));
      s.fillCircle(x - 2 * side, y, 1, ink);
    }
    if (blower) {
      for (int k = 0; k < 6; ++k) {
        int period = 1250 + k * 101;
        float f = float((ms + 212 * k + side * 80 + 80) % period) / period;
        int x = 120 + side * (94 - lroundf(25 * f * (2 - f) + sinf(5 * f + k * 2)));
        int y = 89 + (k % 3 - 1) * 4 - lroundf((17 + 3 * (k % 4)) * f * f);
        s.drawCircle(x, y, 2 + k % 2, blend(water, ink, 140));
      }
    }
  }
}

void utility(LGFX_Sprite& s) {
  bool help=ui.utility==helpView;
  title(s,help?"Help":"Settings",50);
  if (help) {
    s.drawCircle(120,108,26,water);
    s.drawCircle(120,108,25,water);
    label(s,120,108,"?",water,Large);
  } else {
    constexpr int knobs[]={112,131,106};
    for (int j=0;j<3;++j) {
      int y=91+17*j;
      s.fillRect(94,y-1,52,3,water);
      s.fillCircle(knobs[j],y,6,water);
      s.fillCircle(knobs[j],y,4,bg);
    }
  }
  label(s,120,170,"Press to open",ink,Strong);
}

const char* dialNote(const LiveView& v) {
  const Model& m=v.m;
  if (ui.demo) return ui.toast;
  if (m.busy) return "Working...";
  if (*ui.toast) return ui.toast;
  if (*m.feedback && (m.lastView<0 || m.lastView==v.i)) return m.feedback;
  return v.online && v.on && !v.paused && v.b.stalled && !v.b.nearTarget ? "No rise in 15 min" : "";
}

void dial(LGFX_Sprite& s,const Model& m) {
  const int i=ui.selected;
  const LiveView v{m};
  const auto& b=ui.sim.body[i];
  const bool online=ui.demo || v.online;
  const bool paused=ui.demo ? ui.sim.paused(i) : v.paused;
  const bool on=ui.demo ? b.on : v.on;
  const bool active=online && !paused && on;
  bool current=v.b.active && isfinite(v.b.temp);
  bool recent=v.b.ageSec>=0 && v.b.ageSec<=900 && isfinite(v.b.recent);
  const bool heating=active && (ui.demo ? b.temp<b.target*Demo::scale :
      v.b.active && (v.b.heatMode==1 || v.b.heatMode==4));
  const bool holding=active && !heating && (ui.demo ||
      (current && v.b.enabled && v.b.heatMode!=9 && v.b.temp>=v.b.target));
  frame(s,heating ? &heatRing : holding ? &holdRing : nullptr);
  title(s,nameOf(m,i),active ? (ui.demo ? 48 : 44) : 47);
  char text[64];
  const char* note=dialNote(v);
  if (!online) {
    bool known=v.p.identity[0] && v.p.result!=PanelResult::Ambiguous;
    bool showWater=known && on && recent;
    uint32_t elapsed=ui.lastMs-v.p.sampledMs;
    bool lost=elapsed>=180000 || v.p.result==PanelResult::Ambiguous;
    if (showWater) temperature(s,88,v.p.fahrenheit(v.b.recent),muted);
    else if (known && !on && elapsed<90000) label(s,120,91,"Off",muted,Large);
    label(s,120,126,connectionNote(v.p,ui.lastMs),lost?amber:muted,Strong,185);
    if (known) {
      char age[16]; ageText(age,showWater?v.b.ageSec:elapsed/1000);
      snprintf(text,sizeof(text),"Updated %s ago",age);
    } else strcpy(text,"");
    label(s,120,150,*note?note:text,*note?amber:muted,Small,180);
    if (v.warming) button(s,120,188,122,"Cancel jets");
    return;
  }
  bool lightOn=ui.demo ? validColor(b.light) : v.light.known && v.light.on;
  if (paused) {
    label(s,120,93,on?"Heat paused":"Heat off",ink,Large);
    snprintf(text,sizeof(text),"%s is on",nameOf(m,1));
    label(s,120,121,text,muted,Plain);
    label(s,120,151,*note?note:"Press to view spa",*note?amber:ink,Plain);
    button(s,120,187,82,"Lights",lightOn);
    return;
  }
  if (!active) {
    s.fillArc(120,100,23,19,305,595,Color(0x88dfed));
    s.fillRoundRect(118,75,5,24,2,Color(0x88dfed));
    if (!*note && !ui.demo && !v.allows(Control::Start,startTemp(m,i))) note="Start unavailable";
    label(s,120,146,*note?note:v.spa?"Press to start spa":"Press to heat pool",
          *note?amber:ink,Strong,165);
    button(s,120,187,82,"Lights",lightOn);
    return;
  }
  bool jets=v.spa && (ui.demo ? b.jets : v.p.spaFlow);
  bool blower=v.spa && (ui.demo ? b.blower() : v.p.blowerOn);
  bool queued=v.spa && !blower && (ui.demo ? b.air : v.queued);
  bool hint=v.master && !jets && (ui.demo || (!v.mode && v.b.active));
  if (hint) {
    bool automatic=ui.demo ? !b.jetsOff : v.warming && isfinite(v.b.target);
    label(s,43,automatic?74:82,"Jets",muted,Small);
    if (automatic) {
      label(s,43,89,"start at",water,Small);
      snprintf(text,sizeof(text),"%d°",ui.demo?b.jetStart():int(v.p.fahrenheit(v.b.target))-4);
      label(s,43,104,text,water,Strong,44);
    } else label(s,43,98,"off",water,Strong);
  }
  if (jets || blower) spray(s,jets,blower,ui.lastMs);
  temperature(s,92,ui.demo ? b.wholeDegrees() : v.p.fahrenheit(current ? v.b.temp :
              recent ? v.b.recent : NAN),ui.demo || current ? ink : muted,hint ? 90 : 102);
  char msg[48];
  if (ui.demo) {
    if (heating) {
      const int minute=int(((ui.sim.now+b.until(b.target)+59999)/60000)%1440);
      arrival(msg,b.target,minute/60,minute%60);
    } else snprintf(msg,sizeof(msg),"Holding %d°",b.target);
  } else if (!v.b.active || (v.master && !v.mode && v.b.mode!=2 && v.p.body[1].mode==2))
    strcpy(msg,"Heat armed");
  else heatLine(msg,v.p,v.b,holding,m.clockValid?time(nullptr):0);
  if (!*note && !ui.demo && !current && recent) {
    char age[16]; ageText(age,v.b.ageSec);
    snprintf(text,sizeof(text),"Last sample %s ago",age);
    note=text;
  }
  label(s,120,133,*note ? note : msg,*note ? amber : holding ? warm : water,Strong,182);
  if (v.spa) button(s,81,168,67,"Air",blower,queued);
  button(s,v.spa?158:120,168,v.spa?72:82,"Lights",lightOn);
  bool canStop=ui.demo || v.allows(Control::Stop);
  if(canStop){
    label(s,120,194,"Press to stop",muted,Caption,128);
    label(s,120,209,v.spa?"spa":"pool heat",muted,Caption,94);
  }else label(s,120,199,"Stop unavailable",amber,Caption,126);
}

void menu(LGFX_Sprite& s,const Model& m) {
  const char* const* rows=ui.demo ? demoSettings : settings;
  int count=ui.demo ? std::size(demoSettings) : std::size(settings);
  title(s,"Settings");
  int first=clampInt(ui.pos-1,0,count-3);
  for (int j=0;j<3;++j) {
    int y=83+35*j;
    bool active=first+j==ui.pos;
    if (active) s.fillRoundRect(38,y-16,164,32,16,Color(0x16465d));
    label(s,120,y,rows[first+j],active?ink:muted,active?Strong:Plain,142);
  }
  label(s,120,191,"Press to select",water,Small);
}

void editor(LGFX_Sprite& s,const Model& m) {
  char text[56];
  if (ui.page==Edit || ui.page==HeatTo) {
    title(s,nameOf(m,ui.selected));
    label(s,120,63,ui.page==HeatTo?"Next start":"Set target",water,Small);
    temperature(s,109,ui.draft,ink);
    label(s,41,109,"-",water,Large);
    label(s,199,109,"+",water,Large);
  } else if (ui.page==Colors) {
    title(s,nameOf(m,ui.selected));
    label(s,120,64,"LIGHTS",muted,Small);
    int n=preview(m);
    arrows(s,109,81,ui.pos>0,ui.pos<restorePosition);
    label(s,120,109,ui.pos==restorePosition?"Restore":colorName(n),ink,Large,138);
    if (ui.pos==restorePosition) {
      snprintf(text,sizeof(text),"Original   %s",colorName(n));
      label(s,120,136,ui.demo||m.canRestore[ui.selected]?text:"No saved color",muted,Small);
    }
  } else if (ui.page==Rename) {
    title(s,"Rename");
    label(s,120,67,nameOf(m,ui.selected),muted,Plain,145);
    Options options(m);
    arrows(s,107,88,ui.pos>0,ui.pos<options.count-1);
    label(s,120,107,options.items[std::min(ui.pos,options.count-1)],mint,Large,148);
    label(s,120,147,ui.toast[0]?ui.toast:"Press to save",ui.toast[0]?amber:water,Plain);
    return button(s,120,187,90,"Cancel");
  } else {
    bool speed=ui.page==Speed;
    title(s,speed?"Demo speed":"Brightness",51);
    if (speed) snprintf(text,sizeof(text),"%dx",speeds[ui.pos]);
    else snprintf(text,sizeof(text),"%d%%",(ui.pos+1)*25);
    label(s,120,107,text,ink,Number,145);
  }
  label(s,120,157,ui.page==Colors?"Press to apply":"Press to save",water,Plain,146);
  button(s,120,192,74,"Back");
}

void help(LGFX_Sprite& s,const Model& m,int offset) {
  HelpText page(m);
  if(ui.demo)label(s,120,34,"DEMO HELP",amber,Strong,108);
  else title(s,"Help",34);
  offset=clampInt(offset,0,page.count-5);
  for (int j=0;j<5;++j) {
    int k=offset+j;
    int y=page.rowY(j,offset);
    if (!k || k==page.count-1) button(s,120,y,74,"Back");
    else if(k==1) button(s,120,y,120,"Watch video",true);
    else {
      const char* t=page.lines[k];
      bool heading=t[0]=='#';
      label(s,120,y,t+heading,heading?mint:ink,heading?Strong:Plain,158);
    }
  }
  s.fillRect(208,85,2,70,line);
  s.fillRect(208,85+offset*58/(page.count-5),2,12,water);
  label(s,120,201,"Turn to scroll",muted,Small,106);
}

// Dispatch once per view. Demo data is never passed to the live history module.
struct LogView {
  char date[24]{};
  int count = 0, first = 0;
  const HistoryPoint* live = nullptr;
  LogView() {
    if (ui.demo) {
      if (!ui.sim.days()) return;
      int start = (ui.sim.last() / Demo::day - ui.daysBack) * Demo::day;
      first = std::max(start, ui.sim.first);
      count = std::min(start + Demo::day, ui.sim.last() + 1) - first;
      if (ui.daysBack) snprintf(date, sizeof(date), "%d day%s ago", ui.daysBack,
                                ui.daysBack == 1 ? "" : "s");
      else snprintf(date, sizeof(date), "Today");
    } else {
      const auto& day = historyDay(ui.daysBack, ui.selected);
      live = day.points;
      count = day.count;
      snprintf(date, sizeof(date), "%s", day.date);
    }
  }
  HistoryPoint at(int index) const {
    if (live) return live[index];
    const auto& v = ui.sim.point(first + index);
    return {uint16_t((first + index) % Demo::day), float(v.water[ui.selected]), float(v.air), false};
  }
};

void reading(LGFX_Sprite& s, int x, int y, float value, Color color, bool selected = false) {
  char text[12];
  snprintf(text, sizeof(text), "%.0f", value);
  label(s, x, y, isfinite(value) ? text : "--", color, selected ? Strong : Plain, 49);
}

void graph(LGFX_Sprite& s, const LogView& log) {
  float low = INFINITY, high = -INFINITY;
  for (int j = 0; j < log.count; ++j) {
    auto r = log.at(j);
    for (float v : {r.water, r.air}) if (isfinite(v)) {
      low = std::min(low, v);
      high = std::max(high, v);
    }
  }
  if (!isfinite(low)) {
    label(s, 120, 114, "No readings", muted, Plain);
  } else {
    low = floorf(low) - 1;
    high = ceilf(high) + 1;
    char scale[12];
    snprintf(scale, sizeof(scale), "%.0f", high);
    label(s, 47, 77, scale, muted, Small, 27);
    snprintf(scale, sizeof(scale), "%.0f", low);
    label(s, 47, 133, scale, muted, Small, 27);
    for (int y : {77, 105, 133}) s.drawFastHLine(64, y, 137, line);
    for (int k = 0; k < 2; ++k) {
      Color color = k ? water : amber;
      int px = -1, py = 0, lastX = -1, lastY = 0;
      for (int j = 0; j < log.count; ++j) {
        auto r = log.at(j);
        float v = k ? r.water : r.air;
        if (!isfinite(v)) { px = -1; continue; }
        int x = 65 + j * 135 / std::max(1, log.count - 1);
        int y = 133 - lroundf(56 * (v - low) / (high - low));
        if (px < 0) s.fillCircle(x, y, 1, color);
        else if (x != px || y != py) {
          s.drawLine(px, py, x, y, color);
          s.drawLine(px, py + 1, x, y + 1, color);
        }
        lastX = px = x;
        lastY = py = y;
      }
      if (lastX >= 0) s.fillCircle(lastX, lastY, 3, color);
    }
  }
  char text[20];
  timeOfDay(text, log.at(0).minute);
  label(s, 74, 145, text, muted, Small);
  timeOfDay(text, log.at(log.count - 1).minute);
  label(s, 185, 145, text, muted, Small);
  auto last = log.at(log.count - 1);
  snprintf(text, sizeof(text), "Water %.0f°", last.water);
  label(s, 80, 163, isfinite(last.water) ? text : "Water --", water, Small, 76);
  snprintf(text, sizeof(text), "Air %.0f°", last.air);
  label(s, 159, 163, isfinite(last.air) ? text : "Air --", amber, Small, 65);
  label(s, 120, 182, "Tap for minutes", muted, Small, 124);
}

void list(LGFX_Sprite& s, const LogView& log) {
  ui.cursor = ui.cursor < 0 ? log.count - 1 : std::min(ui.cursor, log.count - 1);
  label(s, 64, 75, "Time", muted, Small);
  label(s, 127, 75, "Water", water, Small);
  label(s, 176, 75, "Air", amber, Small);
  for (int j = -2; j <= 2; ++j) {
    int index = ui.cursor + j;
    if (index < 0 || index >= log.count) continue;
    auto r = log.at(index);
    int y = 129 + j * 19;
    if (!j) s.fillRoundRect(32, y - 10, 176, 20, 9, focus);
    char t[6];
    timeOfDay(t, r.minute);
    label(s, 64, y, t, ink, j ? Plain : Strong, 56);
    reading(s, 127, y, r.water, water, !j);
    reading(s, 176, y, r.air, amber, !j);
  }
  label(s, 120, 185, "Tap for graph", muted, Small, 124);
}

void logbook(LGFX_Sprite& s, const Model& m) {
  int days = ui.demo ? ui.sim.days() : historyDays();
  ui.daysBack = clampInt(ui.daysBack, 0, std::max(0, days - 1));
  LogView log;
  char title[32];
  snprintf(title, sizeof(title), "%s%s", ui.demo ? "DEMO  " : "", nameOf(m,ui.selected));
  label(s, 120, 37, title, ui.demo ? amber : muted, Small, 96);
  if (Views(m).count>3) arrows(s,37,56,true,true);
  if (!log.count) {
    label(s, 120, 94, "Daily log", ink, Strong);
    label(s, 120, 124, ui.demo ? "Log unavailable" :
          m.clockValid ? "No samples yet" : "Waiting for clock", muted, Plain);
  } else {
    label(s, 120, 56, log.date, ink, Strong, 114);
    if (ui.page==Graph) arrows(s,56,69,ui.daysBack+1<days,ui.daysBack>0);
    if (ui.page == Graph) graph(s, log);
    else list(s, log);
  }
  label(s, 120, 204, "Back", ink, Strong, 72);
}

// Each panel is represented once, even when it serves two dials.
int panelDial(const Model& m, int role) {
  if (role==1) return m.present[2] ? 2 : -1;
  return m.present[0] ? 0 : m.present[1] ? 1 : -1;
}

void uptimeText(char (&out)[32], uint64_t seconds) {
  unsigned hours=unsigned(seconds/3600%24), minutes=unsigned(seconds/60%60);
  if (seconds>=86400)
    snprintf(out,sizeof(out),"%llud %02u:%02u",(unsigned long long)(seconds/86400),hours,minutes);
  else
    snprintf(out,sizeof(out),"%02u:%02u:%02u",hours,minutes,unsigned(seconds%60));
}

void diagnostics(LGFX_Sprite& s, const Model& m) {
  if (ui.pos==diagnosticsPages-1) return drawDevicePage(s,m.device);
  frame(s);
  label(s, 120, 44, "NETWORK", muted, Strong, 118);
  char text[48];
  if (ui.pos == 0) {
    label(s, 120, 79, !m.associated ? "Wi-Fi offline" : !m.hasIP ? "No IP address" : "Wi-Fi online",
          m.hasIP ? mint : amber, Strong);
    label(s, 120, 106, m.network, ink, Plain, 186);
    if (m.associated) {
      snprintf(text, sizeof(text), "%d dBm", m.rssi);
      label(s, 120, 130, text, muted, Plain);
    }
    if (m.mdns) snprintf(text, sizeof(text), "mDNS found %d", m.candidates);
    else snprintf(text, sizeof(text), "mDNS unavailable");
    label(s, 120, 154, text, m.mdns ? water : amber, Plain);
  } else if (ui.pos == 1) {
    bool both=panelDial(m,0)>=0 && panelDial(m,1)>=0;
    bool ambiguous=false;
    for (int i = 0; i < 2; ++i) {
      int dialId=panelDial(m,i);
      if (dialId<0) continue;
      int y=both ? 73+53*i : 99;
      label(s, 120, y, nameOf(m,dialId), muted, Small);
      const char* status = panelStatus(m.panels[i]);
      if (fresh(m.panels[i])) {
        char age[16];
        ageText(age,(ui.lastMs-m.panels[i].sampledMs)/1000);
        snprintf(text,sizeof(text),"Updated %s ago",age);
        status=text;
      }
      label(s, 120, y+21, status, fresh(m.panels[i]) ? mint : amber, Strong);
      ambiguous |= m.panels[i].result==PanelResult::Ambiguous;
    }
    if (ambiguous) label(s, 120, 168, "Check equipment", amber, Small);
  } else {
    label(s, 120, 80, m.clockValid ? "Clock synced" : "Clock pending",
          m.clockValid ? mint : amber, Strong);
    label(s, 120, 106, historyWritable() ? "Local storage" : "No flash log",
          historyWritable() ? ink : amber, Plain);
    snprintf(text, sizeof(text), "Logged days   %d", historyDays());
    label(s, 120, 130, text, water, Plain);
    snprintf(text,sizeof(text),"Events   %d",m.events);
    label(s,120,153,m.eventStorage?text:"Event log offline",m.eventStorage?water:amber,Plain);
  }
  pager(s, ui.pos, diagnosticsPages, 181);
  label(s, 120, 204, "Back", ink, Strong);
}

void equipment(LGFX_Sprite& s,const Model& m) {
  int i=ui.selected;
  const LiveView v{m};
  title(s,"Equipment",40);
  label(s,120,65,nameOf(m,i),ink,Strong,132);
  if (Views(m).count>3) arrows(s,65,79,true,true);
  char text[60];
  const auto& b=ui.sim.body[i];
  bool on=ui.demo ? b.on : v.on;
  if (!ui.demo && !v.online) label(s,120,106,"Offline",amber,Strong);
  else if (!ui.demo && ui.pos && ui.pos<=v.p.count) {
    snprintf(text,sizeof(text),"%d / %d",ui.pos,v.p.count);
    label(s,120,87,text,muted,Small);
    snprintf(text,sizeof(text),"%s",v.p.equipment[ui.pos-1]);
    if (strlen(text)>19) {
      int half=strlen(text)/2;
      int split=half;
      for (int j=0;j<half/2;++j) {
        if (text[half+j]==' ') {split=half+j;break;}
        if (text[half-j]==' ') {split=half-j;break;}
      }
      label(s,120,126,text+split+(text[split]==' '),ink,Strong);
      text[split]=0;
    }
    label(s,120,105,text,water,Plain);
  } else if (v.master) {
    bool therapy=ui.demo ? b.jets : v.p.body[1].active;
    bool filter=ui.demo || v.p.body[0].active;
    label(s,120,86,therapy?"Therapy":filter?"Filtration":"Inactive",water,Plain);
    bool filterHeat=ui.demo ? b.on : v.p.body[0].mode==2;
    bool therapyHeat=ui.demo ? b.therapyHeat : v.p.body[1].mode==2;
    label(s,120,107,filterHeat?"Filter heat on":"Filter heat off",muted,Plain);
    label(s,120,128,therapyHeat?"Therapy heat on":"Therapy heat off",muted,Plain);
  } else {
    label(s,120,86,on ? "On":"Off",water,Plain);
    label(s,120,107,(ui.demo ? b.on : v.b.enabled)?"Heat enabled":"Heat off",muted,Plain);
    snprintf(text,sizeof(text),"Light   %s",!ui.demo && waterline::lightSelection(v.light)==-2 ?
             "Unknown" : colorName(appliedLight(m)));
    label(s,120,128,text,muted,Plain);
  }
  if (!ui.demo && v.p.count) arrows(s,107,93,ui.pos>0,ui.pos<v.p.count);
  button(s,65,158,84,"Rename");
  snprintf(text,sizeof(text),"Heat to %d°",startTemp(m,i));
  button(s,163,158,106,text);
  button(s,120,192,74,"Back");
}

void network(LGFX_Sprite& s,const Model& m) {
  bool change=ui.page==ChangeWifi;
  title(s,change?"Change Wi-Fi?":"Network",44);
  if (change) {
    label(s,120,79,ui.demo?"Demo only":"Keep current Wi-Fi",ink,Plain);
    label(s,120,101,ui.demo?"No network changes":"until confirmed",water,Plain);
  } else {
    label(s,120,79,ui.demo?"Home":m.network,ink,Strong,169);
    bool ok=ui.demo || (m.hasIP && (panelDial(m,0)<0 || fresh(m.panels[0])) &&
                        (panelDial(m,1)<0 || fresh(m.panels[1])));
    label(s,120,101,ui.demo ? "Controllers online" : ok ? "Online   Tap for details" :
          "Offline   Tap for details",ok ? water : amber,Small,176);
  }
  button(s,120,135,130,change?"Cancel":"Back",!ui.pos);
  button(s,120,171,130,change?"Continue":"Change Wi-Fi",ui.pos);
  label(s,120,201,"Press to select",muted,Small,108);
}

}  // namespace

void drawHelpPreview(LGFX_Sprite& s,const Model& m){
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  frame(s);
  help(s,m,0);
}

void drawVideoPage(LGFX_Sprite& s){
  // https://youtu.be/cwrHpvNtZOs • node-qrcode 1.5.4, level M.
  // Render each module at 4 pixels with a four-module quiet zone.
  static constexpr uint32_t rows[]={
    0b11111110010111001001001111111u,
    0b10000010101000111011001000001u,
    0b10111010000011101010101011101u,
    0b10111010011011110111101011101u,
    0b10111010110010100111001011101u,
    0b10000010010011000011001000001u,
    0b11111110101010101010101111111u,
    0b00000000000111101101000000000u,
    0b10101010001010110101100010010u,
    0b11011000011000110111101001001u,
    0b10000111101001000000111010111u,
    0b11010001001000010100000000010u,
    0b10111110101100001000001101011u,
    0b01111000111001011010111001001u,
    0b11111111101010111110010111011u,
    0b00111000101011101100111001010u,
    0b00001111011010110000011101011u,
    0b01011101111110110000111001101u,
    0b10110110111101000100001100011u,
    0b01011000011000010110011011010u,
    0b10101111001110001100111110000u,
    0b00000000101111011111100010111u,
    0b11111110010000111111101011011u,
    0b10000010010011101110100011010u,
    0b10111010110110110010111110010u,
    0b10111010000010110000100110100u,
    0b10111010101100100101000111001u,
    0b10000010011011010001100000010u,
    0b11111110111001101000111001011u,
  };
  static_assert(std::size(rows)==29);
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  frame(s);
  label(s,120,32,"Scan for video",ink,Caption,114);
  s.fillRect(46,44,148,148,0xffffffu);
  for(int y=0;y<29;++y)
    for(int x=0;x<29;++x)
      if(rows[y]&(1u<<(28-x)))s.fillRect(62+x*4,60+y*4,4,4,0u);
  button(s,120,207,74,"Back");
}

void drawAboutPage(LGFX_Sprite& s,int section){
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  frame(s);
  if(!section){
    title(s,"Waterline",47);
    label(s,120,73,firmwareBuild,water,Plain,152);
    label(s,120,104,"Designed by Bob Pritchett",ink,Caption,189);
    label(s,120,130,"BobPritchett.com",mint,Strong,172);
    label(s,120,157,"Turn for notices",muted,Caption,150);
  }else if(section==1){
    title(s,"Notices",47);
    label(s,120,73,"Waterline MIT",water,Strong,146);
    label(s,120,96,"2026 Bob Pritchett",ink,Caption,168);
    label(s,120,119,"Turn for licenses",muted,Caption,168);
    label(s,120,139,"github.com/BobPritchett",mint,Caption,182);
    label(s,120,156,"/Waterline",mint,Caption,120);
  }else{
    title(s,"Libraries",42);
    label(s,120,65,"Arduino-ESP32 LGPL 2.1+",water,Caption,154);
    label(s,120,83,"(c) 2005-2013 Arduino Team",ink,Caption,180);
    label(s,120,101,"Adafruit NeoPixel LGPL 3+",water,Caption,178);
    label(s,120,119,"Phil Burgess, Adafruit",ink,Caption,170);
    label(s,120,137,"(c) 2020 Lucian Copeland",ink,Caption,174);
    label(s,120,157,"GPL / LGPL in licenses/",mint,Caption,158);
  }
  s.fillRect(218,95,2,48,line);
  s.fillRect(218,95+section*16,2,16,water);
  button(s,120,192,74,"Back");
}

// A synthetic, read-only rendering for checking the actual font metrics.
// It cannot inject input, and the live state is restored before returning.
void drawWarmupPreview(LGFX_Sprite& s){
  State saved=ui;
  ui=State{};
  Model sample;
  sample.associated=sample.hasIP=sample.clockValid=sample.warming=true;
  auto& p=sample.panels[1];
  p.result=PanelResult::Ok;
  p.controllable=p.blower.known=true;
  strcpy(p.identity,"fixture");
  for(auto& b:p.body){
    b.gas=true;
    b.mode=1;
    b.target=104;
  }
  auto& b=p.body[0];
  b.temp=89;b.active=b.enabled=true;b.mode=2;b.heatMode=1;b.etaSec=1980;
  b.etaTarget=101;b.estimated=true;
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  dial(s,sample);
  ui=saved;
}

void drawDevicePage(LGFX_Sprite& s,const DeviceHealth& device) {
  s.setTextWrap(false,false);
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  frame(s);
  label(s,120,41,"DEVICE",muted,Strong,118);
  char value[32];
  auto row=[&](int y,const char* name,int labelWidth,Color color) {
    s.setTextDatum(lgfx::textdatum_t::middle_left);
    label(s,39,y,name,muted,Plain,labelWidth);
    s.setTextDatum(lgfx::textdatum_t::middle_right);
    label(s,201,y,value,color,Strong,156-labelWidth);
  };
  auto heapText=[&](uint32_t bytes) {
    if (bytes<1024) snprintf(value,sizeof(value),"%u B",unsigned(bytes));
    else snprintf(value,sizeof(value),"%u KiB",unsigned(bytes/1024));
  };
  uptimeText(value,device.uptimeSec);
  row(70,"Uptime",64,ink);
  s.drawFastHLine(39,86,162,line);
  heapText(device.freeBytes);
  row(102,"Free heap",83,water);
  heapText(device.minimumBytes);
  row(127,"Min free",83,water);
  const int percent=device.fragmentation();
  if (percent<0) strcpy(value,"--");
  else snprintf(value,sizeof(value),"%d%%",percent);
  row(152,"Fragmentation",109,water);
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  pager(s,diagnosticsPages-1,diagnosticsPages,181);
  label(s,120,204,"Back",ink,Strong,72);
}

void drawUI(LGFX_Sprite& s,const Model& m,int turn,bool push,
            int x,int y,uint32_t ms,UiOutput& out) {
  out={};
  input(m,turn,push,x,y,ms,out);
  out.demo=ui.demo;
  out.view=ui.view();
  int level=ui.page==Brightness?(ui.pos+1)*25:ui.brightness;
  out.brightness=(level*ui.idlePercent+50)/100;
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  s.setTextWrap(false,false);
  bool home=ui.page==Home && !ui.utility;
  const LiveView v{m};
  ui.cancelShown=home && !ui.demo && !v.online && v.warming;
  if (home && !ui.demo) v.observeActions();
  else ui.guardedView=-1;
  if (home) {
    dial(s,m);
    ui.shown=v.ready() && out.intent.action==Control::None &&
             !out.startSetup && !out.editNames;
    if (ui.shown) ui.binding=v.capture();
  } else if (ui.page==Diagnostics) {
    diagnostics(s,m);
  } else {
    const int n=ui.page==Colors ? preview(m) : -1;
    frame(s,validColor(n) ? &lights[n] : nullptr);
    switch (ui.page) {
      case Home: utility(s); break;
      case Menu: menu(s,m); break;
      case Help: help(s,m,ui.pos); break;
      case Edit: case HeatTo: case Colors: case Rename: case Brightness: case Speed: editor(s,m); break;
      case Video: drawVideoPage(s); break;
      case About: drawAboutPage(s,ui.pos); break;
      case Graph: case List: logbook(s,m); break;
      case Equipment: equipment(s,m); break;
      case Network: case ChangeWifi: network(s,m); break;
    }
  }
  if (ui.demo && ui.page!=Graph && ui.page!=List && ui.page!=Video && ui.page!=Help)
    label(s,120,26,"DEMO",amber,Small,58);
  if ((home || ui.page==Colors) && v.spa && (ui.demo ? ui.sim.body[ui.selected].on :
      v.online && v.on)) {
    int n=appliedLight(m);
    if (validColor(n)) {
      const auto& palette=lights[n];
      Color color=palette.colors[(ms/3000)%palette.size];
      for (auto& led:out.rgb) led=color;
    }
  }
}

#include "../test/gesture.inc"
#include "../test/ui.inc"

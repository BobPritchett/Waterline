// Temporary, password-protected AP only. No equipment control routes.
bool onAP(){
    return state.setup && !closing && !elapsed(millis(),setupUntil) &&
           web.client().localIP()==WiFi.softAPIP() && web.hostHeader()==WiFi.softAPIP().toString();
}
static String escapeHtml(String s){
    s.replace("&","&amp;");s.replace("<","&lt;");s.replace(">","&gt;");s.replace("\"","&quot;");
    return s;
}
void respond(const String& body,bool refresh=false){
    web.sendHeader("Cache-Control","no-store");
    web.sendHeader("Content-Security-Policy","default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'");
    if(refresh)web.sendHeader("Refresh","3; url=/");
    String html=R"(<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Waterline setup</title><style>body{max-width:24rem;margin:1rem auto;background:#f2f8fa;color:#123448;font:1rem system-ui;padding:1rem}
h1,h3{margin:0 0 .5rem}h3{color:#006d78}p{line-height:1.4}section{background:white;border-radius:1rem;padding:1rem;margin:1rem 0}
input,button{display:block;width:100%;font:inherit;padding:.72rem;margin:.4rem 0 .8rem;border:1px solid #b3cbd3;border-radius:.6rem;box-sizing:border-box}
button{background:#006d78;color:white;font-weight:600}small{display:block;margin-bottom:.7rem}</style><h1>Waterline</h1>)";
    web.send(200,"text/html",html+body);
}
void page(){
    if(!onAP()){web.send(403);return;}
    if(state.reviewing||state.namesOnly){
        const Model& m=state.namesOnly?state:review;
        String form=state.namesOnly?"<h2>Rename equipment</h2>":"<h2>Review equipment</h2>";
        form+="<p>Choose a preset or type up to 16 characters. Only Waterline names change.</p>"
              "<form method=post action=/save autocomplete=off>";
        for(int role=0;role<2;role++){
            if(!m.present[role?2:0])continue;
            const auto& p=m.panels[role];
            form+="<section><h3>"+escapeHtml(p.property)+"</h3><small>IntelliCenter ";
            form+=role?"B":"A";
            form+=role?(m.extraPool?" · Pool only":" · Standalone spa"):(m.present[1]?" · Pool + attached spa":" · Pool only");
            form+="</small>";
            for(int i=0;i<3;i++)if((i==2)==role && m.present[i]){
                bool spa=i==1||(i==2&&!m.extraPool);
                String name=role&&!m.extraPool?escapeHtml(p.body[0].name)+" / "+escapeHtml(p.body[1].name):
                    escapeHtml(p.body[i==1].name);
                String key="dial"+String(i);
                form+="<label>"+name+"<input required maxlength=16 name="+key+" list=options"+key+" value=\""+escapeHtml(m.names[i])+"\"></label>";
                form+="<datalist id=options"+key+"><option>"+escapeHtml(m.defaultNames[i])+"</option>";
                auto option=[&](const char* s){if(strcmp(s,m.defaultNames[i]))form+=String("<option>")+s+"</option>";};
                if(spa){for(auto s:waterline::spaNames)option(s);}
                else {for(auto s:waterline::poolNames)option(s);}
                form+="</datalist>";
            }
            form+="</section>";
        }
        form+="<label>Code on the knob<input type=password autocomplete=off name=code required maxlength=12></label><button>";
        form+=state.namesOnly?"Save names":"Confirm equipment";
        respond(form+"</button></form>");
        return;
    }
    if(trying){respond("<p>Looking for IntelliCenters. Stay connected to Waterline.</p>",true);return;}
    String form=saved.login.ssid[0]?"<p>Your saved network stays in place until you verify the equipment.</p>":
        "<p>Verify the equipment before saving your first network.</p>";
    if(!strcmp(state.network,"Setup failed. Retry"))form+="<p>Setup failed. Check the network and controller access, then try again.</p>";
    form+=R"(<p>Use a protected 2.4 GHz network.</p>
<form method="post" action="/join" autocomplete="off">
<label>Setup code on the knob<input type="password" name="code" required maxlength="12"></label>
<label>Choose or type a network<input list="near" name="ssid" required maxlength="32"></label>
<datalist id="near">)";
    form+=choices;
    form+=R"(</datalist><label>Network password<input type="password" name="key" minlength="8" maxlength="63" required></label><button>Connect</button></form>)";
    respond(form);
}
void join(){
    if(!onAP() || web.arg("code")!=state.code || trying || state.namesOnly){
        web.send(403,"text/plain","Check the code on the knob and try again.");return;
    }
    auto ssid=web.arg("ssid"),key=web.arg("key");
    if(!legalLogin(ssid.length(),key.length()) || strlen(ssid.c_str())!=ssid.length() ||
       strlen(key.c_str())!=key.length()){web.send(400);return;}
    trial=saved;
    trial.login={};
    ssid.toCharArray(trial.login.ssid,sizeof(trial.login.ssid));
    key.toCharArray(trial.login.key,sizeof(trial.login.key));
    respond("<p>Checking Wi-Fi and controllers. Stay on Waterline. If disconnected, rejoin and open 192.168.4.1 again.</p>",true);
    delay(150);
    usbTrial=false;
    connect(true);
}
void savePage(){
    if(!onAP() || web.arg("code")!=state.code || (!state.namesOnly&&!state.reviewing)){
        web.send(403,"text/plain","Check the code and setup session.");return;
    }
    Config next=state.namesOnly?saved:trial;
    const Model& m=state.namesOnly?state:review;
    for(int i=0;i<3;i++)if(m.present[i]){
        String value=web.arg("dial"+String(i));
        if(strlen(value.c_str())!=value.length()||!waterline::normalizeName(next.aliases[i],value.c_str())){
            web.send(400,"text/plain","Go back and use 1-16 printable English characters per dial.");return;
        }
    }
    if(!waterline::uniqueNames(next.aliases,m.present)){
        web.send(400,"text/plain","Go back and give each dial a different name.");return;
    }
    for(int i=0;i<3;i++)if(!strcmp(next.aliases[i],m.defaultNames[i]))next.aliases[i][0]=0;
    if(state.namesOnly){
        if(!save(next)){web.send(500);return;}
        respond("<p>Names saved. You can close this page.</p>");
        delay(250);stopAP();message("Names saved");pollAt=millis();return;
    }
    trial=next;
    commitTrial(true);
}

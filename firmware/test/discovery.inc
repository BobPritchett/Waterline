// No LAN or persisted data. Exercise the exact resolver used before committing a trial.
bool discoveryTests(){
    Config c;
    Model m;
    Candidate list[2];
    auto& master=list[0].panel;
    auto& shared=list[1].panel;
    strcpy(master.identity,"B");strcpy(shared.identity,"A");
    strcpy(master.property,"Cedar spa");strcpy(shared.property,"Pool");
    strcpy(master.body[0].name,"Filtration");strcpy(master.body[1].name,"Therapy");
    strcpy(shared.body[0].name,"Pool");strcpy(shared.body[1].name,"Spa");
    for(auto& item:list){
        strcpy(item.panel.body[0].id,"B0001");
        strcpy(item.panel.body[1].id,"B0002");
    }
    list[0].ip=11;list[1].ip=12;
    if(!resolve(c,m,list,2)||strcmp(m.names[2],"Cedar Spa")||strcmp(m.names[1],"Pool Spa")||
       c.site.ip[0]!=12||c.site.ip[1]!=11||c.mask!=7||c.extra)return false;
    Config replacement=c;
    if(resolve(replacement,m,list,1))return false;
    strcpy(c.aliases[2],"Rear Spa");
    list[0].ip=13;
    if(!resolve(c,m,list,2)||c.site.ip[1]!=13||strcmp(m.names[2],"Rear Spa"))return false;
    Config merged{};
    if(!usbProfile(c,replacement,merged)||merged.site.ip[1]!=11||
       strcmp(merged.aliases[2],"Rear Spa"))return false;
    Config single=c;
    single.mask=4;single.site.id[0][0]=0;
    if(!usbProfile(single,replacement,merged)||merged.mask!=4||merged.site.id[0][0])return false;
    strcpy(single.site.id[1],"X");
    if(usbProfile(single,replacement,merged))return false;
    if(!waterline::timely(Control::Stop,9000)||!waterline::timely(Control::JetsOff,9000)||
       waterline::timely(Control::Start,6000)||waterline::timely(Control::Stop,15000))return false;
    strcpy(master.identity,"A");
    if(resolve(c,m,list,2))return false;
    c=Config{};
    if(resolve(c,m,list,2))return false;
    strcpy(master.identity,"B");
    c=Config{};
    if(!resolve(c,m,list,1)||c.mask!=4)return false;
    c=Config{};
    if(!resolve(c,m,list+1,1)||c.mask!=3)return false;
    master.body[1]={};
    strcpy(master.property,"Lap pool");
    c=Config{};
    if(!resolve(c,m,list,1)||c.mask!=1)return false;
    c=Config{};
    if(!resolve(c,m,list,2)||!c.extra||c.mask!=7||strcmp(m.names[2],"Lap Pool"))return false;
    char name[33]{};
    if(!waterline::normalizeName(name,"   Front   Pool  ")||strcmp(name,"Front Pool")||
       waterline::normalizeName(name,"Settings")||waterline::normalizeName(name,"01234567890123456"))return false;
    strcpy(m.names[2],"pool");
    return !waterline::uniqueNames(m.names,m.present);
}

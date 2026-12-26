// Compiled with history.cpp to exercise the real recovery and trend logic
// without attaching to a partition, changing the clock or touching live data.
bool historyTests() {
    // Exercise a target hit and metadata encoding without allocating an
    // entire training model on the startup stack.
    {
        std::unique_ptr<forecast::Profile> profile(new (std::nothrow) forecast::Profile{});
        if (!profile) return false;
        for (uint32_t t=0;t<=11;++t)
            profile->observe({60*(t+1),90+float(t),45,100,t<10?1:0,1});
        if (!profile->count || profile->tops!=1 || !profile->peaks[0].reached) return false;
        profile->bind(2);
        if (profile->count || profile->tops) return false;
    }
    JournalClock clock;
    constexpr time_t start=1767225600;
    if(clock.accept(0,0) || clock.accept(start,1) || !clock.accept(start+3,3001) ||
       clock.accept(start+86400,3200) || clock.accept(start+4,4001) ||
       !clock.accept(start+7,7001) || clock.accept(4102444800LL,7002))return false;
    struct Fixture {
        PanelTrend tracker;
        Panel panel;
        Block image[2 * PerSector];
        Minute rows[8];
        forecast::Metadata meta[8];
    };
    std::unique_ptr<Fixture> fixture(new (std::nothrow) Fixture{});
    if (!fixture) return false;
    auto& tracker = fixture->tracker;
    auto& p = fixture->panel;
    auto& b = p.body[1];
    p.result = PanelResult::Ok;
    b.active = true;
    b.target = 104;
    b.heatMode = 1;
    auto sample = [&](int seconds, float water) {
        // Cross the millis wrap in the middle of the fit.
        p.sampledMs = UINT32_MAX - 150000 + seconds * 1000u;
        b.temp = water;
        tracker.update(p, p.sampledMs, true);
    };
    for (int i = 0; i <= 5; ++i) sample(i * 60, 90 + i * 0.5f);
    if (b.etaSec != 1380 || b.stalled || b.ageSec != 0) return false;
    tracker.update(p, p.sampledMs + 30000, true);
    if (b.etaSec != 1350 || b.ageSec != 30) return false;
    for (int i = 6; i <= 20; ++i) sample(i * 60, 92.5f);
    if (!b.stalled || b.etaSec != -1) return false;
    sample(1230, 93);
    if (b.stalled || b.etaSec < 0) return false;
    b.target = 102;
    sample(1260, 94);
    if (b.etaSec != -1 || tracker.modes[1].count != 1) return false;
    strcpy(b.source, "other");
    sample(1290, 95);
    if (tracker.modes[1].count != 1) return false;
    sample(1390, 96);
    if (tracker.modes[1].count != 1) return false;
    p.result = PanelResult::Disconnected;
    tracker.update(p, p.sampledMs + 1000, true);
    if (tracker.modes[1].count || b.ageSec != 1 || b.stalled) return false;
    p.result = PanelResult::Ok;
    b.active = false;
    sample(1420, 102);
    tracker.update(p, p.sampledMs + 870000, true);
    if (b.ageSec != 900 || b.recent != 96) return false;
    tracker.update(p, p.sampledMs + 870001, true);
    if (b.ageSec != -1 || !isnan(b.recent)) return false;
    b.active = true;
    sample(2400, 104);
    if (b.etaSec != -1 || tracker.modes[1].count) return false;
    p.celsius = true;
    b.active = false;
    sample(2430, 40);
    if (!isnan(b.recent)) return false;
    {
        Trend rapid{};
        Body water{};
        water.active=true;
        water.target=104;
        water.temp=96;
        water.heatMode=1;
        for(int i=0;i<=160;i++)rapid.observe(water,i*6000,true);
        rapid.display(water,960000);
        if(!water.stalled || water.ageSec!=0 || water.etaSec!=-1)return false;
    }

    auto& image = fixture->image;
    constexpr int slots = 2 * PerSector;
    auto recover = [&](Log& log) {
        log = Log{};
        log.rows = fixture->rows;
        log.meta = fixture->meta;
        log.capacity = 8;
        return log.recover(image, slots);
    };
    Log log;
    memset(image, 0, sizeof(image));
    if (recover(log)) return false;  // Unrecognized nonblank data
    memset(image, 0xff, sizeof(image));
    if (!recover(log) || log.count || log.nextSlot) return false;
    auto commit = [&](int slot, uint32_t minute) {
        Block& block = image[slot];
        block = Block{};
        block.magic = Magic;
        block.rows[0].utc = minute;
        block.rows[1].utc = minute + 1;
        block.checksum = block.crc();
    };
    commit(slots-1, 60);
    commit(0, 62);
    commit(1, 64);
    image[1].checksum ^= 1;
    if (!recover(log) || log.count != 4 || log.nextSlot != 2 ||
        log.at(0).utc != 60 || log.at(3).utc != 63) return false;
    commit(2, 66);
    if (!recover(log) || log.count != 6 || log.lowerBound(64) != 4) return false;
    if (log.metadata(0).demand(0)!=-1 || isfinite(log.metadata(0).target(0))) return false;
    if (log.capture(0, 0, 0, p) || log.capture(63, 0, 0, p) ||
        log.capture(67, 0, 0, p)) return false;
    p.air = 20;
    if(!log.capture(100000,1,0,p) || !log.advance(68) || log.count!=6 || log.pending)return false;
    if (!log.capture(68, 5, 0, p) || log.capture(68, 30, 0, p)) return false;
    b.active = true;
    b.temp = 40;
    b.target = 40;
    if (!log.capture(68, 9, 1, p)) return false;
    if (log.metadata(6).demand(3)!=1 || log.metadata(6).target(3)!=104) return false;
    HistoryPoint point{};
    log.at(6).show(1, point);
    if (!isnan(point.water) || point.air != 68) return false;
    log.at(6).show(2, point);
    if (!point.therapy || point.water != 104) return false;
    if (!log.capture(69, 0, 0, p)) return false;
    log.advance(70);
    return !log.pending && log.capture(70, 0, 0, p) && log.count == 8 && log.at(0).utc == 61;
}

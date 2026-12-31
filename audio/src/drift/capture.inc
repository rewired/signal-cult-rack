// One extra bar keeps the last 64 complete bars intact while writing.
static constexpr int historySize = 65 * 64;
std::unique_ptr<std::array<int,historySize>[]> tape{new std::array<int,historySize>[8]{}};
int lengths[65]{};
int historyStart(int back) const { return wrap(barStart-64*back,historySize); }
int historyLength(int back) const { return lengths[historyStart(back)/64]; }
int historySpan(int skip,int bars) const {
    int total=0;
    for (int i=1;i<=bars;++i) total+=historyLength(skip+i);
    return total;
}
int historyCell(int t,int skip,int bars,int j) const {
    for (int back=skip+bars;back>skip;--back) {
        if (j<historyLength(back)) return tape[t][historyStart(back)+j];
        j-=historyLength(back);
    }
    return 1;
}
int writePos = -1, subdivision = -1, barStart = -1;
sc::SchmittGate captureGate[8];
bool lastGate[8]{}, recordingExternal = false;
std::atomic<int> recordedBars{0};
void resetHistory() {
    writePos = subdivision = barStart = -1;
    recordedBars = 0;
    barNumber = 0;
    nextScan = 8;
    for (auto& row : finds)
        for (auto& f : row) {
            f.score = 0;
            f.end = -1;
        }
    std::fill_n(lastGate, 8, false);
    for (auto& gate : captureGate) {
        gate.reset();
        gate.process(0.f);
    }
}
void stepHistory(bool tick, bool barEdge) {
    bool mode = val(RecordExternal);
    if (mode != recordingExternal) {
        recordingExternal = mode;
        resetHistory();
    }
    if (!tick) return;
    if (barEdge) {
        if (barStart >= 0) {
            if (recordedBars < 64) ++recordedBars;
            ++barNumber;
            nextScan = 0;
        }
        barStart = barStart < 0 ? 0 : (barStart+64)%historySize;
        lengths[barStart/64]=currentMeter.steps();
        for (int t=0;t<8;++t) std::fill_n(tape[t].data()+barStart,64,1);
    }
    if (barStart >= 0) writePos = barStart+barStep;
}
void recordHit(int t, bool gate, float pitch, float velocity) {
    if (writePos < 0)
        return;
    if (recordingExternal) {
        auto& cv = inputs[ChordIn];
        auto& triggers = inputs[FillIn];
        float volts = cv.getChannels() > t && triggers.isConnected() ? triggers.getPolyVoltage(t) : 0.f;
        captureGate[t].process(safeVoltage(volts, -10.f, 10.f));
        gate = captureGate[t].isHigh();
        pitch = cv.getVoltage(t);
        velocity = 8.f;
    }
    if (gate && !lastGate[t] && std::isfinite(pitch)) {
        int& word = tape[t][writePos];
        auto c = Cell::unpack(word);
        c.pitch = 128 + int(std::round(clamp(pitch, -10.f, 10.f) * 12));
        c.velocity = std::clamp(int(std::round(velocity * 10)), 1, 100);
        c.repeats = std::min(8, c.repeats + 1);
        word = c.pack();
    }
    lastGate[t] = gate;
}
void recallBars(int t) {
    int bars = val(CaptureBars), skip = val(CaptureBack);
    if (val(extra(t, Protect)) || barStart < 0 || bars + skip > recordedBars)
        return;
    auto& d = pattern[t];
    int span=historySpan(skip,bars);
    if (!span || span>64) return;
    for (int j = 0; j < span; j++) {
        Cell c = Cell::unpack(historyCell(t,skip,bars,j));
        if (c.pitch > 1)
            c.pitch = std::clamp(c.pitch - map.root, 2, 255);
        d.cell[j] = c.pack();
        d.art[j] = 0;
        d.rule[j] = Always;
    }
    rhythms[t].disable();
    meters[9+t] = 0;
    put(trackParamId(t, Length), span);
    put(trackParamId(t, Rate), 20);
    put(trackParamId(t, Direction), 0);
    restartLine(t);
}
struct Transport {
    bool valid = false, run = false, freeze = false, pulse = false, restart = false;
    int slot = -1;
    double period = .5;
    uint64_t frame = 0;
    bool external = false, locked = false, clockRunning = false;
    double beat = 0, elapsed = 0;
};
struct Receiver : Transport { driftio::Incoming poly; };
Receiver linkBuffers[2];
uint64_t lastUpstreamFrame = 0;
bool linked() {
    return val(LinkLeft) && leftExpander.module && leftExpander.module->model == model;
}
void sendTransport(const Transport& data) {
    auto neighbor = rightExpander.module;
    if (!neighbor || neighbor->model != model || !neighbor->leftExpander.producerMessage)
        return;
    *static_cast<Transport*>(static_cast<Receiver*>(neighbor->leftExpander.producerMessage)) = data;
    neighbor->leftExpander.requestMessageFlip();
}

#pragma once
#include "core.hpp"
#include <cctype>
#include <sstream>
#include <string>
#include <vector>
#include <utility>
#include <stdexcept>

namespace score {
using std::string;
inline bool singleMacro(unsigned mask) { return mask && !(mask & (mask - 1)); }

// Rack stores byte offsets. The fixed-width editor draws one cell per code point.
inline int nextChar(const string& s, int pos) {
    if (pos < int(s.size()))
        ++pos;
    while (pos < int(s.size()) && (uint8_t(s[pos]) & 0xc0) == 0x80)
        ++pos;
    return pos;
}
inline int prevChar(const string& s, int pos) {
    if (pos)
        --pos;
    while (pos > 0 && (uint8_t(s[pos]) & 0xc0) == 0x80)
        --pos;
    return pos;
}
inline int columns(const string& s, int start, int end) {
    int count = 0;
    for (int i = start; i < end && i < int(s.size()); i = nextChar(s, i))
        ++count;
    return count;
}
constexpr size_t maxProgramBytes = 32768;

// OMN separates events with whitespace. Score strings occupy one source line.
inline string flatOmn(string text) {
    for (char& ch : text)
        if (ch == '\r' || ch == '\n' || ch == '\t')
            ch = ' ';
    return text;
}
constexpr int notesJack = ports, cvJack = ports + 1, blocks = ports + endpoints;
inline string outputName(int i) {
    if (noteEndpoint(i)) return "Poly " + string(1, char('A' + (i ? i - 1 : 0)));
    return i < 20 ? "CV " + std::to_string(i == 1 ? 1 : i - 7) : "Trig " + std::to_string(i - 19);
}
inline bool onExpander(int i) {
    return noteEndpoint(i) ? i >= polyIndex(4) : i < 20 ? i >= cvIndex(4) : i >= trigIndex(4);
}
constexpr const char* arpWords[] = {
    "up", "down", "pendulum", "bounce", "random", "low-pedal", "high-pedal", "alberti",
    "climb", "descend", "outside-in", "inside-out", "pairs", "skip", "mirror-steps", "orbit"};
constexpr const char* keyword[] = {"held",   "transpose", "chance",  "count", "divide",   "clamp",   "delay",
                                   "invert", "omn",       "reverse", "add",   "multiply", "pitch-cv", "curve", "current-section", "macro",
                                   "latch", "key", "fit", "arp", "weave", "mutate", "stutter", "during",
                                   "mix", "level", "flash", "accents", "cv-in", "phase", "form", "poly-in", "gate-in", "clock"};
constexpr const char* example = R"((score "Answer"
  (meter 4 4)
  (tempo 120)
  (seed 1984)
  (let theme (omn "q d4 mp e f4 a4 q c5 f -q"))
  (let answer (transpose -12 (reverse theme)))
  (out poly A answer)))";

struct Position {
    float x = 0, y = 0;
    bool operator==(const Position& b) const { return x == b.x && y == b.y; }
};
inline string meterCode(sc::Meter m) {
    return "(meter "+std::to_string(m.count)+" "+std::to_string(m.denominator)+
        (m == sc::Meter::standard(m.count,m.denominator) ? "" : " (group "+m.groups(" ")+")")+")";
}
struct Document {
    sc::Meter meter{};
    std::array<int,16> partMeter{};
    Graph graph;
    std::array<string, ports> ids{}, omn{};
    std::array<Position, blocks> pos{};
    static constexpr uint32_t defaultOutputs = 3;
    uint32_t exposed = defaultOutputs;
    void clearGraph() {
        graph.nodes.fill(Node{});
        for (int i = 0; i < endpoints; ++i) graph.route(i) = -1;
        exposed = 0;
    }
    int tempo = 120, swing = 50, beat = 0, swingUnit = 2;
    std::vector<std::pair<string, int>> sections;
    std::array<Envelope, ports> curves{};
    string title = "Untitled", comments, textCode;
    Document() {
        ids[0] = "in";
        ids[bus] = "bus";
        for (int i = 1; i <= slots; ++i)
            ids[i] = "n" + std::to_string(i);
        pos[0] = {0, 40};
        pos[bus] = {0, 300};
        pos[1] = {200, 40};
        pos[2] = {400, 170};
        pos[3] = {600, 170};
        pos[4] = {400, 300};
        pos[5] = {400, 40};
        pos[6] = {600, 430};
        pos[notesJack] = {600, 40};
        pos[cvJack] = {600, 300};
    }
    bool present(int i) const {
        if (i < 0 || i >= blocks) return false;
        if (i >= ports) return graph.route(i - ports) >= 0 || (exposed & (1u << (i - ports)));
        if (i == 0 || i == bus) return exposed != 0;
        return graph.nodes[i - 1].op != Empty;
    }
    void place(int id, Position desired) {
        for (int pass = 0; pass < blocks; ++pass) {
            bool occupied = false;
            for (int i = 0; i < blocks; ++i)
                if (i != id && present(i) && std::abs(desired.x - pos[i].x) < 170 &&
                    std::abs(desired.y - pos[i].y) < 92)
                    occupied = true;
            if (!occupied)
                break;
            desired.y += 110;
        }
        pos[id] = desired;
    }
    int find(const string& s) const {
        for (int i = 0; i < ports; ++i)
            if (present(i) && ids[i] == s)
                return i;
        return -1;
    }
    int inputOf(int i) const {
        if (i > blocks)
            return graph.nodes[i - blocks - 1].aux;
        if (i >= ports && i < blocks) return graph.route(i - ports);
        return i > 0 && i < bus ? graph.nodes[i - 1].src : -1;
    }
    void wire(int i, int from) {
        if (i > blocks)
            graph.nodes[i - blocks - 1].aux = from;
        else if (i >= ports && i < blocks) graph.route(i - ports) = from;
        else if (i > 0 && i < bus)
            graph.nodes[i - 1].src = from;
    }
    void erase(int id) {
        for (int i = 1; i < blocks; ++i)
            if (inputOf(i) == id)
                wire(i, -1);
        for (auto& n : graph.nodes)
            if (n.aux == id)
                n.aux = -1;
        graph.nodes[id - 1] = {};
        omn[id].clear();
        curves[id] = {};
    }
    bool operator==(const Document& d) const {
        return meter == d.meter && partMeter == d.partMeter && exposed == d.exposed && sections == d.sections && curves == d.curves && graph == d.graph && pos == d.pos && ids == d.ids && omn == d.omn && beat == d.beat && swingUnit == d.swingUnit && tempo == d.tempo && swing == d.swing &&
               textCode == d.textCode && comments == d.comments && title == d.title;
    }
    string ref(int i) const { return i < 0 ? "none" : ids[i]; }
    string print() const {
        std::ostringstream s;
        s << comments << "(score \"" << title << "\"\n  " << meterCode(meter) << "\n  (tempo " << tempo << ")\n  (seed "
          << graph.seed << ")\n";
        if (beat) s << "  (beat " << sc::Rhythm::beats[beat] << ")\n";
        if (swingUnit != 2) s << "  (swing-grid " << (swingUnit==4?"e":"z") << ")\n";
        if (swing != 50)
            s << "  (swing " << swing << ")\n";
        for (size_t j=0; j<sections.size(); ++j) {
            s << "  (section " << sections[j].first << " " << sections[j].second;
            if (j<16 && partMeter[j]) s << " " << meterCode(sc::Meter::unpack(partMeter[j]));
            s << ")\n";
        }
        for (int i = 1; i <= slots; ++i)
            if (present(i)) {
                auto n = graph.nodes[i - 1];
                s << "  (let " << ids[i] << " (" << keyword[n.op] << " ";
                if (n.op == Curve) {
                    auto& c = curves[i];
                    for (int k = 0; k < c.count; ++k)
                        s << "(" << c.bars[k] << " " << c.levels[k] << ")";
                } else if (n.op == Macro || n.signalInput()) {
                    s << n.arg;
                    if (n.op == Cv && n.channel != 1) s << " " << n.channel;
                } else if (n.op == Section || n.op == Form || n.op == ClockInput) {
                    // Positions in the form have no inlet.
                } else if (n.op == Omn)
                    s << "\"" << flatOmn(omn[i]) << "\"" << (n.localMeter ? " "+meterCode(sc::Meter::unpack(n.localMeter)) : "");
                else {
                    if (n.op == Transpose)
                        s << n.arg << " ";
                    if (n.op == During)
                        s << (n.arg < int(sections.size()) ? sections[n.arg].first : std::to_string(n.arg + 1)) << " ";
                    s << ref(n.src);
                    if (n.dual() && !(n.optional() && n.aux < 0))
                        s << " " << ref(n.aux);
                    if (n.op == Arp && n.arp.mode != Arpeggio::Written) {
                        if (n.arp.mode == Arpeggio::Custom) {
                            s << " (pattern";
                            for (int j = 0; j < n.arp.length; ++j) s << " " << int(n.arp.steps[j]);
                            s << ")";
                        } else s << " " << arpWords[n.arp.mode];
                        s << " " << n.arp.octaves << " " << n.arp.offset;
                    }
                    if (n.op == Chance || n.op == Divide || n.op == Mutate || n.op == Flash)
                        s << " " << n.arg;
                }
                s << "))\n";
            }
        for (int i = 0; i < endpoints; ++i) {
            if (!present(ports + i)) continue;
            const int num = noteEndpoint(i) ? (i ? i : 1) : i == 1 ? 1 : i < 20 ? i - 7 : i - 19;
            s << "  (out " << (noteEndpoint(i) ? "poly" : i < 20 ? "cv" : "trig") << " "
              << (noteEndpoint(i) ? string(1, char('A' + num - 1)) : std::to_string(num)) << " " << ref(graph.route(i)) << ")\n";
        }
        s << ")";
        return s.str();
    }
};
constexpr const char* dynamics[] = {"pp", "p", "mp", "mf", "f", "ff"};
constexpr int velocities[] = {20, 35, 50, 65, 80, 100};
inline double duration(const string& token) { return sc::Rhythm::duration(token); }
inline string phrase(Plan& plan, int id, string text) {
    if (text.size() > 8192)
        return "Phrase too long";
    sc::Rhythm grid;
    if (!text.empty() && text[0]=='@') {
        auto sep=text.find_first_of(" \t\n");
        if (sep==string::npos || !grid.parse(text.substr(0,sep))) return "Expected rhythm such as @et:Xxx";
        text.erase(0,sep+1);
    }
    const int local=plan.graph.nodes[id-1].localMeter;
    int bar=(local?sc::Meter::unpack(local):plan.meter).units();
    if(text.size()>1 && text.front()=='(' && text.back()==')' && text.find("(tuplet")!=0)
        text=text.substr(1,text.size()-2);
    string spaced;
    for(char c:text) {
        if(c=='(' || c==')' || c=='~') spaced+=string(" ")+c+" ";
        else spaced+=c;
    }
    std::istringstream input(spaced);
    bool tie=false, tuple=false;
    double ratio=1, elapsed=0;
    int begin=0;
    Phrase& p = plan.phrases[id];
    p.first = plan.used;
    p.localMeter = local;
    double len = 0;
    int vel = 65;
    bool waiting = false, played = false, marked = false;
    string token;
    while (input >> token) {
        if(token=="(") {
            int n,m;
            if(tuple || waiting || !(input>>token>>n>>m) || token!="tuplet" || n<2 || n>64 || m<1 || m>64)
                return "Expected (tuplet N M events), N 2..64 and M 1..64";
            tuple=true; ratio=double(m)/n; begin=plan.used;
            continue;
        }
        if(token==")") {
            if(!tuple || waiting || plan.used==begin) return "Incomplete tuplet";
            ratio=1; tuple=false;
            continue;
        }
        if(token=="~") {
            if(!played || tie || waiting || plan.groups[plan.used-1].tremolo || plan.groups[plan.used-1].shortGate)
                return "Tie after a sustained pitch or chord";
            tie=true;
            continue;
        }
        int dyn = -1;
        for (int i = 0; i < 6; ++i)
            if (token == dynamics[i])
                dyn = i;
        bool shape = token == "stacc" || token == "leg" || token == "trem";
        if (dyn >= 0 || shape || token == "marc") {
            if (!played || waiting)
                return "Unexpected " + token;
            auto& e = plan.groups[plan.used - 1];
            if (dyn >= 0) {
                if (marked)
                    return "Duplicate dynamic";
                e.velocity = vel = velocities[dyn];
                marked = true;
            } else if (token == "marc") {
                if (e.marcato)
                    return "Duplicate marc";
                e.marcato = true;
            } else {
                if (e.shortGate || e.legato || e.tremolo)
                    return "Use one of stacc, leg or trem per note";
                (token == "stacc" ? e.shortGate : token == "leg" ? e.legato : e.tremolo) = true;
            }
            continue;
        }
        bool rest = token.front() == '-';
        double units = duration(rest ? token.substr(1) : token);
        if (units && !rest) {
            if (waiting)
                return "Expected pitch before " + token;
            len = units;
            waiting = true;
            continue;
        }
        if (plan.used == capacity)
            return "More than 256 groups";
        Group e;
        if (rest) {
            if (!units || waiting)
                return "Invalid rest " + token;
        } else {
            if (!len)
                return "Set a duration before " + token;
            units = len;
            for (size_t j = 0; j < token.size();) {
                auto k = string("cdefgab").find(token[j++]);
                if (k == string::npos || e.count >= voices)
                    return "Invalid pitch or chord " + token;
                int semi = std::array<int, 7>{0, 2, 4, 5, 7, 9, 11}[k];
                if (j < token.size() && (token[j] == 's' || token[j] == 'b'))
                    semi += token[j++] == 's' ? 1 : -1;
                if (j == token.size() || token[j] < '0' || token[j] > '9')
                    return "Missing octave in " + token;
                e.pitch[e.count++] = semi + 12 * (token[j++] - '4');
            }
        }
        e.velocity = vel;
        elapsed+=units*ratio;
        e.end=p.span=std::round(elapsed*sc::Rhythm::ticks)/sc::Rhythm::ticks;
        if(tie) {
            auto& prev=plan.groups[plan.used-1];
            if(grid.form || !e.count || e.count!=prev.count || !std::equal(e.pitch,e.pitch+e.count,prev.pitch))
                return "Tie requires identical pitches and written durations without a grid";
            prev.end=e.end; tie=false;
        } else {
            plan.groups[plan.used++] = e;
            ++p.size;
        }
        played = !rest;
        waiting = false;
        marked = false;
    }
    if (tuple || tie || !p.size || waiting)
        return "Expected a complete OMN event";
    p.written=p.size;
    if(grid.form) {
        if(grid.follow) grid.size=std::min(64,p.written);
        int length=grid.follow?p.written:grid.size;
        if(p.first+length>capacity) return "More than 256 groups";
        for(int i=p.written;i<length;++i)
            plan.groups[p.first+i]=plan.groups[p.first+i%p.written];
        plan.used=p.first+length;
        p.size=length;
        for(int i=0;i<length;++i) {
            auto& e=plan.groups[p.first+i];
            int level=grid.level(i);
            if(level==3) e.count=0;
            e.accent=level==1?20:level==2?-20:0;
            e.end=p.span=std::round((i+1)*grid.units(bar)*sc::Rhythm::ticks)/sc::Rhythm::ticks;
        }
    }
    return {};
}
inline string compileDocument(const Document& d, Plan& plan) {
    if (auto error = plan.compile(d.graph))
        return error;
    if (d.tempo < 20 || d.tempo > 400)
        return "Tempo must be 20 to 400 BPM";
    if (d.swing < 50 || d.swing > 75)
        return "Swing must be 50 to 75";
    if(d.beat<0 || d.beat>3 || (d.swingUnit!=1 && d.swingUnit!=2 && d.swingUnit!=4)) return "Invalid beat or swing grid";
    plan.tempo = d.tempo * sc::Rhythm::factors[d.beat];
    plan.swingUnit = d.swingUnit;
    plan.swing = d.swing;
    plan.meter = d.meter;
    plan.sections = 0;
    int total = 0;
    for (auto& part : d.sections) {
        if (part.second < 1 || part.second > 1024 || plan.sections >= 16)
            return "Use up to 16 sections of 1-1024 bars";
        total += part.second;
        int& first = plan.name[plan.sections];
        first = 0;
        while (d.sections[first].first != part.first)
            ++first;
        int idx = plan.sections;
        auto m = d.partMeter[idx] ? sc::Meter::unpack(d.partMeter[idx]) : d.meter;
        plan.signatures[idx] = m;
        plan.boundaries[idx+1] = plan.boundaries[idx] + part.second * m.units();
        plan.ends[plan.sections++] = total;
    }
    for (int i = 1; i <= slots; ++i) {
        if (d.graph.nodes[i - 1].op != Curve)
            continue;
        auto& curve = d.curves[i];
        if (curve.count < 2 || curve.count > 16 || curve.bars[0] != 0 ||
            curve.bars[curve.count - 1] > std::max(total, 1))
            return d.ids[i] + " / curve starts at bar 0 and must fit the sections";
        plan.curves[i] = curve;
    }
    for (int k = 0; k < plan.length; ++k) {
        int id = plan.order[k];
        Node n = d.graph.nodes[id - 1];
        if (n.op == During && n.arg >= std::max(1, plan.sections))
            return d.ids[id] + " / unknown section";
        if (n.op == Weave && n.aux >= 0 && !plan.phrases[n.aux].size)
            return d.ids[id] + " needs an OMN phrase in the second inlet";
        if (n.op == Reverse && n.src == 0)
            return d.ids[id] + " needs an OMN phrase";
        if (n.op == Omn) {
            auto err = phrase(plan, id, d.omn[id]);
            if (!err.empty())
                return d.ids[id] + " / " + err;
        } else if (n.src > 0 && (n.op == Reverse || n.op == Transpose || n.op == Held)) {
            auto p = plan.phrases[n.src];
            if (!p.size) {
                if (n.op == Reverse)
                    return d.ids[id] + " needs an OMN phrase";
                continue;
            }
            if (n.op == Held || (n.op == Transpose && n.arg == 0)) {
                plan.phrases[id] = p;
                continue;
            }
            if (plan.used + p.size > capacity)
                return "Compiled phrase limit (256 groups)";
            // Reverse the written groups, then apply the same local bar reset as the source.
            plan.phrases[id] = p;
            plan.phrases[id].first = plan.used;
            double end = 0;
            for (int j = 0; j < p.size; ++j) {
                int ix = p.first + (n.op == Reverse ? p.size - 1 - j : j);
                auto e = plan.groups[ix];
                end += e.end - (ix == p.first ? 0 : plan.groups[ix - 1].end);
                e.end = end;
                if (n.op == Transpose)
                    for (int v = 0; v < e.count; ++v) {
                        int pitch = e.pitch[v] + n.arg;
                        if (std::abs(pitch) > 120)
                            return d.ids[id] + " outside pitch range";
                        e.pitch[v] = pitch;
                    }
                plan.groups[plan.used++] = e;
            }
            if (p.size > 0)
                plan.groups[plan.used - 1].end = p.span;
        }
    }
    // Shared phrases repeat this harmlessly.
    for (auto& p : plan.phrases) {
        p.attacks = 0;
        for (int j = 0; j < p.size; ++j) {
            auto& e = plan.groups[p.first + j];
            e.rank = p.attacks;
            p.attacks += e.count > 0;
        }
    }
    // Lane counts known in advance keep mixed parts in place. Live input counts as zero.
    std::fill_n(plan.width, ports, 0);
    std::fill_n(plan.cycle, ports, 0);
    for (int k = 0; k < plan.length; ++k) {
        int id = plan.order[k];
        Node n = d.graph.nodes[id - 1];
        auto width = [&](int from) { return from < 0 ? 0 : plan.width[from]; };
        auto p = plan.phrases[id];
        auto cycle = [&](int from) { return from < 0 ? 0 : plan.cycle[from]; };
        plan.cycle[id] = p.localMeter ? sc::Meter::unpack(p.localMeter).units() : p.size ? p.span
                         : n.op == Mix || n.op == During ? std::max(cycle(n.src), cycle(n.aux))
                         : n.op == Latch                 ? 0
                                                         : cycle(n.src);
        for (int j = 0; j < p.size; ++j)
            plan.width[id] = std::max(plan.width[id], plan.groups[p.first + j].count);
        if (p.size || n.type() == Value)
            continue;
        int a = width(n.src), b = width(n.aux);
        plan.width[id] = n.op == Mix ? std::min(voices, a + b) : n.op == Weave ? b : n.op == During ? std::max(a, b) : a;
    }
    return {};
}
inline string exportOmn(const Plan& plan, int id) {
    if (id <= 0 || id >= bus || !plan.phrases[id].size)
        return {};
    auto p = plan.phrases[id];
    double last = 0;
    std::ostringstream s;
    for (int j = 0; j < p.size; ++j) {
        auto e = plan.groups[p.first + j];
        if (j)
            s << " ";
        string found;
        for(auto b:{"w","h","q","e","s","z"})
            for(auto f:{"",".","..","t","5t","7t","9t"}) {
                string name=string(b)+f;
                if(std::abs(duration(name)-(e.end-last))<1./sc::Rhythm::ticks) found=name;
            }
        if(found.empty() || e.accent) return {};
        if(!e.count) s<<"-";
        s<<found;
        last = e.end;
        if (!e.count)
            continue;
        s << " ";
        for (int k = 0; k < e.count; ++k) {
            int note = e.pitch[k] + 48;
            if (note < 0 || note >= 120)
                return {};
            s
                << std::array<const char*, 12>{"c",  "cs", "d",  "ds", "e",  "f",
                                               "fs", "g",  "gs", "a",  "as", "b"}[note % 12]
                << note / 12;
        }
        for (int k = 0; k < 6; ++k)
            if (e.velocity == velocities[k])
                s << " " << dynamics[k];
        s << (e.shortGate ? " stacc" : e.legato ? " leg" : e.tremolo ? " trem" : "") << (e.marcato ? " marc" : "");
    }
    return s.str();
}

struct CodeRange {
    int begin = -1, end = -1;
    bool valid() const { return begin >= 0 && end > begin; }
};

struct Reader {
    // Byte offsets into the original UTF-8 program, including anonymous expressions.
    std::array<CodeRange, blocks> ranges{}, primary{}, secondary{};
    CodeRange fault{}, tempoRange{}, swingRange{};
    int textLength = 0;
    CodeRange tokenRange(size_t index) const {
        if (index >= tokens.size()) return {textLength, textLength};
        const auto& t = tokens[index];
        return {t.offset, t.offset + int(t.word.size()) + (t.quoted ? 2 : 0)};
    }
    struct Token {
        string word;
        int line = 1;
        bool quoted = false;
        int offset = 0;
    };
    std::vector<Token> tokens;
    int line = 1;
    size_t cursor = 0;
    Document d;
    const Document& previous;
    std::array<string, blocks> refs{}, aux{};
    std::array<int, blocks> lines{};
    bool assigned[blocks]{};
    std::array<string, ports> during{};
    explicit Reader(const Document& old) : previous(old) {
        d.graph.nodes.fill(Node{});
        d.graph.notes = d.graph.cv = -1;
        d.pos = old.pos;
    }
    [[noreturn]] void error(string msg) const {
        throw std::runtime_error("Line " + std::to_string(line) + " / " + msg);
    }
    void tokenize(string& s, bool saved) {
        textLength = int(s.size());
        // Older patches could contain a full set of individually valid imported
        // phrases plus the original source and generated declarations.
        if (saved && s.size() > 256 * 1024)
            error("Saved program exceeds 256 KB");
        if (!saved && s.size() > maxProgramBytes)
            error("Maximum 32 KB");
        for (size_t i = 0; i < s.size();) {
            if (std::isspace((unsigned char)s[i])) {
                if (s[i++] == '\n')
                    ++line;
                continue;
            }
            if (s.compare(i, 2, "//") == 0) {
                auto end = s.find('\n', i);
                d.comments += s.substr(i, end - i) + "\n";
                i = end;
                continue;
            }
            int offset = int(i);
            fault = {offset, offset + 1};
            if (s[i] == '"') {
                // Repair old clipboard imports only inside a saved OMN literal.
                const bool imported = saved && tokens.size() >= 2 && tokens.back().word == "omn" &&
                                      tokens[tokens.size() - 2].word == "(";
                auto end = imported ? s.find('"', i + 1) : s.find_first_of("\"\n", i + 1);
                if (end == string::npos || s[end] != '"')
                    error("Close the string on this line");
                if (imported)
                    for (size_t j = i + 1; j < end; ++j)
                        if (s[j] == '\r' || s[j] == '\n')
                            s[j] = ' ';
                tokens.push_back({s.substr(i + 1, end - i - 1), line, true});
                i = end + 1;
            } else if (s[i] == '(' || s[i] == ')')
                tokens.push_back({s.substr(i++, 1), line});
            else {
                auto end = s.find_first_of("()\" \t\r\n", i);
                if (end == i)
                    error("Invalid whitespace");
                tokens.push_back({s.substr(i, end - i), line});
                i = end;
            }
            tokens.back().offset = offset;
        }
    }
    string pop(bool quote = false) {
        fault = tokenRange(cursor);
        if (cursor == tokens.size())
            error("Unexpected end of score");
        auto& t = tokens[cursor++];
        line = t.line;
        if (t.quoted != quote)
            error(quote ? "Expected quoted text" : "Unexpected string");
        return t.word;
    }
    bool next(const string& s) const {
        return cursor < tokens.size() && !tokens[cursor].quoted && tokens[cursor].word == s;
    }
    void expect(string s) {
        if (pop() != s)
            error("Expected " + s);
    }
    int integer() {
        string s = pop();
        size_t i = s.front() == '-' ? 1 : 0;
        if (i == s.size() || s.size() > 9 || s.find_first_not_of("0123456789", i) != string::npos)
            error("Expected integer");
        return std::stoi(s);
    }
    int allocate(const string& name) {
        if (name.empty() || name.size() > 32 || !std::isalpha((unsigned char)name[0]) ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") !=
                string::npos)
            error("Invalid node name " + name);
        if (d.find(name) >= 0 || name == "none")
            error("Duplicate or reserved name " + name);
        int id = previous.find(name);
        if (id <= 0 || id >= bus || assigned[id]) {
            id = 1;
            while (id <= slots && (assigned[id] || reserved[id]))
                ++id;
            if (id > slots)
                error("Maximum 24 nodes");
            d.pos[id] = {190.f + ((id - 1) % 4) * 190, 40.f + ((id - 1) / 4) * 115};
        }
        assigned[id] = true;
        lines[id] = line;
        d.ids[id] = name;
        return id;
    }
    bool reserved[ports]{};
    string expression(string name = {}) {
        if (name.empty() && !next("("))
            return pop();
        expect("(");
        int begin = tokens[cursor-1].offset;
        auto op = pop();
        int k = 0;
        while (k < OpCount && keyword[k] != op)
            ++k;
        if (k == OpCount)
            error("Unknown operation " + op);
        if (name.empty()) {
            int i = 1;
            do {
                name = "auto" + std::to_string(i++);
            } while (d.find(name) >= 0);
        }
        int id = allocate(name);
        Node& n = d.graph.nodes[id - 1];
        n.op = k;
        if (k == Curve) {
            auto& c = d.curves[id];
            while (next("(")) {
                pop();
                if (c.count == 16)
                    error("Maximum 16 curve points");
                int i = c.count++;
                c.bars[i] = integer();
                if (i && c.bars[i] <= c.bars[i - 1])
                    error("Curve bars must increase");
                auto value = pop();
                if (value.size() > 6 || (value[0] != '0' && value[0] != '1') ||
                    (value.size() > 1 && (value[1] != '.' || value.size() == 2 ||
                     value.find_first_not_of("0123456789", 2) != string::npos)))
                    error("Use a decimal from 0 to 1 (up to four places)");
                float level = value[0] - '0';
                if (value.size() > 2)
                    level += std::stoi(value.substr(2)) / std::pow(10., int(value.size()) - 2);
                if (level > 1)
                    error("Curve exceeds 1");
                c.levels[i] = level;
                expect(")");
            }
        } else if (k == Macro || n.signalInput()) {
            n.arg = integer();
            if (n.arg < n.least() || n.arg > n.most())
                error(op + " expects 1-" + std::to_string(n.most()));
            if (k == Cv && !next(")")) {
                n.channel = integer();
                if (n.channel < 1 || n.channel > voices) error("CV channel must be 1-16");
            }
        } else if (k == Section || k == Form || k == ClockInput) {
            // No arguments.
        } else if (k == Omn) {
            d.omn[id] = pop(true);
            n.localMeter = overrideMeter();
        }
        else {
            if (k == Transpose)
                n.arg = integer();
            if (k == During)
                during[id] = pop();
            primary[id] = tokenRange(cursor);
            refs[id] = expression();
            secondary[id] = tokenRange(cursor);
            if (n.dual() && !(n.optional() && next(")")))
                aux[id] = expression();
            if (k == Arp && !next(")")) {
                auto& arp = n.arp;
                if (next("(")) {
                    pop();
                    expect("pattern");
                    arp.mode = Arpeggio::Custom;
                    while (!next(")")) {
                        int degree = integer();
                        if (degree < 1 || degree > 9) error("Arp position must be 1-9");
                        if (arp.length == 16) error("Arp pattern expects 1-16 steps");
                        arp.steps[arp.length++] = uint8_t(degree);
                    }
                    if (!arp.length) error("Empty arp pattern");
                    pop();
                } else {
                    auto name = pop();
                    for (int i = 0; i < 16; ++i)
                        if (name == arpWords[i]) arp.mode = i;
                    if (arp.mode == Arpeggio::Written) error("Unknown arp mode " + name);
                }
                if (!next(")")) arp.octaves = integer();
                if (arp.octaves < 1 || arp.octaves > 3) error("Arp octaves must be 1-3");
                if (!next(")")) arp.offset = integer();
                if (arp.offset < 0 || arp.offset > 15) error("Arp offset must be 0-15");
            }
            if (k == Divide || k == Chance || k == Mutate || k == Flash)
                n.arg = integer();
        }
        expect(")");
        ranges[id] = {begin, tokens[cursor-1].offset + 1};
        return name;
    }
    sc::Meter readMeter() {
        int n = integer(), den = integer();
        auto m = sc::Meter::standard(n,den);
        if (!m.valid()) error("Meter needs 1-16 over 2, 4, 8 or 16, up to 64 sixteenths");
        if (next("(")) {
            pop();
            expect("group");
            m.starts = 0;
            int sum = 0;
            while (!next(")")) {
                int width = integer();
                if (width <= 0 || width > n-sum) error("Group exceeds meter");
                m.starts |= 1u << sum;
                sum += width;
            }
            if (sum != n) error("Groups must add up to the numerator");
            pop();
        }
        return m;
    }
    int overrideMeter() {
        if (!next("(")) return 0;
        pop();
        expect("meter");
        int x = readMeter().pack();
        expect(")");
        return x;
    }
    Document read(string s, bool saved = false) {
        tokenize(s, saved);
        for (size_t i = 0; i + 1 < tokens.size(); ++i)
            if (tokens[i].word == "let") {
                int id = previous.find(tokens[i + 1].word);
                if (id > 0 && id < bus)
                    reserved[id] = true;
            }
        expect("(");
        expect("score");
        d.title = pop(true);
        while (next("(")) {
            pop();
            int declaration = tokens[cursor-1].offset;
            auto key = pop();
            if (key == "let")
                expression(pop());
            else if (key == "out") {
                auto target = pop();
                int number;
                if (target == "poly") {
                    string letter = pop();
                    if (letter.size() != 1 || letter[0] < 'A' || letter[0] > 'H')
                        error("Use out poly A-H");
                    number = letter[0] - 'A' + 1;
                } else number = integer();
                if (number < 1 || number > (target == "poly" ? polyCount : valueCount) ||
                    (target != "poly" && target != "cv" && target != "trig"))
                    error("Use poly A-H, cv 1-12 or trig 1-12");
                const int sink = target == "poly" ? polyIndex(number - 1) :
                                 target == "cv" ? cvIndex(number - 1) : trigIndex(number - 1);
                int id = ports + sink;
                d.exposed |= 1u << sink;
                if (assigned[id])
                    error("Duplicate output");
                assigned[id] = true;
                lines[id] = line;
                primary[id] = tokenRange(cursor);
                refs[id] = expression();
                if (next(")")) ranges[id] = {declaration, tokens[cursor].offset + 1};
            } else if (key == "section") {
                auto name = pop();
                if (name.size() > 16 || name.find_first_not_of(
                        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") != string::npos)
                    error("Invalid section name");
                if (d.sections.size() >= 16) error("Maximum 16 sections");
                d.sections.emplace_back(name, integer());
                d.partMeter[d.sections.size()-1] = overrideMeter();
            } else if (key == "seed")
                d.graph.seed = integer();
            else if (key == "tempo") {
                d.tempo = integer();
                tempoRange = fault;
            } else if (key == "beat") {
                auto value=pop();
                d.beat=0;
                while (d.beat<4 && value!=sc::Rhythm::beats[d.beat]) ++d.beat;
                if(d.beat==4) error("Beat expects q, q., e or h");
            } else if (key == "swing-grid") {
                auto value=pop();
                if(value!="e" && value!="s" && value!="z") error("Swing grid expects e, s or z");
                d.swingUnit=value=="e"?4:value=="s"?2:1;
            } else if (key == "swing") {
                d.swing = integer();
                swingRange = fault;
            }
            else if (key == "meter") {
                d.meter = readMeter();
            } else
                error("Unknown declaration " + key);
            expect(")");
        }
        expect(")");
        if (cursor != tokens.size()) {
            fault = tokenRange(cursor);
            error("Unexpected trailing text");
        }
        fault = {};
        // Sections may follow the parts that use them. A number also selects a section.
        for (int i = 1; i <= slots; ++i) {
            fault = ranges[i];
            if (during[i].empty())
                continue;
            int at = 0;
            while (at < int(d.sections.size()) && d.sections[at].first != during[i])
                ++at;
            if (at == int(d.sections.size())) {
                line = lines[i];
                if (during[i].size() > 2 || during[i].find_first_not_of("0123456789") != string::npos ||
                    during[i] == "0" || during[i] == "00")
                    error("Unknown section " + during[i]);
                at = std::stoi(during[i]) - 1;
            }
            d.graph.nodes[i - 1].arg = at;
        }
        for (int i = 1; i < blocks; ++i)
            if (!refs[i].empty()) {
                line = lines[i];
                fault = primary[i];
                int from = d.find(refs[i]);
                if (from == -1 && refs[i] != "none")
                    error("Unknown source " + refs[i]);
                if (i >= ports && from >= 0 && (d.graph.type(from) == Poly) != noteEndpoint(i - ports))
                    error("Wrong output type");
                d.wire(i, from);
                if (!aux[i].empty()) {
                    fault = secondary[i];
                    int b = d.find(aux[i]);
                    if (b < 0 && aux[i] != "none")
                        error("Unknown source " + aux[i]);
                    d.wire(i + blocks, b);
                }
            }
        for (int i = 1; i <= slots; ++i)
            if (d.present(i)) {
                auto n = d.graph.nodes[i - 1];
                line = lines[i];
                fault = primary[i];
                if (n.src >= 0 && d.graph.type(n.src) != n.input())
                    error("Port type mismatch at " + d.ids[i]);
                fault = secondary[i];
                if (n.aux >= 0 && d.graph.type(n.aux) != n.second())
                    error(n.second() == Poly ? "Second inlet needs notes" : "Second inlet needs a value");
                fault = ranges[i];
                if (n.op == Divide && n.arg <= 0)
                    error("Divisor must be positive");
            }
        Plan p;
        auto msg = compileDocument(d, p);
        if (!msg.empty()) {
            fault = {};
            if (msg.find("Tempo ") == 0) fault = tempoRange;
            if (msg.find("Swing ") == 0) fault = swingRange;
            for (int i = 1; i <= slots; ++i)
                if (d.present(i) && msg.find(d.ids[i] + " ") == 0) {
                    line = lines[i];
                    fault = ranges[i];
                }
            error(msg);
        }
        // Lay out new definitions in dependency order. Existing names keep their positions.
        int depth[ports]{}, rows[ports]{};
        bool fresh = true;
        for (int i = 1; i <= slots; ++i)
            if (d.present(i) && previous.find(d.ids[i]) > 0)
                fresh = false;
        if (fresh) {
            d.pos[0] = {0, 170};
            d.pos[bus] = {0, 300};
            d.pos[notesJack] = {600, 40};
            d.pos[cvJack] = {600, 300};
        }
        for (int i = 1; i <= slots; ++i)
            if (d.present(i) && previous.find(d.ids[i]) < 0)
                d.pos[i] = {-10000.f, -10000.f};
        for (int k = 0; k < p.length; ++k) {
            int id = p.order[k];
            auto n = d.graph.nodes[id - 1];
            int col = n.src < 0 ? 0 : depth[n.src] + 1;
            if (n.aux >= 0)
                col = std::max(col, depth[n.aux] + 1);
            depth[id] = col;
            if (previous.find(d.ids[id]) < 0) {
                if (n.type() == Value && fresh)
                    rows[col] = std::max(rows[col], 2);
                int row = rows[col]++;
                d.place(id, {col * 200.f, 40.f + row * 130.f});
            }
        }
        if (fresh) {
            d.pos[notesJack].x = d.pos[cvJack].x = 200.f;
            for (int k = 0; k < p.length; ++k) {
                float x = (depth[p.order[k]] + 1) * 200.f;
                d.pos[notesJack].x = std::max(d.pos[notesJack].x, x);
                d.pos[cvJack].x = std::max(d.pos[cvJack].x, x);
            }
        }
        int visible = 0;
        for (int i = 2; i < endpoints; ++i)
            if (d.present(ports + i)) {
                if (fresh || !previous.present(ports + i))
                    d.place(ports + i, {d.pos[notesJack].x + 190.f * ((visible + 2) / 7), 40.f});
                ++visible;
            }
        // Preserve a blank canvas on reload. Explicit disconnected outputs still count.
        if (!p.length && std::none_of(assigned + ports, assigned + blocks, [](bool set) { return set; }))
            d.exposed = 0;
        d.textCode = std::move(s);
        return d;
    }
};

// A patch stores the program as its authoritative representation. A graph edit
// can expand short code into a longer program, including generated declarations.
inline string validateProgram(const Document& d) {
    if (!d.textCode.empty())
        return {}; // Already parsed by Reader.
    try {
        Reader(d).read(d.print());
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}
} // namespace score

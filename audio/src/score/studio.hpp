struct Paint {
    NVGcontext* vg;
    NVGcolor paper = sc::surfacePalette(true).displayGlass, ink = sc::surfacePalette(true).panelInk,
             muted = sc::surfacePalette(true).mutedInk, card = sc::surfacePalette(true).panelTop,
             rule = sc::surfacePalette(true).divider, accent = sc::displayAccent(4),
             note = sc::displayAccent(3);
    void rect(float x, float y, float w, float h, NVGcolor color, float radius = 4) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, radius);
        nvgFillColor(vg, color);
        nvgFill(vg);
    }
    void label(float x, float y, const string& text, NVGcolor c, float size = 13) {
        nvgFontSize(vg, size);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, c);
        nvgText(vg, x, y, text.c_str(), nullptr);
    }
    void cable(Vec from, Vec to, NVGcolor c) {
        float reach = std::max(45.f, std::abs(from.x - to.x) * .46f);
        nvgBeginPath(vg);
        nvgMoveTo(vg, from.x, from.y);
        if (to.x <= from.x && std::abs(to.y - from.y) > 82) {
            float mid = (from.y + to.y) / 2 - 12;
            nvgBezierTo(vg, from.x + 38, from.y, from.x + 38, mid, from.x, mid);
            nvgLineTo(vg, to.x, mid);
            nvgBezierTo(vg, to.x - 38, mid, to.x - 38, to.y, to.x, to.y);
        } else
            nvgBezierTo(vg, from.x + reach, from.y, to.x - reach, to.y, to.x, to.y);
        nvgStrokeWidth(vg, 2.7f);
        nvgStrokeColor(vg, c);
        nvgStroke(vg);
    }
    void jack(Vec pt, NVGcolor c) {
        rect(pt.x - 8, pt.y - 8, 16, 16, c, 8);
        rect(pt.x - 5, pt.y - 5, 10, 10, paper, 5);
    }
};
inline NVGcolor issueColor(Severity severity) {
    return severity == Severity::Error ? sc::displayAccent(0)
        : severity == Severity::Info ? sc::displayAccent(3)
        : nvgLerpRGBA(sc::displayAccent(1), sc::displayAccent(0), .45f);
}
struct CodeField : ui::TextField {
    std::function<void()> changed, apply;
    float sx = 0, sy = 0;
    int previous = -1;
    CodeRange highlight;
    Diagnostics report;
    void focusIssue(const Diagnostic& issue, bool select) {
        const int at = issue.range.begin;
        if (select) {
            cursor = at;
            selection = issue.range.end;
            APP->event->setSelectedWidget(this);
        }
        sy = std::max(0.f, 20.f * (issue.row - 3));
        sx = std::max(0.f, 8.f * (issue.column - 1) - std::max(0.f, box.size.x - 150.f));
        previous = cursor;
    }
    void reveal(CodeRange range) {
        highlight = range;
        if (!range.valid()) return;
        const auto start = text.rfind('\n', range.begin);
        int row = int(std::count(text.begin(), text.begin() + range.begin, '\n'));
        sy = std::clamp(sy, std::max(0.f, 20.f * row + 36 - box.size.y), 20.f * row);
        float x = 8.f * columns(text, int(start + 1), range.begin);
        sx = std::clamp(sx, std::max(0.f, x - std::max(0.f, box.size.x - 150)), x);
        previous = cursor;
    }
    CodeField() { multiline = true; }
    void onChange(const ChangeEvent&) override {
        if (changed)
            changed();
    }
    void onSelectKey(const SelectKeyEvent& e) override {
        if (e.key == GLFW_KEY_ESCAPE) {
            APP->event->setSelectedWidget(nullptr);
            e.consume(this);
            return;
        }
        if (e.key == GLFW_KEY_ENTER && (e.mods & RACK_MOD_CTRL)) {
            e.consume(this);
            if (e.action == GLFW_PRESS)
                apply();
            return;
        }
        // Keep navigation and deletion on UTF-8 boundaries, including key repeats.
        if ((e.action == GLFW_PRESS || e.action == GLFW_REPEAT) &&
            !(e.mods & (RACK_MOD_CTRL | GLFW_MOD_ALT | GLFW_MOD_SUPER))) {
            if (e.key == GLFW_KEY_LEFT || e.key == GLFW_KEY_RIGHT) {
                const bool left = e.key == GLFW_KEY_LEFT;
                if (cursor != selection && !(e.mods & GLFW_MOD_SHIFT))
                    cursor = left ? std::min(cursor, selection) : std::max(cursor, selection);
                else
                    cursor = left ? prevChar(text, cursor) : nextChar(text, cursor);
                if (!(e.mods & GLFW_MOD_SHIFT))
                    selection = cursor;
                e.consume(this);
                return;
            }
            if (cursor == selection && (e.key == GLFW_KEY_BACKSPACE || e.key == GLFW_KEY_DELETE))
                selection = e.key == GLFW_KEY_BACKSPACE ? prevChar(text, cursor) : nextChar(text, cursor);
        }
        TextField::onSelectKey(e);
    }
    int getTextPosition(Vec p) override {
        int line = std::max(0, int((p.y + sy - 6) / 20));
        size_t start = 0;
        while (line--) {
            auto end = text.find('\n', start);
            if (end == string::npos)
                return int(text.size());
            start = end + 1;
        }
        int col = std::max(0, int((p.x + sx - 37) / 8));
        int pos = int(start);
        while (col-- && pos < int(text.size()) && text[pos] != '\n')
            pos = nextChar(text, pos);
        return pos;
    }
    void onHoverScroll(const HoverScrollEvent& e) override {
        e.consume(this);
        sy = std::clamp(
            sy - e.scrollDelta.y * 32, 0.f,
            std::max(0.f, float(40 + 20 * std::count(text.begin(), text.end(), '\n')) - box.size.y));
        sx = std::max(0.f, sx - e.scrollDelta.x * 32);
    }
    void draw(const DrawArgs& args) override {
        auto vg = args.vg;
        Paint p{vg};
        nvgSave(vg);
        nvgIntersectScissor(vg, 0, 0, box.size.x, box.size.y);
        p.rect(0, 0, box.size.x, box.size.y, p.paper);
        auto font = APP->window->loadFont(sc::ui::monoFontPath());
        nvgFontFaceId(vg, font ? font->handle : APP->window->uiFont->handle);
        bool focused = APP->event->getSelectedWidget() == this;
        if (cursor != previous) {
            previous = cursor;
            auto pre = text.substr(0, std::max(0, cursor));
            float y = 20 * std::count(pre.begin(), pre.end(), '\n'),
                  x = 8 * columns(pre, int(pre.rfind('\n') + 1), int(pre.size()));
            sy = std::max(0.f, std::max(y + 30 - box.size.y, std::min(sy, y)));
            sx = std::max(0.f, std::max(x + 60 - box.size.x, std::min(sx, x)));
        }
        int start = 0;
        for (int line = 1; start <= int(text.size()); ++line) {
            float y = 16 + (line - 1) * 20 - sy;
            if (y > box.size.y + 12)
                break;
            int end = int(std::min(text.find('\n', start), text.size()));
            if (y >= -10) {
                if (highlight.valid() && highlight.begin < end && highlight.end > start) {
                    p.rect(0, y - 9, box.size.x, 19, p.card, 2);
                    p.rect(0, y - 9, 3, 19, p.accent, 0);
                }
                p.label(6, y, std::to_string(line), p.muted, 11);
                int l = std::max(start, std::min(cursor, selection)),
                    r = std::min(end, std::max(cursor, selection));
                float x = 41 - sx;
                if (r > l)
                    p.rect(std::max(38.f, x + 8 * columns(text, start, l)), y - 9,
                           std::max(0.f, x + 8 * columns(text, start, r) - std::max(38.f, x + 8 * columns(text, start, l))), 19,
                           p.rule, 0);
                for (const auto& issue : report.items) {
                    if (issue.row != line) continue;
                    auto c = issueColor(issue.severity);
                    p.rect(28, y - 3, 6, 6, c, 3);
                    int a = issue.range.begin, b = std::min(end, issue.range.end);
                    float left = x + 8 * columns(text, start, a);
                    float last = std::min(box.size.x, left + 8 * std::max(1, columns(text, a, b)));
                    if (last < 38 || left >= box.size.x) continue;
                    nvgBeginPath(vg);
                    float first = std::max(38.f, left);
                    nvgMoveTo(vg, first, y + 8);
                    for (int j = 1; first + j * 2 <= last; ++j)
                        nvgLineTo(vg, first + j * 2, y + (j % 2 ? 6 : 8));
                    nvgStrokeWidth(vg, 1.3f);
                    nvgStrokeColor(vg, c);
                    nvgStroke(vg);
                }
                bool literal = false, comment = false;
                for (int i = start, col = 0; i < end; i = nextChar(text, i), ++col) {
                    if (text[i] == '"')
                        literal = !literal;
                    if (!literal && text.compare(i, 2, "//") == 0)
                        comment = true;
                    float left = x + 8 * col;
                    if (left >= 38 && left < box.size.x)
                        p.label(left, y, text.substr(i, nextChar(text, i) - i),
                                comment                            ? p.muted
                                : highlight.valid() && i >= highlight.begin && i < highlight.end ? p.accent
                                : literal || text[i] == '"'        ? p.note
                                : text[i] == '(' || text[i] == ')' ? p.accent
                                                                   : p.ink,
                                14);
                }
                if (focused && cursor >= start && cursor <= end)
                    p.rect(x + 8 * columns(text, start, cursor), y - 8, 1.4f, 17, p.accent, 0);
            }
            start = end + 1;
        }
        nvgRestore(vg);
    }
};
struct Studio : widget::OpaqueWidget {
    int64_t id;
    CodeField* field = new CodeField;
    Edit doc;
    Plan preview;
    unsigned revision = ~0u, initialization = 0;
    int adding = -1;
    int view = 1, selected = -1, drag = -1, wireFrom = -1, wireTo = -1;
    Vec pan, mouse, down;
    float zoom = 1, left = 158, right = 0, bottom = 0;
    bool panning = false, fitPending = true, loading = false;
    string message;
    struct Button {
        Rect hit;
        string text;
        int cmd;
        bool hot;
    };
    std::vector<Button> buttons;
    // A record of what really sounded, in OMN units. Live harmony has no printed phrase.
    struct Sounded {
        double from, to;
        int lane;
        float pitch, velocity;
    };
    std::vector<Sounded> trace;
    unsigned seen[voices]{};
    bool listening = false; // Attacks from before the Studio opened are not new.
    double now = 0;
    void listen(Score* m) {
        double at = m->position.load() * (doc.tempo*sc::Rhythm::factors[doc.beat]) * 8 / (60. * m->clockRate.load());
        // After a restart, a jump or while playing backwards, drop what now lies ahead.
        if (at < now)
            trace.erase(std::remove_if(trace.begin(), trace.end(), [&](const Sounded& s) { return s.from > at; }),
                        trace.end());
        now = at;
        int mask = m->lanes;
        for (int k = 0; k < voices; ++k) {
            auto count = m->heard[k].attacks.load(std::memory_order_acquire);
            bool fresh = count != seen[k] && listening;
            seen[k] = count;
            Sounded* open = nullptr;
            for (auto& s : trace)
                if (s.lane == k && s.to < 0)
                    open = &s;
            if (open && (fresh || !(mask & (1 << k))))
                open->to = std::max(at, open->from + .4);
            if (fresh && m->transport)
                trace.push_back({at, mask & (1 << k) ? -1. : at + .5, k, m->heard[k].pitch, m->heard[k].velocity});
        }
        listening = true;
        trace.erase(std::remove_if(trace.begin(), trace.end(),
                                   [&](const Sounded& s) { return s.to >= 0 && s.to < now - 128; }), trace.end());
    }
    static string pitchName(int semi) {
        int midi = 120 + semi;
        return std::array<string, 12>{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}[midi % 12] +
               std::to_string(midi / 12 - 6);
    }
    enum Command {
        PatchView,
        SplitView,
        CodeView,
        Fit,
        Undo,
        Redo,
        Run,
        Close,
        Apply,
        Revert,
        Examples,
        Import,
        Export,
        Remove,
        Less,
        More,
        EditText,
        OutputsMenu,
        OpenScore,
        SaveScore,
        SaveDraft,
        PreviousIssue, NextIssue,
        ChooseMeter, EditRhythm,
        Add = 100
    };
    explicit Studio(int64_t moduleId) : id(moduleId) {
        addChild(field);
        field->changed = [this] { saveDraft(); };
        field->apply = [this] { applyCode(); };
    }
    Score* target() { return sc::findModule<Score>(id); }
    string program() const { return doc.textCode.empty() ? doc.print() : doc.textCode; }
    bool checking = false, lastIn = false, lastOut = false;
    double checkAt = 0;
    int issueIndex = 0;
    Rect issueHit;
    int arpEditor = -1;
    unsigned arpRevision = 0;
    Arpeggio working;
    static string arpName(int mode) {
        return mode < 0 ? "Written" : mode == Arpeggio::Custom ? "Custom" : scarp::arpNames[mode];
    }
    void openArp(int i) {
        auto m = target();
        if (!m || m->pending || revision != m->revision) {
            message = "Apply or revert the code draft first";
            return;
        }
        arpRevision = revision;
        working = doc.graph.nodes[i-1].arp;
        arpEditor = i;
        APP->event->setSelectedWidget(nullptr);
        field->setVisible(false);
        buttons.clear();
    }
    void makePattern() {
        if (working.mode == Arpeggio::Custom) return;
        if (working.mode < 0) working.mode = 0;
        for (int i = 0; i < 16; ++i)
            working.steps[i] = 1 + working.index(i, 3, unsigned(doc.graph.seed));
        working.offset = 0;
        working.mode = Arpeggio::Custom;
        working.length = 16;
    }
    void arpAction(int cmd) {
        auto m = target();
        if (!m || m->revision != arpRevision || arpEditor < 1 || cmd == 1) {
            arpEditor = -1;
            return;
        }
        if (cmd == 2) {
            Edit next = doc;
            auto& a = next.graph.nodes[arpEditor-1].arp;
            arpEditor = -1;
            if (!(working == a)) {
                a = working;
                commit(next);
            }
        } else if (cmd >= 200 && cmd <= 217) {
            if (cmd == 217) makePattern();
            else {
                working.mode = cmd - 201;
                working.steps = {};
                working.length = 0;
                if (cmd == 200) working = {};
            }
        } else if (cmd >= 300 && cmd < 444) {
            makePattern();
            int col = (cmd-300)/9, degree = (cmd-300)%9+1;
            while (working.length <= col) working.steps[working.length++] = 1;
            working.steps[col] = degree;
            working.octaves = std::max(working.octaves, 1+(degree-1)/3);
        } else if (working.mode >= 0) {
            if (cmd >= 11 && cmd <= 13) working.octaves = cmd-10;
            if (cmd == 14 || cmd == 15)
                working.offset = std::clamp(working.offset + (cmd == 14 ? -1 : 1), 0, 15);
            if (cmd == 16 || cmd == 17) {
                makePattern();
                if (cmd == 16 && working.length > 1) working.steps[--working.length] = 0;
                if (cmd == 17 && working.length < 16) working.steps[working.length++] = 1;
            }
        }
    }
    template<class ButtonFn>
    void drawArp(Paint& p, ButtonFn button, float w, float h) {
        buttons.clear();
        p.rect(0,0,w,h,nvgRGBA(0,0,0,180));
        float x = (w-960)/2, y = (h-638)/2;
        p.rect(x-24,y-12,1008,662,p.paper,9);
        p.label(x,y+21,"ARP   /   "+doc.ids[arpEditor],p.accent,18);
        p.label(x+565,y+21,"Choose a mode or click a step to edit a copy.",p.muted);
        for (int j=0; j<18; ++j)
            button(x+(j%6)*161,y+49+(j/6)*34,154,arpName(j-1),200+j,working.mode==j-1);
        bool custom = working.mode == Arpeggio::Custom;
        if (working.mode >= 0) {
            p.label(x,y+178,"OCTAVES",p.ink);
            for (int i=1;i<=3;++i) button(x+36+i*44,y+164,38,std::to_string(i),10+i,working.octaves==i);
            p.label(x+305,y+178,"OFFSET",p.ink);
            p.label(x+427,y+178,std::to_string(working.offset),p.accent);
            button(x+375,y+164,36,"-",14);
            button(x+464,y+164,36,"+",15);
            p.label(x+602,y+178,custom ? "STEPS" : "PREVIEW",p.ink);
            p.label(x+737,y+178,custom ? std::to_string(working.length) : "16",p.accent);
            button(x+684,y+164,36,"-",16);
            button(x+774,y+164,36,"+",17);
        } else p.label(x,y+178,"Written follows the pitches of the first input. Click a cell to start from Up.",p.ink);
        for (int row=1; row<=9; ++row) {
            float top = y+237+(9-row)*31;
            p.label(x+12,top+13,std::to_string(row),row<=3*working.octaves?p.ink:p.muted);
            for (int i=0;i<16;++i) {
                int degree = custom ? working.steps[i] : working.mode<0 ? 0 :
                    working.index(i,3,unsigned(doc.graph.seed))+1;
                float col = x+48+i*57;
                if (row==9)
                    p.label(col+17,y+217,std::to_string(i+1),custom && i==working.offset%working.length?p.accent:p.muted);
                button(col,top,51,custom && i>=working.length ? "-" : "",300+i*9+row-1,degree==row,26);
            }
        }
        p.label(x,y+538,"Reference: three notes per octave. Positions wrap across the available chord. Custom starts at the highlighted step.",p.muted);
        string expr = "(arp "+doc.ref(doc.graph.nodes[arpEditor-1].src)+" "+doc.ref(doc.graph.nodes[arpEditor-1].aux);
        if (custom) {
            expr += " (pattern";
            for (int i=0;i<working.length;++i) expr += " "+std::to_string(working.steps[i]);
            expr += ")";
        } else if (working.mode>=0) expr += string(" ")+arpWords[working.mode];
        if (working.mode>=0) expr += " "+std::to_string(working.octaves)+" "+std::to_string(working.offset);
        p.label(x,y+570,expr+")",p.accent,14);
        button(x+740,y+600,96,"Cancel",1);
        button(x+845,y+600,115,"Apply Arp",2,true);
    }
    void scheduleCheck(bool wait) {
        checking = true;
        checkAt = system::getTime() + (wait ? .4 : 0.);
        field->report = {};
        issueIndex = 0;
    }
    void validate(Score* host) {
        lastIn = host->hasIn.load();
        lastOut = host->hasOut.load();
        field->report.check(field->text, doc, lastIn, lastOut, !host->pending);
        issueIndex = 0;
        checking = false;
    }
    void jump(int delta) {
        int count = int(field->report.items.size());
        if (!count) return;
        issueIndex = (issueIndex + delta + count) % count;
        field->focusIssue(field->report.items[issueIndex], true);
    }
    void saveDraft() {
        if (loading)
            return;
        if (auto m = target()) {
            m->pending = field->text != program();
            m->draft = m->pending ? field->text : "";
            scheduleCheck(m->pending);
            message.clear();
        }
    }
    std::array<CodeRange, blocks> codeRanges{};
    int revealed = -1;
    void setText(const string& s) {
        codeRanges = {};
        revealed = -1;
        field->highlight = {};
        // Parse only when the program changes, never during drawing or audio processing.
        if (s == program()) {
            try {
                Reader reader(doc);
                reader.read(s, true);
                codeRanges = reader.ranges;
            } catch (const std::runtime_error&) {
                // Incomplete graphs can be displayed before they compile.
            }
        }
        loading = true;
        field->setText(s);
        field->cursor = field->selection = 0;
        field->sx = field->sy = 0;
        field->previous = -1;
        loading = false;
        scheduleCheck(false);
    }
    void sync() {
        auto m = target();
        if (!m) {
            requestDelete();
            return;
        }
        if (revision == m->revision)
            return;
        revision = m->revision;
        if (initialization != m->initialization) {
            initialization = m->initialization;
            message.clear();
            trace.clear();
            listening = false;
            now = 0;
            selected = drag = wireFrom = wireTo = adding = -1;
            fitPending = true;
        }
        if (doc.exposed != m->edit.exposed) fitPending = true;
        doc = m->edit;
        compileDocument(doc, preview);
        if (selected >= 0 && !doc.present(selected))
            selected = -1;
        setText(m->pending ? m->draft : program());
    }
    bool commit(Edit next, bool layoutOnly = false) {
        auto m = target();
        if (!m)
            return false;
        if (m->pending && !layoutOnly) {
            message = "Apply or revert the code draft first";
            return false;
        }
        if (!layoutOnly)
            next.textCode.clear();
        change(id, next);
        message = m->warning;
        sync();
        return message.empty();
    }
    void applyCode() {
        auto m = target();
        if (!m)
            return;
        if (!m->pending) return;
        if (checking) validate(m);
        if (field->report.errors) { jump(0); return; }
        try {
            Edit next = doc;
            static_cast<Document&>(next) = Reader(doc).read(field->text);
            m->pending = false;
            m->draft.clear();
            change(id, next);
            sync();
            message = m->warning;
            if (message.empty())
                fitPending = true;
        } catch (const std::exception& e) {
            message = e.what();
            m->pending = true;
            m->draft = field->text;
        }
    }
    Vec origin(int i) const { return pan.plus(Vec(doc.pos[i].x, doc.pos[i].y).mult(zoom)); }
    Vec socket(int i, bool output) const {
        if (i >= blocks)
            return origin(i - blocks).plus(Vec(0, 59).mult(zoom));
        bool dual = i > 0 && i < bus && doc.graph.nodes[i - 1].dual();
        return origin(i).plus(Vec(output ? 150 : 0, !output && dual ? 26 : 49).mult(zoom));
    }
    bool hasInput(int i) const {
        return i >= ports || (i > 0 && i < bus && !doc.graph.nodes[i - 1].source());
    }
    Type type(int i) const { return i >= ports ? (noteEndpoint(i - ports) ? Poly : Value) : doc.graph.type(i); }
    int jackAt(Vec p, bool out) const {
        if (!out)
            for (int i = slots; i >= 1; --i)
                if (doc.graph.nodes[i - 1].dual() &&
                    socket(i + blocks, false).minus(p).norm() < std::max(5.f, 11 * zoom))
                    return i + blocks;
        for (int i = blocks - 1; i >= 0; --i)
            if (doc.present(i) && (out ? i < ports : hasInput(i)) &&
                socket(i, out).minus(p).norm() < std::max(5.f, 11 * zoom))
                return i;
        return -1;
    }
    void fit() {
        float x0 = 1e6, y0 = 1e6, x1 = -1e6, y1 = -1e6;
        for (int i = 0; i < blocks; ++i)
            if (doc.present(i)) {
                auto p = doc.pos[i];
                x0 = std::min(x0, p.x);
                y0 = std::min(y0, p.y);
                x1 = std::max(x1, p.x + 150);
                y1 = std::max(y1, p.y + 74);
            }
        if (x1 < x0) {
            // Centre the workspace where the first node and standard ports will appear.
            x0 = 0; y0 = 40; x1 = 750; y1 = 374;
        }
        zoom = std::clamp(std::min((right - left - 46) / (x1 - x0), (bottom - 110) / (y1 - y0)), .18f, 1.35f);
        pan = {(left + right - zoom * (x1 + x0)) * .5f, (bottom + 60 - zoom * (y1 + y0)) * .5f};
    }
    void step() override {
        auto size = parent->box.size.div(getAbsoluteZoom());
        if (!size.equals(box.size))
            fitPending = true;
        box.size = size;
        sync();
        if (auto m = target())
            listen(m);
        if (view == 1 && box.size.x < 920)
            view = 0;
        right = view == 0 ? box.size.x : view == 1 ? box.size.x - std::min(460.f, box.size.x * .4f) : 0;
        bottom = box.size.y - 154;
        auto host = target();
        if (host && !checking && (lastIn != host->hasIn || lastOut != host->hasOut))
            scheduleCheck(false);
        if (host && checking && system::getTime() >= checkAt) validate(host);
        float issueHeight = field->report.items.empty() ? 0.f : 64.f;
        field->box = {{right + 10, 100}, {box.size.x - right - 20, std::max(50.f, bottom - 110 - issueHeight)}};
        if (arpEditor > 0 && (!host || host->revision != arpRevision)) arpEditor = -1;
        field->setVisible(view != 0 && arpEditor < 0);
        if (fitPending && view != 2) {
            fit();
            fitPending = false;
        }
        int node = host && !host->pending && view != 0 ? selected : -1;
        if (node != revealed) {
            revealed = node;
            field->reveal(node >= 0 && node < blocks ? codeRanges[node] : CodeRange{});
        }
        OpaqueWidget::step();
    }
    void addNode(int op, Vec point, string phraseText = {}) {
        int i = 1;
        while (i <= slots && doc.present(i))
            ++i;
        if (i > slots) {
            message = "24 nodes in use";
            return;
        }
        Edit next = doc;
        next.exposed |= Document::defaultOutputs;
        next.ids[i] = "n" + std::to_string(i);
        while (doc.find(next.ids[i]) != -1)
            next.ids[i] += "x";
        next.graph.nodes[i - 1] = {op, -1, op == Chance      ? 75
                                                 : op == Divide    ? 3
                                                 : op == Transpose ? -12
                                                 : op == Macro     ? 1
                                                 : (op == Cv || op == PolyInput || op == GateInput) ? 1
                                                 : op == Mutate    ? 4
                                                 : op == Flash     ? 8
                                                                   : 0};
        if (op == Curve)
            next.curves[i] = {2, {0, 1}, {0.f, 1.f}};
        if (op == Omn && phraseText.size() > 8192) {
            message = "Maximum 8192 OMN characters";
            return;
        }
        if (op == Omn)
            next.omn[i] = phraseText.empty() ? "q d4 mp e f4 a4 q c5 f -q" : flatOmn(phraseText);
        Vec pos = point.minus(pan).div(zoom);
        next.place(i, {pos.x - 75, pos.y - 35});
        if (commit(next)) {
            selected = i;
            if (origin(i).y > bottom - 60)
                fitPending = true;
        }
    }
    void action(int command) {
        auto m = target();
        if (!m)
            return;
        if (command <= CodeView) {
            view = command;
            fitPending = true;
            return;
        }
        if (command >= Add) {
            addNode(command - Add, {(left + right) / 2, (bottom + 60) / 2});
            return;
        }
        switch (command) {
        case EditRhythm: {
            if(m->pending) break;
            std::vector<int> choices;
            for(int j=1;j<=slots;++j) if(doc.graph.nodes[j-1].op==Omn) choices.push_back(j);
            if(choices.empty()) { message="Add an OMN phrase first"; break; }
            auto launch=[owner=id,rev=m->revision](int j) {
                auto host=sc::findModule<Score>(owner);
                if(!host || host->revision!=rev || host->pending) return;
                const auto& d=host->edit;
                auto plan=std::make_shared<Plan>();
                if(!compileDocument(d,*plan).empty()) return;
                auto ph=plan->phrases[j];
                sc::Rhythm r;
                auto body=d.omn[j];
                if(!body.empty() && body[0]=='@') {
                    auto end=body.find_first_of(" \t\n");
                    if(!r.parse(body.substr(0,end))) return;
                    body.erase(0,end+1);
                } else {
                    r.size=std::clamp(ph.written,1,64);
                    r.follow=true;
                    for(int b=0;b<6;++b) if(plan->groups[ph.first].end==(32>>b)) r.base=b;
                }
                sc::rhythmEditor("score   /   "+d.ids[j],{r,d.beat,d.swingUnit},false,
                    [owner,rev,ph,plan](sc::RhythmPosition& pos) {
                        auto h=sc::findModule<Score>(owner);
                        if(!h || h->revision!=rev) return false;
                        int local=ph.localMeter;
                        pos.length=ph.written;
                        pos.meter=local?sc::Meter::unpack(local):plan->meter;
                        pos.head=-1;
                        if(h->transport && ph.size) {
                            int rate=h->clockRate.load();
                            double at=plan->clock(h->position.load(),rate)/(rate*60.);
                            if(local) at=std::fmod(at,pos.meter.units());
                            double phase=std::fmod(at,ph.span);
                            int i=0;
                            while(i+1<ph.size && plan->groups[ph.first+i].end<=phase) ++i;
                            pos.head=i%64;
                        }
                        return true;
                    },
                    [owner,rev,j,body](const sc::RhythmEdit& value) {
                        auto h=sc::findModule<Score>(owner);
                        if(!h || h->revision!=rev || h->pending) return false;
                        auto next=h->edit;
                        auto code=value.pattern.code();
                        next.omn[j]=(code.empty()?"":code+" ")+body;
                        next.beat=value.beat;
                        next.swingUnit=value.swing;
                        next.textCode.clear();
                        auto test=std::make_unique<Plan>();
                        if(!compileDocument(next,*test).empty()) return false;
                        change(owner,next);
                        return true;
                    });
            };
            if(choices.size()==1) launch(choices.front());
            else {
                auto list=createMenu();
                list->addChild(createMenuLabel("Rhythm / choose OMN phrase"));
                for(int j:choices)
                    list->addChild(createMenuItem(doc.ids[j],j==selected?"Selected":"",[launch,j]{launch(j);}));
            }
            break;
        }
        case ChooseMeter: {
            if (m->pending) { message = "Apply or revert the draft first"; break; }
            auto menu = createMenu();
            auto add = [owner=id,rev=m->revision,menu](string name,int index,int stored) {
                menu->addChild(createSubmenuItem(name,stored ? sc::Meter::unpack(stored).name() : "Global",
                    [=](ui::Menu* list) {
                        sc::meterMenu(list,stored,[=](int value) {
                            auto host = sc::findModule<Score>(owner);
                            if (!host || host->revision != rev || host->pending) return;
                            auto next = host->edit;
                            if (!index) next.meter = sc::Meter::unpack(value);
                            else if (index < 0) next.partMeter[-index-1] = value;
                            else next.graph.nodes[index-1].localMeter = value;
                            next.textCode.clear();
                            change(owner,next);
                        },index!=0);
                    }));
            };
            add("Global",0,doc.meter.pack());
            for (int j=0;j<int(doc.sections.size());++j)
                add(std::to_string(j+1)+"  "+doc.sections[j].first,-1-j,doc.partMeter[j]);
            for (int j=1;j<=slots;++j)
                if (doc.graph.nodes[j-1].op==Omn)
                    add("Phrase  "+doc.ids[j],j,doc.graph.nodes[j-1].localMeter);
            break;
        }
        case PreviousIssue: jump(-1); break;
        case NextIssue: jump(1); break;
        case OpenScore:
        case SaveScore:
        case SaveDraft:
            scoreFileDialog(id, command == SaveDraft ? FileCommand::Draft :
                            command == SaveScore ? FileCommand::Save : FileCommand::Open, true);
            if (command==OpenScore && (m = target()) && revision!=m->revision) {
                selected = -1;
                if (m->pending && !view) view = 1;
                fitPending = true;
                message.clear();
                sync();
            }
            break;
        case OutputsMenu: {
            auto menu = createMenu();
            menu->addChild(createMenuLabel("Output nodes / check to show"));
            for (int kind = 0; kind < 3; ++kind) {
                menu->addChild(createSubmenuItem(std::array<string,3>{"Poly", "CV", "Trigger"}[kind], "",
                    [owner = id, kind](ui::Menu* list) {
                        auto m = sc::findModule<Score>(owner);
                        if (!m) return;
                        for (int n = 0; n < (kind ? valueCount : polyCount); ++n) {
                            int sink = kind == 0 ? polyIndex(n) : kind == 1 ? cvIndex(n) : trigIndex(n);
                            int idx = ports + sink;
                            bool ext = onExpander(sink);
                            string detail = ext ? (m->hasOut.load() ?
                                "score out" : "score out offline") : "score";
                            list->addChild(createCheckMenuItem(outputName(sink) + " / " + detail, "",
                                [owner, idx] {
                                    auto s = sc::findModule<Score>(owner);
                                    return s && s->edit.present(idx);
                                }, [owner, idx, sink] {
                                    auto s = sc::findModule<Score>(owner);
                                    if (!s || s->pending || (sink < 2 && s->edit.present(idx))) return;
                                    Edit next = s->edit;
                                    if (next.present(idx)) {
                                        if (next.inputOf(idx) >= 0) return;
                                        next.exposed &= ~(1u << sink);
                                    } else {
                                        next.exposed |= Document::defaultOutputs | (1u << sink);
                                        if (sink >= 2) next.place(idx, {next.pos[notesJack].x, 40.f});
                                    }
                                    next.textCode.clear();
                                    change(owner, next);
                                }, (sink < 2 && m->edit.present(idx)) || m->pending || m->edit.inputOf(idx) >= 0));
                        }
                    }));
            }
            break;
        }
        case Close:
            requestDelete();
            break;
        case Fit:
            fit();
            break;
        case Undo:
        case Redo:
            if (m->pending) {
                message = "Apply or revert draft before Rack undo";
                break;
            }
            if (command == Undo && APP->history->canUndo())
                APP->history->undo();
            if (command == Redo && APP->history->canRedo())
                APP->history->redo();
            sync();
            break;
        case Run:
            if (doc.mode == Follow || m->inputs[Score::RunIn].isConnected()) {
                message = "Start the transport owner";
                break;
            }
            m->getParamQuantity(Score::Run)->setValue(m->params[Score::Run].getValue() < .5f ? 1.f : 0.f);
            break;
        case Apply:
            applyCode();
            break;
        case Revert:
            setText(program());
            saveDraft();
            break;
        case Examples:
            exampleMenu(createMenu(), id);
            break;
        case EditText: {
            view = box.size.x < 920 ? 2 : 1;
            if (selected > 0 && selected < bus && !m->pending) {
                auto range = codeRanges[selected];
                if (range.valid()) {
                    field->cursor = range.begin;
                    field->selection = range.end;
                }
            }
            APP->event->setSelectedWidget(field);
            break;
        }
        case Remove:
            if (selected > 0 && selected < bus) {
                Edit next = doc;
                next.erase(selected);
                commit(next);
            }
            break;
        case Less:
        case More:
            if (selected > 0 && selected < bus) {
                auto next = doc;
                auto& n = next.graph.nodes[selected - 1];
                int step = command == More ? 1 : -1;
                if (n.op == During)
                    n.arg = std::clamp(n.arg + step, 0, std::max(0, preview.sections - 1));
                else
                    n.arg = std::clamp(n.arg + step * (n.op == Chance ? 5 : 1), n.least(), n.most());
                commit(next);
            }
            break;
        case Import: {
            auto t = glfwGetClipboardString(APP->window->win);
            if (!t) {
                message = "Copy a flat OMN phrase first";
                break;
            }
            addNode(Omn, {(left + right) / 2, (bottom + 60) / 2}, t);
            break;
        }
        case Export: {
            int i = selected > 0 && selected < bus ? selected : doc.graph.notes;
            auto s = i>0 && i<=slots && doc.graph.nodes[i-1].op==Omn ? doc.omn[i] : exportOmn(preview, i);
            if (s.empty()) {
                message = "Select a finite OMN phrase within octaves 0 to 9";
                break;
            }
            glfwSetClipboardString(APP->window->win, s.c_str());
            message = "OMN copied";
            break;
        }
        }
    }
    void addressMenu(int idx) {
        auto host = target();
        if (!host || host->pending) { message = "Apply or revert the draft first"; return; }
        if (!idx) { routes(createMenu(), id); return; }
        auto menu = createMenu();
        auto choose = [owner=id, rev=host->revision, idx](int number, bool channel) {
            auto m = sc::findModule<Score>(owner);
            if (!m || m->pending || m->revision != rev) return;
            auto next = m->edit;
            if (idx >= ports) {
                const int dest = ports + number;
                if (dest == idx || next.inputOf(dest) >= 0) return;
                next.wire(dest, next.inputOf(idx));
                next.wire(idx, -1);
                next.exposed |= 1u << number;
                std::swap(next.pos[dest],next.pos[idx]);
                if (idx >= ports+2) next.exposed &= ~(1u << (idx-ports));
                else next.place(idx, {next.pos[dest].x,next.pos[dest].y+110});
            } else {
                auto& n = next.graph.nodes[idx-1];
                (channel ? n.channel : n.arg) = number;
            }
            next.textCode.clear();
            change(owner,next);
        };
        if (idx >= ports) {
            int from = idx-ports;
            menu->addChild(createMenuLabel("Route to"));
            for (int k = 0; k < (noteEndpoint(from) ? polyCount : valueCount); ++k) {
                int sink = noteEndpoint(from) ? polyIndex(k) : from < 20 ? cvIndex(k) : trigIndex(k);
                bool busy = doc.inputOf(ports+sink) >= 0 && sink != from;
                menu->addChild(createCheckMenuItem(outputName(sink), busy ? "In use" :
                    onExpander(sink) && !host->hasOut ? "Offline" : "",
                    [=]{ return sink==from; }, [=]{ choose(sink,false); },busy));
            }
            return;
        }
        Node n = doc.graph.nodes[idx-1];
        menu->addChild(createMenuLabel(names[n.op]));
        for (int k=1; k<=n.most(); ++k) {
            Node choice=n;
            choice.arg=k;
            menu->addChild(createCheckMenuItem(string(names[n.op])+" "+std::to_string(k),
                choice.requiresInputBank() && !host->hasIn ? "Offline" : "",
                [=]{return n.arg==k;}, [=]{choose(k,false);}));
        }
        if (n.op == Cv)
            menu->addChild(createSubmenuItem("Channel",std::to_string(n.channel),[=](ui::Menu* list) {
                for (int k=1;k<=voices;++k)
                    list->addChild(createCheckMenuItem(std::to_string(k),"",[=]{return k==n.channel;},
                                                       [=]{choose(k,true);}));
            }));
    }
    void onButton(const ButtonEvent& e) override {
        OpaqueWidget::onButton(e);
        if (e.action != GLFW_PRESS || e.getTarget() == field)
            return;
        mouse = down = e.pos;
        if (arpEditor > 0) {
            e.consume(this);
            for (auto b : buttons)
                if (e.button == GLFW_MOUSE_BUTTON_LEFT && b.hit.contains(mouse)) {
                    arpAction(b.cmd);
                    break;
                }
            return;
        }
        if (view && issueHit.contains(mouse) && !field->report.items.empty()) {
            jump(0);
            e.consume(this);
            return;
        }
        for (auto b : buttons)
            if (b.hit.contains(mouse)) {
                if (e.button == GLFW_MOUSE_BUTTON_LEFT) {
                    if (b.cmd >= Add)
                        adding = b.cmd - Add;
                    else
                        action(b.cmd);
                }
                return;
            }
        if (mouse.y < 60 || mouse.y > bottom || mouse.x < left || mouse.x > right)
            return;
        int in = jackAt(mouse, false), out = jackAt(mouse, true);
        if (e.button == GLFW_MOUSE_BUTTON_RIGHT && in >= 0) {
            auto next = doc;
            next.wire(in, -1);
            commit(next);
            return;
        }
        if (e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        message.clear();
        if (out >= 0) {
            wireFrom = out;
            selected = out;
            return;
        }
        if (in >= 0) {
            wireTo = in;
            selected = in % blocks;
            return;
        }
        for (int i = blocks - 1; i >= 0; --i)
            if (doc.present(i) && Rect(origin(i), Vec(150, 74).mult(zoom)).contains(mouse)) {
                selected = i;
                auto pos = mouse.minus(origin(i)).div(zoom);
                if (pos.y < 29 && pos.x >= 93 && i > 0 && i < bus && doc.graph.nodes[i-1].op == Arp) {
                    openArp(i);
                    return;
                }
                if (pos.y < 29 && pos.x >= 93 && (i == 0 || i >= ports ||
                    (i < bus && (doc.graph.nodes[i-1].signalInput() || doc.graph.nodes[i-1].op == Macro)))) {
                    addressMenu(i);
                    return;
                }
                drag = i;
                return;
            }
        selected = -1;
        panning = true;
    }
    void onDragMove(const DragMoveEvent& e) override {
        auto delta = e.mouseDelta.div(getAbsoluteZoom());
        mouse = mouse.plus(delta);
        if (panning)
            pan = pan.plus(delta);
        if (drag >= 0) {
            auto& p = doc.pos[drag];
            p.x += delta.x / zoom;
            p.y += delta.y / zoom;
        }
    }
    void onDragEnd(const DragEndEvent&) override {
        if (adding >= 0) {
            if (mouse.x >= left && mouse.x < right && mouse.y > 60 && mouse.y < bottom)
                addNode(adding, mouse);
            else if (mouse.minus(down).norm() < 5)
                action(Add + adding);
            adding = -1;
        }
        if (drag >= 0 && mouse.minus(down).norm() > .1f)
            commit(doc, true);
        if (wireFrom >= 0 || wireTo >= 0) {
            int src = wireFrom >= 0 ? wireFrom : jackAt(mouse, true);
            int dst = wireTo >= 0 ? wireTo : jackAt(mouse, false);
            if (src >= 0 && dst >= 0) {
                Edit next = doc;
                next.wire(dst, src);
                commit(next);
            }
        }
        drag = wireFrom = wireTo = -1;
        panning = false;
    }
    void onHoverScroll(const HoverScrollEvent& e) override {
        if (arpEditor > 0) { e.consume(this); return; }
        OpaqueWidget::onHoverScroll(e);
        if (e.pos.x >= left && e.pos.x < right && e.pos.y > 60 && e.pos.y < bottom) {
            auto z = std::clamp(zoom * std::pow(1.13f, e.scrollDelta.y), .18f, 2.4f);
            pan = e.pos.minus(e.pos.minus(pan).mult(z / zoom));
            zoom = z;
        }
    }
    void onHoverKey(const HoverKeyEvent& e) override {
        e.consume(this);
        if (e.action != GLFW_PRESS)
            return;
        if (arpEditor > 0) {
            if (e.key == GLFW_KEY_ESCAPE) arpAction(1);
            else if (e.key == GLFW_KEY_ENTER) arpAction(2);
            return;
        }
        if (e.key == GLFW_KEY_ESCAPE)
            requestDelete();
        else if (e.key == GLFW_KEY_DELETE)
            action(Remove);
        else if (e.key == GLFW_KEY_F)
            action(Fit);
        else if (e.key == GLFW_KEY_Z && (e.mods & RACK_MOD_CTRL))
            action((e.mods & GLFW_MOD_SHIFT) ? Redo : Undo);
    }
    void roll(Paint& p, Score* m) {
        float w = box.size.x;
        p.rect(10, bottom + 5, w - 20, 110, p.card);
        if (selected > 0 && selected < bus) {
            int op = doc.graph.nodes[selected - 1].op;
            if (op == Curve || op == Section || op == Form) {
                int bars = preview.sections ? preview.ends[preview.sections - 1] : 1;
                float dx = (w - 195) / bars;
                double bar = preview.barAt(m->position.load(), m->clockRate.load());
                int part = preview.part(bar);
                p.label(22, bottom + 23, op == Curve ? "CURVE" : op == Form ? "FORM" : "SECTIONS", p.accent, 11);
                p.label(22, bottom + 49, doc.ids[selected].substr(0, 15), p.ink);
                p.label(22, bottom + 75, "Bar " + std::to_string(int(bar) + 1) + " / " +
                        std::to_string(bars), p.muted);
                for (int i = 0; i < preview.sections; ++i) {
                    int start = i ? preview.ends[i - 1] : 0;
                    float x = 165 + start * dx;
                    float width = doc.sections[i].second * dx;
                    p.rect(x, bottom + 14, 1, 90, p.muted);
                    if (width > 30)
                        p.label(x + 6, bottom + 23, doc.sections[i].first.substr(0, int(width / 8) - 1),
                                part == i ? p.accent : p.muted, 11);
                    if (op == Section)
                        p.rect(x, bottom + 98 - 58.f * i / std::max(1, preview.sections - 1),
                               width, 3, p.note);
                }
                if (op == Curve) {
                    auto& curve = preview.curves[selected];
                    nvgBeginPath(p.vg);
                    nvgMoveTo(p.vg, 165, bottom + 98 - 58 * curve.levels[0]);
                    for (int i = 1; i < curve.count; ++i)
                        nvgLineTo(p.vg, 165 + dx * curve.bars[i], bottom + 98 - 58 * curve.levels[i]);
                    nvgLineTo(p.vg, w - 30, bottom + 98 - 58 * curve.levels[curve.count - 1]);
                    nvgStrokeWidth(p.vg, 2);
                    nvgStrokeColor(p.vg, p.note);
                    nvgStroke(p.vg);
                    for (int i = 0; i < curve.count; ++i)
                        p.rect(161 + dx * curve.bars[i], bottom + 94 - 58 * curve.levels[i], 8, 8, p.note);
                }
                p.rect(165 + dx * bar, bottom + 14, 2, 90, p.ink);
                return;
            }
        }
        int idToShow =
            selected > 0 && selected < bus && preview.phrases[selected].size ? selected : doc.graph.notes;
        p.label(22, bottom + 23, "PIANO ROLL", p.accent, 11);
        if (idToShow < 1 || !preview.phrases[idToShow].size) {
            // The last four bars of the output, newest at the right.
            p.label(22, bottom + 46, "Played", p.ink);
            p.label(22, bottom + 70, "16 quarters", p.muted);
            float x0 = 165, span = w - 195, dx = span / 128, lo = 99, hi = -99;
            for (auto& s : trace) {
                lo = std::min(lo, s.pitch * 12);
                hi = std::max(hi, s.pitch * 12);
            }
            float dy = std::min(14.f, 84.f / std::max(1.f, hi - lo + 1));
            nvgSave(p.vg);
            nvgIntersectScissor(p.vg, x0, bottom + 8, span, 104);
            for (int u = int(std::max(0.,now-128)/2)*2; u<=now; u+=2) {
                int level = preview.grid(u);
                if (level || u%8==0)
                    p.rect(x0+span-(now-u)*dx,bottom+15,level==2?2:1,90,level==2?p.accent:level?p.muted:p.rule);
            }
            for (auto& s : trace) {
                float x = x0 + span - (now - s.from) * dx, y = bottom + 18 + (hi - s.pitch * 12) * dy;
                float width = std::max(2.f, float((s.to < 0 ? now : s.to) - s.from) * dx - 1);
                p.rect(x, y, width, std::max(2.f, dy - 1),
                       s.to < 0 ? p.ink : sc::displayAccent(m->getAccentIndex(), .33f + .067f * s.velocity), 2);
                if (width > 30 && dy > 10)
                    p.label(x + 4, y + dy / 2, pitchName(int(std::lround(s.pitch * 12))), p.paper, 10);
            }
            nvgRestore(p.vg);
            return;
        }
        auto ph = preview.phrases[idToShow];
        p.label(22, bottom + 46, doc.ids[idToShow].substr(0, 15), p.ink);
        p.label(22, bottom + 70, std::to_string(doc.tempo) + " bpm", p.muted);
        int lo = 128, hi = -128;
        for (int j = 0; j < ph.size; ++j) {
            auto& e = preview.groups[ph.first + j];
            for (int k = 0; k < e.count; ++k) {
                lo = std::min(lo, int(e.pitch[k]));
                hi = std::max(hi, int(e.pitch[k]));
            }
        }
        float dx = (w - 195) / ph.span, dy = std::min(16.f, 84.f / std::max(1, hi - lo + 1));
        int local = ph.localMeter;
        auto signature = local ? sc::Meter::unpack(local) : doc.meter;
        p.label(22,bottom+91,signature.name()+"  "+signature.groups().substr(0,13),p.muted,11);
        for (int t=0;t<ph.span;t+=2) {
            int step = (t/2)%signature.steps();
            int level = local ? (!step ? 2 : int(signature.group(step))) : preview.grid(t);
            if (level || t%8==0)
                p.rect(165+t*dx,bottom+15,level==2?2:1,90,level==2?p.accent:level?p.muted:p.rule);
        }
        double last = 0;
        for (int j = 0; j < ph.size; ++j) {
            auto& e = preview.groups[ph.first + j];
            for (int k = 0; k < e.count; ++k) {
                float x = 165 + last * dx, y = bottom + 18 + (hi - e.pitch[k]) * dy;
                float width = std::max(1.f, float(e.end - last) * dx * (e.shortGate ? .5f : 1.f) - 2);
                p.rect(x, y, width, std::max(1.f, dy - 1),
                       sc::displayAccent(m->getAccentIndex(), .33f + .0067f * e.velocity), 2);
                if (width > 35) {
                    int midi = 120 + e.pitch[k];
                    p.label(x + 4, y + dy / 2 + (dy < 11 ? 10 : 0),
                            std::array<string, 12>{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#",
                                                   "B"}[midi % 12] +
                                std::to_string(midi / 12 - 6),
                            dy < 11 ? p.ink : p.paper, 10);
                }
            }
            last = e.end;
        }
        double t = m->position.load() * (doc.tempo*sc::Rhythm::factors[doc.beat]) * 8 / (60. * m->clockRate.load());
        p.rect(165 + float(std::fmod(t, ph.span)) * dx, bottom + 13, 2, 94, p.ink);
    }
    void draw(const DrawArgs& args) override {
        auto m = target();
        if (!m)
            return;
        auto vg = args.vg;
        Paint p{vg};
        p.accent = sc::displayAccent(m->getAccentIndex());
        float w = box.size.x, h = box.size.y;
        nvgSave(vg);
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        p.rect(0, 0, w, h, p.paper, 0);
        buttons.clear();
        auto button = [&](float x, float y, float width, string text, int cmd, bool hot = false, float height = 27) {
            buttons.push_back({{{x, y}, {width, height}}, text, cmd, hot});
        };
        p.label(17, 26, "SCORE", p.accent, 18);
        if(w<1320 && !m->pending) button(84,12,68,"Rhythm",EditRhythm);
        else p.label(90, 26, number(id), p.muted);
        for (int i = 0; i < 3; ++i)
            button(158 + i * 71, 12, 66, std::array<string, 3>{"Patch", "Split", "Code"}[i], i, view == i);
        button(386, 12, 49, "Fit", Fit);
        button(442, 12, 61, "Undo", Undo);
        button(510, 12, 61, "Redo", Redo);
        button(578, 12, 88, "Outputs", OutputsMenu);
        button(673,12,103,"Open Score",OpenScore);
        button(783,12,122,"Save Score As",SaveScore);
        if (m->pending) button(912,12,120,"Save Draft As",SaveDraft);
        else if (w >= 1250) {
            auto meter = preview.sections ? preview.signatures[std::clamp(m->section.load(),0,preview.sections-1)] : doc.meter;
            button(912,12,133,std::to_string(doc.tempo)+" bpm   "+meter.name()+"  v",ChooseMeter);
            if(w>=1320) button(1052,12,83,"Rhythm",EditRhythm);
            if(w>1420) p.label(1145,26,doc.title.substr(0,size_t((w-1330)/10)),p.ink,14);
        }
        else if (w > 1120)
            p.label(920, 26, doc.title.substr(0, size_t((w - 1110) / 10)), p.ink, 14);
        button(w - 178, 12, 83, m->transport ? "Stop" : "Run", Run, m->transport);
        button(w - 87, 12, 72, "Close", Close);
        if (view != 2) {
            p.rect(left, 56, right - left, bottom - 56, sc::surfacePalette(true).panelBottom);
            p.label(17, 70, "INPUTS", p.muted, 11);
            const int sources[] = {PolyInput, Cv, GateInput, Macro, ClockInput, Phase};
            const float rowHeight = std::min(31.f, (bottom - 175) / ((OpCount+1)/2));
            int cell = 0;
            auto tile = [&](int op, float top) {
                button(10 + (cell%2)*72, top + (cell/2)*rowHeight, 69, names[op],
                       Add + op, false, rowHeight-2);
                ++cell;
            };
            for (int op : sources) tile(op,80);
            float top = 80 + rowHeight*3;
            p.label(17,top+10,"OPERATIONS",p.muted,11);
            cell = 0;
            for (int op=0; op<OpCount; ++op)
                if (std::find(std::begin(sources),std::end(sources),op)==std::end(sources))
                    tile(op,top+20);
            float y=top+24+((cell+1)/2)*rowHeight;
            button(10, y, 137, "Paste OMN", Import);
            button(10, y + 31, 137, "Copy OMN", Export);
            if (bottom > y + 125) {
                p.jack({23, y + 80}, p.accent);
                p.label(40, y + 80, "Poly notes", p.ink, 12);
                p.jack({23, y + 104}, p.note);
                p.label(40, y + 104, "CV value", p.ink, 12);
            }
            nvgSave(vg);
            nvgIntersectScissor(vg, left, 56, right - left, bottom - 56);
            float grid = zoom * 32;
            if (grid > 11)
                for (float x = left + std::fmod(pan.x - left, grid); x < right; x += grid)
                    for (float y = 56 + std::fmod(pan.y - 56, grid); y < bottom; y += grid)
                        p.rect(x, y, 1.5f, 1.5f, p.rule, 0);
            nvgTranslate(vg, pan.x, pan.y);
            nvgScale(vg, zoom, zoom);
            auto world = [&](Vec pt) { return pt.minus(pan).div(zoom); };
            auto at = [&](int i, bool out) { return world(socket(i, out)); };
            for (int i = 1; i < blocks; ++i)
                if (doc.present(i) && doc.inputOf(i) >= 0) {
                    int from = doc.inputOf(i);
                    p.cable(at(from, true), at(i, false), type(from) == Poly ? p.accent : p.note);
                }
            for (int i = 1; i <= slots; ++i)
                if (doc.graph.nodes[i - 1].aux >= 0)
                    p.cable(at(doc.graph.nodes[i - 1].aux, true), at(i + blocks, false),
                            doc.graph.nodes[i - 1].second() == Poly ? p.accent : p.note);
            for (int i = 0; i < blocks; ++i)
                if (doc.present(i)) {
                    auto o = world(origin(i));
                    float x = o.x, y0 = o.y;
                    Node n = i > 0 && i < bus ? doc.graph.nodes[i - 1] : Node{};
                    auto color = type(i) == Poly ? p.accent : p.note;
                    if (selected == i)
                        p.rect(x - 2, y0 - 2, 154, 78, p.ink, 8);
                    p.rect(x, y0, 150, 74, p.card, 7);
                    p.rect(x + 10, y0 + 29, 130, 1, p.rule);
                    string name = i >= ports ? outputName(i - ports) + " OUT"
                                  : i == 0       ? "SOURCE"
                                  : i == bus     ? "CV BUS"
                                                 : names[n.op];
                    p.label(x + 13, y0 + 15, name, color, 15);
                    const bool selectable = n.signalInput() || n.op == Macro;
                    if (i == 0 || i >= ports || selectable || n.op == Arp) {
                        p.rect(x+104,y0+4,40,21,p.rule,4);
                        p.label(x+111,y0+15,selectable ? std::to_string(n.arg)+"  v" : "  v",color,12);
                    } else if (i > 0 && i < bus)
                        p.label(x + 119, y0 + 15, inlet(i), p.muted, 11);
                    string info = i == 0       ? modes[doc.mode]
                                  : i >= ports ? doc.ref(doc.inputOf(i))
                                               : doc.ids[i];
                    if (i >= ports && onExpander(i - ports) && !m->hasOut.load())
                        info = "Offline / " + info;
                    if (n.op == During)
                        info = n.arg < int(doc.sections.size()) ? "in " + doc.sections[n.arg].first : "Add a section";
                    if (n.numbered() && !selectable)
                        info = info.substr(0, 9) + "   " + std::to_string(n.arg);
                    if (n.op == Arp) p.label(x+14,y0+61,arpName(n.arp.mode),p.accent,11);
                    if (selectable) {
                        string detail = n.op == Cv ? "CH "+std::to_string(n.channel)+"   " : "";
                        if (n.requiresInputBank() && !m->hasIn.load()) detail += "OFFLINE";
                        else if (preview.reached[i]) {
                            float value = m->nodeLevels[i].load(std::memory_order_relaxed);
                            detail += n.type()==Poly ? std::to_string(int(value))+" voices" :
                                rack::string::f("%.2f V",value);
                        }
                        p.label(x+14,y0+61,detail,p.muted,11);
                    }
                    if (n.op == Omn)
                        info = doc.ids[i].substr(0, 6) + " / " + std::to_string(preview.phrases[i].size);
                    p.label(x + 14, y0 + (selectable || n.op == Arp ? 42 : 50), info.substr(0, 15), p.ink, 14);
                    if (hasInput(i))
                        p.jack(at(i, false), i >= ports ? color : n.input() == Poly ? p.accent : p.note);
                    if (n.dual())
                        p.jack(at(i + blocks, false), n.second() == Poly ? p.accent : p.note);
                    if (i < ports)
                        p.jack(at(i, true), color);
                }
            if (adding >= 0) {
                auto pt = world(mouse);
                p.rect(pt.x - 75, pt.y - 35, 150, 74, p.rule);
                p.label(pt.x - 54, pt.y, names[adding], p.ink, 16);
            }
            if (wireFrom >= 0)
                p.cable(at(wireFrom, true), world(mouse), p.ink);
            if (wireTo >= 0)
                p.cable(world(mouse), at(wireTo, false), p.ink);
            nvgRestore(vg);
        }
        if (view != 0) {
            auto& report = field->report;
            button(right + 10, 62, 85, "Apply", Apply, m->pending && !checking && !report.errors);
            button(right + 101, 62, 78, "Revert", Revert);
            button(right + 185, 62, 88, "Examples", Examples);
            string status = m->pending ? "DRAFT / VALID" : "LIVE";
            auto color = m->pending ? p.note : p.accent;
            if (checking) { status = "CHECKING"; color = p.muted; }
            else if (report.errors || report.warnings) {
                int count = report.errors ? report.errors : report.warnings;
                status = (m->pending ? "DRAFT / " : "LIVE / ") + std::to_string(count)
                       + (report.errors ? " ERROR" : " WARNING") + (count > 1 ? "S" : "");
                color = issueColor(report.items.front().severity);
            }
            p.label(right + 284, 76, status, color, 11);
            if (!report.items.empty()) {
                const auto& item = report.items[issueIndex];
                auto tint = issueColor(item.severity);
                float y = bottom - 68;
                issueHit = {{right+10,y},{w-right-110,58}};
                p.rect(right+10,y,w-right-20,58,p.card);
                p.rect(right+10,y,3,58,tint,0);
                string type = item.severity == Severity::Error ? "Error" :
                              item.severity == Severity::Warning ? "Warning" : "Info";
                p.label(right+22,y+12,type+"  "+std::to_string(issueIndex+1)+"/"+
                        std::to_string(report.items.size())+"    Line "+std::to_string(item.row)+
                        ", column "+std::to_string(item.column),tint,12);
                string description = item.message;
                int limit = std::max(22, int((w-right-135)/7));
                if (int(description.size()) > limit) {
                    size_t cut = description.rfind(' ', limit);
                    if (cut == string::npos || cut < size_t(limit/2)) cut = limit;
                    while (cut && (description[cut] & 0xc0) == 0x80) --cut;
                    p.label(right+22,y+30,description.substr(0,cut),p.ink,11);
                    p.label(right+22,y+46,description.substr(cut,limit),p.ink,11);
                } else p.label(right+22,y+36,description,p.ink,11);
                if (report.items.size()>1) {
                    button(w-100,y+15,38,"<",PreviousIssue);
                    button(w-55,y+15,38,">",NextIssue);
                }
            }
        }
        roll(p, m);
        if (view != 2 && selected > 0 && selected < bus) {
            auto op = doc.graph.nodes[selected - 1].op;
            button(10, h - 34, 66, "Edit", EditText);
            button(82, h - 34, 68, "Delete", Remove);
            if (doc.graph.nodes[selected - 1].numbered() || op == During) {
                button(157, h - 34, 42, "-", Less);
                button(204, h - 34, 42, "+", More);
            }
        }
        string msg = !message.empty() ? message
                     : m->pending && field->report.errors ? (m->transport ?
                         "Last valid score is still playing. Click an error to locate it." :
                         "Last valid score is unchanged. Click an error to locate it.")
                     : m->pending     ? "Draft pending   /   Ctrl + Enter to apply   /   Revert to discard"
                     : view == 2      ? "Edit the score and apply with Ctrl + Enter"
                                 : "Drag nodes and jacks   /   Right-click input to unplug   /   Wheel to "
                                   "zoom   /   Drag space to pan";
        p.label(view == 2 ? 18 : 260, h - 21, msg.substr(0, 100), message.empty() ? p.muted : p.note, 12);
        if (arpEditor > 0) drawArp(p,button,w,h);
        for (auto& b : buttons) {
            auto r = b.hit;
            p.rect(r.pos.x, r.pos.y, r.size.x, r.size.y, b.hot ? p.accent : p.card);
            p.label(r.pos.x + 9, r.pos.y + r.size.y / 2 + .5f, b.text, b.hot ? p.paper : p.ink, r.size.x < 71 ? 11 : 13);
        }
        nvgRestore(vg);
        OpaqueWidget::draw(args);
    }
};
struct StudioLayer : widget::ZoomWidget {
    void step() override {
        box.size = parent->box.size;
        setZoom(std::min({1.f, box.size.x / 1250.f, box.size.y / 720.f}));
        ZoomWidget::step();
        if (children.empty())
            requestDelete();
    }
};
inline void openStudio(int64_t id) {
    if (!sc::findModule<Score>(id))
        return;
    auto layer = new StudioLayer;
    layer->addChild(new Studio(id));
    APP->scene->addChild(layer);
}

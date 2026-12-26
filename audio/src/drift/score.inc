// UI only. Use the same cell and parameter actions as Drift's step editor.
#include "../score/send.hpp"
namespace {
struct Mapping {
    int rate = -1;
    std::vector<int> before, cells;
    std::string check(Drift* d, const score::Transfer& phrase, int first) {
        if (!d || first < 0 || first + phrase.width > 8)
            return "Missing Drift tracks";
        if (d->flag(Run) || d->flag(Hold) || d->flag(LinkLeft) || d->flag(FormOn) ||
            d->requested >= 0 || !d->commands.empty())
            return "Stop Drift, disable Hold, Form and Follow";
        if (d->inputMask.load() & ~uint64_t{2})
            return "Disconnect Drift modulation and clock";
        if (d->rhythmBeat.load()) return "Set Drift Beat to q";
        if (d->val(Bpm) != phrase.tempo)
            return "Set Drift to " + std::to_string(phrase.tempo) + " BPM";
        if (d->val(GlobalSwing) || d->val(Solo) || d->flag(FillButton))
            return "Clear swing, solo and fill";
        for (int i = 0; i < int(std::size(rates)); ++i)
            if (std::abs(rates[i] * phrase.units - 8.) < 1e-8)
                rate = i;
        if (rate < 0)
            return "Unsupported step length";
        ScaleMap scale;
        scale.root = d->val(Root);
        scale.mode = d->val(Scale);
        scale.set(d->val(Mask));
        for (int i = 0; i < int(d->params.size()); ++i)
            before.push_back(d->val(i));
        for (int lane = 0; lane < phrase.width; ++lane) {
            int t = first + lane;
            if(d->rhythms[t].load().form) return "Disable the destination rhythm grid";
            auto prefix = "Track " + std::to_string(t + 1) + " / ";
            if (d->val(extra(t, Protect)))
                return prefix + "locked";
            if (d->takes[t].playing || d->takes[t].queued >= 0)
                return prefix + "finish take first";
            for (int c : {CycleChance, Direction, Shift, Transpose, Octave, Follow, Tie, Humanize, Mute, Gain, Offset, drift::Level})
                if (d->val(trackParamId(t, c)) != spec[c].initial)
                    return prefix + "reset " + spec[c].name;
            for (int c : {Swing, Pulses, Morph})
                if (d->val(extra(t, c)))
                    return prefix + "reset " + extraSpec[c].name;
            if (d->val(GrooveSource + t) || d->val(Ensemble + t) || d->val(ArpMode + t) ||
                d->val(SpaceFrom + t) || d->val(RoleAt + t))
                return prefix + "clear performance modifiers";
            auto& p = d->pattern[t];
            for (int j = 0; j < phrase.steps; ++j) {
                before.insert(before.end(), {p.cell[j].load(), p.rule[j].load(), p.art[j].load()});
                auto& g = phrase.rows[j];
                int pitch = 1;
                if (lane < g.count) {
                    int relative = g.pitch[lane] - scale.root;
                    if (relative < -126 || scale.snap(relative) != g.pitch[lane])
                        return prefix + "step " + std::to_string(j + 1) + " outside key / scale";
                    if (g.pitch[lane] < d->val(RangeLow + t) || g.pitch[lane] > d->val(RangeHigh + t))
                        return prefix + "step " + std::to_string(j + 1) + " outside range";
                    pitch = relative + 128;
                }
                cells.push_back(Cell{pitch, 1, g.velocity, 15, 9}.pack());
            }
        }
        return "";
    }
    void commit(Drift* d, const score::Transfer& phrase, int first) const {
        auto action = new history::ComplexAction;
        action->name = "send Score to Drift";
        size_t k = 0;
        for (int t = first; t < first + phrase.width; ++t) {
            if (d->meters[t+9].load()!=phrase.localMeter) {
                auto change = new sc::PropertyAction<Drift,int>;
                change->moduleId=d->id;
                change->before=d->meters[t+9].load();
                change->after=phrase.localMeter;
                change->applyFn=[t](Drift* target,const int& m) { target->meters[t+9]=m; };
                action->push(change);
            }
            for (int c : {Length, Rate}) {
                auto p = new history::ParamChange;
                p->moduleId = d->id;
                p->paramId = trackParamId(t, c);
                p->oldValue = d->params[p->paramId].getValue();
                p->newValue = c == Length ? phrase.steps : rate;
                action->push(p);
            }
            auto& p = d->pattern[t];
            for (int j = 0; j < phrase.steps; ++j) {
                auto h = new panel::ChangeCell;
                h->moduleId = d->id;
                h->track = t;
                h->index = j;
                h->before = p.cell[j];
                h->oldRule = p.rule[j];
                h->oldArt = p.art[j];
                h->after = cells[k++];
                h->newRule = Always;
                h->newArt = 0;
                action->push(h);
            }
        }
        action->redo();
        APP->history->push(action);
    }
};
} // namespace

void score::driftDestinations(ui::Menu* menu, const Transfer& phrase, SendStatus status) {
    bool found = false;
    for (auto id : APP->engine->getModuleIds()) {
        auto d = sc::findModule<Drift>(id);
        if (!d)
            continue;
        found = true;
        menu->addChild(createMenuLabel("Drift " + std::to_string(id) + " / " + modes[d->val(Scale)]));
        menu->addChild(createMenuLabel(rack::string::f("Replace steps 1-%d / %d BPM / 50%% gates", phrase.steps, phrase.tempo)));
        for (int first = 0; first + phrase.width <= 8; ++first) {
            Mapping preview;
            auto error = preview.check(d, phrase, first);
            auto label = phrase.width == 1 ? rack::string::f("Track %d", first + 1)
                                          : rack::string::f("Tracks %d-%d", first + 1, first + phrase.width);
            auto detail = error.empty() ? std::string("Copy / ") + ratios[preview.rate] : error;
            menu->addChild(createMenuItem(label, detail, [=] {
                if (!status(""))
                    return;
                auto target = sc::findModule<Drift>(id);
                Mapping now;
                if (!now.check(target, phrase, first).empty() || now.before != preview.before) {
                    status("Drift changed. Retry");
                    return;
                }
                now.commit(target, phrase, first);
                status("Copied. RST then RUN");
            }, !error.empty()));
        }
    }
    if (!found)
        menu->addChild(createMenuLabel("Add Drift to the rack first"));
}

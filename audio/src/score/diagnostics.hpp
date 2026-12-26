#pragma once
#include "language.hpp"

namespace score {
enum class Severity { Error, Warning, Info };
struct Diagnostic {
    Severity severity;
    CodeRange range;
    int row, column;
    string message;
};
struct Diagnostics {
    std::vector<Diagnostic> items;
    int errors = 0, warnings = 0;

    void add(const string& text, Severity level, CodeRange r, string message) {
        const int length = int(text.size());
        r.begin = std::clamp(r.begin, 0, length);
        r.end = std::clamp(r.end, r.begin, length);
        while (r.end < length && (text[r.end] & 0xc0) == 0x80) ++r.end;
        int line = 1, col = 1;
        for (int i = 0; i < r.begin; ++i) {
            if (text[i] == '\n') { ++line; col = 1; }
            else if ((text[i] & 0xc0) != 0x80) ++col;
        }
        items.push_back({level, r, line, col, std::move(message)});
        errors += level == Severity::Error;
        warnings += level == Severity::Warning;
    }
    static string suggest(const string& word, const Document& d, bool source) {
        if (word.size() < 2 || word.size() > 32) return {};
        int best = word.size() > 5 ? 3 : 2;
        string result;
        auto consider = [&](const string& candidate) {
            if (candidate.empty() || candidate.size() > 32) return;
            int cost[33]{};
            for (int j = 0; j <= int(candidate.size()); ++j) cost[j] = j;
            for (int i = 1; i <= int(word.size()); ++i) {
                int prev = cost[0]++;
                for (int j = 1; j <= int(candidate.size()); ++j) {
                    int old = cost[j];
                    cost[j] = std::min({old + 1, cost[j-1] + 1, prev + (word[i-1] != candidate[j-1])});
                    prev = old;
                }
            }
            int diff = cost[candidate.size()];
            if (diff < best) { best = diff; result = candidate; }
            else if (diff == best) result.clear();
        };
        if (source) {
            for (int i = 0; i <= bus; ++i)
                if (i == 0 || i == bus || d.present(i)) consider(d.ids[i]);
        } else for (auto k : keyword) consider(k);
        return result.empty() ? "" : "  Did you mean " + result + "?";
    }
    void inspect(const string& text, const Document& d, const Reader& reader, bool left, bool right) {
        Plan plan;
        if (plan.compile(d.graph)) return;
        bool routed = false;
        for (int i = 0; i < endpoints; ++i) {
            int id = d.graph.route(i);
            if (id < 0) continue;
            routed = true;
            if (id > 0 && id < bus && !noteEndpoint(i) && i < trigIndex(0)) {
                auto op = d.graph.nodes[id-1].op;
                if (op == Count || op == SumCV)
                    add(text, Severity::Warning, reader.primary[ports+i], outputName(i) + " may clip above 1. Try divide or clamp.");
            }
        }
        if (!routed && d.exposed) add(text, Severity::Warning, {0, 1}, "No outputs assigned. Connect a destination.");
        for (int i = 1; i <= slots; ++i) {
            if (!d.present(i) || plan.reached[i]) continue;
            const auto& n = d.graph.nodes[i-1];
            string name = n.op == Macro ? "Macro " + std::to_string(n.arg) : d.ids[i];
            add(text, Severity::Warning, reader.ranges[i], name + " has no path to an output.");
        }
        for (int i = 1; i <= slots; ++i) {
            const auto& n = d.graph.nodes[i-1];
            if (!left && d.present(i) && n.requiresInputBank())
                add(text, Severity::Info, reader.ranges[i], string(names[n.op]) + " " + std::to_string(n.arg) + " needs score in.");
        }
        for (int i = 0; i < endpoints; ++i)
            if (!right && onExpander(i) && d.graph.route(i) >= 0)
                add(text, Severity::Info, reader.ranges[ports+i], outputName(i) + " needs score out.");
    }
    // Skip only complete, balanced top-level declarations in a disposable copy.
    // Preserve byte positions. Neither recovery nor suggestions can become executable code.
    static bool skipDeclaration(string& scratch, const Reader& r, int pos, std::vector<string>& removed) {
        int depth = 0;
        size_t first = 0;
        for (size_t i = 0; i < r.tokens.size(); ++i) {
            const auto& t = r.tokens[i];
            if (t.quoted) continue;
            if (t.word == "(" && ++depth == 2) first = i;
            if (t.word != ")" || --depth != 1) continue;
            int begin = r.tokens[first].offset;
            if (pos < begin || pos > t.offset) continue;
            if (first + 2 < i && r.tokens[first+1].word == "let")
                removed.push_back(r.tokens[first+2].word);
            for (int j = begin; j <= t.offset; ++j)
                if (scratch[j] != '\n') scratch[j] = ' ';
            return true;
        }
        return false;
    }
    void check(const string& text, const Document& previous, bool left, bool right, bool saved = false) {
        items.clear();
        errors = warnings = 0;
        string scratch = text;
        std::vector<string> removed;
        for (int pass = 0; pass < 12; ++pass) {
            Reader reader(previous);
            try {
                auto parsed = reader.read(scratch, saved);
                if (!pass) inspect(text, parsed, reader, left, right);
                break;
            } catch (const std::runtime_error& e) {
                auto r = reader.fault;
                string msg = e.what();
                auto slash = msg.find(" / ");
                if (slash != string::npos) msg.erase(0, slash + 3);
                bool cascade = false;
                for (const string prefix : {"Unknown operation ", "Unknown source "}) {
                    if (msg.find(prefix) != 0) continue;
                    string word = msg.substr(prefix.size());
                    bool source = prefix == "Unknown source ";
                    cascade = source && std::find(removed.begin(), removed.end(), word) != removed.end();
                    msg += suggest(word, reader.d, source);
                }
                if (msg == "Wrong output type") msg += ". Poly needs notes, CV and TRIG need values.";
                if (r.begin < 0) {
                    for (const auto& t : reader.tokens)
                        if (t.line == reader.line && !t.quoted) { r = {t.offset, t.offset + int(t.word.size())}; break; }
                }
                if (!cascade) add(text, Severity::Error, r, msg);
                if (!skipDeclaration(scratch, reader, r.begin, removed)) break;
            }
        }
        std::stable_sort(items.begin(), items.end(), [](const Diagnostic& a, const Diagnostic& b) {
            return a.severity != b.severity ? a.severity < b.severity : a.range.begin < b.range.begin;
        });
    }
};
} // namespace score

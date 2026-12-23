#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace video::textcue {

constexpr size_t kMaxFileBytes = 256 * 1024;
constexpr size_t kMaxCues = 2000;
constexpr double kDefaultTailSeconds = 4.0;

enum class Format { Empty = 0, Lrc = 1, Srt = 2, Plain = 3 };

struct CueItem {
    double startSec = -1.0;
    double endSec = -1.0; // < 0 means open-ended
    std::string text;

    bool operator==(const CueItem& o) const {
        return startSec == o.startSec && endSec == o.endSec && text == o.text;
    }
};

struct CueDoc {
    std::string name;
    Format format = Format::Empty;
    std::vector<CueItem> items;
    bool hasTimestamps = false;

    bool operator==(const CueDoc& o) const {
        return name == o.name && format == o.format &&
               hasTimestamps == o.hasTimestamps && items == o.items;
    }
};

struct CueLookup {
    int index = -1;       // -1 when before first cue, in gap, or empty
    double progress = 0.; // [0, 1]
    bool active = false;  // true when index >= 0 and text is non-empty
    const std::string* text = nullptr;
};

inline std::string sanitizeUtf8(const std::string& raw, bool& sanitized) {
    sanitized = false;
    std::string out;
    out.reserve(raw.size());
    const size_t n = raw.size();
    size_t i = 0;
    // Strip UTF-8 BOM if present at start.
    if (n >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB &&
        static_cast<unsigned char>(raw[2]) == 0xBF) {
        i = 3;
    }
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c == 0) {
            sanitized = true;
            ++i;
            continue;
        }
        if (c < 0x80) {
            out.push_back(char(c));
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
            const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
            const uint32_t cp = ((c & 0x1Fu) << 6) | (c1 & 0x3Fu);
            if ((c1 & 0xC0) == 0x80 && cp >= 0x80) {
                out.append(raw, i, 2);
                i += 2;
            } else {
                sanitized = true;
                out.push_back('?');
                ++i;
            }
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
            const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
            const unsigned char c2 = static_cast<unsigned char>(raw[i + 2]);
            const uint32_t cp = ((c & 0x0Fu) << 12) | ((c1 & 0x3Fu) << 6) | (c2 & 0x3Fu);
            if ((c1 & 0xC0) == 0x80 && (c2 & 0xC0) == 0x80 && cp >= 0x800 && (cp < 0xD800 || cp > 0xDFFF)) {
                out.append(raw, i, 3);
                i += 3;
            } else {
                sanitized = true;
                out.push_back('?');
                ++i;
            }
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
            const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
            const unsigned char c2 = static_cast<unsigned char>(raw[i + 2]);
            const unsigned char c3 = static_cast<unsigned char>(raw[i + 3]);
            const uint32_t cp = ((c & 0x07u) << 18) | ((c1 & 0x3Fu) << 12) | ((c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
            if ((c1 & 0xC0) == 0x80 && (c2 & 0xC0) == 0x80 && (c3 & 0xC0) == 0x80 && cp >= 0x10000 && cp <= 0x10FFFF) {
                out.append(raw, i, 4);
                i += 4;
            } else {
                sanitized = true;
                out.push_back('?');
                ++i;
            }
        } else {
            sanitized = true;
            out.push_back('?');
            ++i;
        }
    }
    return out;
}

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string toLowerAscii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

inline std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string cur;
    for (size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
            lines.push_back(std::move(cur));
            cur.clear();
        } else if (ch == '\n') {
            lines.push_back(std::move(cur));
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    lines.push_back(std::move(cur));
    return lines;
}

inline std::string stripSubtitleTags(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '<') {
            const size_t limit = std::min(s.size(), i + 65);
            size_t close = std::string::npos;
            for (size_t k = i + 1; k < limit; ++k) {
                if (s[k] == '>') { close = k; break; }
            }
            if (close != std::string::npos) {
                const std::string inner = toLowerAscii(trim(s.substr(i + 1, close - i - 1)));
                if (inner == "i" || inner == "/i" || inner == "b" || inner == "/b" ||
                    inner == "u" || inner == "/u" || inner == "s" || inner == "/s" ||
                    inner == "/font" || inner.rfind("font ", 0) == 0 ||
                    inner == "br" || inner == "br/") {
                    if (inner == "br" || inner == "br/") out.push_back('\n');
                    i = close + 1;
                    continue;
                }
            }
        }
        out.push_back(s[i]);
        ++i;
    }
    return out;
}

inline bool parseSrtTimestamp(const std::string& s, double& outSec) {
    // Accepts HH:MM:SS,mmm or HH:MM:SS.mmm (fractional part scaled by digit count, max 3 digits).
    const std::string t = trim(s);
    size_t i = 0;
    auto readDigits = [&](int minDigits, int maxDigits, int& outVal, int* outLen = nullptr) -> bool {
        int val = 0;
        int len = 0;
        while (i < t.size() && len < maxDigits && t[i] >= '0' && t[i] <= '9') {
            val = val * 10 + (t[i] - '0');
            ++i;
            ++len;
        }
        if (len < minDigits) return false;
        outVal = val;
        if (outLen) *outLen = len;
        return true;
    };
    int hh = 0, mm = 0, ss = 0, frac = 0, fracLen = 0;
    if (!readDigits(1, 5, hh)) return false;
    if (i >= t.size() || t[i++] != ':') return false;
    if (!readDigits(2, 2, mm) || mm > 59) return false;
    if (i >= t.size() || t[i++] != ':') return false;
    if (!readDigits(2, 2, ss) || ss > 59) return false;
    if (i >= t.size() || (t[i] != ',' && t[i] != '.')) return false;
    ++i;
    if (!readDigits(1, 3, frac, &fracLen)) return false;
    if (i != t.size()) return false;
    double ms = double(frac);
    if (fracLen == 1) ms *= 100.0;
    else if (fracLen == 2) ms *= 10.0;
    outSec = double(hh) * 3600.0 + double(mm) * 60.0 + double(ss) + ms * 0.001;
    return true;
}

inline bool parseLrcBracketTime(const std::string& inner, double& outSec) {
    // Accepts mm:ss, mm:ss.xx, mm:ss.xxx, mm:ss:xx
    const size_t colon = inner.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    for (size_t i = 0; i < colon; ++i)
        if (!std::isdigit(static_cast<unsigned char>(inner[i]))) return false;
    int mins = 0;
    for (size_t i = 0; i < colon; ++i) {
        if (mins > 100000) return false;
        mins = mins * 10 + (inner[i] - '0');
    }
    const std::string rest = inner.substr(colon + 1);
    if (rest.empty()) return false;
    size_t fracPos = rest.find_first_of(".:");
    const std::string secPart = fracPos == std::string::npos ? rest : rest.substr(0, fracPos);
    if (secPart.empty()) return false;
    for (char ch : secPart)
        if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
    int secs = 0;
    for (char ch : secPart) {
        if (secs > 100000) return false;
        secs = secs * 10 + (ch - '0');
    }
    double frac = 0.0;
    if (fracPos != std::string::npos) {
        const std::string fPart = rest.substr(fracPos + 1);
        if (fPart.empty()) return false;
        double scale = 0.1;
        for (char ch : fPart) {
            if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
            frac += (ch - '0') * scale;
            scale *= 0.1;
        }
    }
    outSec = double(mins) * 60.0 + double(secs) + frac;
    return std::isfinite(outSec) && outSec >= 0.0;
}

inline CueDoc parseSrt(const std::string& raw, const std::string& name = {}) {
    CueDoc doc;
    doc.name = name;
    doc.format = Format::Srt;
    doc.hasTimestamps = true;
    const auto lines = splitLines(raw);
    size_t i = 0;
    while (i < lines.size() && doc.items.size() < kMaxCues) {
        // Skip blank lines.
        while (i < lines.size() && trim(lines[i]).empty()) ++i;
        if (i >= lines.size()) break;

        // Optional numeric cue index line.
        size_t arrowLine = i;
        if (lines[arrowLine].find("-->") == std::string::npos) {
            if (arrowLine + 1 < lines.size() && lines[arrowLine + 1].find("-->") != std::string::npos)
                ++arrowLine;
        }
        const size_t arrow = lines[arrowLine].find("-->");
        if (arrow == std::string::npos) {
            ++i;
            continue;
        }
        const std::string startStr = lines[arrowLine].substr(0, arrow);
        std::string endStr = lines[arrowLine].substr(arrow + 3);
        // Strip optional positioning metadata after end timestamp (e.g. X1:... Y1:...).
        const std::string trimmedEnd = trim(endStr);
        const size_t ws = trimmedEnd.find_first_of(" \t");
        if (ws != std::string::npos) endStr = trimmedEnd.substr(0, ws);
        else endStr = trimmedEnd;

        double t0 = 0.0, t1 = 0.0;
        if (!parseSrtTimestamp(startStr, t0) || !parseSrtTimestamp(endStr, t1)) {
            i = arrowLine + 1;
            continue;
        }
        if (t1 < t0) t1 = t0;

        i = arrowLine + 1;
        std::string text;
        while (i < lines.size() && !trim(lines[i]).empty()) {
            const std::string cleaned = stripSubtitleTags(trim(lines[i]));
            if (!cleaned.empty()) {
                if (!text.empty()) text.push_back('\n');
                text += cleaned;
            }
            ++i;
        }
        doc.items.push_back({t0, t1, std::move(text)});
    }
    std::stable_sort(doc.items.begin(), doc.items.end(), [](const CueItem& a, const CueItem& b) {
        return a.startSec < b.startSec;
    });
    return doc;
}

inline CueDoc parseLrc(const std::string& raw, const std::string& name = {}) {
    CueDoc doc;
    doc.name = name;
    doc.format = Format::Lrc;
    doc.hasTimestamps = true;
    const auto lines = splitLines(raw);
    double offsetSec = 0.0;
    for (const auto& line : lines) {
        if (doc.items.size() >= kMaxCues) break;
        const std::string t = trim(line);
        if (t.empty() || t[0] != '[') continue;

        std::vector<double> times;
        size_t pos = 0;
        bool isMeta = false;
        while (pos < t.size() && t[pos] == '[') {
            const size_t close = t.find(']', pos + 1);
            if (close == std::string::npos) break;
            const std::string inner = trim(t.substr(pos + 1, close - pos - 1));
            double sec = 0.0;
            if (parseLrcBracketTime(inner, sec)) {
                times.push_back(sec);
                pos = close + 1;
            } else {
                // Metadata tag: e.g. [offset:+500], [ar:...], [ti:...]
                const std::string lower = toLowerAscii(inner);
                if (lower.rfind("offset:", 0) == 0) {
                    const std::string val = trim(inner.substr(7));
                    char* endPtr = nullptr;
                    const double ms = std::strtod(val.c_str(), &endPtr);
                    if (endPtr && endPtr != val.c_str() && std::isfinite(ms))
                        offsetSec = ms * 0.001;
                }
                isMeta = true;
                break;
            }
        }
        if (isMeta || times.empty()) continue;
        const std::string lyric = trim(t.substr(pos));
        for (double sec : times) {
            if (doc.items.size() >= kMaxCues) break;
            doc.items.push_back({std::max(0.0, sec), -1.0, lyric});
        }
    }
    if (offsetSec != 0.0) {
        for (auto& item : doc.items)
            item.startSec = std::max(0.0, item.startSec + offsetSec);
    }
    std::stable_sort(doc.items.begin(), doc.items.end(), [](const CueItem& a, const CueItem& b) {
        return a.startSec < b.startSec;
    });
    for (size_t i = 0; i + 1 < doc.items.size(); ++i)
        doc.items[i].endSec = doc.items[i + 1].startSec;
    return doc;
}

inline CueDoc parsePlain(const std::string& raw, const std::string& name = {}) {
    CueDoc doc;
    doc.name = name;
    doc.format = Format::Plain;
    doc.hasTimestamps = false;
    for (const auto& line : splitLines(raw)) {
        if (doc.items.size() >= kMaxCues) break;
        const std::string t = trim(line);
        if (!t.empty())
            doc.items.push_back({-1.0, -1.0, t});
    }
    return doc;
}

inline CueDoc parseAuto(const std::string& raw, const std::string& filename = {}) {
    const std::string lower = toLowerAscii(filename);
    if (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".srt") == 0)
        return parseSrt(raw, filename);
    if (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".lrc") == 0)
        return parseLrc(raw, filename);
    // Content sniff fallback.
    if (raw.find("-->") != std::string::npos) {
        CueDoc d = parseSrt(raw, filename);
        if (!d.items.empty()) return d;
    }
    CueDoc lrc = parseLrc(raw, filename);
    if (!lrc.items.empty()) return lrc;
    return parsePlain(raw, filename);
}

inline CueLookup cueAtTime(const CueDoc& doc, double timeSec, double offsetSec = 0.0) {
    static const std::string kEmpty;
    if (doc.items.empty()) return {-1, 0.0, false, &kEmpty};
    const double t = timeSec + offsetSec;
    int idx = -1;
    // Items are sorted by startSec; use binary search for large lyric sheets.
    size_t lo = 0, hi = doc.items.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (doc.items[mid].startSec <= t) lo = mid + 1;
        else hi = mid;
    }
    if (lo > 0) idx = int(lo - 1);
    if (idx < 0) return {-1, 0.0, false, &kEmpty};

    const CueItem& item = doc.items[size_t(idx)];
    if (item.endSec >= 0.0 && t > item.endSec)
        return {-1, 0.0, false, &kEmpty};

    const double span = (item.endSec > item.startSec)
        ? (item.endSec - item.startSec)
        : kDefaultTailSeconds;
    const double prog = std::clamp((t - item.startSec) / span, 0.0, 1.0);
    return {idx, prog, !item.text.empty(), &item.text};
}

inline std::string formatTime(double sec) {
    if (!(sec >= 0.0) || !std::isfinite(sec)) return "--:--.-";
    const double clamped = std::min(sec, 3599999.9);
    const int64_t totalTenths = int64_t(std::llround(clamped * 10.0));
    const int64_t mins = totalTenths / 600;
    const int secs = int((totalTenths / 10) % 60);
    const int tenths = int(totalTenths % 10);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02lld:%02d.%d", static_cast<long long>(mins), secs, tenths);
    return buf;
}

inline const char* formatBadge(Format f) {
    switch (f) {
        case Format::Lrc: return "LRC";
        case Format::Srt: return "SRT";
        case Format::Plain: return "TXT";
        default: return "EMPTY";
    }
}

inline bool readFileBounded(const std::string& path, CueDoc& out, std::string& error, bool& sanitized) {
    error.clear();
    sanitized = false;
    std::error_code ec;
    const auto fsPath = std::filesystem::u8path(path);
    if (!std::filesystem::is_regular_file(fsPath, ec)) {
        error = "File not found";
        return false;
    }
    const auto sz = std::filesystem::file_size(fsPath, ec);
    if (ec || sz == 0 || sz > kMaxFileBytes) {
        error = sz > kMaxFileBytes ? "File > 256 KiB" : "Empty file";
        return false;
    }
    std::ifstream f(fsPath, std::ios::binary);
    if (!f) {
        error = "Cannot open file";
        return false;
    }
    std::string raw(size_t(sz), '\0');
    f.read(&raw[0], std::streamsize(sz));
    if (!f) {
        error = "Read failed";
        return false;
    }
    const std::string clean = sanitizeUtf8(raw, sanitized);
    const std::string filename = fsPath.filename().u8string();
    out = parseAuto(clean, filename);
    if (out.items.empty()) {
        error = "No cues found";
        return false;
    }
    return true;
}

} // namespace video::textcue

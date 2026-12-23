#include "../src/text_cue_parser.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace video::textcue;

static bool near(double a, double b) { return std::abs(a - b) < 1e-6; }

int main() {
    // 1. LRC with metadata, offset, multi-timestamp chorus, and empty break line
    {
        const std::string lrc =
            "[ar:Signal Cult]\n"
            "[ti:Night Signal]\n"
            "[offset:+500]\n"
            "[00:01.00]First line\n"
            "[00:05.50][00:12.00]Chorus line\n"
            "[00:08.00]\n"
            "[00:15.250]Outro line\n";
        const auto doc = parseAuto(lrc, "night.lrc");
        assert(doc.format == Format::Lrc && doc.hasTimestamps);
        assert(doc.items.size() == 5);
        // Sorted chronologically with +0.5s offset applied
        assert(near(doc.items[0].startSec, 1.5) && doc.items[0].text == "First line");
        assert(near(doc.items[0].endSec, 6.0));
        assert(near(doc.items[1].startSec, 6.0) && doc.items[1].text == "Chorus line");
        assert(near(doc.items[2].startSec, 8.5) && doc.items[2].text.empty());
        assert(near(doc.items[3].startSec, 12.5) && doc.items[3].text == "Chorus line");
        assert(near(doc.items[4].startSec, 15.75) && doc.items[4].endSec < 0.0);

        // Time lookups
        auto before = cueAtTime(doc, 0.5);
        assert(before.index == -1 && !before.active);

        auto first = cueAtTime(doc, 3.75);
        assert(first.index == 0 && first.active && *first.text == "First line");
        assert(near(first.progress, 0.5));

        auto brk = cueAtTime(doc, 9.0);
        assert(brk.index == 2 && !brk.active && brk.text->empty());

        // User offset shifts lookup earlier/later
        auto shifted = cueAtTime(doc, 0.5, 1.5);
        assert(shifted.index == 0 && shifted.active);

        // Open-ended last cue clamps progress over kDefaultTailSeconds
        auto tail = cueAtTime(doc, 17.75);
        assert(tail.index == 4 && near(tail.progress, 0.5));
        assert(near(cueAtTime(doc, 99.0).progress, 1.0));
    }

    // 2. SRT with BOM, CRLF, multi-line cue, inline tags, gaps, positioning metadata
    {
        const std::string srt =
            "\xEF\xBB\xBF"
            "1\r\n"
            "00:00:02,000 --> 00:00:05,000 X1:10 Y1:20\r\n"
            "<i>Hello</i> <b>world</b>\r\n"
            "Second line\r\n"
            "\r\n"
            "2\r\n"
            "00:00:08.500 --> 00:00:10.500\r\n"
            "<font color='#ff0000'>Signal Cult</font>\r\n";
        const auto doc = parseAuto(srt, "demo.srt");
        assert(doc.format == Format::Srt && doc.hasTimestamps);
        assert(doc.items.size() == 2);
        assert(near(doc.items[0].startSec, 2.0) && near(doc.items[0].endSec, 5.0));
        assert(doc.items[0].text == "Hello world\nSecond line");
        assert(near(doc.items[1].startSec, 8.5) && near(doc.items[1].endSec, 10.5));
        assert(doc.items[1].text == "Signal Cult");

        // Gap between 5.0 and 8.5 returns inactive
        assert(cueAtTime(doc, 6.0).index == -1);
        assert(!cueAtTime(doc, 11.0).active);
        auto mid = cueAtTime(doc, 9.5);
        assert(mid.index == 1 && near(mid.progress, 0.5));
    }

    // 3. Plain text fallback
    {
        const auto doc = parseAuto("Line one\n\nLine two\r\nLine three", "notes.txt");
        assert(doc.format == Format::Plain && !doc.hasTimestamps);
        assert(doc.items.size() == 3 && doc.items[1].text == "Line two");
    }

    // 4. UTF-8 sanitization removes NUL and replaces invalid bytes
    {
        bool san = false;
        const std::string bad = std::string("OK") + '\0' + char(0xFF) + "!";
        const std::string clean = sanitizeUtf8(bad, san);
        assert(san && clean == "OK?!");
    }

    // 5. Formatting
    assert(formatTime(72.44) == "01:12.4");
    assert(formatTime(-1.0) == "--:--.-");

    std::cout << "PASS: TextCue LRC/SRT parser unit tests" << std::endl;
    return 0;
}

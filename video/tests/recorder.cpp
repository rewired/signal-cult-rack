// Compile as a standalone test to exercise the internal FFmpeg pipe as well.
#include <filesystem>
#include <iostream>
#include "media_ffmpeg.cpp"
#include "recording.hpp"

using namespace video;

static bool waitFor(Recording& rec, uint64_t frames) {
	const auto deadline = GetTickCount64() + 10000;
	while (GetTickCount64() < deadline) {
		const auto state = rec.snapshot();
		if (state.phase == Recording::Phase::Error)
			return false;
		if (frames ? state.frames >= frames : state.phase == Recording::Phase::Saved)
			return true;
		Sleep(2);
	}
	return false;
}

static bool capture(Recording& rec, bool overflow) {
	const auto file = overflow ? "over.mkv" : "normal.mkv";
	rec.arm(std::filesystem::absolute(file).u8string(), 10, FrameRate{24});
	rec.begin({64, 64}, 48000);
	auto frame = [&](int slot) {
		if (rec.wantsFrame(slot))
			rec.submit(slot, std::vector<uint16_t>(64 * 64 * 4, 32768));
	};
	frame(0);
	if (!waitFor(rec, 1))
		return false;

	// Hold back video long enough to cross the audio queue limit on take two.
	const int seconds = overflow ? 6 : 5;
	for (int i = 0; i < seconds * 48000; ++i)
		rec.pushAudio(.1f, -.1f);
	frame(seconds * 24);
	if (!waitFor(rec, seconds * 24 + 1))
		return false;
	for (int i = 0; i < 48000; ++i)
		rec.pushAudio(.6f, -.6f);
	frame((seconds + 1) * 24 - 1);
	rec.stop();
	if (!waitFor(rec, 0))
		return false;
	const auto state = rec.snapshot();
	std::cout << file << " " << state.frames << " frames " << state.message << "\n";
	return state.frames == uint64_t(seconds + 1) * 24
		&& state.message == (overflow ? "Audio gap: silence inserted" : "");
}

int main(int argc, char** argv) {
	if (argc > 1) {
		Sleep(5000); // Deliberately leave stdin unread.
		return 0;
	}
	{
		Process stalled;
		if (!stalled.start(std::filesystem::absolute(argv[0]), {L"--stall"}, true))
			return 1;
		std::vector<char> data(4 << 20);
		const auto start = GetTickCount64();
		if (stalled.write(data.data(), data.size(), nullptr, 250) || GetTickCount64() - start > 3000)
			return 2;
	}
	Recording rec;
	return capture(rec, false) && capture(rec, true) ? 0 : 3;
}

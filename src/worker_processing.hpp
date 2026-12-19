// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge_protocol.hpp"
#include "pluginterfaces/vst/ivstevents.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>

namespace worker {

// VST3 state calls and processing share plugin state. Only the audio thread
// takes lockAudio(), so its only possible contender is the capture thread.
class ProcessingGate {
	using Clock = std::chrono::steady_clock;
	bridge::Shared& shared;
	std::mutex mutex;

	static void record(Clock::time_point start, volatile LONG& last, volatile LONG& peak) {
		const auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
		const LONG elapsed = static_cast<LONG>(std::min<int64_t>(us, INT32_MAX));
		bridge::publish(last, elapsed);
		if (elapsed > bridge::read(peak))
			bridge::publish(peak, elapsed);
	}

public:
	explicit ProcessingGate(bridge::Shared& memory) : shared(memory) {}

	std::unique_lock<std::mutex> lockAudio() {
		std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
		if (!lock.owns_lock()) {
			const auto start = Clock::now();
			InterlockedIncrement(&shared.captureWaitEvents);
			lock.lock();
			record(start, shared.lastAudioWaitUs, shared.maxAudioWaitUs);
		}
		return lock;
	}

	template<class Processor>
	void render(bridge::Slot& slot, Processor& processor) {
		{
			auto lock = lockAudio();
			processor.process(slot);
		}
		// Only the client knows whether a playback deadline was missed.
		bridge::publish(slot.state, bridge::done);
		// Single writer. Only differences between observations matter.
		bridge::publish(shared.completedBlocks, static_cast<LONG>(uint32_t(bridge::read(shared.completedBlocks)) + 1u));
	}

	template<class Save>
	bool capture(Save save) {
		std::lock_guard<std::mutex> lock(mutex);
		const auto start = Clock::now();
		bool saved = false;
		try {
			saved = save();
		}
		catch (...) {
			saved = false;
		}
		record(start, shared.lastStateCaptureUs, shared.maxStateCaptureUs);
		return saved;
	}
};

class NoteEvents {
	std::array<int, bridge::voices> playingNotes{};
	std::array<int32_t, bridge::voices> playingNoteIds{};
	int32_t nextNoteId = 1;

public:
	NoteEvents() {
		playingNotes.fill(-1);
		playingNoteIds.fill(-1);
	}

	template<class List>
	void append(const bridge::Slot& block, int frames, int noteInput, List& events) {
		using namespace Steinberg;
		using namespace Steinberg::Vst;
		if (block.resetNotes) {
			for (int voice = 0; voice < bridge::voices; ++voice) {
				if (playingNotes[voice] < 0)
					continue;
				Event off{};
				off.busIndex = noteInput;
				off.type = Event::kNoteOffEvent;
				off.noteOff.pitch = static_cast<int16>(playingNotes[voice]);
				off.noteOff.noteId = playingNoteIds[voice];
				events.addEvent(off);
				playingNotes[voice] = -1;
				playingNoteIds[voice] = -1;
			}
		}
		for (unsigned i = 0; i < std::min(block.noteCount, uint32_t(bridge::maxNotes)); ++i) {
			const auto& note = block.notes[i];
			if (note.voice >= bridge::voices || note.offset >= frames)
				continue;
			Event event{};
			event.busIndex = noteInput;
			event.sampleOffset = note.offset;
			event.flags = Event::kIsLive;
			if (note.on) {
				const int32 noteId = nextNoteId;
				nextNoteId = nextNoteId == INT32_MAX ? 1 : nextNoteId + 1;
				playingNotes[note.voice] = note.pitch;
				playingNoteIds[note.voice] = noteId;
				event.type = Event::kNoteOnEvent;
				event.noteOn.pitch = note.pitch;
				event.noteOn.velocity = note.velocity;
				event.noteOn.noteId = noteId;
			}
			else {
				event.type = Event::kNoteOffEvent;
				event.noteOff.pitch = note.pitch;
				event.noteOff.noteId = playingNoteIds[note.voice] >= 0 ? playingNoteIds[note.voice] : note.voice;
				playingNotes[note.voice] = -1;
				playingNoteIds[note.voice] = -1;
			}
			events.addEvent(event);
		}
	}
};

} // namespace worker

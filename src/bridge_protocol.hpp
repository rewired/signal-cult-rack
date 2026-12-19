// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdint>
#include <cstddef>

namespace bridge {

constexpr int smallestBlockSize = 128;
constexpr int blockSize = 512;
constexpr int minimumLead = 1;
constexpr int maximumLead = 20;
constexpr int slotCount = maximumLead + 4;
constexpr int voices = 16;
constexpr size_t maxStateBytes = 32 * 1024 * 1024;
constexpr size_t classIdLength = 32;
constexpr int maxNotes = 512;
constexpr int hostCvInputs = 6;
constexpr int sidecarCvInputs = 8;
constexpr int maxSidecars = 16;
constexpr int maxExtraAudio = 32;
constexpr int maxControls = hostCvInputs + sidecarCvInputs * maxSidecars;
constexpr uint32_t maxParameters = 4096;
constexpr wchar_t protocolVersion[] = L"cv10";
constexpr char groupSeparator = '\x1f';

enum SlotState : LONG { freeSlot, ready, done };
enum Status : LONG { starting, warmingUp, running, failed };
enum EditorStatus : LONG { editorClosed, editorOpen, editorUnavailable };

constexpr LONG64 learnIdle = 0;
constexpr LONG64 learnArmed = 1;
constexpr LONG64 learnedParameter = 1LL << 32;

struct Note {
	uint16_t offset;
	uint8_t voice;
	uint8_t pitch;
	float velocity;
	bool on;
};

struct Transport {
	double tempo = 120.;
	double quarters = 0.;
	int64_t sample = 0;
};

struct Control {
	uint32_t id;
	float value;
};

struct ParameterInfo {
	uint32_t id;
	char title[385]; // UTF-8 conversion of VST3 String128.
	char group[1024]; // VST3 unit path, separated by groupSeparator.
};

struct ParameterCatalog {
	char classId[classIdLength + 1];
	uint32_t count;
	ParameterInfo entries[maxParameters];
};

struct AudioOutput {
	int32_t bus;
	int32_t channel;
	int32_t channels;
	char title[385];
};

struct AudioCatalog {
	char classId[classIdLength + 1];
	uint32_t count;
	AudioOutput entries[maxExtraAudio];
};

struct alignas(64) Slot {
	volatile LONG state;
	uint64_t sequence;
	uint32_t noteCount;
	bool resetNotes;
	Transport transport;
	uint32_t controlCount;
	Control controls[maxControls];
	Note notes[maxNotes];
	float in[2][blockSize];
	float out[2 + maxExtraAudio][blockSize];
};

enum CaptureStatus : LONG { captureIdle, capturePending, captureComplete, captureFailed };

struct StateBuffer {
	volatile LONG capture;
	uint32_t componentSize;
	uint32_t controllerSize;
	char classId[classIdLength + 1];
	uint8_t bytes[maxStateBytes];
};

enum MainPhase : LONG { pumping, openingEditor, syncingEditor, dispatching, saving };

struct Shared {
	alignas(64) volatile LONG status;
	volatile LONG workerPid;
	alignas(64) volatile LONG editorStatus;
	volatile LONG mainPhase;
	volatile LONG mainTick;
	alignas(64) volatile LONG completedBlocks;
	alignas(64) volatile LONG64 learn;
	alignas(64) volatile LONG workerSleeping;
	alignas(64) double sampleRate;
	int framesPerBlock;
	uint32_t outputBuses;
	volatile LONG lastStateCaptureUs;
	volatile LONG maxStateCaptureUs;
	volatile LONG captureWaitEvents;
	volatile LONG lastAudioWaitUs;
	volatile LONG maxAudioWaitUs;
	char message[512];
	ParameterCatalog parameters;
	AudioCatalog audioOutputs;
	Slot slots[slotCount];
	StateBuffer state;
};

inline LONG64 learnStatus(Shared& shared) {
	return __atomic_load_n(&shared.learn, __ATOMIC_ACQUIRE);
}

inline LONG read(volatile LONG& state) {
	return __atomic_load_n(&state, __ATOMIC_ACQUIRE);
}

inline void publish(volatile LONG& state, LONG value) {
	__atomic_store_n(&state, value, __ATOMIC_RELEASE);
}

} // namespace bridge

// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "bridge_protocol.hpp"
#include <objbase.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace bridge {

struct PluginState {
	std::string classId;
	std::vector<uint8_t> component;
	std::vector<uint8_t> controller;
};

struct ParameterList {
	struct Entry {
		uint32_t id;
		std::string title;
		std::string group;
	};
	std::string classId;
	std::vector<Entry> entries;
};

struct AudioPlayback {
	uint64_t generation = 0;
	AudioCatalog catalog{};
	float out[2 + maxExtraAudio][blockSize]{};
};

class Client {
	friend struct ClientFixture;
	std::mutex mutex;
	std::mutex lifecycleMutex;
	HANDLE job = nullptr;
	HANDLE process = nullptr;
	HANDLE processWait = nullptr;
	HANDLE mapping = nullptr;
	HANDLE wake = nullptr;
	HANDLE editorWake = nullptr;
	HANDLE stateRequest = nullptr;
	HANDLE stateResponse = nullptr;
	HANDLE shutdown = nullptr;
	Shared* shared = nullptr;
	std::shared_ptr<const ParameterList> catalogCache;
	std::shared_ptr<const AudioCatalog> audioCatalogCache;
	uint64_t sequence = 0;
	uint64_t generation = 0;
	size_t submitIndex = 0;
	size_t releaseIndex = 0;
	uint64_t nextPlayback = 0;
	int lead = minimumLead;
	unsigned missedInWindow = 0;
	unsigned windowBlocks = 0;
	bool hadOutput = false;
	// Only lifecycleMutex users sample progress. No clocks on Rack's audio thread.
	bool awaitingResponse = false;
	bool trackingAudio = false;
	DWORD audioSince = 0;
	LONG lastCompleted = 0;

	const char* stalled(DWORD now) {
		const LONG completed = read(shared->completedBlocks);
		bool pending = false;
		for (auto& slot : shared->slots)
			pending |= read(slot.state) == ready;
		if (!trackingAudio || completed != lastCompleted)
			audioSince = now;
		trackingAudio = pending;
		lastCompleted = completed;
		const DWORD tick = static_cast<DWORD>(read(shared->mainTick));
		// The worker can update the tick just after our sample.
		const DWORD age = now - tick;
		if (pending && now - audioSince >= 2000)
			return "Worker audio stalled";
		if (tick && age >= 2000 && age < 0x80000000u) {
			switch (read(shared->mainPhase)) {
				case saving: return "Worker save stalled";
				case openingEditor: return "Editor open stalled";
				case syncingEditor: return "Editor sync stalled";
				default: return "Worker UI stalled";
			}
		}
		return nullptr;
	}
	std::atomic<bool> processAlive{false};
	std::atomic<unsigned> lateBlocks{0};
	std::atomic<int> bufferLead{minimumLead};
	std::atomic<int> blockFrames{smallestBlockSize};
	double sampleRate = 0;
	std::string lastStatus = "No plugin loaded";
	static inline std::atomic<uint64_t> nextGeneration{0};

	static void CALLBACK onProcessExit(PVOID context, BOOLEAN) {
		static_cast<std::atomic<bool>*>(context)->store(false, std::memory_order_release);
	}

	static void closeHandle(HANDLE& handle) {
		if (handle)
			CloseHandle(handle);
		handle = nullptr;
	}

	static std::wstring quoteArg(const std::wstring& arg) {
		std::wstring out = L"\"";
		size_t backslashes = 0;
		for (wchar_t ch : arg) {
			if (ch == L'\\') {
				++backslashes;
			}
			else if (ch == L'"') {
				out.append(backslashes * 2 + 1, L'\\');
				out.push_back(L'"');
				backslashes = 0;
			}
			else {
				if (backslashes) {
					out.append(backslashes, L'\\');
					backslashes = 0;
				}
				out.push_back(ch);
			}
		}
		if (backslashes)
			out.append(backslashes * 2, L'\\');
		out.push_back(L'"');
		return out;
	}

	static std::string boundedString(const char* src, size_t maxLen) {
		return std::string(src, strnlen(src, maxLen));
	}

	void closeSession() {
		catalogCache.reset();
		audioCatalogCache.reset();
		generation = ++nextGeneration;
		awaitingResponse = trackingAudio = false;
		sequence = 0;
		submitIndex = releaseIndex = 0;
		nextPlayback = 0;
		lead = minimumLead;
		missedInWindow = windowBlocks = 0;
		hadOutput = false;
		lateBlocks.store(0, std::memory_order_relaxed);
		bufferLead.store(minimumLead, std::memory_order_relaxed);
		blockFrames.store(smallestBlockSize, std::memory_order_relaxed);
		if (shutdown && process) {
			SetEvent(shutdown);
			if (wake)
				SetEvent(wake);
			WaitForSingleObject(process, 500);
		}
		if (processWait) {
			UnregisterWaitEx(processWait, INVALID_HANDLE_VALUE);
			processWait = nullptr;
		}
		processAlive.store(false, std::memory_order_release);
		closeHandle(job);
		closeHandle(process);
		closeHandle(wake);
		closeHandle(editorWake);
		closeHandle(stateRequest);
		closeHandle(stateResponse);
		closeHandle(shutdown);
		if (shared)
			UnmapViewOfFile(shared);
		shared = nullptr;
		closeHandle(mapping);
	}

	bool launchFailed(const std::string& stage) {
		const auto code = GetLastError();
		closeSession();
		lastStatus = stage + " (Windows " + std::to_string(code) + ")";
		return false;
	}

public:
	struct Transfer {
		uint64_t generation;
		bool running;
		bool output;
		bool submitted;
	};

	Client() = default;
	Client(const Client&) = delete;
	Client& operator=(const Client&) = delete;
	Client(Client&&) = delete;
	Client& operator=(Client&&) = delete;
	~Client() { closeSession(); }

	int framesPerBlock() const {
		return blockFrames.load(std::memory_order_relaxed);
	}

	bool open(const std::string& executable, const std::string& plugin, double rate, int rackBlockFrames = 0, const PluginState& saved = {}) {
		return openWithMonitor(executable, plugin, rate, rackBlockFrames, saved, RegisterWaitForSingleObject);
	}

private:
	bool openWithMonitor(const std::string& executable, const std::string& plugin, double rate, int rackBlockFrames,
			const PluginState& saved, decltype(&RegisterWaitForSingleObject) monitor) {
		std::scoped_lock guard(lifecycleMutex, mutex);
		closeSession();
		GUID id{};
		if (FAILED(CoCreateGuid(&id))) {
			lastStatus = "Could not create session ID";
			return false;
		}
		wchar_t guid[40]{};
		StringFromGUID2(id, guid, 40);
		const std::wstring name = std::wstring(L"Local\\SignalCult-Patchport-") + guid;
		const std::wstring eventName = name + L"-wake";
		mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), name.c_str());
		if (!mapping)
			return launchFailed("Could not allocate plugin shared memory");
		shared = static_cast<Shared*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
		wake = CreateEventW(nullptr, FALSE, FALSE, eventName.c_str());
		editorWake = CreateEventW(nullptr, FALSE, FALSE, (eventName + L"-editor").c_str());
		stateRequest = CreateEventW(nullptr, FALSE, FALSE, (eventName + L"-state-request").c_str());
		stateResponse = CreateEventW(nullptr, FALSE, FALSE, (eventName + L"-state-response").c_str());
		shutdown = CreateEventW(nullptr, TRUE, FALSE, (eventName + L"-shutdown").c_str());
		if (!shared || !wake || !editorWake || !stateRequest || !stateResponse || !shutdown)
			return launchFailed("Could not create plugin communication channel");

		auto& state = shared->state;
		if (saved.classId.size() > classIdLength || saved.component.size() > maxStateBytes ||
				saved.controller.size() > maxStateBytes - saved.component.size()) {
			closeSession();
			lastStatus = "Saved VST3 state is too large";
			return false;
		}
		state.componentSize = static_cast<uint32_t>(saved.component.size());
		state.controllerSize = static_cast<uint32_t>(saved.controller.size());
		std::copy(saved.classId.begin(), saved.classId.end(), state.classId);
		std::copy(saved.component.begin(), saved.component.end(), state.bytes);
		std::copy(saved.controller.begin(), saved.controller.end(), state.bytes + state.componentSize);
		int frames = smallestBlockSize;
		while (frames < blockSize && frames * 2 <= rackBlockFrames)
			frames *= 2;
		shared->sampleRate = rate;
		shared->framesPerBlock = frames;
		blockFrames.store(frames, std::memory_order_relaxed);
		lead = std::max(minimumLead, (512 + frames - 1) / frames - 1);
		bufferLead.store(lead, std::memory_order_relaxed);
		job = CreateJobObjectW(nullptr, nullptr);
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
			return launchFailed("Could not create plugin process group");

		const auto program = std::filesystem::u8path(executable).wstring();
		const auto path = std::filesystem::u8path(plugin).wstring();
		std::wstring command = quoteArg(program) + L" " + quoteArg(name) + L" " + quoteArg(eventName) +
			L" " + quoteArg(path) + L" " + protocolVersion;
		STARTUPINFOW startup{};
		startup.cb = sizeof(startup);
		PROCESS_INFORMATION info{};
		if (!CreateProcessW(program.c_str(), &command[0], nullptr, nullptr, FALSE,
				CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info))
			return launchFailed("Could not launch VST3 worker");
		process = info.hProcess;
		publish(shared->workerPid, static_cast<LONG>(info.dwProcessId));
		const bool assigned = AssignProcessToJobObject(job, process);
		const bool resumed = assigned && ResumeThread(info.hThread) != static_cast<DWORD>(-1);
		if (!resumed)
			TerminateProcess(process, 1);
		CloseHandle(info.hThread);
		if (!resumed)
			return launchFailed("Could not start worker in its process group");
		processAlive.store(true, std::memory_order_release);
		if (!monitor(&processWait, process, onProcessExit, &processAlive, INFINITE, WT_EXECUTEONLYONCE)) {
			processWait = nullptr;
			return launchFailed("Could not monitor worker process");
		}

		sampleRate = rate;
		lastStatus = "Starting VST3 worker";
		return true;
	}

public:
	void close() {
		std::scoped_lock guard(lifecycleMutex, mutex);
		closeSession();
		lastStatus = "No plugin loaded";
	}

	bool canOpenEditor() {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		return hasLivePlugin();
	}

	bool captureState(PluginState& saved) {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		if (!hasLivePlugin())
			return false;

		auto& state = shared->state;
		// Only one request may own the buffer. Drain a late signal before
		// asking for a fresh snapshot, never reuse its potentially stale bytes.
		if (awaitingResponse) {
			if (WaitForSingleObject(stateResponse, 0) != WAIT_OBJECT_0)
				return false;
			awaitingResponse = false;
		}
		if (read(shared->status) == running && stalled(GetTickCount()))
			return false;
		ResetEvent(stateResponse);
		publish(state.capture, capturePending);
		if (!SetEvent(stateRequest)) {
			publish(state.capture, captureIdle);
			return false;
		}
		const HANDLE completion[] = {stateResponse, process};
		if (WaitForMultipleObjects(2, completion, FALSE, 1500) != WAIT_OBJECT_0) {
			awaitingResponse = true;
			return false;
		}
		if (read(state.capture) != captureComplete)
			return false;

		const size_t componentBytes = state.componentSize;
		const size_t controllerBytes = state.controllerSize;
		if (componentBytes > maxStateBytes || controllerBytes > maxStateBytes - componentBytes ||
				state.classId[classIdLength])
			return false;
		saved.classId = boundedString(state.classId, classIdLength);
		saved.component.assign(state.bytes, state.bytes + componentBytes);
		saved.controller.assign(state.bytes + componentBytes, state.bytes + componentBytes + controllerBytes);
		return true;
	}

private:
	bool hasLivePlugin() {
		if (!shared)
			return false;
		if (!process || WaitForSingleObject(process, 0) != WAIT_TIMEOUT) {
			processAlive.store(false, std::memory_order_release);
			return false;
		}
		const auto state = read(shared->status);
		return state == warmingUp || state == running;
	}

public:
	std::shared_ptr<const ParameterList> parameters() {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		if (!hasLivePlugin())
			return {};
		if (catalogCache)
			return catalogCache;
		const auto& catalog = shared->parameters;
		auto list = std::make_shared<ParameterList>();
		list->classId = boundedString(catalog.classId, classIdLength);
		list->entries.reserve(std::min(maxParameters, catalog.count));
		for (uint32_t i = 0; i < std::min(maxParameters, catalog.count); ++i) {
			const auto& item = catalog.entries[i];
			list->entries.push_back({item.id, std::string(item.title, strnlen(item.title, sizeof(item.title))),
				std::string(item.group, strnlen(item.group, sizeof(item.group)))});
		}
		catalogCache = std::move(list);
		return catalogCache;
	}

	void openEditor() {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		if (hasLivePlugin()) {
			AllowSetForegroundWindow(GetProcessId(process));
			SetEvent(editorWake);
		}
	}

	std::shared_ptr<const AudioCatalog> audioOutputs() {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		if (!hasLivePlugin())
			return {};
		if (!audioCatalogCache) {
			auto copy = std::make_shared<AudioCatalog>(shared->audioOutputs);
			copy->classId[classIdLength] = '\0';
			copy->count = std::min<uint32_t>(copy->count, maxExtraAudio);
			for (uint32_t i = 0; i < copy->count; ++i)
				copy->entries[i].title[sizeof(copy->entries[i].title) - 1] = '\0';
			audioCatalogCache = std::move(copy);
		}
		return audioCatalogCache;
	}

	bool setParameterLearn(bool armed) {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		if (!shared)
			return false;
		if (!armed) {
			InterlockedExchange64(&shared->learn, learnIdle);
			return true;
		}
		if (!hasLivePlugin() || read(shared->editorStatus) == editorUnavailable)
			return false;
		InterlockedExchange64(&shared->learn, learnArmed);
		AllowSetForegroundWindow(GetProcessId(process));
		if (SetEvent(editorWake))
			return true;
		InterlockedExchange64(&shared->learn, learnIdle);
		return false;
	}

	LONG64 parameterLearnStatus() {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		return hasLivePlugin() ? learnStatus(*shared) : learnIdle;
	}

	std::string captureDiagnostics() {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		if (!shared || read(shared->status) != running)
			return {};
		return "State save (last/peak): " + std::to_string(read(shared->lastStateCaptureUs)) +
			"/" + std::to_string(read(shared->maxStateCaptureUs)) + " us | Audio waits: " +
			std::to_string(read(shared->captureWaitEvents)) + " (last/peak: " +
			std::to_string(read(shared->lastAudioWaitUs)) + "/" +
			std::to_string(read(shared->maxAudioWaitUs)) + " us)";
	}

	std::string status(bool compact = false, const std::string& saveWarning = {}) {
		std::lock_guard<std::mutex> guard(lifecycleMutex);
		if (shared && read(shared->status) == failed)
			return compact ? "Load failed (see menu)" : boundedString(shared->message, sizeof(shared->message));
		if (process && WaitForSingleObject(process, 0) == WAIT_OBJECT_0) {
			processAlive.store(false, std::memory_order_release);
			return compact ? "Worker stopped" : "VST3 worker stopped";
		}
		if (shared && read(shared->status) == warmingUp)
			return compact ? "Preparing audio" : boundedString(shared->message, sizeof(shared->message)) + " / Preparing audio";
		if (shared && read(shared->status) == running) {
			if (const char* problem = stalled(GetTickCount()))
				return problem;
			if (awaitingResponse && read(shared->state.capture) == capturePending)
				return "Worker save timed out";
			if (!saveWarning.empty())
				return saveWarning;
			if (compact && read(shared->editorStatus) == editorUnavailable)
				return "Editor unavailable";
			if (compact)
				return boundedString(shared->message, sizeof(shared->message));
			return boundedString(shared->message, sizeof(shared->message)) + " / " + std::to_string(shared->outputBuses) +
				" audio bus(es) / " + std::to_string((bufferLead.load(std::memory_order_relaxed) + 1) * framesPerBlock()) +
				" buffered samples / " + std::to_string(lateBlocks.load(std::memory_order_relaxed)) + " late blocks";
		}
		if (compact && lastStatus == "No plugin loaded")
			return "No plugin / Audio thru";
		if (compact && lastStatus == "Starting VST3 worker")
			return "Loading VST3…";
		return lastStatus;
	}

	template <class FillControls>
	Transfer transfer(const float (&input)[2][blockSize], AudioPlayback& output,
			const Note* notes, uint32_t noteCount, uint64_t audioGeneration, bool wasRunning, double rate,
			const Transport& transport, int rackBlockFrames, int frames, FillControls fillControls,
			bool forceNoteReset = false) {
		std::unique_lock<std::mutex> guard(mutex, std::try_to_lock);
		if (!guard.owns_lock())
			return {audioGeneration, false, false, false};
		if (!shared || sampleRate != rate || frames != shared->framesPerBlock || read(shared->status) != running ||
				!processAlive.load(std::memory_order_acquire))
			return {generation, false, false, false};

		// Rack can generate an entire device buffer before the worker gets
		// a timeslice. Keep at least one callback's worth of extra lead.
		const int callbackBlocks = rackBlockFrames > 0 ? 1 + (rackBlockFrames - 1) / frames : 1;
		const int callbackLead = std::min(maximumLead, callbackBlocks + 1);
		lead = std::max(lead, callbackLead);
		const int leadLimit = std::min(maximumLead, callbackLead + std::max(2, 1024 / frames));

		const uint64_t current = sequence++;
		bool received = false;
		// A cold first process() may need an extra callback. Keep block
		// zero (including note attacks) until the normal lead budget runs out.
		if (!nextPlayback && current == static_cast<uint64_t>(lead) && lead < leadLimit &&
				read(shared->slots[releaseIndex].state) == ready)
			++lead;
		if (current >= static_cast<uint64_t>(lead)) {
			const uint64_t expected = current - lead;
			if (expected >= nextPlayback) {
				// Retire completed blocks in submission order. A block that
				// missed its playback deadline is never used for a later one.
				for (;;) {
					auto& slot = shared->slots[releaseIndex];
					if (read(slot.state) != done || slot.sequence > expected)
						break;
					if (slot.sequence == expected) {
						if (output.generation != generation) {
							output.generation = generation;
							output.catalog = shared->audioOutputs;
							output.catalog.classId[classIdLength] = '\0';
							output.catalog.count = std::min<uint32_t>(output.catalog.count, maxExtraAudio);
							for (uint32_t i = 0; i < output.catalog.count; ++i)
								output.catalog.entries[i].title[sizeof(output.catalog.entries[i].title) - 1] = '\0';
						}
						const uint32_t channelCount = 2 + std::min<uint32_t>(output.catalog.count, maxExtraAudio);
						for (uint32_t channel = 0; channel < channelCount; ++channel)
							std::memcpy(output.out[channel], slot.out[channel], frames * sizeof(float));
						if (!hadOutput) {
							const int fade = std::min(32, frames);
							const float invFade = 1.f / float(fade);
							for (uint32_t channel = 0; channel < channelCount; ++channel)
								for (int s = 0; s < fade; ++s)
									output.out[channel][s] *= float(s + 1) * invFade;
						}
						received = true;
					}
					publish(slot.state, freeSlot);
					releaseIndex = (releaseIndex + 1) % slotCount;
				}

				nextPlayback = expected + 1;
				if (!received) {
					lateBlocks.fetch_add(1, std::memory_order_relaxed);
					++missedInWindow;
				}
				if (++windowBlocks == 32 || missedInWindow == 3) {
					if (missedInWindow == 3 && lead < leadLimit)
						++lead;
					missedInWindow = windowBlocks = 0;
				}
			}
		}
		hadOutput = received;
		bufferLead.store(lead, std::memory_order_relaxed);

		auto& slot = shared->slots[submitIndex];
		if (read(slot.state) != freeSlot)
			return {generation, true, received, false};

		slot.sequence = current;
		slot.transport = transport;
		slot.controlCount = 0;
		if (shared->parameters.count)
			fillControls(slot, std::string_view(shared->parameters.classId, strnlen(shared->parameters.classId, classIdLength)));
		slot.resetNotes = forceNoteReset || !wasRunning || generation != audioGeneration;
		slot.noteCount = (generation == audioGeneration && notes) ? std::min(noteCount, uint32_t(maxNotes)) : 0;
		if (slot.noteCount)
			std::memcpy(slot.notes, notes, slot.noteCount * sizeof(Note));
		for (int channel = 0; channel < 2; ++channel)
			std::memcpy(slot.in[channel], input[channel], frames * sizeof(float));
		publish(slot.state, ready);
		submitIndex = (submitIndex + 1) % slotCount;
		MemoryBarrier();
		if (read(shared->workerSleeping) != 0)
			SetEvent(wake);
		return {generation, true, received, true};
	}
};

} // namespace bridge

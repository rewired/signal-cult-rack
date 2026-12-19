// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bridge_protocol.hpp"
#include "vst_editor.hpp"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/connectionproxy.h"
#include <thread>
#include <chrono>
#include <mutex>
#include <cstring>
#include <ole2.h>
#include <avrt.h>
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace worker {
IMPLEMENT_FUNKNOWN_METHODS(ParameterEdits, Steinberg::Vst::IComponentHandler, Steinberg::Vst::IComponentHandler::iid)
IMPLEMENT_FUNKNOWN_METHODS(EditorWindow, Steinberg::IPlugFrame, Steinberg::IPlugFrame::iid)
}

namespace {

using namespace Steinberg;
using namespace Steinberg::Vst;

class Processor {
	IPtr<HostApplication> host = owned(new HostApplication);
	VST3::Hosting::Module::Ptr library;
	IPtr<IComponent> component;
	FUnknownPtr<IAudioProcessor> audio;
	IPtr<IEditController> controller;
	IPtr<ConnectionProxy> componentConnection;
	IPtr<ConnectionProxy> controllerConnection;
	IPtr<worker::ParameterEdits> edits = owned(new worker::ParameterEdits);
	bool separateController = false;
	HostProcessData data;
	ProcessContext context{};
	EventList events{bridge::maxNotes + bridge::voices};
	std::array<int, bridge::voices> playingNotes{};
	std::array<int32, bridge::voices> playingNoteIds{};
	int32 nextNoteId = 1;
	EventList outputEvents{256};
	std::string name;
	std::string classId;
	int mainInput = -1;
	int mainOutput = -1;
	int noteInput = -1;
	bridge::AudioCatalog extraOutputs{};
	std::vector<int> activeOutputs;
	int frames = bridge::smallestBlockSize;
	bool initialized = false;
	bool active = false;
	bool processing = false;

	static void require(tresult result, const char* message) {
		if (result != kResultOk && result != kNotImplemented)
			throw std::runtime_error(message);
	}

	int mainBus(MediaType media, BusDirection direction) {
		for (int i = 0; i < component->getBusCount(media, direction); ++i) {
			BusInfo bus{};
			if (component->getBusInfo(media, direction, i, bus) == kResultOk &&
					bus.busType == kMain && bus.channelCount > 0) {
				require(component->activateBus(media, direction, i, true), "Cannot activate main plugin bus");
				return i;
			}
		}
		return -1;
	}

	void activateExtraOutputs() {
		std::snprintf(extraOutputs.classId, sizeof(extraOutputs.classId), "%s", classId.c_str());
		activeOutputs.push_back(mainOutput);
		for (int i = 0; i < component->getBusCount(kAudio, kOutput) && extraOutputs.count < bridge::maxExtraAudio; ++i) {
			BusInfo bus{};
			if (i == mainOutput || component->getBusInfo(kAudio, kOutput, i, bus) != kResultOk ||
					bus.channelCount <= 0 || (bus.flags & BusInfo::kIsControlVoltage))
				continue;
			const auto result = component->activateBus(kAudio, kOutput, i, true);
			if (result != kResultOk && result != kNotImplemented)
				continue;
			activeOutputs.push_back(i);
			bus.name[std::size(bus.name) - 1] = 0;
			const auto name = StringConvert::convert(bus.name);
			for (int channel = 0; channel < bus.channelCount && extraOutputs.count < bridge::maxExtraAudio; ++channel) {
				auto& entry = extraOutputs.entries[extraOutputs.count++];
				entry.bus = i;
				entry.channel = channel;
				entry.channels = bus.channelCount;
				std::snprintf(entry.title, sizeof(entry.title), "%s", name.c_str());
			}
		}
	}

public:
	~Processor() {
		if (processing)
			audio->setProcessing(false);
		if (active)
			component->setActive(false);
		if (controller)
			controller->setComponentHandler(nullptr);
		if (componentConnection)
			componentConnection->disconnect();
		if (controllerConnection)
			controllerConnection->disconnect();
		if (controller && separateController)
			controller->terminate();
		if (initialized)
			component->terminate();
	}

	void open(const std::string& path, double rate, int requestedFrames, const bridge::StateBuffer& saved,
			bridge::ParameterCatalog& catalog) {
		if (requestedFrames < bridge::smallestBlockSize || requestedFrames > bridge::blockSize)
			throw std::runtime_error("Invalid worker block size");
		frames = requestedFrames;
		if (saved.classId[bridge::classIdLength] || saved.componentSize > bridge::maxStateBytes ||
				saved.controllerSize > bridge::maxStateBytes - saved.componentSize)
			throw std::runtime_error("Invalid saved VST3 state");
		std::string error;
		library = VST3::Hosting::Module::create(path, error);
		if (!library)
			throw std::runtime_error(error.empty() ? "Could not load VST3 module" : error);
		playingNotes.fill(-1);
		playingNoteIds.fill(-1);
		const auto& factory = library->getFactory();
		factory.setHostContext(host.get());
		std::string initializationError = saved.classId[0] ? "Saved VST3 class is unavailable" : "No VST3 audio component found";
		for (const auto& entry : factory.classInfos()) {
			const auto id = entry.ID().toString();
			if (entry.category() != kVstAudioEffectClass || (saved.classId[0] && id != saved.classId))
				continue;
			name = entry.name();
			void* instance = nullptr;
			const auto created = factory.get()->createInstance(entry.ID().data(), IComponent::iid, &instance);
			if (created == kResultOk && instance)
				component = owned(static_cast<IComponent*>(instance));
			else {
				auto unknown = factory.createInstance<FUnknown>(entry.ID());
				component = FUnknownPtr<IComponent>(unknown.get());
			}
			if (!component) {
				initializationError = name + ": Could not create VST3 component (" + std::to_string(created) + ")";
				continue;
			}
			auto base = FUnknownPtr<IPluginBase>(component.get());
			const auto result = base ? base->initialize(host.get()) : component->initialize(host.get());
			if (result == kResultOk) {
				classId = id;
				break;
			}
			initializationError = name + ": VST3 initialize returned " + std::to_string(result);
			component = nullptr;
		}
		if (!component)
			throw std::runtime_error(initializationError);
		initialized = true;
		controller = FUnknownPtr<IEditController>(component.get());
		if (!controller) {
			TUID id{};
			if (component->getControllerClassId(id) == kResultOk) {
				controller = factory.createInstance<IEditController>(VST3::UID(id));
				if (controller && controller->initialize(host.get()) == kResultOk)
					separateController = true;
				else
					controller = nullptr;
			}
		}
		if (controller) {
			if (separateController) {
				FUnknownPtr<IConnectionPoint> processorPoint(component.get());
				FUnknownPtr<IConnectionPoint> controllerPoint(controller.get());
				if (processorPoint && controllerPoint) {
					componentConnection = owned(new ConnectionProxy(processorPoint.get()));
					controllerConnection = owned(new ConnectionProxy(controllerPoint.get()));
					componentConnection->connect(controllerPoint.get());
					controllerConnection->connect(processorPoint.get());
				}

			}
		}

		if (saved.componentSize) {
			MemoryStream state(const_cast<uint8_t*>(saved.bytes), saved.componentSize);
			if (component->setState(&state) != kResultOk)
				throw std::runtime_error("VST3 rejected saved processor state");
			if (controller) {
				state.seek(0, IBStream::kIBSeekSet, nullptr);
				require(controller->setComponentState(&state), "VST3 could not sync saved processor state");
			}
		}
		else if (separateController) {
			MemoryStream state;
			if (component->getState(&state) == kResultOk) {
				state.seek(0, IBStream::kIBSeekSet, nullptr);
				controller->setComponentState(&state);
			}
		}
		if (saved.controllerSize && controller) {
			MemoryStream state(const_cast<uint8_t*>(saved.bytes) + saved.componentSize, saved.controllerSize);
			require(controller->setState(&state), "VST3 rejected saved editor state");
		}
		std::snprintf(catalog.classId, sizeof(catalog.classId), "%s", classId.c_str());
		if (controller) {
			edits->prepare(*controller, catalog);
			controller->setComponentHandler(edits.get());
		}
		audio = FUnknownPtr<IAudioProcessor>(component.get());
		if (!audio || audio->canProcessSampleSize(kSample32) != kResultTrue)
			throw std::runtime_error("Plugin requires a different sample format");

		mainInput = mainBus(kAudio, kInput);
		mainOutput = mainBus(kAudio, kOutput);
		noteInput = mainBus(kEvent, kInput);
		mainBus(kEvent, kOutput);
		if (mainOutput < 0)
			throw std::runtime_error("Plugin has no main audio output");

		ProcessSetup setup{kRealtime, kSample32, frames, rate};
		require(audio->setupProcessing(setup), "Plugin rejected the audio block configuration");
		activateExtraOutputs();
		require(component->setActive(true), "Could not activate audio component");
		active = true;
		require(audio->setProcessing(true), "Could not start plugin audio processing");
		processing = true;
		data.prepare(*component, frames, kSample32);
		data.processMode = kRealtime;
		context.sampleRate = rate;
		context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid |
			ProcessContext::kProjectTimeMusicValid | ProcessContext::kTimeSigValid | ProcessContext::kBarPositionValid;
		context.timeSigNumerator = 4;
		context.timeSigDenominator = 4;
		data.processContext = &context;
		data.numSamples = frames;
		data.inputEvents = noteInput >= 0 ? &events : nullptr;
		data.outputEvents = &outputEvents;
		for (int i = 0; i < data.numInputs; ++i) {
			auto& bus = data.inputs[i];
			bus.silenceFlags = ~uint64(0);
			for (int channel = 0; channel < bus.numChannels; ++channel)
				std::fill_n(bus.channelBuffers32[channel], frames, 0.f);
		}
	}

	// This runs on the processing thread before the editor thread reads state.
	bool flushParameterEdits() {
		auto* changes = edits->take();
		if (!changes->getParameterCount())
			return true;
		ProcessData flush{};
		flush.processMode = kRealtime;
		flush.symbolicSampleSize = kSample32;
		flush.processContext = &context;
		flush.inputParameterChanges = changes;
		if (audio->process(flush) == kResultOk)
			return true;
		for (int32 i = 0; i < changes->getParameterCount(); ++i) {
			auto* queue = changes->getParameterData(i);
			int32 offset = 0;
			ParamValue value = 0.;
			if (queue && queue->getPoint(0, offset, value) == kResultOk)
				edits->queueEdit(queue->getParameterId(), value);
		}
		return false;
	}

	bool captureState(bridge::StateBuffer& saved) {
		MemoryStream processorState;
		MemoryStream editorState;
		const auto processorResult = component->getState(&processorState);
		const auto editorResult = separateController ? controller->getState(&editorState) : kNotImplemented;
		if ((processorResult != kResultOk && processorResult != kNotImplemented) ||
				(editorResult != kResultOk && editorResult != kNotImplemented))
			return false;

		const auto processorBytes = processorResult == kResultOk ? processorState.getSize() : 0;
		const auto editorBytes = editorResult == kResultOk ? editorState.getSize() : 0;
		if (processorBytes < 0 || editorBytes < 0 ||
				static_cast<uint64_t>(processorBytes) > bridge::maxStateBytes ||
				static_cast<uint64_t>(editorBytes) > bridge::maxStateBytes - processorBytes)
			return false;
		saved.componentSize = static_cast<uint32_t>(processorBytes);
		saved.controllerSize = static_cast<uint32_t>(editorBytes);
		if (processorBytes)
			std::memcpy(saved.bytes, processorState.getData(), saved.componentSize);
		if (editorBytes)
			std::memcpy(saved.bytes + saved.componentSize, editorState.getData(), saved.controllerSize);
		std::snprintf(saved.classId, sizeof(saved.classId), "%s", classId.c_str());
		return true;
	}

	IEditController* editController() const { return controller.get(); }
	void connectLearn(bridge::Shared& session) { edits->connectLearn(session); }
	void syncCvToEditor() {
		if (controller)
			edits->syncCvToEditor(*controller);
	}
	const std::string& title() const { return name; }
	uint32_t busCount() const { return data.numOutputs; }
	const bridge::AudioCatalog& audioOutputs() const { return extraOutputs; }

	void process(bridge::Slot& block) {
		context.tempo = block.transport.tempo;
		context.projectTimeMusic = block.transport.quarters;
		context.projectTimeSamples = block.transport.sample;
		context.barPositionMusic = 4. * std::floor(context.projectTimeMusic / 4.);
		if (mainInput >= 0) {
			auto& bus = data.inputs[mainInput];
			bus.silenceFlags = 0;
			for (int channel = 0; channel < std::min(2, bus.numChannels); ++channel)
				std::copy_n(block.in[channel], frames, bus.channelBuffers32[channel]);
		}

		events.clear();
		outputEvents.clear();
		if (noteInput >= 0) {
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
					const int32 noteId = nextNoteId++;
					if (nextNoteId <= 0)
						nextNoteId = 1;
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

		for (int index : activeOutputs) {
			auto& bus = data.outputs[index];
			bus.silenceFlags = 0;
			for (int channel = 0; channel < bus.numChannels; ++channel)
				std::fill_n(bus.channelBuffers32[channel], frames, 0.f);
		}
		data.inputParameterChanges = edits->take();
		edits->applyControls(block);
		const bool ok = audio->process(data) == kResultOk;
		const auto& bus = data.outputs[mainOutput];
		for (int channel = 0; channel < 2; ++channel) {
			const int source = std::min(channel, bus.numChannels - 1);
			if (ok && source >= 0)
				std::copy_n(bus.channelBuffers32[source], frames, block.out[channel]);
			else
				std::fill_n(block.out[channel], frames, 0.f);
		}
		for (uint32_t i = 0; i < extraOutputs.count; ++i) {
			const auto& entry = extraOutputs.entries[i];
			const auto& auxiliary = data.outputs[entry.bus];
			if (ok && entry.channel < auxiliary.numChannels)
				std::copy_n(auxiliary.channelBuffers32[entry.channel], frames, block.out[i + 2]);
			else
				std::fill_n(block.out[i + 2], frames, 0.f);
		}
	}
};

} // namespace

static std::string wideToUtf8(const wchar_t* wide) {
	if (!wide || !*wide)
		return {};
	const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
	if (bytes <= 1)
		return {};
	std::string out(static_cast<size_t>(bytes - 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), bytes, nullptr, nullptr);
	return out;
}

struct UniqueHandle {
	HANDLE handle = nullptr;
	explicit UniqueHandle(HANDLE h = nullptr) : handle(h) {}
	~UniqueHandle() { if (handle) CloseHandle(handle); }
	UniqueHandle(const UniqueHandle&) = delete;
	UniqueHandle& operator=(const UniqueHandle&) = delete;
	operator HANDLE() const { return handle; }
	explicit operator bool() const { return handle != nullptr; }
};

struct MappedView {
	bridge::Shared* ptr = nullptr;
	explicit MappedView(void* p = nullptr) : ptr(static_cast<bridge::Shared*>(p)) {}
	~MappedView() { if (ptr) UnmapViewOfFile(ptr); }
	MappedView(const MappedView&) = delete;
	MappedView& operator=(const MappedView&) = delete;
	bridge::Shared* get() const { return ptr; }
	bridge::Shared* operator->() const { return ptr; }
	bridge::Shared& operator*() const { return *ptr; }
	explicit operator bool() const { return ptr != nullptr; }
};

int wmain(int argc, wchar_t** argv) {
	if (argc != 5 || std::wcscmp(argv[4], bridge::protocolVersion) != 0)
		return 1;

	UniqueHandle mapping(OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, argv[1]));
	UniqueHandle wake(OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, argv[2]));
	const std::wstring eventName = argv[2];
	UniqueHandle editorWake(OpenEventW(SYNCHRONIZE, FALSE, (eventName + L"-editor").c_str()));
	UniqueHandle stateRequest(OpenEventW(SYNCHRONIZE, FALSE, (eventName + L"-state-request").c_str()));
	UniqueHandle stateResponse(OpenEventW(EVENT_MODIFY_STATE, FALSE, (eventName + L"-state-response").c_str()));
	UniqueHandle shutdown(OpenEventW(SYNCHRONIZE, FALSE, (eventName + L"-shutdown").c_str()));
	if (!mapping || !wake || !editorWake || !stateRequest || !stateResponse || !shutdown)
		return 2;
	MappedView shared(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(bridge::Shared)));
	if (!shared || static_cast<DWORD>(bridge::read(shared->workerPid)) != GetCurrentProcessId())
		return 2;

	const HRESULT ole = OleInitialize(nullptr);
	struct OleSession {
		HRESULT result;
		~OleSession() { if (SUCCEEDED(result)) OleUninitialize(); }
	} oleSession{ole};

	try {
		const double rate = shared->sampleRate;
		if (!std::isfinite(rate) || rate <= 0.)
			throw std::runtime_error("Invalid worker sample rate");
		Processor processor;
		processor.open(wideToUtf8(argv[3]), rate,
			shared->framesPerBlock, shared->state, shared->parameters);
		processor.connectLearn(*shared);
		shared->outputBuses = processor.busCount();
		shared->audioOutputs = processor.audioOutputs();
		std::snprintf(shared->message, sizeof(shared->message), "%s", processor.title().c_str());
		worker::EditorWindow editor(*shared);
		std::mutex processingMutex;
		std::atomic<bool> stop{false};
		std::atomic<bool> audioExited{false};
		std::atomic<bool> flushRequested{false};
		std::atomic<bool> flushSucceeded{false};
		std::atomic<bool> stateCapturing{false};
		UniqueHandle flushFinished(CreateEventW(nullptr, FALSE, FALSE, nullptr));
		if (!flushFinished)
			throw std::runtime_error("Could not create VST3 state event");

		struct AudioThreadGuard {
			std::atomic<bool>& stop;
			HANDLE wake;
			std::thread thread;
			~AudioThreadGuard() {
				stop.store(true, std::memory_order_release);
				SetEvent(wake);
				if (thread.joinable())
					thread.join();
			}
		} audioGuard{stop, wake, std::thread([&] {
			struct AudioTaskGuard {
				HANDLE task = nullptr;
				~AudioTaskGuard() { if (task) AvRevertMmThreadCharacteristics(task); }
			} mmcss;
			struct ExitSignal {
				std::atomic<bool>& exited;
				HANDLE event;
				~ExitSignal() {
					exited.store(true, std::memory_order_release);
					SetEvent(event);
				}
			} onExit{audioExited, flushFinished};

			DWORD taskIndex = 0;
			mmcss.task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);
			if (InterlockedCompareExchange(&shared->status, bridge::warmingUp, bridge::starting) != bridge::starting)
				return;
			for (int elapsed = 0; elapsed < 750 && !stop.load(std::memory_order_acquire); elapsed += 25)
				std::this_thread::sleep_for(std::chrono::milliseconds(25));
			if (stop.load(std::memory_order_acquire))
				return;
			bridge::publish(shared->status, bridge::running);
			size_t next = 0;
			while (!stop.load(std::memory_order_acquire)) {
				bool didWork = false;
				while (!stop.load(std::memory_order_acquire)) {
					if (flushRequested.exchange(false, std::memory_order_acquire)) {
						std::lock_guard<std::mutex> guard(processingMutex);
						flushSucceeded.store(processor.flushParameterEdits(), std::memory_order_release);
						SetEvent(flushFinished);
						didWork = true;
					}
					auto& slot = shared->slots[next];
					if (bridge::read(slot.state) != bridge::ready)
						break;
					const bool waitedOnCapture = stateCapturing.load(std::memory_order_acquire);
					{
						std::lock_guard<std::mutex> guard(processingMutex);
						processor.process(slot);
					}
					if (waitedOnCapture) {
						InterlockedIncrement(&shared->captureWaitEvents);
						const int frames = shared->framesPerBlock;
						const int fade = std::min(64, frames);
						const float invFade = 1.f / float(fade);
						const uint32_t channels = 2 + std::min<uint32_t>(shared->audioOutputs.count, bridge::maxExtraAudio);
						for (uint32_t ch = 0; ch < channels; ++ch)
							for (int s = 0; s < fade; ++s)
								slot.out[ch][s] *= float(s + 1) * invFade;
					}
					bridge::publish(slot.state, bridge::done);
					next = (next + 1) % bridge::slotCount;
					didWork = true;
				}
				if (stop.load(std::memory_order_acquire))
					break;
				bridge::publish(shared->workerSleeping, 1);
				MemoryBarrier();
				if (flushRequested.load(std::memory_order_acquire) ||
						bridge::read(shared->slots[next].state) == bridge::ready ||
						stop.load(std::memory_order_acquire)) {
					bridge::publish(shared->workerSleeping, 0);
					continue;
				}
				const DWORD waited = WaitForSingleObject(wake, INFINITE);
				bridge::publish(shared->workerSleeping, 0);
				if (waited != WAIT_OBJECT_0)
					break;
				(void)didWork;
			}
		})};

		using Clock = std::chrono::steady_clock;
		constexpr auto editorInterval = std::chrono::milliseconds(25);
		auto nextEditorSync = Clock::now();
		bool quit = false;
		while (!quit) {
			DWORD timeout = INFINITE;
			if (editor.isOpen()) {
				const auto now = Clock::now();
				if (now >= nextEditorSync) {
					processor.syncCvToEditor();
					nextEditorSync = now + editorInterval;
				}
				timeout = static_cast<DWORD>(std::chrono::ceil<std::chrono::milliseconds>(nextEditorSync - now).count());
			}
			const HANDLE events[] = {editorWake, stateRequest, shutdown};
			const DWORD event = MsgWaitForMultipleObjects(3, events, FALSE, timeout, QS_ALLINPUT);
			if (event == WAIT_OBJECT_0) {
				processor.syncCvToEditor();
				editor.open(processor.editController(), processor.title());
			}
			else if (event == WAIT_OBJECT_0 + 1) {
				bool flushed = false;
				if (!audioExited.load(std::memory_order_acquire)) {
					ResetEvent(flushFinished);
					flushSucceeded.store(false, std::memory_order_release);
					flushRequested.store(true, std::memory_order_release);
					SetEvent(wake);
					const auto deadline = Clock::now() + std::chrono::milliseconds(1200);
					while (!audioExited.load(std::memory_order_acquire)) {
						const auto now = Clock::now();
						if (now >= deadline)
							break;
						const DWORD waitMs = static_cast<DWORD>(std::chrono::ceil<std::chrono::milliseconds>(deadline - now).count());
						const HANDLE waitHandles[] = {flushFinished, shutdown};
						const DWORD waited = MsgWaitForMultipleObjects(2, waitHandles, FALSE, waitMs, QS_ALLINPUT);
						if (waited == WAIT_OBJECT_0) {
							flushed = flushSucceeded.load(std::memory_order_acquire);
							break;
						}
						if (waited == WAIT_OBJECT_0 + 1) {
							quit = true;
							break;
						}
						if (waited == WAIT_OBJECT_0 + 2) {
							MSG message;
							while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
								if (message.message == WM_QUIT) {
									quit = true;
									break;
								}
								TranslateMessage(&message);
								DispatchMessageW(&message);
							}
						}
						else {
							break;
						}
					}
				}
				bool captured = false;
				if (flushed && !quit) {
					struct CaptureScope {
						std::atomic<bool>& flag;
						explicit CaptureScope(std::atomic<bool>& f) : flag(f) { flag.store(true, std::memory_order_release); }
						~CaptureScope() { flag.store(false, std::memory_order_release); }
					} captureScope{stateCapturing};
					const auto start = Clock::now();
					std::lock_guard<std::mutex> guard(processingMutex);
					try {
						processor.syncCvToEditor();
						captured = processor.captureState(shared->state);
					}
					catch (...) {
						captured = false;
					}
					const auto elapsedUs = static_cast<LONG>(std::min<int64_t>(
						std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count(),
						INT32_MAX));
					bridge::publish(shared->lastStateCaptureUs, elapsedUs);
					if (elapsedUs > bridge::read(shared->maxStateCaptureUs))
						bridge::publish(shared->maxStateCaptureUs, elapsedUs);
				}
				bridge::publish(shared->state.capture, captured ? bridge::captureComplete : bridge::captureFailed);
				SetEvent(stateResponse);
			}
			else if (event == WAIT_OBJECT_0 + 2) {
				break;
			}
			else if (event == WAIT_OBJECT_0 + 3) {
				MSG message;
				while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
					if (message.message == WM_QUIT) {
						quit = true;
						break;
					}
					TranslateMessage(&message);
					DispatchMessageW(&message);
				}
			}
			else if (event != WAIT_TIMEOUT) {
				break;
			}
		}
	}
	catch (const std::exception& error) {
		std::snprintf(shared->message, sizeof(shared->message), "%s", error.what());
		bridge::publish(shared->status, bridge::failed);
		return 3;
	}
	catch (...) {
		std::snprintf(shared->message, sizeof(shared->message), "Unexpected VST3 worker error");
		bridge::publish(shared->status, bridge::failed);
		return 3;
	}
	return 0;
}

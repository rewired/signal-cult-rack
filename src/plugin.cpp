// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <rack.hpp>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <osdialog.h>
#include "bridge_client.hpp"
#include "vst_browser_catalog.hpp"
#include <winver.h>

using namespace rack;

namespace {

Plugin* pluginInstance;
Model* hostModel;
Model* sidecarModel;
Model* audioOutModel;
Model* triggerNotesModel;

constexpr int hostSlots = bridge::hostCvInputs;
constexpr int sidecarSlots = bridge::sidecarCvInputs;
constexpr float cvRowTop = 66.f;
constexpr float cvRowSpacing = 38.f;
constexpr float cvJackX = 31.f;
constexpr float stereoLeftRow = cvRowTop + hostSlots * cvRowSpacing;
constexpr float stereoRightRow = stereoLeftRow + cvRowSpacing;
constexpr std::array<int, 3> clockPpqOptions{{1, 4, 24}};
constexpr float internalClock = 0.f;
constexpr float waitingForClock = -1.f;
constexpr float defaultInternalTempo = 120.f;
constexpr double minimumTempo = 1.;
constexpr double maximumTempo = 999.;
constexpr float fullRotation = 6.28318530718f;
constexpr float midiMiddleC = 60.f;
constexpr float semitonesPerOctave = 12.f;

struct AccentColor {
	const char* id;
	const char* name;
	NVGcolor bright;
	NVGcolor onLight;
};

const std::array<AccentColor, 6> accentColors{{
	{"red", "Red", nvgRGB(255, 91, 83), nvgRGB(172, 37, 36)},
	{"yellow", "Yellow", nvgRGB(255, 215, 20), nvgRGB(124, 92, 0)},
	{"green", "Green", nvgRGB(71, 213, 107), nvgRGB(17, 114, 55)},
	{"blue", "Blue", nvgRGB(100, 145, 255), nvgRGB(38, 77, 188)},
	{"turquoise", "Turquoise", nvgRGB(32, 230, 193), nvgRGB(0, 112, 98)},
	{"purple", "Purple", nvgRGB(227, 108, 244), nvgRGB(144, 46, 159)}
}};

size_t randomAccent() {
	static thread_local std::mt19937 generator(std::random_device{}());
	return std::uniform_int_distribution<size_t>(0, accentColors.size() - 1)(generator);
}

struct SavedPlacement {
	int64_t id = -1;
	int64_t left = -1;
	int64_t right = -1;
	Vec position;
	bool narrow = false;
	bool legacyRight = false;

	static std::optional<SavedPlacement> read(json_t* module) {
		auto* id = json_object_get(module, "id");
		auto* position = json_object_get(module, "pos");
		auto* x = json_array_get(position, 0);
		auto* y = json_array_get(position, 1);
		if (!json_is_integer(id) || json_integer_value(id) < 0 || !json_is_number(x) || !json_is_number(y))
			return {};
		SavedPlacement layout;
		layout.id = json_integer_value(id);
		const auto neighborId = [module](const char* name) {
			auto* value = json_object_get(module, name);
			return json_is_integer(value) ? int64_t(json_integer_value(value)) : int64_t(-1);
		};
		layout.left = neighborId("leftModuleId");
		layout.right = neighborId("rightModuleId");
		layout.position = Vec(json_number_value(x), json_number_value(y));
		const char* version = json_string_value(json_object_get(module, "version"));
		int major = 0, minor = 0, patch = 0;
		const bool earlyRelease = version && std::sscanf(version, "%d.%d.%d", &major, &minor, &patch) == 3 &&
			major == 2 && minor == 0 && patch >= 0;
		layout.narrow = earlyRelease && patch <= 10;
		layout.legacyRight = earlyRelease && patch <= 14;
		return layout;
	}
};

using ScrewAngles = std::array<float, 4>;

ScrewAngles randomScrewAngles() {
	static thread_local std::mt19937 generator(std::random_device{}());
	std::uniform_real_distribution<float> distribution(0.f, fullRotation);
	ScrewAngles angles;
	for (auto& angle : angles)
		angle = distribution(generator);
	return angles;
}

struct PatchportModule : Module {
	std::optional<SavedPlacement> savedPlacement;
	ScrewAngles screwAngles = randomScrewAngles();

	json_t* toJson() override {
		auto* root = Module::toJson();
		auto* angles = json_array();
		for (const float angle : screwAngles)
			json_array_append_new(angles, json_real(angle));
		json_object_set_new(root, "screwAngles", angles);
		return root;
	}

	void fromJson(json_t* root) override {
		const bool creating = id < 0;
		Module::fromJson(root);
		if (!creating)
			return;

		savedPlacement = SavedPlacement::read(root);
		// Rack strips module IDs when it duplicates or pastes a module.
		auto* savedId = json_object_get(root, "id");
		auto* angles = json_object_get(root, "screwAngles");
		if (!json_is_integer(savedId) || id < 0 || json_integer_value(savedId) != id ||
				json_array_size(angles) != screwAngles.size())
			return;

		ScrewAngles restored;
		for (size_t i = 0; i < restored.size(); ++i) {
			const auto* entry = json_array_get(angles, i);
			const double angle = json_number_value(entry);
			if (!json_is_number(entry) || !(angle >= 0. && angle <= fullRotation))
				return;
			restored[i] = float(angle);
		}
		screwAngles = restored;
	}
};

enum class CvRange { unipolar10, bipolar5, unipolar5 };
constexpr std::array<const char*, 3> cvRangeNames{{"0 to 10 V", "−5 to +5 V", "0 to 5 V"}};
constexpr float disconnectedCv = std::numeric_limits<float>::quiet_NaN();

struct CvMapping {
	std::string classId;
	uint32_t parameter = 0;
	CvRange range = CvRange::unipolar10;
	std::string title;
	bool modulated = false;
	float base = .5f;
	float depth = 0.f;

	float low() const { return range == CvRange::bipolar5 ? -5.f : 0.f; }
	float high() const { return range == CvRange::unipolar10 ? 10.f : 5.f; }
	float normalized(float volts) const { return clamp((volts - low()) / (high() - low()), 0.f, 1.f); }

	float value(float volts) const {
		if (!modulated)
			return normalized(volts);
		const float source = !std::isfinite(volts) ? 0.f :
			range == CvRange::bipolar5 ? clamp(volts / 5.f, -1.f, 1.f) : normalized(volts);
		return clamp(base + depth * source, 0.f, 1.f);
	}

	void setModulated(bool enabled, float volts) {
		if (enabled && !modulated && std::isfinite(volts) && depth == 0.f)
			base = normalized(volts);
		modulated = enabled;
	}
};

template <size_t Size>
struct CvMappings {
	struct AudioEntry {
		char classId[bridge::classIdLength + 1]{};
		uint8_t classIdLen = 0;
		uint32_t parameter = 0;
		CvRange range = CvRange::unipolar10;
		bool modulated = false;
		float base = .5f;
		float depth = 0.f;

		float normalized(float volts) const {
			if (!std::isfinite(volts))
				return .5f;
			const float low = range == CvRange::unipolar10 ? 0.f : -5.f;
			const float high = range == CvRange::unipolar10 ? 10.f : 5.f;
			return clamp((volts - low) / (high - low), 0.f, 1.f);
		}

		float value(float volts) const {
			if (!modulated)
				return normalized(volts);
			const float source = !std::isfinite(volts) ? 0.f :
				range == CvRange::bipolar5 ? clamp(volts / 5.f, -1.f, 1.f) : normalized(volts);
			return clamp(base + depth * source, 0.f, 1.f);
		}
	};

	std::mutex mutex;
	std::array<CvMapping, Size> entries;
	std::array<AudioEntry, Size> audioEntries{};
	std::atomic<uint32_t> audioSeq{0};
	std::array<std::atomic<float>, Size> voltages;

	void publishAudioLocked() {
		const uint32_t seq = audioSeq.load(std::memory_order_relaxed);
		audioSeq.store(seq + 1, std::memory_order_relaxed);
		std::atomic_thread_fence(std::memory_order_release);
		for (size_t i = 0; i < Size; ++i) {
			const auto& src = entries[i];
			auto& dst = audioEntries[i];
			const size_t len = std::min(src.classId.size(), bridge::classIdLength);
			std::memcpy(dst.classId, src.classId.data(), len);
			dst.classId[len] = '\0';
			dst.classIdLen = static_cast<uint8_t>(len);
			dst.parameter = src.parameter;
			dst.range = src.range;
			dst.modulated = src.modulated;
			dst.base = src.base;
			dst.depth = src.depth;
		}
		audioSeq.store(seq + 2, std::memory_order_release);
	}

	CvMappings() {
		for (auto& voltage : voltages)
			voltage.store(disconnectedCv, std::memory_order_relaxed);
	}

	void monitor(size_t input, bool connected, float volts) {
		voltages[input].store(connected ? volts : disconnectedCv, std::memory_order_relaxed);
	}

	std::array<CvMapping, Size> snapshot() {
		std::lock_guard<std::mutex> guard(mutex);
		return entries;
	}

	void assign(size_t input, CvMapping mapping) {
		std::lock_guard<std::mutex> guard(mutex);
		entries[input] = std::move(mapping);
		publishAudioLocked();
	}

	void save(json_t* root) {
		const auto mappings = snapshot();
		json_t* array = json_array();
		for (size_t i = 0; i < Size; ++i) {
			const auto& entry = mappings[i];
			if (entry.classId.empty())
				continue;
			auto* object = json_pack("{s:i,s:s,s:I,s:i}", "input", int(i), "classId", entry.classId.c_str(),
				"parameter", json_int_t(entry.parameter), "range", int(entry.range));
			if (!entry.title.empty())
				json_object_set_new(object, "title", json_string(entry.title.c_str()));
			json_object_set_new(object, "modulated", json_boolean(entry.modulated));
			json_object_set_new(object, "base", json_real(entry.base));
			json_object_set_new(object, "depth", json_real(entry.depth));
			json_array_append_new(array, object);
		}
		if (json_array_size(array))
			json_object_set_new(root, "cvMappings", array);
		else
			json_decref(array);
	}

	void restore(json_t* root) {
		std::lock_guard<std::mutex> guard(mutex);
		entries = {};
		size_t index;
		json_t* entry;
		json_array_foreach(json_object_get(root, "cvMappings"), index, entry) {
			json_int_t input, parameter;
			const char* classId;
			int range = int(CvRange::unipolar10);
			if (json_unpack(entry, "{s:I,s:s,s:I,s?i}", "input", &input, "classId", &classId,
					"parameter", &parameter, "range", &range) || input < 0 || input >= json_int_t(Size) ||
					parameter < 0 || parameter > UINT32_MAX || range < 0 || size_t(range) >= cvRangeNames.size())
				continue;
			const std::string id(classId);
			const auto* title = json_string_value(json_object_get(entry, "title"));
			if (id.size() != bridge::classIdLength || id.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos)
				continue;
			auto& mapping = entries[input];
			mapping = {id, uint32_t(parameter), CvRange(range), title ? title : ""};
			mapping.modulated = json_is_true(json_object_get(entry, "modulated"));
			const auto* base = json_object_get(entry, "base");
			const auto* depth = json_object_get(entry, "depth");
			if (json_is_number(base))
				mapping.base = std::clamp(json_number_value(base), 0., 1.);
			if (json_is_number(depth))
				mapping.depth = std::clamp(json_number_value(depth), -1., 1.);
		}
		publishAudioLocked();
	}

	template <class ReadInput>
	void collect(bridge::Slot& slot, std::string_view classId, ReadInput readInput) {
		std::array<AudioEntry, Size> local{};
		bool consistent = false;
		for (int attempt = 0; attempt < 3; ++attempt) {
			const uint32_t s1 = audioSeq.load(std::memory_order_acquire);
			if (s1 & 1u)
				continue;
			local = audioEntries;
			std::atomic_thread_fence(std::memory_order_acquire);
			if (audioSeq.load(std::memory_order_relaxed) == s1) {
				consistent = true;
				break;
			}
		}
		if (!consistent)
			return;
		for (size_t i = 0; i < Size; ++i) {
			if (slot.controlCount >= bridge::maxControls)
				break;
			const auto& mapping = local[i];
			if (!mapping.classIdLen || std::string_view(mapping.classId, mapping.classIdLen) != classId)
				continue;
			float volts = disconnectedCv;
			if (!readInput(i, volts) || !std::isfinite(volts))
				volts = disconnectedCv;
			if (mapping.modulated || std::isfinite(volts))
				slot.controls[slot.controlCount++] = {mapping.parameter, mapping.value(volts)};
		}
	}
};

struct CvBank {
	int64_t frame = -1;
	uint32_t connected = 0;
	std::array<float, sidecarSlots> volts{};
};

struct CvSidecar : PatchportModule {
	enum LightId { CV_LIGHTS, NUM_LIGHTS = CV_LIGHTS + sidecarSlots };

	CvBank buffers[2];
	CvMappings<sidecarSlots> mappings;

	CvSidecar() {
		config(0, sidecarSlots, 0, NUM_LIGHTS);
		for (int i = 0; i < sidecarSlots; ++i)
			configInput(i, "CV " + std::to_string(i + 1))->description = "Assign a VST3 parameter under Map CV. Place this module directly to the left of Patchport or another CV In expander.";

		getRightExpander().producerMessage = &buffers[0];
		getRightExpander().consumerMessage = &buffers[1];
	}

	void process(const ProcessArgs& args) override {
		auto& channel = getRightExpander();
		auto& bank = *static_cast<CvBank*>(channel.producerMessage);
		bank.frame = args.frame;
		bank.connected = 0;
		const bool updateLights = (args.frame & 31) == 0;
		const bool updateMonitor = args.frame % bridge::smallestBlockSize == bridge::smallestBlockSize - 1;
		for (int i = 0; i < sidecarSlots; ++i) {
			const bool connected = inputs[i].isConnected();
			if (connected)
				bank.connected |= 1u << i;
			bank.volts[i] = inputs[i].getVoltage();
			if (updateMonitor)
				mappings.monitor(i, connected, bank.volts[i]);
			if (updateLights)
				lights[CV_LIGHTS + i].setBrightnessSmooth(std::min(1.f, std::abs(bank.volts[i]) / 10.f), args.sampleTime * 32.f);
		}
		channel.requestMessageFlip();
	}

	void processBypass(const ProcessArgs&) override {
		for (int i = 0; i < sidecarSlots; ++i)
			lights[CV_LIGHTS + i].setBrightness(0.f);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		mappings.save(root);
		return root;
	}

	void dataFromJson(json_t* root) override { mappings.restore(root); }

	void onReset(const ResetEvent& event) override {
		Module::onReset(event);
		mappings.restore(nullptr);
	}
};

struct AudioRoute {
	std::string classId;
	int bus = -1;
	int channel = -1;

	bool matches(const bridge::AudioCatalog& catalog, const bridge::AudioOutput& entry) const {
		return classId == catalog.classId && bus == entry.bus && channel == entry.channel;
	}

	bool operator==(const AudioRoute& other) const {
		return classId == other.classId && bus == other.bus && channel == other.channel;
	}
};

using AudioRoutePair = std::array<AudioRoute, 2>;
constexpr int audioOutPairs = 8;
constexpr int audioOutPorts = 2 * audioOutPairs;

struct AudioOutSidecar : PatchportModule {
	struct Frame {
		int64_t number = -1;
		std::array<float, audioOutPorts> voltages{};
	};

	Frame frames[2];
	std::mutex routeMutex;
	std::array<AudioRoute, audioOutPorts> routes;
	std::array<int, audioOutPorts> channels{};
	uint64_t routedGeneration = 0;
	std::atomic<uint64_t> routeVersion{1};
	uint64_t routedVersion = 0;

	AudioOutSidecar() {
		config(0, 0, audioOutPorts, 0);
		for (int i = 0; i < audioOutPorts; ++i)
			configOutput(i, "Audio " + std::to_string(i / 2 + 1) + (i % 2 ? " R" : " L"))->description =
				"Assign a VST3 bus to this output pair under Map Audio.";
		getLeftExpander().producerMessage = &frames[0];
		getLeftExpander().consumerMessage = &frames[1];
		channels.fill(-1);
	}

	void send(int64_t frame, const bridge::AudioPlayback& playback, int sample, bool available) {
		const uint64_t currentVersion = routeVersion.load(std::memory_order_acquire);
		if (available && (routedGeneration != playback.generation || routedVersion != currentVersion)) {
			if (routedGeneration != playback.generation)
				channels.fill(-1);
			std::unique_lock<std::mutex> guard(routeMutex, std::try_to_lock);
			if (guard.owns_lock()) {
				routedGeneration = playback.generation;
				routedVersion = currentVersion;
				const auto& catalog = playback.catalog;
				for (size_t port = 0; port < routes.size(); ++port) {
					channels[port] = -1;
					for (uint32_t i = 0; i < std::min<uint32_t>(catalog.count, bridge::maxExtraAudio); ++i) {
						if (routes[port].matches(catalog, catalog.entries[i])) {
							channels[port] = i;
							break;
						}
					}
				}
			}
		}
		auto& expander = getLeftExpander();
		auto& message = *static_cast<Frame*>(expander.producerMessage);
		message.number = frame;
		for (size_t i = 0; i < channels.size(); ++i)
			message.voltages[i] = available && channels[i] >= 0 ? 5.f * playback.out[2 + channels[i]][sample] : 0.f;
		expander.requestMessageFlip();
	}

	void process(const ProcessArgs& args) override {
		const auto& message = *static_cast<const Frame*>(getLeftExpander().consumerMessage);
		for (int i = 0; i < audioOutPorts; ++i)
			outputs[i].setVoltage(message.number == args.frame - 1 ? message.voltages[i] : 0.f);
	}

	void processBypass(const ProcessArgs&) override {
		for (auto& output : outputs)
			output.setVoltage(0.f);
	}

	auto snapshot() {
		std::lock_guard<std::mutex> guard(routeMutex);
		return routes;
	}

	void assignPair(size_t pair, AudioRoutePair route) {
		std::lock_guard<std::mutex> guard(routeMutex);
		std::move(route.begin(), route.end(), routes.begin() + 2 * pair);
		routeVersion.fetch_add(1, std::memory_order_release);
	}

	json_t* dataToJson() override {
		const auto saved = snapshot();
		auto* root = json_object();
		auto* entries = json_array();
		for (size_t i = 0; i < saved.size(); ++i) {
			const auto& route = saved[i];
			if (!route.classId.empty())
				json_array_append_new(entries, json_pack("{s:i,s:s,s:i,s:i}", "port", int(i),
					"classId", route.classId.c_str(), "bus", route.bus, "channel", route.channel));
		}
		json_object_set_new(root, "audioRoutes", entries);
		return root;
	}

	void dataFromJson(json_t* root) override {
		std::lock_guard<std::mutex> guard(routeMutex);
		routes = {};
		size_t i;
		json_t* entry;
		json_array_foreach(json_object_get(root, "audioRoutes"), i, entry) {
			int port, bus, channel;
			const char* id;
			if (json_unpack(entry, "{s:i,s:s,s:i,s:i}", "port", &port, "classId", &id, "bus", &bus, "channel", &channel) == 0 &&
					port >= 0 && port < audioOutPorts && bus >= 0 && channel >= 0 && std::strlen(id) == bridge::classIdLength)
				routes[port] = {id, bus, channel};
		}
		routeVersion.fetch_add(1, std::memory_order_release);
	}

	void onReset(const ResetEvent& event) override {
		Module::onReset(event);
		dataFromJson(nullptr);
	}
};

static std::wstring preferencesPath() {
	return std::filesystem::u8path(asset::user("Patchport.json")).wstring();
}

static std::mutex preferencesMutex;

static json_t* readPreferencesUnlocked(const std::wstring& path) {
	FILE* file = _wfopen(path.c_str(), L"rb");
	if (!file)
		return nullptr;
	json_t* preferences = json_loadf(file, 0, nullptr);
	std::fclose(file);
	return preferences;
}

static json_t* readPreferences(const std::wstring& path) {
	std::lock_guard<std::mutex> guard(preferencesMutex);
	return readPreferencesUnlocked(path);
}

static std::string fileVersion(const std::filesystem::path& path) {
	const DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
	if (!size || size > 1024 * 1024)
		return {};

	std::vector<unsigned char> data(size);
	if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
		return {};

	void* block = nullptr;
	UINT length = 0;
	if (!VerQueryValueW(data.data(), L"\\", &block, &length) || length < sizeof(VS_FIXEDFILEINFO))
		return {};

	const auto& info = *static_cast<const VS_FIXEDFILEINFO*>(block);
	if (info.dwSignature != VS_FFI_SIGNATURE)
		return {};
	return std::to_string(HIWORD(info.dwFileVersionMS)) + "." +
		std::to_string(LOWORD(info.dwFileVersionMS)) + "." +
		std::to_string(HIWORD(info.dwFileVersionLS)) + "." +
		std::to_string(LOWORD(info.dwFileVersionLS));
}

static std::filesystem::path resolveVst3Path(const std::filesystem::path& selected, const std::wstring& preferences) {
	const auto document = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(preferences), json_decref);
	json_t* overrides = json_object_get(document.get(), "vst3FileOverrides");
	if (!json_is_array(overrides))
		return selected;

	size_t index;
	json_t* entry;
	json_array_foreach(overrides, index, entry) {
		const char* from = json_string_value(json_object_get(entry, "source"));
		const char* version = json_string_value(json_object_get(entry, "sourceVersion"));
		const char* to = json_string_value(json_object_get(entry, "replacement"));
		if (!from || !version || !to)
			continue;

		const auto replacement = std::filesystem::u8path(to);
		std::error_code error;
		if (replacement.is_absolute() && string::lowercase(replacement.extension().u8string()) == ".vst3" &&
				std::filesystem::exists(replacement, error) &&
				std::filesystem::equivalent(selected, std::filesystem::u8path(from), error) &&
				fileVersion(selected) == version)
			return replacement;
	}
	return selected;
}

template <class Edit>
bool updatePreferences(const std::wstring& target, Edit edit) {
	std::lock_guard<std::mutex> guard(preferencesMutex);
	const auto temporary = target + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
	FILE* file = _wfopen(temporary.c_str(), L"wb");
	if (!file)
		return false;

	json_t* preferences = readPreferencesUnlocked(target);
	if (!json_is_object(preferences)) {
		json_decref(preferences);
		preferences = json_object();
	}
	const bool written = edit(preferences) && json_dumpf(preferences, file, JSON_INDENT(2)) == 0;
	json_decref(preferences);
	const bool closed = std::fclose(file) == 0;
	if (written && closed && MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
		return true;
	DeleteFileW(temporary.c_str());
	return false;
}

static void rememberPluginPath(const std::string& path, const std::wstring& target) {
	std::error_code error;
	const auto canonical = std::filesystem::canonical(std::filesystem::u8path(path), error);
	const auto trustedPath = error ? std::string{} : canonical.u8string();
	updatePreferences(target, [&](json_t* preferences) {
		auto* trusted = json_object_get(preferences, "trustedVst3Paths");
		if (!json_is_object(trusted)) {
			if (json_object_set_new(preferences, "trustedVst3Paths", json_object()) != 0)
				return false;
			trusted = json_object_get(preferences, "trustedVst3Paths");
		}
		return (trustedPath.empty() || json_object_set_new(trusted, trustedPath.c_str(), json_true()) == 0) &&
			json_object_set_new(preferences, "lastVstPath", json_string(path.c_str())) == 0;
	});
}

using HiddenGroups = std::set<std::string>;

static HiddenGroups readHiddenGroups(const std::wstring& target, const std::string& classId) {
	const auto document = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(target), json_decref);
	auto* groups = json_object_get(json_object_get(document.get(), "hiddenCvGroups"), classId.c_str());
	HiddenGroups hidden;
	size_t i;
	json_t* entry;
	json_array_foreach(groups, i, entry) {
		const char* path = json_string_value(entry);
		if (path && *path)
			hidden.emplace(path);
	}
	return hidden;
}

static bool writeHiddenGroup(const std::wstring& target, const std::string& classId, const std::string& path, bool hide) {
	if (classId.empty())
		return false;
	return updatePreferences(target, [&](json_t* preferences) {
		auto* groups = json_object_get(preferences, "hiddenCvGroups");
		if (!json_is_object(groups)) {
			if (json_object_set_new(preferences, "hiddenCvGroups", json_object()) != 0)
				return false;
			groups = json_object_get(preferences, "hiddenCvGroups");
		}
		auto* paths = json_object_get(groups, classId.c_str());
		if (!json_is_array(paths)) {
			if (!hide)
				return true;
			if (json_object_set_new(groups, classId.c_str(), json_array()) != 0)
				return false;
			paths = json_object_get(groups, classId.c_str());
		}
		for (size_t i = json_array_size(paths); i > 0; --i) {
			const char* entry = json_string_value(json_array_get(paths, i - 1));
			if (entry && path == entry) {
				if (hide)
					return true;
				json_array_remove(paths, i - 1);
			}
		}
		if (hide)
			return json_array_append_new(paths, json_string(path.c_str())) == 0;
		if (!json_array_size(paths))
			json_object_del(groups, classId.c_str());
		return true;
	});
}

struct Vst3Folders {
	std::vector<std::string> saved;
	std::string start = "all";
	std::string lastPlugin;
};

static Vst3Folders readVst3Folders(const std::wstring& target) {
	const auto preferences = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(target), json_decref);
	Vst3Folders folders;
	size_t index;
	json_t* entry;
	json_array_foreach(json_object_get(preferences.get(), "vst3Folders"), index, entry) {
		if (const auto* path = json_string_value(entry); path && *path)
			folders.saved.emplace_back(path);
	}
	if (const auto* path = json_string_value(json_object_get(preferences.get(), "vst3StartFolder")))
		folders.start = path;
	if (const auto* path = json_string_value(json_object_get(preferences.get(), "lastVstPath")))
		folders.lastPlugin = path;
	return folders;
}

static bool editVst3Folder(const std::wstring& target, const std::string& path, bool remove) {
	return updatePreferences(target, [&](json_t* settings) {
		auto* folders = json_object_get(settings, "vst3Folders");
		if (!json_is_array(folders)) {
			if (json_object_set_new(settings, "vst3Folders", json_array()) != 0)
				return false;
			folders = json_object_get(settings, "vst3Folders");
		}
		for (size_t i = json_array_size(folders); i > 0; --i) {
			const char* existing = json_string_value(json_array_get(folders, i - 1));
			if (existing && string::lowercase(existing) == string::lowercase(path))
				json_array_remove(folders, i - 1);
		}
		if (!remove)
			return json_array_append_new(folders, json_string(path.c_str())) == 0 &&
				json_object_set_new(settings, "vst3StartFolder", json_string(path.c_str())) == 0;
		const auto* start = json_string_value(json_object_get(settings, "vst3StartFolder"));
		return !start || string::lowercase(start) != string::lowercase(path) ||
			json_object_set_new(settings, "vst3StartFolder", json_string("last")) == 0;
	});
}

static std::vector<std::filesystem::path> defaultVst3Directories() {
	std::vector<std::filesystem::path> paths;
	if (const auto* system = _wgetenv(L"CommonProgramFiles"))
		paths.push_back(std::filesystem::path(system) / L"VST3");
	if (const auto* user = _wgetenv(L"LOCALAPPDATA"))
		paths.push_back(std::filesystem::path(user) / L"Programs/Common/VST3");
	return paths;
}

static std::string vst3Directory(const Vst3Folders& folders) {
	std::error_code error;
	if (folders.start == "last" || folders.start == "all") {
		const auto previous = std::filesystem::u8path(folders.lastPlugin).parent_path();
		if (!previous.empty() && std::filesystem::is_directory(previous, error))
			return previous.u8string();
	}
	else if (std::find(folders.saved.begin(), folders.saved.end(), folders.start) != folders.saved.end() &&
			std::filesystem::is_directory(std::filesystem::u8path(folders.start), error)) {
		return folders.start;
	}

	for (const auto& directory : defaultVst3Directories())
		if (std::filesystem::is_directory(directory, error))
			return directory.u8string();
	return {};
}

static void addVst3FolderMenu(ui::Menu* menu) {
	menu->addChild(createSubmenuItem("VST3 start folder", "", [](ui::Menu* choices) {
		const auto target = preferencesPath();
		const auto folders = readVst3Folders(target);
		const auto setStart = [target](const std::string& path) {
			if (!updatePreferences(target, [&](json_t* settings) {
				return json_object_set_new(settings, "vst3StartFolder", json_string(path.c_str())) == 0;
			}))
				osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Could not save the VST3 start folder.");
		};
		const auto option = [&](const std::string& label, const std::string& path) {
			choices->addChild(createCheckMenuItem(label, "",
				[active = folders.start, path] { return path == active; },
				[setStart, path] { setStart(path); }));
		};
		option("All VST3 folders", "all");
		option("Last used folder", "last");
		option("System VST3 folder", "system");
		if (!folders.saved.empty()) {
			choices->addChild(new ui::MenuSeparator);
			for (const auto& path : folders.saved)
				option(path, path);
		}
		choices->addChild(new ui::MenuSeparator);
		choices->addChild(createMenuItem("Add folder…", "", [target, initial = vst3Directory(folders)] {
			const std::unique_ptr<char, decltype(&std::free)> selection(
				osdialog_file(OSDIALOG_OPEN_DIR, initial.empty() ? nullptr : initial.c_str(), nullptr, nullptr), std::free);
			if (!selection)
				return;
			std::error_code error;
			const auto directory = std::filesystem::canonical(std::filesystem::u8path(selection.get()), error);
			if (error || !std::filesystem::is_directory(directory, error) ||
					!editVst3Folder(target, directory.u8string(), false))
				osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Could not save the selected VST3 folder.");
		}));
		if (!folders.saved.empty())
			choices->addChild(createSubmenuItem("Remove saved folder", "", [paths = folders.saved, target](ui::Menu* remove) {
				for (const auto& path : paths)
					remove->addChild(createMenuItem(path, "", [target, path] {
						if (!editVst3Folder(target, path, true))
							osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Could not remove the saved folder.");
					}));
			}));
	}));
}

bool isLocalVst3(const std::filesystem::path& path) {
	const auto drive = path.root_name().wstring();
	return path.is_absolute() && drive.size() == 2 && drive[1] == L':' &&
		string::lowercase(path.extension().u8string()) == ".vst3";
}

bool canRecallVst3(const std::filesystem::path& path, const std::wstring& preferences) {
	if (!isLocalVst3(path))
		return false;
	const auto document = std::unique_ptr<json_t, decltype(&json_decref)>(readPreferences(preferences), json_decref);
	std::error_code error;
	const auto canonical = std::filesystem::canonical(path, error);
	if (error || !isLocalVst3(canonical))
		return false;
	if (json_is_true(json_object_get(json_object_get(document.get(), "trustedVst3Paths"), canonical.u8string().c_str())))
		return true;
	for (const wchar_t* name : {L"CommonProgramFiles", L"LOCALAPPDATA"}) {
		const wchar_t* directory = _wgetenv(name);
		if (!directory)
			continue;
		auto root = std::filesystem::path(directory);
		if (std::wcscmp(name, L"LOCALAPPDATA") == 0)
			root /= L"Programs/Common";
		root = std::filesystem::canonical(root / L"VST3", error);
		if (error)
			continue;
		for (auto parent = canonical.parent_path(); parent.has_relative_path(); parent = parent.parent_path())
			if (std::filesystem::equivalent(parent, root, error))
				return true;
	}
	return false;
}

// The callback owns its inputs and holds a DLL reference until it returns.
struct BackgroundWork {
	HMODULE library = nullptr;
	std::function<void()> task;

	static void CALLBACK run(PTP_CALLBACK_INSTANCE instance, void* context) {
		std::unique_ptr<BackgroundWork> work(static_cast<BackgroundWork*>(context));
		FreeLibraryWhenCallbackReturns(instance, work->library);
		CallbackMayRunLong(instance);
		work->task();
	}

	static bool submit(std::function<void()> task) {
		auto work = std::make_unique<BackgroundWork>();
		work->task = std::move(task);
		if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
				reinterpret_cast<LPCWSTR>(&run), &work->library))
			return false;
		auto* pending = work.release();
		if (TrySubmitThreadpoolCallback(run, pending, nullptr))
			return true;
		FreeLibrary(pending->library);
		delete pending;
		return false;
	}
};

struct PluginLoad {
	bridge::Client client;
	std::atomic<bool> cancelled{false};
	std::atomic<bool> finished{false};
	std::shared_ptr<const bridge::PluginState> saved;
	std::string error;

	void open(const std::string& executable, const std::string& path, const std::wstring& preferences,
			double rate, int frames, bool recall, const std::shared_ptr<PluginLoad>& previous,
			bool preserveLiveState) {
		try {
			if (!cancelled.load()) {
				const auto selected = std::filesystem::u8path(path);
				std::error_code fileError;
				if (recall && !isLocalVst3(selected))
					error = "Select the saved VST3 file to restore";
				else if (!std::filesystem::exists(selected, fileError))
					error = "VST3 file missing";
				else if (recall && !canRecallVst3(selected, preferences))
					error = "Select the saved VST3 file to restore";

				if (!recall && error.empty())
					rememberPluginPath(path, preferences);
				if (preserveLiveState && previous && previous->client.canOpenEditor()) {
					auto snapshot = std::make_shared<bridge::PluginState>();
					if (previous->client.captureState(*snapshot))
						saved = std::move(snapshot);
					else
						error = "Sample rate changed. Reload VST3.";
				}
				if (previous && previous->finished.load(std::memory_order_acquire))
					previous->client.close();
				if (error.empty() && !cancelled.load()) {
					const auto resolved = resolveVst3Path(selected, preferences);
					const bridge::PluginState empty;
					client.open(executable, resolved.u8string(), rate, frames, saved ? *saved : empty);
				}
			}
		}
		catch (const std::exception&) {
			error = "Could not load VST3";
		}
		catch (...) {
			error = "Could not load VST3";
		}
		if (cancelled.load())
			client.close();
		finished.store(true, std::memory_order_release);
	}
};

struct PluginHost : PatchportModule {
	enum InputId {
		LEFT_INPUT, RIGHT_INPUT, PITCH_INPUT, GATE_INPUT, VELOCITY_INPUT,
		CLOCK_INPUT, RESET_INPUT,
		CV_INPUTS, NUM_INPUTS = CV_INPUTS + hostSlots
	};
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, NUM_OUTPUTS };
	enum LightId { CV_SLOT_LIGHTS, NUM_LIGHTS = CV_SLOT_LIGHTS + hostSlots };

	std::mutex patchMutex;
	std::mutex activeLoadMutex;
	PluginLoad* audioLoad = nullptr;
	std::shared_ptr<PluginLoad> load;
	std::string selectedPath;
	std::shared_ptr<const bridge::PluginState> savedPlugin;
	std::string patchStatus;
	double workerRate = 0.;
	std::atomic<int> clockPpq{1};
	std::atomic<float> clockReadout{internalClock};
	std::atomic<float> internalBpm{defaultInternalTempo};
	std::atomic<size_t> accent{randomAccent()};
	CvMappings<hostSlots> mappings;

	~PluginHost() override {
		retireLoad();
	}

	void retireLoad() {
		{
			std::lock_guard<std::mutex> audioGuard(activeLoadMutex);
			audioLoad = nullptr;
		}
		if (!load)
			return;
		load->cancelled.store(true);
		// Release the process/job handles off the UI thread, including when a
		// patch is replaced before CreateProcessW has returned.
		auto previous = std::move(load);
		BackgroundWork::submit([previous] { previous->client.close(); });
	}

	PluginLoad* readyLoad() const {
		return load && load->finished.load(std::memory_order_acquire) ? load.get() : nullptr;
	}

	void keepRestoredState() {
		if (auto* ready = readyLoad(); ready && ready->saved)
			savedPlugin = std::move(ready->saved);
	}

	void startPlugin(double rate, int frames, bool recall, bool preserveLiveState = false) {
		keepRestoredState();
		{
			std::lock_guard<std::mutex> audioGuard(activeLoadMutex);
			audioLoad = nullptr;
		}
		auto previous = std::move(load);
		if (previous)
			previous->cancelled.store(true);
		auto next = std::make_shared<PluginLoad>();
		next->saved = savedPlugin;
		load = next;
		{
			std::lock_guard<std::mutex> audioGuard(activeLoadMutex);
			audioLoad = next.get();
		}
		patchStatus.clear();
		workerRate = rate;
		const auto executable = asset::plugin(pluginInstance, "vst-worker.exe");
		const auto preferences = preferencesPath();
		const auto path = selectedPath;
		if (!BackgroundWork::submit([next, previous, executable, path, preferences, rate, frames, recall, preserveLiveState] {
			next->open(executable, path, preferences, rate, frames, recall, previous, preserveLiveState);
		})) {
			next->error = "Could not schedule VST3 load";
			next->finished.store(true, std::memory_order_release);
		}
	}

	void selectPlugin(const std::string& path, double rate, int frames) {
		std::lock_guard<std::mutex> guard(patchMutex);
		if (selectedPath != path || (readyLoad() && readyLoad()->client.canOpenEditor())) {
			savedPlugin.reset();
			retireLoad();
		}
		selectedPath = path;
		startPlugin(rate, frames, false);
	}

	void unloadPlugin() {
		std::lock_guard<std::mutex> guard(patchMutex);
		selectedPath.clear();
		savedPlugin.reset();
		patchStatus.clear();
		workerRate = 0.;
		retireLoad();
	}

	std::string status(bool compact) {
		std::lock_guard<std::mutex> guard(patchMutex);
		if (!patchStatus.empty())
			return patchStatus;
		if (auto* ready = readyLoad())
			return ready->error.empty() ? ready->client.status(compact) : ready->error;
		if (load)
			return "Loading " + std::filesystem::u8path(selectedPath).stem().u8string() + "…";
		return compact ? "No plugin / Audio thru" : "No plugin loaded";
	}

	bool canOpenEditor() {
		std::lock_guard<std::mutex> guard(patchMutex);
		const auto ready = readyLoad();
		return ready && ready->client.canOpenEditor();
	}

	std::shared_ptr<const bridge::ParameterList> parameters() {
		std::lock_guard<std::mutex> guard(patchMutex);
		auto* ready = readyLoad();
		return ready ? ready->client.parameters() : nullptr;
	}

	std::shared_ptr<const bridge::AudioCatalog> audioOutputs() {
		std::lock_guard<std::mutex> guard(patchMutex);
		auto* ready = readyLoad();
		return ready ? ready->client.audioOutputs() : nullptr;
	}

	void openEditor() {
		std::lock_guard<std::mutex> guard(patchMutex);
		if (auto* ready = readyLoad())
			ready->client.openEditor();
	}

	bool setParameterLearn(const std::shared_ptr<const bridge::ParameterList>& catalog, bool armed) {
		std::lock_guard<std::mutex> guard(patchMutex);
		auto* ready = readyLoad();
		return ready && catalog && ready->client.parameters() == catalog && ready->client.setParameterLearn(armed);
	}

	LONG64 parameterLearnStatus(const std::shared_ptr<const bridge::ParameterList>& catalog) {
		std::lock_guard<std::mutex> guard(patchMutex);
		auto* ready = readyLoad();
		return ready && catalog && ready->client.parameters() == catalog ? ready->client.parameterLearnStatus() : bridge::learnIdle;
	}

	void updatePlaybackRate(double rate, int frames) {
		std::lock_guard<std::mutex> guard(patchMutex);
		if (workerRate <= 0. || rate <= 0. || workerRate == rate || selectedPath.empty() || !readyLoad())
			return;
		startPlugin(rate, frames, false, true);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "clockPpq", json_integer(clockPpq.load(std::memory_order_relaxed)));
		json_object_set_new(root, "internalTempo", json_real(internalBpm.load(std::memory_order_relaxed)));
		json_object_set_new(root, "accentColor", json_string(accentColors[accent.load(std::memory_order_relaxed)].id));
		mappings.save(root);
		std::string pathCopy;
		std::shared_ptr<PluginLoad> currentLoad;
		std::shared_ptr<const bridge::PluginState> fallbackState;
		{
			std::lock_guard<std::mutex> guard(patchMutex);
			if (selectedPath.empty())
				return root;
			keepRestoredState();
			pathCopy = selectedPath;
			fallbackState = savedPlugin;
			if (load && load->finished.load(std::memory_order_acquire))
				currentLoad = load;
		}

		std::shared_ptr<const bridge::PluginState> stateToSave = fallbackState;
		if (currentLoad && currentLoad->client.canOpenEditor()) {
			auto snapshot = std::make_shared<bridge::PluginState>();
			if (currentLoad->client.captureState(*snapshot)) {
				stateToSave = snapshot;
				std::lock_guard<std::mutex> guard(patchMutex);
				if (load == currentLoad) {
					savedPlugin = std::move(snapshot);
					patchStatus.clear();
				}
			}
			else {
				WARN("Patchport: could not refresh VST3 state for %s", pathCopy.c_str());
				std::lock_guard<std::mutex> guard(patchMutex);
				if (load == currentLoad)
					patchStatus = "Save used last available VST3 state";
			}
		}
		json_t* plugin = json_object();
		json_object_set_new(root, "vst3", plugin);
		json_object_set_new(plugin, "path", json_string(pathCopy.c_str()));
		if (stateToSave && !stateToSave->classId.empty())
			json_object_set_new(plugin, "classId", json_string(stateToSave->classId.c_str()));
		if (stateToSave && !stateToSave->component.empty())
			json_object_set_new(plugin, "component", json_string(string::toBase64(stateToSave->component).c_str()));
		if (stateToSave && !stateToSave->controller.empty())
			json_object_set_new(plugin, "controller", json_string(string::toBase64(stateToSave->controller).c_str()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		std::lock_guard<std::mutex> guard(patchMutex);
		if (const auto* id = json_string_value(json_object_get(root, "accentColor"))) {
			const auto color = std::find_if(accentColors.begin(), accentColors.end(), [id](const auto& entry) {
				return std::strcmp(entry.id, id) == 0;
			});
			if (color != accentColors.end())
				accent.store(size_t(color - accentColors.begin()), std::memory_order_relaxed);
		}
		setClockPpq(json_integer_value(json_object_get(root, "clockPpq")));
		if (!setInternalTempo(json_number_value(json_object_get(root, "internalTempo"))))
			setInternalTempo(defaultInternalTempo);
		mappings.restore(root);
		retireLoad();
		selectedPath.clear();
		savedPlugin.reset();
		patchStatus.clear();
		workerRate = 0.;
		json_t* plugin = json_object_get(root, "vst3");
		const char* path = json_string_value(json_object_get(plugin, "path"));
		if (!path || !*path)
			return;

		selectedPath = path;
		auto snapshot = std::make_shared<bridge::PluginState>();
		const char* id = json_string_value(json_object_get(plugin, "classId"));
		if (id)
			snapshot->classId = id;
		try {
			const auto decode = [plugin](const char* key) {
				json_t* encoded = json_object_get(plugin, key);
				if (!encoded)
					return std::vector<uint8_t>();
				if (!json_is_string(encoded) || json_string_length(encoded) > (bridge::maxStateBytes + 2) / 3 * 4)
					throw std::runtime_error("Invalid VST3 state");
				const std::string bytes = json_string_value(encoded);
				auto decoded = string::fromBase64(bytes);
				if (string::toBase64(decoded) != bytes)
					throw std::runtime_error("Invalid VST3 state");
				return decoded;
			};
			snapshot->component = decode("component");
			snapshot->controller = decode("controller");
			if (snapshot->component.size() + snapshot->controller.size() > bridge::maxStateBytes ||
					(!snapshot->classId.empty() && (snapshot->classId.size() != bridge::classIdLength ||
						snapshot->classId.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos)))
				throw std::runtime_error("Invalid VST3 state");

			savedPlugin = std::move(snapshot);
			const double rate = APP->engine->getSampleRate();
			startPlugin(rate > 0. ? rate : 44100., APP->engine->getBlockFrames(), true);
		}
		catch (const std::exception&) {
			savedPlugin.reset();
			patchStatus = "Invalid saved VST3 state";
		}
	}

	void onReset(const ResetEvent& event) override {
		Module::onReset(event);
		setClockPpq(1);
		accent.store(randomAccent(), std::memory_order_relaxed);
		setInternalTempo(defaultInternalTempo);
		unloadPlugin();
		mappings.restore(nullptr);
	}

	void setClockPpq(json_int_t value) {
		const auto option = std::find(clockPpqOptions.begin(), clockPpqOptions.end(), value);
		clockPpq.store(option != clockPpqOptions.end() ? *option : 1, std::memory_order_relaxed);
	}

	bool setInternalTempo(double value) {
		if (!(value >= minimumTempo && value <= maximumTempo))
			return false;
		internalBpm.store(float(value), std::memory_order_relaxed);
		return true;
	}
	float inputBlock[2][bridge::blockSize]{};
	bridge::AudioPlayback playback;
	float previousMain[2]{};
	std::array<bridge::Note, bridge::maxNotes> notes{};
	std::array<dsp::SchmittTrigger, bridge::voices> gates{};
	std::array<uint8_t, bridge::voices> pitches{};
	uint64_t generation = 0;
	uint32_t noteCount = 0;
	int activeGateVoices = 0;
	int sample = 0;
	int activeBlockFrames = bridge::smallestBlockSize;
	bool useWorker = false;
	bool submittedNotes = false;
	bool haveOutput = false;
	dsp::SchmittTrigger clockTrigger;
	dsp::SchmittTrigger resetTrigger;
	bridge::Transport transport;
	bridge::Transport blockTransport;
	int activeClockPpq = 1;
	bool clockWasConnected = false;
	int64_t previousClockFrame = -1;
	int64_t nextClockPulse = 0;
	double clockOrigin = 0.;

	void processTransport(const ProcessArgs& args) {
		const int ppq = clockPpq.load(std::memory_order_relaxed);
		const bool clockConnected = inputs[CLOCK_INPUT].isConnected();
		if (ppq != activeClockPpq || clockConnected != clockWasConnected) {
			activeClockPpq = ppq;
			clockWasConnected = clockConnected;
			previousClockFrame = -1;
			clockReadout.store(clockConnected ? waitingForClock : internalClock, std::memory_order_relaxed);
		}
		const bool wasHigh = clockTrigger.isHigh();
		clockTrigger.process(inputs[CLOCK_INPUT].getNormalVoltage(0.f), 0.1f, 1.f);
		const bool clockEdge = clockConnected && !wasHigh && clockTrigger.isHigh();
		if (clockEdge) {
			if (previousClockFrame >= 0) {
				const auto period = args.frame - previousClockFrame;
				if (period > 0) {
					const double bpm = 60. * args.sampleRate / (double(period) * ppq);
					if (bpm >= minimumTempo && bpm <= maximumTempo) {
						transport.tempo = bpm;
						clockReadout.store(float(bpm), std::memory_order_relaxed);
					}
				}
			}
			else {
				clockOrigin = std::ceil(transport.quarters * ppq) / ppq;
				nextClockPulse = 0;
			}
			previousClockFrame = args.frame;
			transport.quarters = clockOrigin + double(nextClockPulse++) / ppq;
		}
		if (!clockConnected) {
			previousClockFrame = -1;
			transport.tempo = internalBpm.load(std::memory_order_relaxed);
		}

		const bool resetWasHigh = resetTrigger.isHigh();
		resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f);
		if (!resetWasHigh && resetTrigger.isHigh()) {
			transport.quarters = 0.;
			transport.sample = 0;
			clockOrigin = 0.;
			nextClockPulse = 1;
		}
		if (sample == 0)
			blockTransport = transport;
		transport.quarters += transport.tempo * args.sampleTime / 60.;
		++transport.sample;
	}

	void collectControls(bridge::Slot& slot, std::string_view classId, int64_t frame) {
		mappings.collect(slot, classId, [this](size_t i, float& volts) {
			auto& input = inputs[CV_INPUTS + i];
			volts = input.getVoltage();
			return input.isConnected();
		});
		auto* neighbor = getLeftExpander().module;
		for (int i = 0; i < bridge::maxSidecars && neighbor && neighbor->model == sidecarModel;
				++i, neighbor = neighbor->getLeftExpander().module) {
			auto* sidecar = static_cast<CvSidecar*>(neighbor);
			const auto& bank = *static_cast<const CvBank*>(sidecar->getRightExpander().consumerMessage);
			if (bank.frame < 0 || bank.frame != frame - 1)
				continue;
			sidecar->mappings.collect(slot, classId, [&bank](size_t port, float& volts) {
				volts = bank.volts[port];
				return (bank.connected & (1u << port)) != 0;
			});
		}
	}

	void processAudio(const ProcessArgs& args, bool enabled) {
		processTransport(args);
		const float left = inputs[LEFT_INPUT].getVoltage();
		const float right = inputs[RIGHT_INPUT].getNormalVoltage(left);
		inputBlock[0][sample] = left / 5.f;
		inputBlock[1][sample] = right / 5.f;
		outputs[LEFT_OUTPUT].setVoltage(enabled && useWorker ? previousMain[0] : left);
		outputs[RIGHT_OUTPUT].setVoltage(enabled && useWorker ? previousMain[1] : right);
		// Rack flips expander messages on the following sample. Match that delay on the main output.
		previousMain[0] = enabled && haveOutput ? 5.f * playback.out[0][sample] : 0.f;
		previousMain[1] = enabled && haveOutput ? 5.f * playback.out[1][sample] : 0.f;
		auto* neighbor = getRightExpander().module;
		for (int i = 0; i < bridge::maxSidecars && neighbor && neighbor->model == audioOutModel;
				++i, neighbor = neighbor->getRightExpander().module)
			static_cast<AudioOutSidecar*>(neighbor)->send(args.frame, playback, sample, enabled && haveOutput);

		if (useWorker) {
			const int channels = enabled ? std::min(inputs[GATE_INPUT].getChannels(), bridge::voices) : 0;
			const int activeCount = std::max(channels, activeGateVoices);
			int highestActive = 0;
			const bool hasVelocity = inputs[VELOCITY_INPUT].isConnected();
			for (int voice = 0; voice < activeCount; ++voice) {
				const bool wasOn = gates[voice].isHigh();
				const float gate = voice < channels ? inputs[GATE_INPUT].getVoltage(voice) : 0.f;
				gates[voice].process(gate, 0.1f, 1.f);
				const bool on = gates[voice].isHigh();
				if (on)
					highestActive = voice + 1;
				if (wasOn == on)
					continue;
				if (on) {
					const float pitch = inputs[PITCH_INPUT].getPolyVoltage(voice);
					pitches[voice] = static_cast<uint8_t>(std::lround(clamp(midiMiddleC + pitch * semitonesPerOctave, 0.f, 127.f)));
				}
				const float velocity = hasVelocity
					? clamp(inputs[VELOCITY_INPUT].getPolyVoltage(voice) / 10.f, 1.f / 127.f, 1.f) : 0.8f;
				if (noteCount < bridge::maxNotes)
					notes[noteCount++] = {static_cast<uint16_t>(sample), static_cast<uint8_t>(voice), pitches[voice], velocity, on};
			}
			activeGateVoices = highestActive;
		}

		if (++sample == activeBlockFrames) {
			for (int i = 0; i < hostSlots; ++i) {
				auto& input = inputs[CV_INPUTS + i];
				mappings.monitor(i, input.isConnected(), input.getVoltage());
			}
			bridge::Client::Transfer result{generation, false, false, false};
			{
				std::unique_lock<std::mutex> guard(activeLoadMutex, std::try_to_lock);
				if (guard.owns_lock() && audioLoad && audioLoad->finished.load(std::memory_order_acquire)) {
					result = audioLoad->client.transfer(inputBlock, playback, notes.data(), noteCount, generation, submittedNotes, args.sampleRate, blockTransport,
						APP->engine->getBlockFrames(), activeBlockFrames,
						[this, enabled, frame = args.frame](bridge::Slot& slot, std::string_view classId) {
							if (enabled)
								collectControls(slot, classId, frame);
						});
					activeBlockFrames = audioLoad->client.framesPerBlock();
				}
			}
			if (!result.submitted || result.generation != generation) {
				for (auto& gate : gates) {
					gate.reset();
					gate.process(0.f, 0.1f, 1.f);
				}
				activeGateVoices = 0;
			}
			generation = result.generation;
			useWorker = result.running;
			submittedNotes = result.submitted;
			haveOutput = result.output;
			noteCount = 0;
			sample = 0;
		}
	}

	PluginHost() {
		config(0, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configInput(LEFT_INPUT, "Audio left")->description = "Patch the signal to process here for mono effects.";
		configInput(RIGHT_INPUT, "Audio right")->description = "Connect the right channel for stereo effects. With no cable, this takes the left input.";
		configInput(PITCH_INPUT, "Pitch (1 V/octave)")->description = "Connect pitch CV for an instrument. 0 V is middle C, and each polyphonic channel supplies one pitch.";
		configInput(GATE_INPUT, "Gate")->description = "Connect note gates to trigger an instrument. Each polyphonic channel can trigger a voice.";
		configInput(VELOCITY_INPUT, "Velocity")->description = "Optional note velocity (0 to 10 V). Unpatched voices use 80% velocity.";
		configInput(CLOCK_INPUT, "Clock")->description = "Connect a periodic clock and set Clock PPQ in the module menu. With no cable, Patchport uses Internal tempo.";
		configInput(RESET_INPUT, "Transport reset")->description = "A trigger restarts the musical position at the beginning of a bar.";
		for (int i = 0; i < hostSlots; ++i)
			configInput(CV_INPUTS + i, "CV " + std::to_string(i + 1))->description = "Assign a VST3 parameter under Map CV in the module menu.";
		configOutput(LEFT_OUTPUT, "Audio left")->description = "Left channel of the plugin. With no plugin, audio passes through.";
		configOutput(RIGHT_OUTPUT, "Audio right")->description = "Right channel of the plugin. With no plugin, audio passes through.";
		configBypass(LEFT_INPUT, LEFT_OUTPUT);
		configBypass(RIGHT_INPUT, RIGHT_OUTPUT);
	}

	void process(const ProcessArgs& args) override {
		processAudio(args, true);

		if ((args.frame & 31) == 0) {
			for (int i = 0; i < hostSlots; ++i) {
				const float level = std::abs(inputs[CV_INPUTS + i].getVoltage());
				lights[CV_SLOT_LIGHTS + i].setBrightnessSmooth(std::min(1.f, level / 10.f), args.sampleTime * 32.f);
			}
		}
	}

	void processBypass(const ProcessArgs& args) override {
		processAudio(args, false);
		for (int i = 0; i < hostSlots; ++i)
			lights[CV_SLOT_LIGHTS + i].setBrightness(0.f);
	}
};

NVGcolor gray(unsigned char value) {
	return nvgRGB(value, value, value);
}

NVGcolor neutralColor(NVGcolor color) {
	const float level = .2126f * color.r + .7152f * color.g + .0722f * color.b;
	return nvgRGBAf(level, level, level, color.a);
}

struct CvPickerButton : ui::Button {
	std::function<void()> activate;
	bool selected = false;
	bool row = false;
	bool group = false;
	bool muted = false;

	void onAction(const ActionEvent&) override { activate(); }

	void draw(const DrawArgs& args) override {
		if (!row && !selected) {
			ui::Button::draw(args);
			return;
		}
		const auto& font = APP->window->uiFont;
		if (!font)
			return;
		const auto& theme = *bndGetTheme();
		const auto background = theme.menuTheme.innerColor;
		const bool dark = background.r + background.g + background.b < 1.5f;
		if (selected || APP->event->getHoveredWidget() == this) {
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 0.f, 1.f, box.size.x, box.size.y - 2.f, 3.f);
			nvgFillColor(args.vg, selected ? neutralColor(theme.menuItemTheme.innerSelectedColor) :
				dark ? gray(63) : gray(227));
			nvgFill(args.vg);
		}
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 0.f, 0.f, box.size.x - 4.f, box.size.y);
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 13.f);
		nvgTextAlign(args.vg, (row ? NVG_ALIGN_LEFT : NVG_ALIGN_CENTER) | NVG_ALIGN_MIDDLE);
		auto textColor = neutralColor(selected ? theme.menuItemTheme.textSelectedColor : theme.menuTheme.textColor);
		if (muted)
			textColor.a *= .72f;
		else if (group)
			textColor = dark ? gray(211) : gray(66);
		nvgFillColor(args.vg, textColor);
		nvgText(args.vg, row ? 8.f : box.size.x * 0.5f, box.size.y * 0.5f, text.c_str(), nullptr);
		nvgRestore(args.vg);
	}
};

struct CvPickerSearch : ui::TextField {
	std::function<void()> close;
	std::function<void()> accept;

	void onSelectKey(const SelectKeyEvent& event) override {
		if (event.action == GLFW_PRESS && (event.key == GLFW_KEY_ESCAPE || event.key == GLFW_KEY_ENTER ||
				event.key == GLFW_KEY_KP_ENTER)) {
			(event.key == GLFW_KEY_ESCAPE ? close : accept)();
			event.consume(this);
			return;
		}
		ui::TextField::onSelectKey(event);
	}
};

struct CvPickerLabel : ui::Label {
	void draw(const DrawArgs& args) override {
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 0.f, 0.f, box.size.x, box.size.y);
		ui::Label::draw(args);
		nvgRestore(args.vg);
	}
};

struct Vst3Browser : widget::OpaqueWidget {
	struct Scan {
		std::atomic<bool> cancelled{false};
		std::atomic<bool> finished{false};
		std::vector<vstbrowser::Entry> entries;
		bool failed = false;
	};
	struct Row : CvPickerButton {
		std::function<void()> open;
		void onDoubleClick(const DoubleClickEvent& e) override {
			if (open) {
				open();
				e.consume(this);
			}
		}
	};

	ui::MenuOverlay* overlay;
	std::function<void(const std::filesystem::path&)> load;
	std::vector<std::filesystem::path> roots;
	std::shared_ptr<Scan> scanning;
	std::vector<vstbrowser::Entry> entries;
	std::vector<size_t> visibleEntries;
	std::vector<std::pair<size_t, Row*>> rows;
	std::set<std::string> collapsed;
	std::optional<size_t> selected;
	CvPickerSearch* search;
	ui::ScrollWidget* list;
	ui::Label* status;
	ui::Label* detail;
	CvPickerButton* location;
	CvPickerButton* vendors;
	CvPickerButton* types;
	CvPickerButton* loadButton;
	std::string query;
	bool groupByType = false;
	bool treeDirty = false;

	Vst3Browser(ui::MenuOverlay* overlay, Vec sceneSize, std::function<void(const std::filesystem::path&)> load)
		: overlay(overlay), load(std::move(load)) {
		const float width = std::min(650.f, std::max(460.f, sceneSize.x - 24.f));
		box.size = Vec(width, std::min(510.f, std::max(285.f, sceneSize.y - 24.f)));
		const auto close = [overlay] { overlay->requestDelete(); };
		label(Vec(14.f, 13.f), width - 95.f, "Load VST3", 16.f);
		button(this, Vec(width - 76.f, 10.f), Vec(62.f, 25.f), "Cancel", close);
		search = createWidget<CvPickerSearch>(Vec(14.f, 44.f));
		search->box.size = Vec(width - 171.f, 26.f);
		search->placeholder = "Search plugins, vendors or types";
		search->close = close;
		search->accept = [this] {
			refreshSearch();
			if (selected)
				open(*selected);
			else if (visibleEntries.size() == 1)
				open(visibleEntries.front());
		};
		addChild(search);
		button(this, Vec(width - 151.f, 44.f), Vec(137.f, 26.f), "Browse folder…", [this] { browseFolder(); });
		location = button(this, Vec(14.f, 80.f), Vec(142.f, 24.f), "All VST3 folders", [this] { chooseLocation(); });
		vendors = button(this, Vec(164.f, 80.f), Vec(85.f, 24.f), "By vendor", [this] { group(false); });
		types = button(this, Vec(255.f, 80.f), Vec(80.f, 24.f), "By type", [this] { group(true); });
		status = label(Vec(345.f, 82.f), width - 359.f, "");
		list = createWidget<ui::ScrollWidget>(Vec(14.f, 113.f));
		list->box.size = Vec(width - 28.f, box.size.y - 166.f);
		addChild(list);
		detail = label(Vec(14.f, box.size.y - 37.f), width - 125.f, "", 11.f);
		loadButton = button(this, Vec(width - 105.f, box.size.y - 40.f), Vec(91.f, 26.f), "Load", [this] {
			if (selected)
				open(*selected);
		});
		const auto folders = readVst3Folders(preferencesPath());
		const auto start = folders.start == "all" ? std::string{} : vst3Directory(folders);
		if (start.empty())
			startScan(allLocations(), "All VST3 folders");
		else {
			const auto directory = std::filesystem::u8path(start);
			startScan({directory}, directory.filename().u8string());
		}
	}

	~Vst3Browser() override {
		*alive = false;
		if (scanning)
			scanning->cancelled.store(true, std::memory_order_relaxed);
	}

	ui::Label* label(Vec pos, float width, const std::string& text, float size = 13.f) {
		auto* label = createWidget<CvPickerLabel>(pos);
		label->box.size = Vec(width, 21.f);
		label->text = text;
		label->fontSize = size;
		label->color = neutralColor(bndGetTheme()->menuTheme.textColor);
		addChild(label);
		return label;
	}

	static Row* button(widget::Widget* parent, Vec pos, Vec size, const std::string& text, std::function<void()> action) {
		auto* item = createWidget<Row>(pos);
		item->box.size = size;
		item->text = text;
		item->activate = std::move(action);
		parent->addChild(item);
		return item;
	}

	static std::vector<std::filesystem::path> allLocations() {
		const auto settings = readVst3Folders(preferencesPath());
		auto locations = defaultVst3Directories();
		for (const auto& path : settings.saved)
			locations.push_back(std::filesystem::u8path(path));
		if (!settings.lastPlugin.empty())
			locations.push_back(std::filesystem::u8path(settings.lastPlugin).parent_path());
		return locations;
	}

	std::shared_ptr<bool> alive = std::make_shared<bool>(true);

	void chooseLocation() {
		auto* menu = createMenu();
		const auto token = alive;
		menu->addChild(createMenuItem("All VST3 folders", "", [this, token] {
			if (*token)
				startScan(allLocations(), "All VST3 folders");
		}));
		const auto locations = allLocations();
		std::set<std::wstring> seen;
		for (const auto& path : locations) {
			std::error_code error;
			if (!std::filesystem::is_directory(path, error) || !seen.insert(vstbrowser::pathKey(path)).second)
				continue;
			menu->addChild(createMenuItem(path.u8string(), "", [this, token, path] {
				if (*token)
					startScan({path}, path.filename().u8string());
			}));
		}
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Refresh current folder", "", [this, token] {
			if (*token)
				startScan(roots, location->text);
		}));
	}

	void browseFolder() {
		const auto initial = vst3Directory(readVst3Folders(preferencesPath()));
		const std::unique_ptr<char, decltype(&std::free)> selectedFolder(
			osdialog_file(OSDIALOG_OPEN_DIR, initial.empty() ? nullptr : initial.c_str(), nullptr, nullptr), std::free);
		if (!selectedFolder)
			return;
		auto path = std::filesystem::u8path(selectedFolder.get());
		// Treat navigation into Contents as a selection of the enclosing bundle.
		for (auto parent = path; parent.has_relative_path(); parent = parent.parent_path()) {
			if (vstbrowser::hasVst3Extension(parent)) {
				path = parent;
				break;
			}
		}
		startScan({path}, path.filename().empty() ? path.u8string() : path.filename().u8string());
		APP->event->setSelectedWidget(search);
	}

	void startScan(std::vector<std::filesystem::path> locations, const std::string& title) {
		if (scanning)
			scanning->cancelled.store(true, std::memory_order_relaxed);
		roots = std::move(locations);
		location->text = title;
		entries.clear();
		selected.reset();
		collapsed.clear();
		list->offset = Vec();
		scanning = std::make_shared<Scan>();
		const auto job = scanning;
		if (!BackgroundWork::submit([job, locations = roots] {
			try {
				job->entries = vstbrowser::scan(locations, job->cancelled);
			}
			catch (...) {
				job->failed = true;
			}
			job->finished.store(true, std::memory_order_release);
		})) {
			job->failed = true;
			job->finished.store(true, std::memory_order_release);
		}
		rebuild();
	}

	void group(bool byType) {
		groupByType = byType;
		collapsed.clear();
		list->offset = Vec();
		rebuild();
	}

	void select(size_t index) {
		selected = index;
		detail->text = entries[index].path.u8string();
		loadButton->show();
		for (const auto& [entry, row] : rows)
			row->selected = entry == index;
	}

	void open(size_t index) {
		load(entries[index].path);
		overlay->requestDelete();
	}

	void rebuild() {
		visibleEntries.clear();
		rows.clear();
		list->container->clearChildren();
		vendors->selected = !groupByType;
		types->selected = groupByType;
		loadButton->visible = selected.has_value();
		detail->text = selected ? entries[*selected].path.u8string() : "";
		if (scanning) {
			status->text = "Scanning folders…";
			return;
		}
		std::vector<std::string> words;
		std::istringstream input(string::lowercase(query));
		for (std::string word; input >> word;)
			words.push_back(word);
		std::map<std::string, std::vector<size_t>> groups;
		for (size_t i = 0; i < entries.size(); ++i) {
			const auto& entry = entries[i];
			const auto searchable = string::lowercase(entry.name + " " + entry.vendor + " " + entry.type + entry.tags);
			if (!std::all_of(words.begin(), words.end(), [&](const auto& word) { return searchable.find(word) != std::string::npos; }))
				continue;
			visibleEntries.push_back(i);
			groups[string::lowercase(groupByType ? entry.type : entry.vendor)].push_back(i);
		}
		constexpr float rowHeight = 24.f;
		float y = 0.f;
		for (const auto& [key, items] : groups) {
			const auto& first = entries[items.front()];
			const bool isCollapsed = collapsed.count(key) != 0;
			const auto title = groupByType ? first.type : first.vendor;
			auto* header = button(list->container, Vec(0.f, y), Vec(list->box.size.x - 14.f, rowHeight),
				(isCollapsed ? "▸  " : "▾  ") + title + " (" + std::to_string(items.size()) + ")", [this, key] {
					if (!collapsed.erase(key))
						collapsed.insert(key);
					treeDirty = true;
				});
			header->row = true;
			header->group = true;
			y += rowHeight;
			if (isCollapsed)
				continue;
			for (size_t index : items) {
				const auto& entry = entries[index];
				auto* row = button(list->container, Vec(15.f, y), Vec(list->box.size.x - 29.f, rowHeight),
					entry.name + "  ·  " + (groupByType ? entry.vendor : entry.type), [this, index] { select(index); });
				row->open = [this, index] { open(index); };
				row->row = true;
				row->selected = selected == index;
				rows.emplace_back(index, row);
				y += rowHeight;
			}
		}
		status->text = entries.empty() ? "No VST3 plugins found" : visibleEntries.empty() ? "No matches" :
			std::to_string(visibleEntries.size()) + " plugins";
	}

	void refreshSearch() {
		if (query == search->text)
			return;
		query = search->text;
		selected.reset();
		collapsed.clear();
		list->offset = Vec();
		rebuild();
	}

	void step() override {
		box.pos = overlay->box.size.minus(box.size).div(2.f).max(Vec());
		refreshSearch();
		if (treeDirty) {
			treeDirty = false;
			rebuild();
		}
		if (scanning && scanning->finished.load(std::memory_order_acquire)) {
			entries = std::move(scanning->entries);
			const bool failed = scanning->failed;
			scanning.reset();
			std::stable_sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
				return string::lowercase(a.name) < string::lowercase(b.name);
			});
			rebuild();
			if (failed)
				status->text = "Could not scan folders";
		}
		widget::OpaqueWidget::step();
	}

	void draw(const DrawArgs& args) override {
		const auto& theme = bndGetTheme()->menuTheme;
		auto background = neutralColor(theme.innerColor);
		background.a = 1.f;
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0.f, 0.f, box.size.x, box.size.y, 7.f);
		nvgFillColor(args.vg, background);
		nvgFill(args.vg);
		nvgStrokeColor(args.vg, neutralColor(theme.outlineColor));
		nvgStroke(args.vg);
		widget::OpaqueWidget::draw(args);
	}
};

void openVst3Browser(PluginHost* host) {
	auto* overlay = new ui::MenuOverlay;
	overlay->bgColor = nvgRGBA(0, 0, 0, 100);
	auto* browser = new Vst3Browser(overlay, APP->scene->box.size, [id = host->id](const auto& path) {
		auto* module = APP->engine->getModule(id);
		if (module && module->model == hostModel)
			static_cast<PluginHost*>(module)->selectPlugin(path.u8string(), APP->engine->getSampleRate(), APP->engine->getBlockFrames());
	});
	overlay->addChild(browser);
	APP->scene->addChild(overlay);
	APP->event->setSelectedWidget(browser->search);
}

struct CvPicker : widget::OpaqueWidget {
	struct Result {
		uint32_t id;
		std::string title;
		std::string label;
		std::vector<std::string> path;
		std::string searchable;
		bool matches = true;
	};
	struct Group {
		std::string key;
		std::string title;
		bool expanded = false;
		bool searchCollapsed = false;
		size_t matches = 0;
		std::map<std::string, Group> children;
		std::vector<Result*> parameters;
	};

	ui::MenuOverlay* overlay;
	std::string classId;
	std::vector<CvMapping> mappings;
	std::function<void(size_t, CvMapping)> assign;
	std::function<float(size_t)> readVoltage;
	std::vector<Result> results;
	Group root;
	std::vector<std::pair<uint32_t, CvPickerButton*>> rows;
	std::vector<CvPickerButton*> inputs;
	std::array<CvPickerButton*, cvRangeNames.size()> ranges{};
	CvPickerSearch* search;
	ui::ScrollWidget* list;
	ui::Label* count;
	ui::Label* learnHint;
	ui::Label* current;
	ui::Label* signal;
	CvPickerButton* mode;
	CvPickerButton* clear;
	CvPickerButton* groupsTab;
	CvPickerButton* allTab;
	CvPickerButton* hiddenTab;
	CvPickerButton* learn;
	std::function<bool(bool)> armLearn;
	std::function<LONG64()> pollLearn;
	bool learning = false;
	HiddenGroups hidden;
	std::function<bool(const std::string&, bool)> persistVisibility;
	std::string query;
	size_t active = 0;
	bool browseGroups = true;
	bool showHidden = false;
	bool saveFailed = false;
	bool treeDirty = false;
	bool queryChanged = false;
	size_t visibleRows = 0;

	CvPicker(ui::MenuOverlay* overlay, const bridge::ParameterList& catalog, std::vector<CvMapping> mappings,
			std::function<void(size_t, CvMapping)> assign, std::function<float(size_t)> readVoltage,
			const std::string& unavailable, size_t input, float sceneHeight,
			HiddenGroups hidden = {}, std::function<bool(const std::string&, bool)> persistVisibility = {})
		: overlay(overlay), classId(catalog.classId), mappings(std::move(mappings)), assign(std::move(assign)),
		  readVoltage(std::move(readVoltage)),
		  hidden(std::move(hidden)), persistVisibility(std::move(persistVisibility)), active(input) {
		constexpr float width = 498.f;
		constexpr float listTop = 141.f;
		box.size = Vec(width, std::min(460.f, std::max(285.f, sceneHeight - 24.f)));
		const auto close = [overlay] { overlay->requestDelete(); };
		makeLabel(Vec(14.f, 13.f), "Map CV", 16.f);
		learnHint = makeLabel(Vec(94.f, 14.f), "", 11.f);
		learnHint->box.size.x = 215.f;
		learn = makeButton(this, Vec(310.f, 10.f), Vec(104.f, 25.f), "Learn", [this] { toggleLearn(); });
		learn->hide();
		makeButton(this, Vec(width - 76.f, 10.f), Vec(62.f, 25.f), "Done", close);

		const float inputWidth = (width - 28.f) / this->mappings.size();
		for (size_t i = 0; i < this->mappings.size(); ++i)
			inputs.push_back(makeButton(this, Vec(14.f + i * inputWidth, 43.f), Vec(inputWidth - 4.f, 25.f),
				"CV " + std::to_string(i + 1), [this, i] {
					stopLearn();
					learnHint->text.clear();
					active = i;
					updateSelection();
				}));

		search = createWidget<CvPickerSearch>(Vec(14.f, 78.f));
		search->box.size = Vec(width - 140.f, 26.f);
		search->placeholder = "Search parameter name or group";
		search->close = close;
		search->accept = [this] {
			refreshResults();
			if (!query.empty()) {
				const auto first = std::find_if(results.begin(), results.end(), [](const auto& result) { return result.matches; });
				if (first != results.end() && std::none_of(first + 1, results.end(), [](const auto& result) { return result.matches; }))
					map(first->id);
			}
		};
		addChild(search);
		count = makeLabel(Vec(width - 115.f, 82.f), "");
		groupsTab = makeButton(this, Vec(14.f, 110.f), Vec(72.f, 23.f), "Groups", [this] { browse(true); });
		allTab = makeButton(this, Vec(91.f, 110.f), Vec(111.f, 23.f), "All parameters", [this] { browse(false); });
		hiddenTab = makeButton(this, Vec(width - 147.f, 110.f), Vec(133.f, 23.f), "Show hidden", [this] {
			showHidden = !showHidden;
			list->offset = Vec();
			treeDirty = true;
		});
		list = createWidget<ui::ScrollWidget>(Vec(14.f, listTop));
		list->box.size = Vec(width - 28.f, box.size.y - listTop - 99.f);
		addChild(list);

		current = makeLabel(Vec(14.f, box.size.y - 84.f), "");
		current->box.size.x = width - 134.f;
		clear = makeButton(this, Vec(width - 110.f, box.size.y - 88.f), Vec(96.f, 24.f), "Clear mapping",
			[this] { save({}); });
		signal = makeLabel(Vec(14.f, box.size.y - 57.f), "");
		signal->box.size.x = width - 134.f;
		mode = makeButton(this, Vec(width - 110.f, box.size.y - 61.f), Vec(96.f, 24.f), "Direct CV", [this] {
			auto mapping = this->mappings[active];
			mapping.setModulated(!mapping.modulated, this->readVoltage(active));
			save(std::move(mapping));
		});
		makeLabel(Vec(14.f, box.size.y - 30.f), "Input range");
		for (size_t i = 0; i < ranges.size(); ++i)
			ranges[i] = makeButton(this, Vec(92.f + 101.f * i, box.size.y - 35.f), Vec(96.f, 25.f),
				cvRangeNames[i], [this, i] {
					auto mapping = this->mappings[active];
					mapping.range = CvRange(i);
					save(std::move(mapping));
				});

		std::unordered_map<std::string, size_t> titleCount;
		for (const auto& entry : catalog.entries)
			++titleCount[entry.title];
		for (const auto& entry : catalog.entries) {
			const auto id = std::to_string(entry.id);
			std::string title = entry.title.empty() ? "Parameter " + id : entry.title;
			if (!entry.title.empty() && titleCount[entry.title] > 1)
				title += "  #" + id;
			std::vector<std::string> path;
			std::istringstream units(entry.group);
			for (std::string unit; std::getline(units, unit, bridge::groupSeparator);)
				path.push_back(unit);
			std::string label = title;
			for (size_t i = 0; i < path.size(); ++i)
				label += (i ? " › " : "  ·  ") + path[i];
			results.push_back({entry.id, title, label, std::move(path), rack::string::lowercase(label) + " " + id});
		}
		std::stable_sort(results.begin(), results.end(), [](const auto& a, const auto& b) { return a.searchable < b.searchable; });
		for (auto& result : results) {
			auto* branch = &root;
			for (const auto& unit : result.path) {
				const auto name = rack::string::lowercase(unit);
				const auto key = branch == &root ? "group:" + name : branch->key + bridge::groupSeparator + name;
				branch = &branch->children[name];
				branch->title = unit;
				branch->key = key;
			}
			branch->parameters.push_back(&result);
		}
		if (!root.children.empty() && !root.parameters.empty()) {
			auto& ungrouped = root.children["\xff"];
			ungrouped.title = "Ungrouped";
			ungrouped.key = "ungrouped";
			ungrouped.parameters.insert(ungrouped.parameters.end(), root.parameters.begin(), root.parameters.end());
			root.parameters.clear();
		}
		if (results.empty()) {
			makeLabel(Vec(14.f, listTop + 8.f), unavailable);
			search->hide();
			list->hide();
			groupsTab->hide();
			allTab->hide();
		}
		updateResults();
	}

	~CvPicker() override { stopLearn(); }

	void setLearnCallbacks(std::function<bool(bool)> arm, std::function<LONG64()> poll) {
		armLearn = std::move(arm);
		pollLearn = std::move(poll);
		learn->visible = !results.empty();
	}

	void stopLearn() {
		if (!learning)
			return;
		armLearn(false);
		learning = false;
		learn->selected = false;
		learn->text = "Learn";
	}

	void toggleLearn() {
		if (learning) {
			stopLearn();
			learnHint->text.clear();
			return;
		}
		if (!armLearn || !armLearn(true)) {
			learnHint->text = "VST3 editor unavailable";
			return;
		}
		learning = true;
		learn->selected = true;
		learn->text = "Cancel Learn";
		learnHint->text = "Move a control in the VST3 editor";
	}

	ui::Label* makeLabel(Vec pos, const std::string& text, float size = 13.f) {
		auto* label = createWidget<CvPickerLabel>(pos);
		label->box.size = Vec(box.size.x - pos.x - 6.f, 21.f);
		label->text = text;
		label->fontSize = size;
		label->color = neutralColor(bndGetTheme()->menuTheme.textColor);
		addChild(label);
		return label;
	}

	static CvPickerButton* makeButton(widget::Widget* parent, Vec pos, Vec size, const std::string& text,
			std::function<void()> activate) {
		auto* button = createWidget<CvPickerButton>(pos);
		button->box.size = size;
		button->text = text;
		button->activate = std::move(activate);
		parent->addChild(button);
		return button;
	}

	void save(CvMapping mapping) {
		stopLearn();
		learnHint->text.clear();
		assign(active, mapping);
		mappings[active] = std::move(mapping);
		updateSelection();
	}

	void map(uint32_t parameter) {
		const auto found = std::find_if(results.begin(), results.end(), [&](const Result& row) { return row.id == parameter; });
		if (found != results.end()) {
			auto mapping = mappings[active];
			mapping.classId = classId;
			mapping.parameter = parameter;
			mapping.title = found->title;
			save(std::move(mapping));
		}
	}

	void updateSelection() {
		const auto& mapping = mappings[active];
		const bool assigned = !mapping.classId.empty();
		for (size_t i = 0; i < inputs.size(); ++i)
			inputs[i]->selected = i == active;
		for (size_t i = 0; i < ranges.size(); ++i)
			ranges[i]->selected = i == size_t(mapping.range);
		for (const auto& [id, row] : rows)
			row->selected = assigned && mapping.classId == classId && id == mapping.parameter;
		clear->visible = assigned;
		mode->visible = assigned;
		mode->selected = mapping.modulated;
		mode->text = mapping.modulated ? "Modulation" : "Direct CV";
		const auto found = std::find_if(results.begin(), results.end(), [&](const Result& row) { return row.id == mapping.parameter; });
		current->text = !assigned ? "Unassigned" :
			mapping.classId != classId ? "Saved assignment for another VST3" :
			found == results.end() ? "Saved parameter unavailable" : found->label;
	}

	void browse(bool groups) {
		browseGroups = groups;
		list->offset = Vec();
		treeDirty = true;
	}

	CvPickerButton* addResultRow(const std::string& title, size_t depth, std::function<void()> action) {
		constexpr float rowHeight = 24.f;
		const float indent = 14.f * depth;
		auto* row = makeButton(list->container, Vec(indent, rowHeight * visibleRows++),
			Vec(list->box.size.x - indent - 15.f, rowHeight), title, std::move(action));
		row->row = true;
		return row;
	}

	void addParameter(const Result& result, size_t depth, bool fullLabel) {
		auto* row = addResultRow(fullLabel ? result.label : result.title, depth, [this, id = result.id] { map(id); });
		rows.emplace_back(result.id, row);
	}

	size_t countMatches(Group& branch, bool suppressed = false) {
		if (queryChanged)
			branch.searchCollapsed = false;
		suppressed = suppressed || (browseGroups && !showHidden && hidden.count(branch.key));
		if (suppressed)
			for (auto* result : branch.parameters)
				result->matches = false;
		branch.matches = std::count_if(branch.parameters.begin(), branch.parameters.end(), [](const auto* result) { return result->matches; });
		for (auto& [key, child] : branch.children)
			branch.matches += countMatches(child, suppressed);
		return branch.matches;
	}

	void setGroupHidden(const std::string& key, bool hide) {
		if (persistVisibility && !persistVisibility(key, hide)) {
			saveFailed = true;
			treeDirty = true;
			return;
		}
		saveFailed = false;
		if (hide)
			hidden.insert(key);
		else
			hidden.erase(key);
		treeDirty = true;
	}

	void addGroup(Group& branch, size_t depth, bool searching) {
		for (auto& [key, child] : branch.children) {
			if (!child.matches)
				continue;
			auto* group = &child;
			const bool isHidden = hidden.count(group->key);
			const bool expanded = searching ? !group->searchCollapsed : group->expanded;
			auto* row = addResultRow((expanded ? "▾  " : "▸  ") + group->title, depth, [this, group, searching] {
				if (searching)
					group->searchCollapsed = !group->searchCollapsed;
				else
					group->expanded = !group->expanded;
				treeDirty = true;
			});
			row->group = true;
			row->muted = isHidden;
			constexpr float actionWidth = 67.f;
			row->box.size.x -= actionWidth;
			auto* action = makeButton(list->container, row->box.getTopRight(), Vec(actionWidth, row->box.size.y),
				isHidden ? "Unhide" : "Hide", [this, key = group->key, isHidden] { setGroupHidden(key, !isHidden); });
			action->row = true;
			action->muted = !isHidden;
			if (expanded)
				addGroup(*group, depth + 1, searching);
		}
		for (const auto* result : branch.parameters)
			if (result->matches)
				addParameter(*result, depth, false);
	}

	void updateResults() {
		std::istringstream words(rack::string::lowercase(query));
		std::vector<std::string> tokens;
		for (std::string word; words >> word;)
			tokens.push_back(word);
		for (auto& result : results)
			result.matches = std::all_of(tokens.begin(), tokens.end(), [&](const auto& token) {
				return result.searchable.find(token) != std::string::npos;
			});
		const auto matches = countMatches(root);
		queryChanged = false;
		rows.clear();
		list->container->clearChildren();
		visibleRows = 0;
		groupsTab->selected = browseGroups;
		allTab->selected = !browseGroups;
		hiddenTab->visible = browseGroups && !hidden.empty() && !results.empty();
		hiddenTab->selected = showHidden;
		hiddenTab->text = "Show hidden (" + std::to_string(hidden.size()) + ")";
		if (browseGroups) {
			addGroup(root, 0, !tokens.empty());
		}
		else {
			for (const auto& result : results)
				if (result.matches)
					addParameter(result, 0, true);
		}
		count->text = saveFailed ? "Save failed" : results.empty() ? "" : !matches ? "No matches" :
			tokens.empty() ? std::to_string(matches) + " parameters" : std::to_string(matches) + " / " + std::to_string(results.size());
		updateSelection();
	}

	void refreshResults() {
		if (query != search->text) {
			query = search->text;
			list->offset = Vec();
			treeDirty = true;
			queryChanged = true;
		}
		if (treeDirty) {
			treeDirty = false;
			updateResults();
		}
	}

	void step() override {
		box.pos = overlay->box.size.minus(box.size).div(2.f).max(Vec());
		refreshResults();
		if (learning) {
			const auto result = pollLearn();
			if (result == bridge::learnIdle) {
				stopLearn();
				learnHint->text = "Learn stopped. Click Learn to retry";
			}
			else if (result >= bridge::learnedParameter) {
				stopLearn();
				map(static_cast<uint32_t>(result));
				learnHint->text = "Assigned to CV " + std::to_string(active + 1);
			}
		}
		const float volts = readVoltage(active);
		const auto& mapping = mappings[active];
		const bool connected = std::isfinite(volts);
		signal->text = connected ? rack::string::f("%+.2f V", volts) : "No CV signal";
		if (connected || mapping.modulated)
			signal->text += rack::string::f("   →   %.1f%%", 100.f * mapping.value(volts));
		if (connected && (volts < mapping.low() || volts > mapping.high()))
			signal->text += volts < mapping.low() ? "   ·   Below range" : "   ·   Above range";
		if (mapping.modulated)
			signal->text += rack::string::f("   ·   Base %.0f%%   Depth %+.0f%%", 100.f * mapping.base, 100.f * mapping.depth);
		widget::OpaqueWidget::step();
	}

	void draw(const DrawArgs& args) override {
		const auto& theme = bndGetTheme()->menuTheme;
		auto background = neutralColor(theme.innerColor);
		background.a = 1.f;
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0.f, 0.f, box.size.x, box.size.y, 7.f);
		nvgFillColor(args.vg, background);
		nvgFill(args.vg);
		nvgStrokeColor(args.vg, neutralColor(theme.outlineColor));
		nvgStroke(args.vg);
		widget::OpaqueWidget::draw(args);
	}
};

inline PluginHost* findHost(int64_t id) {
	auto* context = APP;
	auto* module = context && context->engine && id >= 0 ? context->engine->getModule(id) : nullptr;
	return module && module->model == hostModel ? static_cast<PluginHost*>(module) : nullptr;
}

inline CvSidecar* findCvSidecar(int64_t id) {
	auto* context = APP;
	auto* module = context && context->engine && id >= 0 ? context->engine->getModule(id) : nullptr;
	return module && module->model == sidecarModel ? static_cast<CvSidecar*>(module) : nullptr;
}

inline AudioOutSidecar* findAudioOutSidecar(int64_t id) {
	auto* context = APP;
	auto* module = context && context->engine && id >= 0 ? context->engine->getModule(id) : nullptr;
	return module && module->model == audioOutModel ? static_cast<AudioOutSidecar*>(module) : nullptr;
}

template <class Owner, size_t Size>
void openCvPicker(Owner* owner, CvMappings<Size>& mappings, PluginHost* host, size_t input = 0, const std::string& disconnected = {}) {
	if (!owner)
		return;
	const int64_t ownerId = owner->id;
	const Model* ownerModel = owner->model;
	auto locateMappings = [ownerId, ownerModel]() -> CvMappings<Size>* {
		auto* context = APP;
		auto* module = context && context->engine && ownerId >= 0 ? context->engine->getModule(ownerId) : nullptr;
		if (!module || module->model != ownerModel)
			return nullptr;
		return &static_cast<Owner*>(module)->mappings;
	};
	const auto catalog = host ? host->parameters() : nullptr;
	const bridge::ParameterList empty;
	const auto settings = preferencesPath();
	const auto classId = catalog ? catalog->classId : std::string{};
	const auto slots = mappings.snapshot();
	auto* overlay = new ui::MenuOverlay;
	overlay->bgColor = nvgRGBA(0, 0, 0, 100);
	auto* picker = new CvPicker(overlay, catalog ? *catalog : empty, {slots.begin(), slots.end()},
		[locateMappings](size_t slot, CvMapping mapping) {
			if (auto* target = locateMappings())
				target->assign(slot, std::move(mapping));
		},
		[locateMappings](size_t slot) {
			auto* target = locateMappings();
			return target ? target->voltages[slot].load(std::memory_order_relaxed) : NAN;
		},
		!disconnected.empty() ? disconnected : catalog ? "No assignable VST3 parameters" : "Load a VST3 to assign CV",
		input, APP->scene->box.size.y, catalog ? readHiddenGroups(settings, classId) : HiddenGroups{},
		[settings, classId](const std::string& key, bool hide) { return writeHiddenGroup(settings, classId, key, hide); });
	if (host && catalog) {
		const int64_t hostId = host->id;
		picker->setLearnCallbacks(
			[hostId, catalog](bool armed) {
				auto* target = findHost(hostId);
				return target && target->setParameterLearn(catalog, armed);
			},
			[hostId, catalog] {
				auto* target = findHost(hostId);
				return target ? target->parameterLearnStatus(catalog) : bridge::learnIdle;
			});
	}
	overlay->addChild(picker);
	APP->scene->addChild(overlay);
	if (picker->search->visible)
		APP->event->setSelectedWidget(picker->search);
}

bool hasCvSidecarOnLeft(Module* module) {
	const auto id = module->getLeftExpander().moduleId;
	const auto* neighbor = id >= 0 ? APP->engine->getModule(id) : nullptr;
	return neighbor && neighbor->model == sidecarModel;
}

PluginHost* sidecarHost(CvSidecar* sidecar, int* distance = nullptr) {
	Module* current = sidecar;
	for (int i = 0; i < bridge::maxSidecars; ++i) {
		const auto neighborId = current->getRightExpander().moduleId;
		current = neighborId >= 0 ? APP->engine->getModule(neighborId) : nullptr;
		if (!current || (current->model != hostModel && current->model != sidecarModel))
			break;
		if (current->model == hostModel) {
			if (distance)
				*distance = i + 1;
			return static_cast<PluginHost*>(current);
		}
	}
	return nullptr;
}

PluginHost* audioOutHost(AudioOutSidecar* sidecar, int* distance = nullptr) {
	Module* current = sidecar;
	for (int i = 0; i < bridge::maxSidecars; ++i) {
		const auto id = current->getLeftExpander().moduleId;
		current = id >= 0 ? APP->engine->getModule(id) : nullptr;
		if (!current || (current->model != hostModel && current->model != audioOutModel))
			break;
		if (current->model == hostModel) {
			if (distance)
				*distance = i + 1;
			return static_cast<PluginHost*>(current);
		}
	}
	return nullptr;
}

bool hasAudioOutOnRight(Module* module) {
	const auto id = module->getRightExpander().moduleId;
	const auto* neighbor = id >= 0 ? APP->engine->getModule(id) : nullptr;
	return neighbor && neighbor->model == audioOutModel;
}

void openSidecarPicker(CvSidecar* sidecar, size_t input = 0) {
	if (!sidecar)
		return;
	auto* host = sidecarHost(sidecar);
	openCvPicker(sidecar, sidecar->mappings, host, input,
		host ? "" : "Place directly to the left of Patchport or another active CV In");
}

NVGcolor panelGray(unsigned char light, unsigned char dark) {
	return gray(settings::preferDarkPanels ? dark : light);
}

NVGcolor panelAccent(size_t accent) {
	const auto& color = accentColors[accent];
	return settings::preferDarkPanels ? color.bright : color.onLight;
}

size_t hostAccent(const PluginHost* host) {
	return host ? host->accent.load(std::memory_order_relaxed) : 1;
}

NVGcolor displayAccent(const PluginHost* host, float opacity = 1.f) {
	auto ink = accentColors[hostAccent(host)].bright;
	ink.a = opacity;
	return ink;
}

struct CvConnectionStrip : widget::Widget {
	PatchportModule* module = nullptr;
	bool left = false;
	bool right = false;
	size_t accent = 1;
	std::vector<int64_t> draggedIds;
	Vec lastPosition;

	bool connected() const { return left || right; }

	void onHover(const HoverEvent& e) override {
		if (connected())
			e.consume(this);
	}

	void onButton(const ButtonEvent& e) override {
		if (module && connected() && !settings::lockModules && e.button == GLFW_MOUSE_BUTTON_LEFT)
			e.consume(this);
	}

	void onDragStart(const DragStartEvent& e) override {
		draggedIds.clear();
		if (!module || e.button != GLFW_MOUSE_BUTTON_LEFT || settings::lockModules)
			return;
		auto* host = module->model == hostModel ? static_cast<PluginHost*>(module) :
			module->model == audioOutModel ? audioOutHost(static_cast<AudioOutSidecar*>(module)) :
			sidecarHost(static_cast<CvSidecar*>(module));
		if (!host)
			return;
		auto* rack = APP->scene->rack;
		draggedIds.push_back(host->id);
		Module* neighbor = host;
		for (int i = 0; i < bridge::maxSidecars; ++i) {
			const auto id = neighbor->getLeftExpander().moduleId;
			neighbor = id >= 0 ? APP->engine->getModule(id) : nullptr;
			if (!neighbor || neighbor->model != sidecarModel)
				break;
			draggedIds.push_back(neighbor->id);
		}
		neighbor = host;
		for (int i = 0; i < bridge::maxSidecars; ++i) {
			const auto id = neighbor->getRightExpander().moduleId;
			neighbor = id >= 0 ? APP->engine->getModule(id) : nullptr;
			if (!neighbor || neighbor->model != audioOutModel)
				break;
			draggedIds.push_back(neighbor->id);
		}
		if (draggedIds.size() < 2 || std::find(draggedIds.begin(), draggedIds.end(), module->id) == draggedIds.end()) {
			draggedIds.clear();
			return;
		}
		lastPosition = rack->getMousePos();
		rack->updateModuleOldPositions();
	}

	void onDragMove(const DragMoveEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || draggedIds.empty() || settings::lockModules)
			return;
		auto* rack = APP->scene->rack;
		const Vec delta = (rack->getMousePos() - lastPosition).div(app::RACK_GRID_SIZE).round().mult(app::RACK_GRID_SIZE);
		if (delta.equals(Vec()))
			return;
		std::vector<ModuleWidget*> group;
		for (const auto id : draggedIds) {
			auto* widget = rack->getModule(id);
			if (!widget)
				return;
			group.push_back(widget);
		}
		const auto previousSelection = rack->getSelected();
		rack->deselectAll();
		for (auto* widget : group)
			rack->select(widget);
		const Vec oldPosition = group.front()->box.pos;
		rack->setSelectionPosNearest(delta);
		lastPosition += group.front()->box.pos - oldPosition;
		rack->deselectAll();
		for (auto* widget : previousSelection)
			rack->select(widget);
	}

	void onDragEnd(const DragEndEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || draggedIds.empty())
			return;
		draggedIds.clear();
		auto* action = APP->scene->rack->getModuleDragAction();
		if (action->isEmpty())
			delete action;
		else
			APP->history->push(action);
	}

	void draw(const DrawArgs& args) override {
		if (!connected())
			return;
		constexpr float inset = 11.f;
		const float start = left ? 0.f : inset;
		const float end = right ? box.size.x : box.size.x - inset;
		const float y = box.size.y * .5f;
		const bool active = APP->event->getHoveredWidget() == this || !draggedIds.empty();
		const float thickness = active ? 2.4f : 1.7f;
		nvgBeginPath(args.vg);
		nvgRect(args.vg, start, y - thickness * .5f - .6f, end - start, thickness + 1.2f);
		nvgFillColor(args.vg, gray(60));
		nvgFill(args.vg);
		nvgBeginPath(args.vg);
		nvgRect(args.vg, start, y - thickness * .5f, end - start, thickness);
		if (!left)
			nvgCircle(args.vg, start, y, 2.f);
		if (!right)
			nvgCircle(args.vg, end, y, 2.f);
		nvgFillColor(args.vg, panelAccent(accent));
		nvgFill(args.vg);
	}
};

struct AccentChange : history::ModuleAction {
	size_t before = 0;
	size_t after = 0;

	void apply(size_t value) {
		auto* module = APP->engine->getModule(moduleId);
		if (module && module->model == hostModel)
			static_cast<PluginHost*>(module)->accent.store(value, std::memory_order_relaxed);
	}
	void undo() override { apply(before); }
	void redo() override { apply(after); }
};

void addAccentMenu(ui::Menu* menu, PluginHost* host) {
	if (!host)
		return;
	const int64_t hostId = host->id;
	menu->addChild(createSubmenuItem("Accent color", accentColors[host->accent.load(std::memory_order_relaxed)].name,
		[hostId](ui::Menu* choices) {
			for (size_t i = 0; i < accentColors.size(); ++i) {
				choices->addChild(createCheckMenuItem(accentColors[i].name, "",
					[hostId, i] {
						auto* target = findHost(hostId);
						return target && target->accent.load(std::memory_order_relaxed) == i;
					},
					[hostId, i] {
						auto* target = findHost(hostId);
						if (!target)
							return;
						const auto previous = target->accent.exchange(i, std::memory_order_relaxed);
						if (previous == i)
							return;
						auto* change = new AccentChange;
						change->name = "change Patchport accent color";
						change->moduleId = target->id;
						change->before = previous;
						change->after = i;
						APP->history->push(change);
					}));
			}
		}));
}

struct OutputPort : app::ThemedSvgPort {
	OutputPort() {
		setSvg(window::Svg::load(asset::system("res/ComponentLibrary/PJ301M-dark.svg")),
			window::Svg::load(asset::system("res/ComponentLibrary/PJ301M.svg")));
	}
};

struct PanelButton : ui::Button {
	std::function<void()> activate;
	PluginHost* editorHost = nullptr;
	bool isEditor = false;
	std::shared_ptr<window::Svg> released = window::Svg::load(asset::system("res/ComponentLibrary/VCVButton_0.svg"));
	std::shared_ptr<window::Svg> pressed = window::Svg::load(asset::system("res/ComponentLibrary/VCVButton_1.svg"));

	bool enabled() const {
		return !isEditor || (editorHost && editorHost->canOpenEditor());
	}

	void onAction(const ActionEvent&) override {
		if (activate && enabled())
			activate();
	}

	void draw(const DrawArgs& args) override {
		const auto& font = APP->window->uiFont;
		if (!font)
			return;

		const bool active = enabled();
		const bool down = active && APP->event->getDraggedWidget() == this;
		const bool hovered = active && APP->event->getHoveredWidget() == this;
		const auto& face = down ? pressed : released;
		const auto size = face->getSize();
		const Vec center(box.size.x * .5f, 22.f);
		nvgSave(args.vg);
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 8.2f);
		nvgTextLetterSpacing(args.vg, .45f);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, active ? panelGray(38, 239) : panelGray(118, 148));
		nvgText(args.vg, center.x, 6.f, text.c_str(), nullptr);
		if (hovered || down) {
			nvgBeginPath(args.vg);
			nvgCircle(args.vg, center.x, center.y, 13.f);
			nvgFillPaint(args.vg, nvgRadialGradient(args.vg, center.x, center.y, 4.f, 13.f,
				nvgRGBA(255, 255, 255, down ? 126 : 60), nvgRGBA(255, 255, 255, 0)));
			nvgFill(args.vg);
		}
		nvgSave(args.vg);
		nvgTranslate(args.vg, center.x - size.x * .5f, center.y - size.y * .5f);
		face->draw(args.vg);
		nvgRestore(args.vg);
		if (hovered || down) {
			nvgBeginPath(args.vg);
			nvgCircle(args.vg, center.x, center.y, down ? 4.5f : 2.8f);
			nvgFillColor(args.vg, gray(down ? 252 : 206));
			nvgFill(args.vg);
		}
		nvgRestore(args.vg);
	}
};

struct SignalCultPanelBrand : widget::TransparentWidget {
	const std::string title;
	const float titleX;
	const float titleRight;
	const bool showFooter;
	std::shared_ptr<window::Svg> light = window::Svg::load(asset::plugin(pluginInstance, "res/brand/signal-cult-light.svg"));
	std::shared_ptr<window::Svg> dark = window::Svg::load(asset::plugin(pluginInstance, "res/brand/signal-cult-dark.svg"));

	SignalCultPanelBrand(const char* title, float titleX, float titleRight, bool showFooter)
		: title(title), titleX(titleX), titleRight(titleRight), showFooter(showFooter) {}

	void drawSignet(NVGcontext* vg, window::Svg& svg, Vec position, float height) {
		const float scale = height / svg.getSize().y;
		nvgSave(vg);
		nvgTranslate(vg, position.x, position.y - height * .5f);
		nvgScale(vg, scale, scale);
		svg.draw(vg);
		nvgRestore(vg);
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const auto& signet = settings::preferDarkPanels ? dark : light;
		const auto titleFont = APP->window->loadFont(asset::plugin(pluginInstance, "res/brand/Oxanium-SemiBold.ttf"));

		nvgSave(vg);
		if (signet)
			drawSignet(vg, *signet, Vec(titleX, 21.f), 30.f);
		const float textX = titleX + (signet ? 35.f : 0.f);
		nvgFontFaceId(vg, (titleFont ? titleFont : APP->window->uiFont)->handle);
		nvgFontSize(vg, 12.2f);
		nvgTextLetterSpacing(vg, 0.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		const float width = nvgTextBounds(vg, 0.f, 0.f, title.c_str(), nullptr, nullptr);
		nvgTextLetterSpacing(vg, std::min(.8f, (titleRight - textX - width) / float(title.size())));
		nvgFillColor(vg, panelGray(20, 244));
		nvgText(vg, textX, 25.3f, title.c_str(), nullptr);

		if (showFooter) {
			const auto footerFont = APP->window->loadFont(asset::system("res/fonts/Nunito-Bold.ttf"));
			constexpr const char* brand = "SIGNAL CULT AUDIO";
			nvgFontFaceId(vg, (footerFont ? footerFont : APP->window->uiFont)->handle);
			nvgFontSize(vg, 7.5f);
			nvgTextLetterSpacing(vg, 1.1f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			const float brandWidth = nvgTextBounds(vg, 0.f, 0.f, brand, nullptr, nullptr);
			const float markSpace = signet ? 17.f : 0.f;
			const float start = (box.size.x - brandWidth - markSpace) * .5f;
			if (signet)
				drawSignet(vg, *signet, Vec(start, 371.f), 13.f);
			nvgFillColor(vg, panelGray(20, 244));
			nvgText(vg, start + markSpace, 371.f, brand, nullptr);
		}
		nvgRestore(vg);
	}
};

void addPanelBrand(ModuleWidget& panel, const char* title, float titleX, float titleRight, bool showFooter = false) {
	auto* brand = new SignalCultPanelBrand(title, titleX, titleRight, showFooter);
	brand->box.size = panel.box.size;
	panel.addChild(brand);
}

struct PluginStatus : widget::Widget {
	PluginHost* host = nullptr;

	void draw(const DrawArgs& args) override {
		const auto font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		if (!font)
			return;

		std::string text = host ? host->status(true) : "No plugin / Audio thru";
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 0.f, 0.f, box.size.x, box.size.y);
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 11.f);
		nvgFillColor(args.vg, displayAccent(host));
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		const float textWidth = box.size.x;
		float width = nvgTextBounds(args.vg, 0.f, 0.f, text.c_str(), nullptr, nullptr);
		if (width > textWidth) {
			size_t cut = text.size();
			do {
				do {
					--cut;
				} while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80);
				text.replace(cut, std::string::npos, "…");
				width = nvgTextBounds(args.vg, 0.f, 0.f, text.c_str(), nullptr, nullptr);
			} while (width > textWidth && cut > 0);
		}
		nvgText(args.vg, 0.f, box.size.y / 2.f, text.c_str(), nullptr);
		nvgRestore(args.vg);
	}
};

struct InternalTempoField : ui::TextField {
	int64_t hostId = -1;
	ui::MenuLabel* label = nullptr;

	bool apply() {
		auto* host = findHost(hostId);
		if (!host)
			return true;
		auto entered = text;
		std::replace(entered.begin(), entered.end(), ',', '.');
		std::istringstream input(entered);
		input.imbue(std::locale::classic());
		double value = 0.;
		if ((input >> value) && (input >> std::ws).eof() && host->setInternalTempo(value))
			return true;
		label->text = "Enter a tempo from 1 to 999 BPM";
		return false;
	}

	void onSelectKey(const SelectKeyEvent& event) override {
		if (event.action == GLFW_PRESS && (event.key == GLFW_KEY_ESCAPE || event.key == GLFW_KEY_ENTER ||
				event.key == GLFW_KEY_KP_ENTER)) {
			if (event.key == GLFW_KEY_ESCAPE || apply())
				getAncestorOfType<ui::MenuOverlay>()->requestDelete();
			event.consume(this);
			return;
		}
		ui::TextField::onSelectKey(event);
	}
};

void openInternalTempo(PluginHost* host) {
	if (!host)
		return;
	auto* menu = createMenu();
	auto* label = createMenuLabel("Internal tempo (BPM) · Enter to apply");
	menu->addChild(label);
	auto* input = new InternalTempoField;
	input->hostId = host->id;
	input->label = label;
	input->box.size = Vec(120.f, 24.f);
	input->setText(string::f("%.2f", host->internalBpm.load(std::memory_order_relaxed)));
	input->selectAll();
	menu->addChild(input);
	APP->event->setSelectedWidget(input);
}

struct ClockStatus : ui::Button {
	PluginHost* host = nullptr;

	void onAction(const ActionEvent&) override {
		if (host && host->clockReadout.load(std::memory_order_relaxed) == internalClock)
			openInternalTempo(host);
	}

	void draw(const DrawArgs& args) override {
		const auto& font = APP->window->uiFont;
		if (!font)
			return;

		const float bpm = host ? host->clockReadout.load(std::memory_order_relaxed) : internalClock;
		const bool internal = bpm == internalClock;
		const bool waiting = bpm == waitingForClock;
		const int ppq = host ? host->clockPpq.load(std::memory_order_relaxed) : 1;
		const float manualBpm = host ? host->internalBpm.load(std::memory_order_relaxed) : defaultInternalTempo;
		const auto tempo = waiting ? std::string("Waiting for clock") : string::f("%.1f", internal ? manualBpm : bpm);
		const auto source = internal ? std::string("INT") : std::to_string(ppq) + " PPQ";
		const bool editing = host && internal && APP->event->getHoveredWidget() == this;
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 0.f, 0.f, box.size.x, box.size.y);
		if (editing) {
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 0.f, .5f, box.size.x, box.size.y - 1.f, 3.f);
			nvgFillColor(args.vg, displayAccent(host, .12f));
			nvgFill(args.vg);
		}
		const auto digits = waiting ? font : APP->window->loadFont(asset::system("res/fonts/DSEG7ClassicMini-Regular.ttf"));
		nvgFontFaceId(args.vg, digits ? digits->handle : font->handle);
		nvgFontSize(args.vg, waiting ? 8.5f : 19.f);
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, displayAccent(host, waiting ? .8f : 1.f));
		nvgText(args.vg, 0.f, box.size.y * .5f, tempo.c_str(), nullptr);
		if (waiting) {
			nvgRestore(args.vg);
			return;
		}
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 7.5f);
		nvgTextLetterSpacing(args.vg, .4f);
		nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, displayAccent(host));
		nvgText(args.vg, box.size.x - 1.f, 10.f, "BPM", nullptr);
		nvgFillColor(args.vg, displayAccent(host, .8f));
		nvgText(args.vg, box.size.x - 1.f, 21.f, source.c_str(), nullptr);
		nvgRestore(args.vg);
	}
};

struct CvPortCaption : ui::Button {
	std::function<void()> activate;
	ui::Tooltip* tooltip = nullptr;
	bool available = false;

	~CvPortCaption() override { closeTooltip(); }

	void closeTooltip() {
		if (tooltip) {
			tooltip->requestDelete();
			tooltip = nullptr;
		}
	}

	void setCaption(std::string label, bool valid) {
		available = valid;
		text = std::move(label);
		visible = bool(activate);
		if (text.empty())
			closeTooltip();
		else if (tooltip)
			tooltip->text = text;
	}

	void show(const CvMapping& mapping, const std::shared_ptr<const bridge::ParameterList>& catalog) {
		auto label = mapping.title;
		bool valid = false;
		if (catalog && !mapping.classId.empty() && mapping.classId == catalog->classId) {
			const auto& entries = catalog->entries;
			const auto item = std::find_if(entries.begin(), entries.end(), [&](const auto& entry) { return entry.id == mapping.parameter; });
			if (item != entries.end()) {
				valid = true;
				if (!item->title.empty())
					label = item->title;
			}
		}
		if (label.empty() && !mapping.classId.empty())
			label = "Param. " + std::to_string(mapping.parameter);
		setCaption(std::move(label), valid);
	}

	void onAction(const ActionEvent&) override {
		if (activate)
			activate();
	}
	void onEnter(const EnterEvent&) override {
		if (text.empty() || tooltip)
			return;
		tooltip = new ui::Tooltip;
		tooltip->text = text;
		APP->scene->addChild(tooltip);
	}
	void onLeave(const LeaveEvent&) override { closeTooltip(); }

	void draw(const DrawArgs& args) override {
		const auto& font = APP->window->uiFont;
		const bool hovered = APP->event->getHoveredWidget() == this;
		if (!font || (text.empty() && !hovered))
			return;
		if (hovered) {
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 0.f, 1.f, box.size.x, box.size.y - 2.f, 2.f);
			nvgFillColor(args.vg, panelGray(221, 54));
			nvgFill(args.vg);
		}
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 1.f, 0.f, box.size.x - 2.f, box.size.y);
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 10.5f);
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		const auto ink = panelGray(35, hovered ? 249 : 238);
		nvgFillColor(args.vg, available || hovered ? ink : panelGray(95, 164));
		const std::string label = text.empty() ? "Assign…" : text;
		const auto* end = label.data() + label.size();
		constexpr float inset = 5.f;
		const float width = box.size.x - 2.f * inset;
		NVGtextRow lines[2];
		const int count = nvgTextBreakLines(args.vg, label.data(), end, width, lines, 2);
		constexpr float lineHeight = 12.f;
		for (int i = 0; i < count; ++i) {
			const float y = (box.size.y - (count - 1) * lineHeight) * 0.5f + i * lineHeight;
			const auto& line = lines[i];
			if (i == count - 1 && line.next < end) {
				std::string caption(line.start, line.end);
				size_t length = caption.size();
				caption += "…";
				while (length && nvgTextBounds(args.vg, 0.f, 0.f, caption.c_str(), nullptr, nullptr) > width) {
					do { --length; } while (length && (static_cast<unsigned char>(caption[length]) & 0xC0) == 0x80);
					caption.replace(length, std::string::npos, "…");
				}
				nvgText(args.vg, inset, y, caption.c_str(), nullptr);
			}
			else {
				nvgText(args.vg, inset, y, line.start, line.end);
			}
		}
		nvgRestore(args.vg);
	}
};

struct CvModulationKnob : widget::OpaqueWidget {
	static constexpr float center = 15.f;
	static constexpr float ringRadius = 13.f;
	static constexpr float knobRadius = 9.f;
	CvMapping mapping;
	std::optional<size_t> accent;
	const std::atomic<float>* voltage = nullptr;
	std::function<void(CvMapping)> assign;
	ui::Tooltip* tooltip = nullptr;
	bool adjustDepth = false;

	~CvModulationKnob() override { closeTooltip(); }

	float volts() const { return voltage ? voltage->load(std::memory_order_relaxed) : disconnectedCv; }

	void onButton(const ButtonEvent& e) override {
		if (!assign || mapping.classId.empty() || e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		if (e.action == GLFW_PRESS)
			adjustDepth = e.pos.minus(Vec(center, center)).norm() > knobRadius + 1.f;
		e.consume(this);
	}

	void onDragMove(const DragMoveEvent& e) override {
		if (!assign || mapping.classId.empty() || e.button != GLFW_MOUSE_BUTTON_LEFT || e.mouseDelta.y == 0.f)
			return;
		mapping.setModulated(true, volts());
		const float delta = -e.mouseDelta.y / 150.f;
		if (adjustDepth)
			mapping.depth = clamp(mapping.depth + delta, -1.f, 1.f);
		else
			mapping.base = clamp(mapping.base + delta, 0.f, 1.f);
		assign(mapping);
	}

	void closeTooltip() {
		if (tooltip) {
			tooltip->requestDelete();
			tooltip = nullptr;
		}
	}

	void onEnter(const EnterEvent&) override {
		if (!assign || tooltip)
			return;
		tooltip = new ui::Tooltip;
		APP->scene->addChild(tooltip);
		updateTooltip();
	}
	void onLeave(const LeaveEvent&) override { closeTooltip(); }

	void updateTooltip() {
		if (!tooltip)
			return;
		if (mapping.classId.empty())
			tooltip->text = "Assign a VST3 parameter to this input";
		else if (!mapping.modulated)
			tooltip->text = "Direct CV\nDrag the center for the base value or the outer ring for CV depth";
		else
			tooltip->text = string::f("Base %.0f%%   CV depth %+.0f%%\nCenter: base   Ring: CV depth",
				mapping.base * 100.f, mapping.depth * 100.f);
	}

	void step() override {
		updateTooltip();
		widget::OpaqueWidget::step();
	}

	static float angle(float value) { return fullRotation * (.375f + .75f * value); }

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const auto arc = [vg](float low, float high, float width, NVGcolor ink) {
			nvgBeginPath(vg);
			nvgArc(vg, center, center, ringRadius, angle(low), angle(high), NVG_CW);
			nvgStrokeWidth(vg, width);
			nvgStrokeColor(vg, ink);
			nvgStroke(vg);
		};
		const float voltage = volts();
		const bool connected = std::isfinite(voltage);
		const bool mapped = !mapping.classId.empty();
		const float base = mapping.modulated ? mapping.base : connected && mapped ? mapping.value(voltage) : .5f;
		nvgSave(vg);
		const bool colored = mapped && accent.has_value();
		const auto ringInk = colored ? panelAccent(*accent) : panelGray(85, 177);
		auto track = panelGray(mapped ? 159 : 191, mapped ? 92 : 59);
		if (mapped && mapping.modulated)
			track = panelGray(119, 48);
		if (colored)
			track = nvgLerpRGBA(track, ringInk, mapping.modulated ? .14f : .85f);
		arc(0.f, 1.f, 1.7f, track);
		if (mapped && mapping.modulated) {
			const float low = mapping.value(mapping.low());
			const float high = mapping.value(mapping.high());
			if (low != high) {
				const auto rangeInk = colored ? nvgLerpRGBA(ringInk, gray(0), .18f) : ringInk;
				arc(std::min(low, high), std::max(low, high), 2.8f, rangeInk);
			}
		}
		nvgBeginPath(vg);
		nvgCircle(vg, center, center, knobRadius);
		nvgFillColor(vg, panelGray(mapped ? 60 : 115, mapped ? 42 : 34));
		nvgFill(vg);
		nvgStrokeColor(vg, panelGray(mapped ? 34 : 92, mapped ? 101 : 60));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);

		const float phase = angle(base);
		nvgBeginPath(vg);
		nvgMoveTo(vg, center + 3.f * std::cos(phase), center + 3.f * std::sin(phase));
		nvgLineTo(vg, center + 7.f * std::cos(phase), center + 7.f * std::sin(phase));
		nvgStrokeWidth(vg, 1.5f);
		nvgStrokeColor(vg, panelGray(mapped && mapping.modulated ? 242 : 154, mapped && mapping.modulated ? 238 : 135));
		nvgStroke(vg);
		if (mapped && connected) {
			const float live = angle(mapping.value(voltage));
			const float x = center + ringRadius * std::cos(live);
			const float y = center + ringRadius * std::sin(live);
			constexpr float glowRadius = 6.5f;
			auto glow = colored ? accentColors[*accent].bright : gray(242);
			glow.a = settings::preferDarkPanels ? .42f : .24f;
			auto edge = glow;
			edge.a = 0.f;
			nvgBeginPath(vg);
			nvgCircle(vg, x, y, glowRadius);
			nvgFillPaint(vg, nvgRadialGradient(vg, x, y, 2.f, glowRadius, glow, edge));
			nvgFill(vg);

			nvgBeginPath(vg);
			nvgCircle(vg, x, y, 2.7f);
			nvgStrokeWidth(vg, 1.25f);
			nvgStrokeColor(vg, gray(38));
			nvgStroke(vg);
			const auto spot = colored ? nvgLerpRGBA(accentColors[*accent].bright, gray(255), .32f) : gray(252);
			nvgFillColor(vg, spot);
			nvgFill(vg);
		}
		nvgRestore(vg);
	}
};

template <size_t Size>
CvModulationKnob* addCvKnob(ModuleWidget& widget, Vec center, CvMappings<Size>* mappings, size_t input) {
	auto* knob = createWidget<CvModulationKnob>(center.minus(Vec(CvModulationKnob::center, CvModulationKnob::center)));
	knob->box.size = Vec(2.f * CvModulationKnob::center, 2.f * CvModulationKnob::center);
	if (mappings) {
		knob->voltage = &mappings->voltages[input];
		knob->assign = [mappings, input](CvMapping mapping) { mappings->assign(input, std::move(mapping)); };
	}
	widget.addChild(knob);
	return knob;
}

template <size_t Size>
void updateCvControls(const std::array<CvPortCaption*, Size>& captions, const std::array<CvModulationKnob*, Size>& knobs,
		CvMappings<Size>& mappings, PluginHost* host) {
	const auto slots = mappings.snapshot();
	const bool assigned = std::any_of(slots.begin(), slots.end(), [](const auto& slot) { return !slot.classId.empty(); });
	const auto catalog = assigned && host ? host->parameters() : nullptr;
	const auto accent = host ? std::optional<size_t>(hostAccent(host)) : std::nullopt;
	for (size_t i = 0; i < Size; ++i) {
		captions[i]->show(slots[i], catalog);
		knobs[i]->mapping = slots[i];
		knobs[i]->accent = accent;
	}
}

struct LoadedPlacement {
	ModuleWidget* widget;
	SavedPlacement saved;
	bool host;
};

LoadedPlacement* savedInputSidecar(const LoadedPlacement& inner, bool legacyRight, std::vector<LoadedPlacement>& placements) {
	LoadedPlacement* match = nullptr;
	const auto expected = legacyRight ? inner.saved.right : inner.saved.left;
	for (auto& outer : placements) {
		const auto& saved = outer.saved;
		if (outer.host || saved.position.y != inner.saved.position.y || saved.position.x == inner.saved.position.x ||
				(saved.position.x > inner.saved.position.x) != legacyRight)
			continue;
		if (expected >= 0 && expected != saved.id)
			continue;
		const auto backlink = legacyRight ? saved.left : saved.right;
		if (backlink >= 0 && backlink != inner.saved.id)
			continue;
		if (expected == saved.id || backlink == inner.saved.id)
			return &outer;
		// Older files without neighbor IDs can still identify a chain by their original panel widths.
		const int oldWidth = inner.host ? (inner.saved.narrow ? 9 : 20) : (inner.saved.narrow ? 4 : 11);
		if (legacyRight && saved.legacyRight && saved.position.x == inner.saved.position.x + oldWidth) {
			if (match)
				return nullptr;
			match = &outer;
		}
	}
	return match;
}

void restoreSidecarLayout(app::RackWidget& rackWidget) {
	std::vector<LoadedPlacement> placements;
	const auto widgets = rackWidget.getModules();
	for (auto* widget : widgets) {
		auto* module = widget->getModule();
		if (!module || (module->model != hostModel && module->model != sidecarModel))
			continue;
		const bool host = module->model == hostModel;
		auto& saved = host ? static_cast<PluginHost*>(module)->savedPlacement : static_cast<CvSidecar*>(module)->savedPlacement;
		if (saved && saved->id == module->id)
			placements.push_back({widget, *saved, host});
		saved.reset();
	}

	std::unordered_map<ModuleWidget*, std::vector<ModuleWidget*>> chains;
	std::unordered_set<ModuleWidget*> attached;
	std::set<float> repairRows;
	for (auto& host : placements) {
		if (!host.host)
			continue;
		auto* inner = &host;
		for (int i = 0; i < bridge::maxSidecars; ++i) {
			auto* outer = savedInputSidecar(*inner, host.saved.legacyRight, placements);
			if (!outer || !attached.insert(outer->widget).second)
				break;
			chains[host.widget].push_back(outer->widget);
			if (!outer->widget->box.getTopRight().equals(inner->widget->box.pos))
				repairRows.insert(host.widget->getGridBox().pos.y);
			inner = outer;
		}
	}
	if (repairRows.empty())
		return;

	// Make each chain contiguous before Rack updates the expander links. Keep the order of other modules
	// in the affected row and move them left only when their rectangle overlaps a reconstructed chain.
	std::map<float, std::vector<ModuleWidget*>> rows;
	for (auto* widget : widgets) {
		const auto y = widget->getGridBox().pos.y;
		if (repairRows.count(y) && !attached.count(widget))
			rows[y].push_back(widget);
	}
	ModuleWidget* refresh = nullptr;
	for (auto& [y, row] : rows) {
		std::stable_sort(row.begin(), row.end(), [](auto* a, auto* b) {
			return a->getGridBox().pos.x > b->getGridBox().pos.x;
		});
		float cursor = std::numeric_limits<float>::max();
		for (auto* widget : row) {
			const auto box = widget->getGridBox();
			cursor = std::min(cursor, box.getRight()) - box.size.x;
			if (cursor != box.pos.x)
				widget->setGridPosition(Vec(cursor, y));
			const auto chain = chains.find(widget);
			if (chain != chains.end()) {
				for (auto* sidecar : chain->second) {
					cursor -= sidecar->getGridBox().size.x;
					sidecar->setGridPosition(Vec(cursor, y));
				}
			}
			refresh = widget;
		}
	}
	if (refresh)
		rackWidget.setModulePosForce(refresh, refresh->box.pos);
}

struct PanelScrew : widget::TransparentWidget {
	float slotAngle = 0.f;

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const auto center = box.size.div(2.f);
		nvgSave(vg);
		nvgTranslate(vg, center.x, center.y);

		nvgBeginPath(vg);
		nvgCircle(vg, 0.f, .45f, 6.2f);
		nvgFillColor(vg, panelGray(136, 18));
		nvgFill(vg);

		nvgBeginPath(vg);
		nvgCircle(vg, 0.f, 0.f, 5.85f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, -5.85f, 0.f, 5.85f, panelGray(249, 104), panelGray(151, 38)));
		nvgFill(vg);

		nvgBeginPath(vg);
		nvgCircle(vg, 0.f, 0.f, 5.15f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, -5.15f, 0.f, 5.15f, panelGray(227, 70), panelGray(191, 55)));
		nvgFill(vg);

		nvgRotate(vg, slotAngle);
		nvgBeginPath(vg);
		nvgMoveTo(vg, -.62f, -3.55f);
		nvgLineTo(vg, .62f, -3.55f);
		nvgLineTo(vg, 1.03f, -1.03f);
		nvgLineTo(vg, 3.55f, -.62f);
		nvgLineTo(vg, 3.55f, .62f);
		nvgLineTo(vg, 1.03f, 1.03f);
		nvgLineTo(vg, .62f, 3.55f);
		nvgLineTo(vg, -.62f, 3.55f);
		nvgLineTo(vg, -1.03f, 1.03f);
		nvgLineTo(vg, -3.55f, .62f);
		nvgLineTo(vg, -3.55f, -.62f);
		nvgLineTo(vg, -1.03f, -1.03f);
		nvgClosePath(vg);
		nvgFillColor(vg, panelGray(122, 18));
		nvgFill(vg);
		nvgRestore(vg);
	}
};

void addPanelScrews(ModuleWidget& widget, const PatchportModule* module) {
	const auto angles = module ? module->screwAngles : randomScrewAngles();
	const float pitch = app::RACK_GRID_WIDTH;
	const float right = widget.box.size.x - pitch;
	const float bottom = app::RACK_GRID_HEIGHT - pitch;
	const std::array<Vec, 4> positions{{Vec(0.f, 0.f), Vec(right, 0.f),
		Vec(0.f, bottom), Vec(right, bottom)}};
	for (size_t i = 0; i < angles.size(); ++i) {
		auto* screw = createWidget<PanelScrew>(positions[i]);
		screw->box.size = Vec(pitch, pitch);
		screw->slotAngle = angles[i];
		widget.addChild(screw);
	}
}

struct PluginHostWidget : ModuleWidget {
	std::array<CvPortCaption*, hostSlots> captions{};
	std::array<CvModulationKnob*, hostSlots> cvKnobs{};
	CvConnectionStrip* connection;
	double nextCaptionUpdate = 0.;

	explicit PluginHostWidget(PluginHost* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/PluginHost.svg"),
			asset::plugin(pluginInstance, "res/PluginHost-dark.svg")));
		connection = createWidget<CvConnectionStrip>(Vec(0.f, 357.f));
		connection->box.size = Vec(box.size.x, 10.f);
		connection->module = module;
		addChild(connection);
		addPanelScrews(*this, module);
		addPanelBrand(*this, "patchport", 232.f, 344.f, true);
		auto* load = createWidget<PanelButton>(Vec(240.f, 111.f));
		load->box.size = Vec(53.f, 33.f);
		load->text = "LOAD VST3";
		if (module)
			load->activate = [module] { openVst3Browser(module); };
		addChild(load);

		auto* editor = createWidget<PanelButton>(Vec(296.f, 111.f));
		editor->box.size = Vec(54.f, 33.f);
		editor->text = "EDITOR";
		editor->isEditor = true;
		editor->editorHost = module;
		if (module)
			editor->activate = [module] { module->openEditor(); };
		addChild(editor);

		auto* map = createWidget<PanelButton>(Vec(83.f, 6.f));
		map->box.size = Vec(65.f, 33.f);
		map->text = "MAP CV";
		if (module)
			map->activate = [module] { openCvPicker(module, module->mappings, module); };
		addChild(map);

		auto* status = createWidget<PluginStatus>(Vec(242.f, 51.f));
		status->box.size = Vec(100.f, 17.f);
		status->host = module;
		addChild(status);
		auto* clockStatus = createWidget<ClockStatus>(Vec(242.f, 73.f));
		clockStatus->box.size = Vec(100.f, 31.f);
		clockStatus->host = module;
		addChild(clockStatus);
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(cvJackX, stereoLeftRow), module, PluginHost::LEFT_INPUT));
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(cvJackX, stereoRightRow), module, PluginHost::RIGHT_INPUT));
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(178.f, 66.f), module, PluginHost::PITCH_INPUT));
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(178.f, 104.f), module, PluginHost::GATE_INPUT));
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(178.f, 142.f), module, PluginHost::VELOCITY_INPUT));
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(178.f, 218.f), module, PluginHost::CLOCK_INPUT));
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(178.f, 256.f), module, PluginHost::RESET_INPUT));
		for (int i = 0; i < hostSlots; ++i) {
			const Vec position(cvJackX, cvRowTop + cvRowSpacing * i);
			addInput(createInputCentered<ThemedPJ301MPort>(position, module, PluginHost::CV_INPUTS + i));
			addChild(createLightCentered<SmallLight<WhiteLight>>(Vec(15.f, position.y + 9.f), module, PluginHost::CV_SLOT_LIGHTS + i));
			cvKnobs[i] = addCvKnob<hostSlots>(*this, Vec(62.f, position.y), module ? &module->mappings : nullptr, i);
			auto* caption = createWidget<CvPortCaption>(Vec(79.f, position.y - 13.f));
			caption->box.size = Vec(73.f, 26.f);
			caption->hide();
			if (module)
				caption->activate = [module, i] { openCvPicker(module, module->mappings, module, i); };
			addChild(caption);
			captions[i] = caption;
		}
		addOutput(createOutputCentered<OutputPort>(Vec(333.f, stereoLeftRow), module, PluginHost::LEFT_OUTPUT));
		addOutput(createOutputCentered<OutputPort>(Vec(333.f, stereoRightRow), module, PluginHost::RIGHT_OUTPUT));
	}
	void step() override {
		ModuleWidget::step();
		if (auto* host = static_cast<PluginHost*>(module)) {
			if (host->savedPlacement)
				restoreSidecarLayout(*APP->scene->rack);
			connection->left = hasCvSidecarOnLeft(host);
			connection->right = hasAudioOutOnRight(host);
			connection->accent = hostAccent(host);
			host->updatePlaybackRate(APP->engine->getSampleRate(), APP->engine->getBlockFrames());
			const auto now = system::getTime();
			if (now >= nextCaptionUpdate) {
				updateCvControls(captions, cvKnobs, host->mappings, host);
				nextCaptionUpdate = now + .15;
			}
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		auto* host = static_cast<PluginHost*>(module);
		if (!host)
			return;
		const int64_t hostId = host->id;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Map CV…", "", [hostId] {
			if (auto* target = findHost(hostId))
				openCvPicker(target, target->mappings, target);
		}));
		addAccentMenu(menu, host);
		menu->addChild(createSubmenuItem("Clock PPQ", std::to_string(host->clockPpq.load(std::memory_order_relaxed)),
			[hostId](ui::Menu* clockMenu) {
				for (const int pulses : clockPpqOptions) {
					clockMenu->addChild(createCheckMenuItem(std::to_string(pulses) + (pulses == 1 ? " pulse per quarter" : " pulses per quarter"), "",
						[hostId, pulses] {
							auto* target = findHost(hostId);
							return target && target->clockPpq.load(std::memory_order_relaxed) == pulses;
						},
						[hostId, pulses] {
							if (auto* target = findHost(hostId))
								target->setClockPpq(pulses);
						}));
				}
			}));
		menu->addChild(createMenuItem("Internal tempo…", string::f("%.1f BPM", host->internalBpm.load(std::memory_order_relaxed)),
			[hostId] {
				if (auto* target = findHost(hostId))
					openInternalTempo(target);
			}));
		menu->addChild(new ui::MenuSeparator);
		addPluginMenu(menu, host);
	}

	static void addPluginMenu(ui::Menu* menu, PluginHost* host) {
		if (!host)
			return;
		const int64_t hostId = host->id;
		menu->addChild(createMenuLabel(host->status(false)));
		menu->addChild(createMenuItem("Load VST3…", "", [hostId] {
			if (auto* target = findHost(hostId))
				openVst3Browser(target);
		}));
		addVst3FolderMenu(menu);
		menu->addChild(createMenuItem("Open Editor", "", [hostId] {
			if (auto* target = findHost(hostId))
				target->openEditor();
		}, !host->canOpenEditor()));
		menu->addChild(createMenuItem("Unload VST3", "", [hostId] {
			if (auto* target = findHost(hostId))
				target->unloadPlugin();
		}));
	}

};

struct CvSidecarWidget : ModuleWidget {
	std::array<CvPortCaption*, sidecarSlots> captions{};
	std::array<CvModulationKnob*, sidecarSlots> cvKnobs{};
	CvConnectionStrip* connection;
	double nextCaptionUpdate = 0.;

	explicit CvSidecarWidget(CvSidecar* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/CVSidecar.svg"),
			asset::plugin(pluginInstance, "res/CVSidecar-dark.svg")));
		connection = createWidget<CvConnectionStrip>(Vec(0.f, 357.f));
		connection->box.size = Vec(box.size.x, 10.f);
		connection->module = module;
		addChild(connection);
		addPanelScrews(*this, module);
		addPanelBrand(*this, "cv in", 16.f, 105.f);
		for (int i = 0; i < sidecarSlots; ++i) {
			const float y = cvRowTop + cvRowSpacing * i;
			addInput(createInputCentered<ThemedPJ301MPort>(Vec(cvJackX, y), module, i));
			addChild(createLightCentered<SmallLight<WhiteLight>>(Vec(15.f, y + 9.f), module, CvSidecar::CV_LIGHTS + i));
			cvKnobs[i] = addCvKnob<sidecarSlots>(*this, Vec(62.f, y), module ? &module->mappings : nullptr, i);
			auto* caption = createWidget<CvPortCaption>(Vec(79.f, y - 13.f));
			caption->box.size = Vec(73.f, 26.f);
			caption->hide();
			if (module)
				caption->activate = [module, i] { openSidecarPicker(module, i); };
			addChild(caption);
			captions[i] = caption;
		}
		auto* map = createWidget<PanelButton>(Vec(109.f, 6.f));
		map->box.size = Vec(48.f, 33.f);
		map->text = "MAP CV";
		if (module)
			map->activate = [module] { openSidecarPicker(module); };
		addChild(map);
	}

	void step() override {
		ModuleWidget::step();
		const auto now = system::getTime();
		if (auto* sidecar = static_cast<CvSidecar*>(module)) {
			if (sidecar->savedPlacement)
				restoreSidecarLayout(*APP->scene->rack);
			int distance = 0;
			auto* host = sidecarHost(sidecar, &distance);
			connection->right = host != nullptr;
			connection->left = host && distance < bridge::maxSidecars && hasCvSidecarOnLeft(sidecar);
			if (host)
				connection->accent = hostAccent(host);
			if (now >= nextCaptionUpdate) {
				updateCvControls(captions, cvKnobs, sidecar->mappings, host);
				nextCaptionUpdate = now + .15;
			}
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		auto* sidecar = static_cast<CvSidecar*>(module);
		if (!sidecar)
			return;
		const int64_t sidecarId = sidecar->id;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Map CV…", "", [sidecarId] {
			if (auto* target = findCvSidecar(sidecarId))
				openSidecarPicker(target);
		}));
		if (auto* host = sidecarHost(sidecar))
			addAccentMenu(menu, host);
	}
};

std::string audioOutputName(const bridge::AudioOutput& entry) {
	std::string title = entry.title[0] ? entry.title : "Bus " + std::to_string(entry.bus + 1);
	if (entry.channels == 2)
		title += entry.channel == 0 ? " L" : " R";
	else if (entry.channels > 2)
		title += " / " + std::to_string(entry.channel + 1);
	return title;
}

struct AudioPairChoice {
	AudioRoutePair routes;
	std::string name;
};

std::vector<AudioPairChoice> audioPairChoices(const bridge::AudioCatalog& catalog) {
	std::vector<AudioPairChoice> choices;
	const auto count = std::min<uint32_t>(catalog.count, bridge::maxExtraAudio);
	for (uint32_t i = 0; i < count; ++i) {
		const auto& left = catalog.entries[i];
		if (left.channel % 2)
			continue;
		AudioPairChoice choice;
		choice.routes[0] = {catalog.classId, left.bus, left.channel};
		choice.name = left.title[0] ? left.title : "Bus " + std::to_string(left.bus + 1);
		if (i + 1 < count) {
			const auto& right = catalog.entries[i + 1];
			if (right.bus == left.bus && right.channel == left.channel + 1)
				choice.routes[1] = {catalog.classId, right.bus, right.channel};
		}
		if (left.channels > 2) {
			choice.name += " / " + std::to_string(left.channel + 1);
			if (!choice.routes[1].classId.empty())
				choice.name += "–" + std::to_string(left.channel + 2);
		}
		if (choice.routes[1].classId.empty())
			choice.name += " (mono L)";
		choices.push_back(std::move(choice));
	}
	return choices;
}

struct AudioRouteChange : history::ModuleAction {
	size_t pair = 0;
	AudioRoutePair before;
	AudioRoutePair after;

	void apply(const AudioRoutePair& route) {
		auto* module = APP->engine->getModule(moduleId);
		if (module && module->model == audioOutModel)
			static_cast<AudioOutSidecar*>(module)->assignPair(pair, route);
	}
	void undo() override { apply(before); }
	void redo() override { apply(after); }
};

void setAudioPair(AudioOutSidecar* sidecar, size_t pair, AudioRoutePair route) {
	const auto snapshot = sidecar->snapshot();
	const AudioRoutePair previous{snapshot[2 * pair], snapshot[2 * pair + 1]};
	if (previous == route)
		return;
	auto* action = new AudioRouteChange;
	action->name = "assign Patchport audio pair";
	action->moduleId = sidecar->id;
	action->pair = pair;
	action->before = previous;
	action->after = route;
	sidecar->assignPair(pair, std::move(route));
	APP->history->push(action);
}

void addAudioRouteMenu(ui::Menu* menu, AudioOutSidecar* sidecar, size_t pair) {
	if (!sidecar)
		return;
	const int64_t sidecarId = sidecar->id;
	auto* host = audioOutHost(sidecar);
	const auto catalog = host ? host->audioOutputs() : nullptr;
	const auto snapshot = sidecar->snapshot();
	const AudioRoutePair route{snapshot[2 * pair], snapshot[2 * pair + 1]};
	menu->addChild(createMenuLabel("Output pair " + std::to_string(pair + 1)));
	if (!catalog || !catalog->count)
		menu->addChild(createMenuLabel(!host ? "Place to the right of Patchport or Audio Out" :
			catalog ? "This VST3 has no additional audio outputs" : "Load a VST3 on the host"));
	if (catalog) {
		for (const auto& choice : audioPairChoices(*catalog)) {
			menu->addChild(createCheckMenuItem(choice.name, "",
				[selected = route == choice.routes] { return selected; },
				[sidecarId, pair, target = choice.routes] {
					if (auto* mod = findAudioOutSidecar(sidecarId))
						setAudioPair(mod, pair, target);
				}));
		}
	}
	if (!route[0].classId.empty() || !route[1].classId.empty()) {
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Clear pair", "", [sidecarId, pair] {
			if (auto* mod = findAudioOutSidecar(sidecarId))
				setAudioPair(mod, pair, {});
		}));
	}
}

void addAudioRoutesMenu(ui::Menu* menu, AudioOutSidecar* sidecar) {
	if (!sidecar)
		return;
	const int64_t sidecarId = sidecar->id;
	for (size_t pair = 0; pair < audioOutPairs; ++pair) {
		menu->addChild(createSubmenuItem("Output pair " + std::to_string(pair + 1), "",
			[sidecarId, pair](ui::Menu* outputs) {
				if (auto* mod = findAudioOutSidecar(sidecarId))
					addAudioRouteMenu(outputs, mod, pair);
			}));
	}
}

struct AudioPairLegend : widget::TransparentWidget {
	void draw(const DrawArgs& args) override {
		const auto& font = APP->window->uiFont;
		if (!font)
			return;
		nvgSave(args.vg);
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 8.f);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, panelGray(235, 38));
		nvgText(args.vg, 105.f, 49.5f, "L", nullptr);
		nvgText(args.vg, 139.f, 49.5f, "R", nullptr);
		nvgFillColor(args.vg, panelGray(76, 182));
		for (int i = 0; i < audioOutPairs; ++i) {
			const char number[] = {char('1' + i), 0};
			nvgText(args.vg, 17.f, cvRowTop + cvRowSpacing * i, number, nullptr);
		}
		nvgRestore(args.vg);
	}
};

struct AudioOutWidget : ModuleWidget {
	std::array<CvPortCaption*, audioOutPairs> captions{};
	CvConnectionStrip* connection;
	double nextCaptionUpdate = 0.;

	explicit AudioOutWidget(AudioOutSidecar* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/AudioOut.svg"),
			asset::plugin(pluginInstance, "res/AudioOut-dark.svg")));
		connection = createWidget<CvConnectionStrip>(Vec(0.f, 357.f));
		connection->box.size = Vec(box.size.x, 10.f);
		connection->module = module;
		addChild(connection);
		addPanelScrews(*this, module);
		addPanelBrand(*this, "audio out", 16.f, 109.f);
		auto* map = createWidget<PanelButton>(Vec(111.f, 6.f));
		map->box.size = Vec(46.f, 33.f);
		map->text = "MAP AUDIO";
		if (module)
			map->activate = [module] { addAudioRoutesMenu(createMenu(), module); };
		addChild(map);
		auto* legend = createWidget<AudioPairLegend>(Vec());
		legend->box.size = box.size;
		addChild(legend);
		for (size_t i = 0; i < audioOutPairs; ++i) {
			const float y = cvRowTop + cvRowSpacing * i;
			addOutput(createOutputCentered<OutputPort>(Vec(105.f, y), module, 2 * i));
			addOutput(createOutputCentered<OutputPort>(Vec(139.f, y), module, 2 * i + 1));
			auto* caption = createWidget<CvPortCaption>(Vec(24.f, y - 13.f));
			caption->box.size = Vec(62.f, 26.f);
			caption->hide();
			if (module)
				caption->activate = [module, i] { addAudioRouteMenu(createMenu(), module, i); };
			addChild(caption);
			captions[i] = caption;
		}
	}

	void step() override {
		ModuleWidget::step();
		if (!module)
			return;
		auto* sidecar = static_cast<AudioOutSidecar*>(module);
		int distance = 0;
		auto* host = audioOutHost(sidecar, &distance);
		connection->left = host != nullptr;
		connection->right = host && distance < bridge::maxSidecars && hasAudioOutOnRight(sidecar);
		if (host)
			connection->accent = hostAccent(host);
		const auto now = system::getTime();
		if (now < nextCaptionUpdate)
			return;
		nextCaptionUpdate = now + .15;
		const auto catalog = host ? host->audioOutputs() : nullptr;
		const auto routes = sidecar->snapshot();
		const auto choices = catalog ? audioPairChoices(*catalog) : std::vector<AudioPairChoice>{};
		for (size_t i = 0; i < audioOutPairs; ++i) {
			const AudioRoutePair pair{routes[2 * i], routes[2 * i + 1]};
			const auto found = std::find_if(choices.begin(), choices.end(), [&](const auto& item) { return item.routes == pair; });
			if (found != choices.end()) {
				captions[i]->setCaption(found->name, true);
				continue;
			}
			std::string label;
			if (catalog) {
				const auto end = catalog->entries + std::min<uint32_t>(catalog->count, bridge::maxExtraAudio);
				for (size_t side = 0; side < pair.size(); ++side) {
					const auto entry = std::find_if(catalog->entries, end, [&](const auto& item) { return pair[side].matches(*catalog, item); });
					if (entry != end)
						label += (label.empty() ? "" : " · ") + std::string(side == 0 ? "L: " : "R: ") + audioOutputName(*entry);
				}
			}
			if (label.empty() && (!pair[0].classId.empty() || !pair[1].classId.empty()))
				label = "Saved output unavailable";
			captions[i]->setCaption(std::move(label), false);
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		auto* sidecar = static_cast<AudioOutSidecar*>(module);
		if (!sidecar)
			return;
		const int64_t sidecarId = sidecar->id;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("Map audio outputs", "", [sidecarId](ui::Menu* routes) {
			if (auto* target = findAudioOutSidecar(sidecarId))
				addAudioRoutesMenu(routes, target);
		}));
	}
};

struct TriggerNoteQuantity : engine::ParamQuantity {
	static constexpr int off = -1;

	static int noteNumber(float value) {
		return value >= 0.f && value <= 127.f ? int(std::lround(value)) : off;
	}

	static std::string nameOf(int note) {
		static constexpr const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
		return note == off ? "Off" : names[note % 12] + std::to_string(note / 12 - 2);
	}

	static std::optional<int> parse(std::string text) {
		text = string::lowercase(string::trim(text));
		if (text == "off")
			return off;
		try {
			size_t end = 0;
			const char first = text.empty() ? '\0' : text.front();
			if (first == '-' || (first >= '0' && first <= '9')) {
				const int note = std::stoi(text, &end);
				if (end == text.size() && note >= off && note <= 127)
					return note;
				return {};
			}
			if (first < 'a' || first > 'g')
				return {};

			static constexpr int semitones[] = {9, 11, 0, 2, 4, 5, 7};
			int note = semitones[first - 'a'];
			size_t octaveStart = 1;
			if (std::string_view(text).substr(1).rfind("♯", 0) == 0) {
				note += 1;
				octaveStart += std::string_view("♯").size();
			}
			else if (std::string_view(text).substr(1).rfind("♭", 0) == 0) {
				note -= 1;
				octaveStart += std::string_view("♭").size();
			}
			else if (text.size() > 1 && (text[1] == '#' || text[1] == 'b')) {
				note += text[1] == '#' ? 1 : -1;
				++octaveStart;
			}
			const int octave = std::stoi(text.substr(octaveStart), &end);
			if (octave < -3 || octave > 9 || octaveStart + end != text.size())
				return {};
			note += (octave + 2) * 12;
			if (note >= 0 && note <= 127)
				return note;
		}
		catch (const std::exception&) {
		}
		return {};
	}

	std::string getDisplayValueString() override {
		return nameOf(noteNumber(getValue()));
	}

	void setDisplayValueString(std::string text) override {
		if (const auto note = parse(std::move(text)))
			setImmediateValue(*note);
	}
};

struct TriggerNotes : PatchportModule {
	enum InputId { TRIG_INPUT, NUM_INPUTS };
	enum OutputId { GATE_OUTPUT, PITCH_OUTPUT, NUM_OUTPUTS };

	std::array<dsp::SchmittTrigger, bridge::voices> trigger;
	std::array<int, bridge::voices> activeNote{};
	std::array<std::atomic<bool>, bridge::voices> activeGate{};
	int previousChannels = 0;

	static int defaultNote(int channel) {
		constexpr std::array<int, 3> drums{{36, 38, 42}};
		return channel < int(drums.size()) ? drums[channel] : TriggerNoteQuantity::off;
	}

	TriggerNotes() {
		config(bridge::voices, NUM_INPUTS, NUM_OUTPUTS, 0);
		for (int channel = 0; channel < bridge::voices; ++channel) {
			auto* note = configParam<TriggerNoteQuantity>(channel, TriggerNoteQuantity::off, 127.f,
				defaultNote(channel), "Channel " + std::to_string(channel + 1) + " note");
			note->snapEnabled = true;
			note->randomizeEnabled = false;
			note->description = "Enter a MIDI note number, a note name (C1 = MIDI 36), or Off.";
			activeNote[channel] = defaultNote(channel);
			activeGate[channel].store(false, std::memory_order_relaxed);
		}
		configInput(TRIG_INPUT, "Poly trigger")->description = "One trigger or gate per note channel";
		configOutput(GATE_OUTPUT, "Poly gate")->description = "10 V gate on the corresponding enabled channel";
		configOutput(PITCH_OUTPUT, "Poly V/oct")->description = "Pitch on the corresponding channel";
	}

	void process(const ProcessArgs&) override {
		const int channels = std::min(int(inputs[TRIG_INPUT].getChannels()), bridge::voices);
		for (int channel = 0; channel < channels; ++channel) {
			auto& gate = trigger[channel];
			const bool wasHigh = gate.isHigh();
			gate.process(inputs[TRIG_INPUT].getVoltage(channel), .1f, 1.f);
			if (!wasHigh || !gate.isHigh())
				activeNote[channel] = TriggerNoteQuantity::noteNumber(params[channel].getValue());
			const int note = activeNote[channel];
			const bool high = gate.isHigh() && note != TriggerNoteQuantity::off;
			outputs[GATE_OUTPUT].setVoltage(high ? 10.f : 0.f, channel);
			outputs[PITCH_OUTPUT].setVoltage(note == TriggerNoteQuantity::off ? 0.f :
				(note - midiMiddleC) / semitonesPerOctave, channel);
			if (activeGate[channel].load(std::memory_order_relaxed) != high)
				activeGate[channel].store(high, std::memory_order_relaxed);
		}
		for (int channel = channels; channel < previousChannels; ++channel) {
			trigger[channel].reset();
			activeGate[channel].store(false, std::memory_order_relaxed);
		}
		previousChannels = channels;
		outputs[GATE_OUTPUT].setChannels(channels);
		outputs[PITCH_OUTPUT].setChannels(channels);
	}

	void processBypass(const ProcessArgs&) override {
		for (int channel = 0; channel < previousChannels; ++channel) {
			trigger[channel].reset();
			activeGate[channel].store(false, std::memory_order_relaxed);
		}
		previousChannels = 0;
		for (auto& output : outputs)
			output.setChannels(0);
	}
};

struct TriggerNoteDisplay : app::Knob {
	TriggerNoteDisplay() {
		box.size = Vec(59.f, 25.f);
		speed = .22f;
		forceLinear = true;
		smooth = false;
	}

	void onAction(const ActionEvent&) override {
		if (module)
			createContextMenu();
	}

	void draw(const DrawArgs& args) override {
		const auto font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		if (!font)
			return;
		auto* notes = static_cast<TriggerNotes*>(module);
		const int note = notes ? TriggerNoteQuantity::noteNumber(getParamQuantity()->getValue()) : TriggerNotes::defaultNote(paramId);
		const bool enabled = note != TriggerNoteQuantity::off;
		const bool active = notes && notes->activeGate[paramId].load(std::memory_order_relaxed);
		const bool hover = APP->event->getHoveredWidget() == this;
		auto* vg = args.vg;
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, .5f, .5f, box.size.x - 1.f, box.size.y - 1.f, 3.f);
		nvgFillColor(vg, active ? nvgRGB(54, 43, 13) : gray(hover ? 38 : 20));
		nvgFill(vg);
		nvgStrokeColor(vg, panelGray(139, hover ? 100 : 65));
		nvgStrokeWidth(vg, .65f);
		nvgStroke(vg);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 13.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, enabled ? nvgRGB(255, 215, 20) : gray(132));
		const auto name = TriggerNoteQuantity::nameOf(note);
		nvgText(vg, 6.f, box.size.y * .5f, name.c_str(), nullptr);
		if (enabled) {
			const auto number = std::to_string(note);
			nvgFontSize(vg, 9.5f);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgRGB(181, 159, 91));
			nvgText(vg, box.size.x - 5.f, box.size.y * .5f, number.c_str(), nullptr);
		}
		nvgRestore(vg);
	}
};

struct TriggerNotesLabels : widget::TransparentWidget {
	void draw(const DrawArgs& args) override {
		const auto& font = APP->window->uiFont;
		if (!font)
			return;
		auto* vg = args.vg;
		nvgSave(vg);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 9.f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, panelGray(63, 193));
		for (int channel = 0; channel < bridge::voices; ++channel) {
			const auto label = std::to_string(channel + 1);
			nvgText(vg, 18.f + (channel / 8) * 86.f, 65.5f + (channel % 8) * 30.f, label.c_str(), nullptr);
		}
		nvgFontSize(vg, 8.f);
		nvgText(vg, 34.f, 315.f, "TRIG IN", nullptr);
		nvgFillColor(vg, panelGray(235, 38));
		nvgText(vg, 97.f, 315.f, "GATE OUT", nullptr);
		nvgText(vg, 146.f, 315.f, "V/OCT OUT", nullptr);
		nvgRestore(vg);
	}
};

struct TriggerNotesWidget : ModuleWidget {
	explicit TriggerNotesWidget(TriggerNotes* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/TriggerNotes.svg"),
			asset::plugin(pluginInstance, "res/TriggerNotes-dark.svg")));
		addPanelScrews(*this, module);
		addPanelBrand(*this, "trigger notes", 16.f, 164.f);
		auto* labels = createWidget<TriggerNotesLabels>(Vec());
		labels->box.size = box.size;
		addChild(labels);
		for (int channel = 0; channel < bridge::voices; ++channel)
			addParam(createParam<TriggerNoteDisplay>(Vec(29.f + (channel / 8) * 86.f, 53.f + (channel % 8) * 30.f),
				module, channel));
		addInput(createInputCentered<ThemedPJ301MPort>(Vec(34.f, 335.f), module, TriggerNotes::TRIG_INPUT));
		addOutput(createOutputCentered<OutputPort>(Vec(97.f, 335.f), module, TriggerNotes::GATE_OUTPUT));
		addOutput(createOutputCentered<OutputPort>(Vec(146.f, 335.f), module, TriggerNotes::PITCH_OUTPUT));
	}
};

} // namespace

void init(Plugin* plugin) {
	pluginInstance = plugin;
	hostModel = createModel<PluginHost, PluginHostWidget>("PluginHost");
	sidecarModel = createModel<CvSidecar, CvSidecarWidget>("CVSidecar");
	audioOutModel = createModel<AudioOutSidecar, AudioOutWidget>("AudioOut");
	triggerNotesModel = createModel<TriggerNotes, TriggerNotesWidget>("TriggerNotes");
	plugin->addModel(hostModel);
	plugin->addModel(sidecarModel);
	plugin->addModel(audioOutModel);
	plugin->addModel(triggerNotesModel);
}

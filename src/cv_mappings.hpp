// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <rack.hpp>
#include "bridge_protocol.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>

namespace patchport {

enum class CvRange { unipolar10, bipolar5, unipolar5 };
inline constexpr std::array<const char*, 3> cvRangeNames{{"0 to 10 V", "−5 to +5 V", "0 to 5 V"}};
inline constexpr float disconnectedCv = std::numeric_limits<float>::quiet_NaN();

inline float cvRangeLow(CvRange range) {
	return range == CvRange::bipolar5 ? -5.f : 0.f;
}

inline float cvRangeHigh(CvRange range) {
	return range == CvRange::unipolar10 ? 10.f : 5.f;
}

inline float normalizeCv(CvRange range, float volts) {
	if (!std::isfinite(volts))
		return .5f;
	const float low = cvRangeLow(range);
	const float high = cvRangeHigh(range);
	return rack::math::clamp((volts - low) / (high - low), 0.f, 1.f);
}

inline float evaluateCv(CvRange range, bool modulated, float base, float depth, float volts) {
	if (!modulated)
		return normalizeCv(range, volts);
	const float source = !std::isfinite(volts) ? 0.f :
		range == CvRange::bipolar5 ? rack::math::clamp(volts / 5.f, -1.f, 1.f) : normalizeCv(range, volts);
	return rack::math::clamp(base + depth * source, 0.f, 1.f);
}

struct CvMapping {
	std::string classId;
	uint32_t parameter = 0;
	CvRange range = CvRange::unipolar10;
	std::string title;
	bool modulated = false;
	float base = .5f;
	float depth = 0.f;

	float low() const { return cvRangeLow(range); }
	float high() const { return cvRangeHigh(range); }
	float normalized(float volts) const { return normalizeCv(range, volts); }
	float value(float volts) const { return evaluateCv(range, modulated, base, depth, volts); }

	void setModulated(bool enabled, float volts) {
		if (enabled && !modulated && std::isfinite(volts) && depth == 0.f)
			base = normalized(volts);
		modulated = enabled;
	}

	bool operator==(const CvMapping& o) const {
		return classId == o.classId && parameter == o.parameter && range == o.range &&
			title == o.title && modulated == o.modulated && base == o.base && depth == o.depth;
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

		float normalized(float volts) const { return normalizeCv(range, volts); }
		float value(float volts) const { return evaluateCv(range, modulated, base, depth, volts); }
	};

	struct AudioSnapshot {
		std::array<AudioEntry, Size> entries{};
	};

	std::mutex mutex;
	std::array<CvMapping, Size> entries;
	// Wait-free triple buffer (UI writer serialized by mutex, audio thread single reader).
	std::array<AudioSnapshot, 3> audioBuffers{};
	std::atomic<uint8_t> audioPublished{0};
	uint8_t audioWriteIndex = 1;
	uint8_t audioReadIndex = 2;
	std::array<std::atomic<float>, Size> voltages;

	void publishAudioLocked() {
		auto& dstEntries = audioBuffers[audioWriteIndex].entries;
		for (size_t i = 0; i < Size; ++i) {
			const auto& src = entries[i];
			auto& dst = dstEntries[i];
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
		const uint8_t prev = audioPublished.exchange(static_cast<uint8_t>(audioWriteIndex | 0x80u), std::memory_order_acq_rel);
		audioWriteIndex = static_cast<uint8_t>(prev & 0x7Fu);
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
		if (audioPublished.load(std::memory_order_relaxed) & 0x80u) {
			const uint8_t prev = audioPublished.exchange(audioReadIndex, std::memory_order_acq_rel);
			audioReadIndex = static_cast<uint8_t>(prev & 0x7Fu);
		}
		const auto& local = audioBuffers[audioReadIndex].entries;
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

} // namespace patchport

#pragma once

namespace video {

constexpr int tonePointLimit = 16;
constexpr float tonePointSpacing = .001f;
constexpr int toneTableSize = 4096;

template <size_t channels>
struct TonePoint {
	float x;
	std::array<float, channels> value;
};

template <size_t channels>
using TonePoints = std::vector<TonePoint<channels>>;

inline const TonePoints<1> identityCurve{{0.f, {0.f}}, {1.f, {1.f}}};
inline const TonePoints<4> grayscaleRamp{{0.f, {0.f, 0.f, 0.f, 1.f}}, {1.f, {1.f, 1.f, 1.f, 1.f}}};

template <size_t channels>
json_t* tonePointsToJson(const TonePoints<channels>& points) {
	auto* array = json_array();
	for (const auto& point : points) {
		auto* row = json_array();
		json_array_append_new(row, json_real(point.x));
		for (float value : point.value)
			json_array_append_new(row, json_real(value));
		json_array_append_new(array, row);
	}
	return array;
}

template <size_t channels>
TonePoints<channels> tonePointsFromJson(json_t* array, const TonePoints<channels>& fallback) {
	const size_t count = json_array_size(array);
	if (count < 2 || count > tonePointLimit)
		return fallback;
	TonePoints<channels> points;
	for (size_t i = 0; i < count; ++i) {
		auto* row = json_array_get(array, i);
		if (json_array_size(row) != channels + 1)
			return fallback;
		for (size_t j = 0; j <= channels; ++j) {
			auto* value = json_array_get(row, j);
			if (!json_is_number(value) || !std::isfinite(json_number_value(value)))
				return fallback;
		}
		TonePoint<channels> point{};
		point.x = clamp(static_cast<float>(json_number_value(json_array_get(row, 0))), 0.f, 1.f);
		if (!points.empty() && point.x - points.back().x < tonePointSpacing * .99f)
			return fallback;
		for (size_t channel = 0; channel < channels; ++channel)
			point.value[channel] = clamp(static_cast<float>(json_number_value(json_array_get(row, channel + 1))), 0.f, 1.f);
		points.push_back(point);
	}
	return points;
}

template <size_t channels>
size_t toneSegment(const TonePoints<channels>& points, float x) {
	const auto upper = std::upper_bound(points.begin() + 1, points.end() - 1, x,
		[](float level, const TonePoint<channels>& point) { return level < point.x; });
	return upper - points.begin() - 1;
}

inline float curveSlope(const TonePoints<1>& points, size_t segment) {
	const auto& a = points[segment];
	const auto& b = points[segment + 1];
	return (b.value[0] - a.value[0]) / (b.x - a.x);
}

inline float curveTangent(const TonePoints<1>& points, size_t index) {
	if (index == 0)
		return curveSlope(points, 0);
	if (index == points.size() - 1)
		return curveSlope(points, index - 1);
	const float left = curveSlope(points, index - 1);
	const float right = curveSlope(points, index);
	if (left * right <= 0.f)
		return 0.f;
	const float before = points[index].x - points[index - 1].x;
	const float after = points[index + 1].x - points[index].x;
	const float a = 2.f * after + before;
	const float b = after + 2.f * before;
	return (a + b) / (a / left + b / right);
}

inline float curveValue(const TonePoints<1>& points, float x) {
	const size_t i = toneSegment(points, x);
	const auto& a = points[i];
	const auto& b = points[i + 1];
	const float interval = b.x - a.x;
	const float t = clamp((x - a.x) / interval, 0.f, 1.f);
	const float start = a.value[0];
	const float slope = b.value[0] - start;
	const float m0 = curveTangent(points, i) * interval;
	const float m1 = curveTangent(points, i + 1) * interval;
	return clamp(start + t * (m0 + t * (3.f * slope - 2.f * m0 - m1 + t * (m0 + m1 - 2.f * slope))), 0.f, 1.f);
}

enum class RampInterpolation { Linear, Smooth, Constant };

template <size_t channels>
std::array<float, channels> rampValue(const TonePoints<channels>& points, float x, RampInterpolation mode) {
	if (points.size() == 1)
		return points.front().value;
	if (x >= points.back().x)
		return points.back().value;
	const size_t i = toneSegment(points, x);
	const auto& a = points[i];
	const auto& b = points[i + 1];
	if (mode == RampInterpolation::Constant)
		return a.value;
	float t = clamp((x - a.x) / (b.x - a.x), 0.f, 1.f);
	if (mode == RampInterpolation::Smooth)
		t = t * t * (3.f - 2.f * t);
	std::array<float, channels> color{};
	for (size_t channel = 0; channel < color.size(); ++channel)
		color[channel] = a.value[channel] + t * (b.value[channel] - a.value[channel]);
	return color;
}

struct Curves : CvModule<1> {
	enum { MIX, CHANNEL, PARAMS };
	enum { VIDEO, MIX_CV, INPUTS };
	inline static const std::vector<std::string> labels{"RGB", "Red", "Green", "Blue", "Alpha"};
	std::array<TonePoints<1>, 5> curves{identityCurve, identityCurve, identityCurve, identityCurve, identityCurve};
	unsigned revision = 0;
	dsp::ClockDivider poll;

	Curves() {
		config(PARAMS, INPUTS, 1, 0);
		configParam(MIX, 0.f, 1.f, 1.f, "Mix", "%", 0.f, 100.f);
		configSwitch(CHANNEL, 0.f, 4.f, 0.f, "Curve", labels);
		configInput(VIDEO, "Source video");
		configInput(MIX_CV, "Mix CV");
		configOutput(0, "Graded video");
		configBypass(VIDEO, 0);
		poll.setDivision(16);
	}

	void processVideo(const ProcessArgs&) override {
		if (poll.process())
			cv[0].update(getParam(MIX).getValue(), getInput(MIX_CV), .1f, 0.f, 1.f);
	}

	int channel() { return clamp(static_cast<int>(getParam(CHANNEL).getValue()), 0, 4); }

	std::array<float, 4> evaluate(float x) const {
		const float master = curveValue(curves[0], x);
		return {curveValue(curves[1], master), curveValue(curves[2], master),
			curveValue(curves[3], master), curveValue(curves[4], x)};
	}

	json_t* dataToJson() override {
		auto* data = CvModule::dataToJson();
		auto* array = json_array();
		for (const auto& points : curves)
			json_array_append_new(array, tonePointsToJson(points));
		json_object_set_new(data, "curves", array);
		return data;
	}

	void dataFromJson(json_t* data) override {
		CvModule::dataFromJson(data);
		auto* array = json_object_get(data, "curves");
		for (size_t i = 0; i < curves.size(); ++i) {
			auto points = tonePointsFromJson(json_array_get(array, i), identityCurve);
			curves[i] = points.front().x == 0.f && points.back().x == 1.f ? std::move(points) : identityCurve;
		}
		++revision;
	}

	void onReset(const ResetEvent& event) override {
		CvModule::onReset(event);
		curves.fill(identityCurve);
		++revision;
	}
};

struct ColorRamp : ResettableEffect<CvModule<4>> {
	enum { MIX, OFFSET, SOURCE, INTERPOLATION, MOD_STOP, TRANSFER, HUE, CONTRAST, REVERSE, PARAMS };
	enum { VIDEO, MIX_CV, OFFSET_CV, STOP_POSITION, STOP_COLOR, FIRST_STOP_COLOR,
		HUE_CV = FIRST_STOP_COLOR + tonePointLimit, CONTRAST_CV, RESET, INPUTS };
	enum { PALETTE_HUE_CV_INDEX = 2, PALETTE_CONTRAST_CV_INDEX };
	inline static const std::vector<std::string> sources{"Luma", "Red", "Green", "Blue", "Alpha"};
	inline static const std::vector<std::string> interpolations{"Linear", "Smooth", "Constant"};
	inline static const std::vector<std::string> transfers{"Ramp", "Palette"};
	TonePoints<4> stops = grayscaleRamp;
	unsigned revision = 0;
	std::array<TimedValue<float>, tonePointLimit> positionCV;
	void snapshotMotion(int64_t frame) override {
		for (int i = 0; i < positionChannels.load(std::memory_order_relaxed); ++i)
			positionCV[i].sampleAt(frame);
	}
	std::atomic<int> positionChannels{0};
	dsp::ClockDivider poll;

	ColorRamp() {
		config(PARAMS, INPUTS, 1, 0);
		configParam(MIX, 0.f, 1.f, 1.f, "Mix", "%", 0.f, 100.f);
		configParam(OFFSET, -1.f, 1.f, 0.f, "Ramp offset", "%", 0.f, 100.f);
		configSwitch(SOURCE, 0.f, 4.f, 0.f, "Ramp source", sources);
		configSwitch(INTERPOLATION, 0.f, 2.f, 0.f, "Interpolation", interpolations);
		configSwitch(TRANSFER, 0.f, 1.f, 0.f, "Color mapping", transfers);
		configParam(HUE, 0.f, 1.f, .12f, "Palette hue", "°", 0.f, 360.f);
		configParam(CONTRAST, 0.f, 3.f, 1.f, "Palette contrast", "×");
		configSwitch(REVERSE, 0.f, 1.f, 0.f, "Reverse", {"Off", "On"});
		configParam(MOD_STOP, 0.f, tonePointLimit - 1.f, 0.f, "Modulation stop", "", 0.f, 1.f, 1.f)->snapEnabled = true;
		configInput(VIDEO, "Source video");
		configInput(MIX_CV, "Mix CV");
		configInput(OFFSET_CV, "Ramp offset CV");
		configInput(STOP_POSITION, "Stop position (0–10 V, mono uses MOD STOP, poly follows stop order)");
		configInput(STOP_COLOR, "Stop RGBA color (center pixel, uses MOD STOP)");
		for (int stop = 0; stop < tonePointLimit; ++stop)
			configInput(FIRST_STOP_COLOR + stop, string::f("Stop %d RGBA color (center pixel)", stop + 1));
		configInput(HUE_CV, "Palette hue CV");
		configInput(CONTRAST_CV, "Palette contrast CV");
		configInput(RESET, "Reset effect trigger");
		configOutput(0, "Mapped video");
		configBypass(VIDEO, 0);
		poll.setDivision(16);
		for (auto& value : positionCV)
			value.store(0.f, std::memory_order_relaxed);
	}

	void processVideo(const ProcessArgs&) override {
		effectReset.process(getInput(RESET));
		if (!poll.process())
			return;
		cv[MIX].update(getParam(MIX).getValue(), getInput(MIX_CV), .1f, 0.f, 1.f);
		cv[OFFSET].update(getParam(OFFSET).getValue(), getInput(OFFSET_CV), .1f, -1.f, 1.f);
		cv[PALETTE_HUE_CV_INDEX].update(getParam(HUE).getValue(), getInput(HUE_CV), .1f, 0.f, 1.f, true);
		cv[PALETTE_CONTRAST_CV_INDEX].update(getParam(CONTRAST).getValue(), getInput(CONTRAST_CV), .3f, 0.f, 3.f);
		auto& positions = getInput(STOP_POSITION);
		const int channels = std::min<int>(positions.getChannels(), positionCV.size());
		for (int channel = 0; channel < channels; ++channel)
			positionCV[channel].store(clamp(positions.getVoltage(channel) * .1f, 0.f, 1.f), std::memory_order_relaxed);
		positionChannels.store(channels, std::memory_order_relaxed);
	}

	int source() { return clamp(static_cast<int>(getParam(SOURCE).getValue()), 0, 4); }
	bool paletteMode() { return getParam(TRANSFER).getValue() >= .5f; }
	int modStop() { return clamp(static_cast<int>(getParam(MOD_STOP).getValue()), 0, static_cast<int>(stops.size()) - 1); }

	std::array<float, tonePointLimit> resolvedPositions() {
		std::array<float, tonePointLimit> positions{};
		const int channels = positionChannels.load(std::memory_order_relaxed);
		const int selected = modStop();
		for (int i = 0; i < static_cast<int>(stops.size()); ++i) {
			const bool patched = channels == 1 ? i == selected : i < channels;
			positions[i] = patched ? positionCV[channels == 1 ? 0 : i].load(std::memory_order_relaxed) : stops[i].x;
		}
		return positions;
	}

	struct ResolvedStop {
		float x;
		size_t index;
	};

	std::vector<ResolvedStop> resolvedRamp(const std::array<float, tonePointLimit>& positions) const {
		std::vector<ResolvedStop> result;
		result.reserve(stops.size());
		for (size_t i = 0; i < stops.size(); ++i)
			result.push_back({positions[i], i});
		std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.x < b.x; });
		auto out = result.begin();
		for (auto it = result.begin() + 1; it != result.end(); ++it) {
			if (it->x != out->x)
				++out;
			*out = *it;
		}
		result.erase(out + 1, result.end());
		return result;
	}
	RampInterpolation interpolation() {
		return static_cast<RampInterpolation>(clamp(static_cast<int>(getParam(INTERPOLATION).getValue()), 0, 2));
	}

	json_t* dataToJson() override {
		auto* data = CvModule::dataToJson();
		json_object_set_new(data, "stops", tonePointsToJson(stops));
		return data;
	}

	void dataFromJson(json_t* data) override {
		CvModule::dataFromJson(data);
		stops = tonePointsFromJson(json_object_get(data, "stops"), grayscaleRamp);
		++revision;
	}

	void onReset(const ResetEvent& event) override {
		ResettableEffect::onReset(event);
		stops = grayscaleRamp;
		++revision;
	}
};

struct TonePanel : VideoNode {
	RenderTarget table;
	unsigned tableRevision = 0;
	int tableMode = -1;

	TonePanel(StyledModule* module, int hp, const char* name, int footerInputs = 1) : VideoNode(module, hp, name, nullptr, 1) {
		inputSection(footerInputs);
		videoIn(0);
		videoOut();
	}

	template <typename Evaluate>
	bool updateTable(unsigned revision, RampInterpolation mode, Evaluate evaluate) {
		const int filterMode = static_cast<int>(mode);
		if (table.texture.id && tableRevision == revision && tableMode == filterMode)
			return true;
		if (!table.resize({toneTableSize, 1}, GL_RGBA16))
			return false;
		std::array<std::array<uint16_t, 4>, toneTableSize> samples{};
		for (int i = 0; i < toneTableSize; ++i) {
			const auto values = evaluate(static_cast<float>(i) / (toneTableSize - 1));
			for (size_t channel = 0; channel < 4; ++channel)
				samples[i][channel] = static_cast<uint16_t>(std::lround(values[channel] * 65535.f));
		}
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, table.texture.id);
		const GLint filter = mode == RampInterpolation::Constant ? GL_NEAREST : GL_LINEAR;
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, toneTableSize, 1, GL_RGBA, GL_UNSIGNED_SHORT, samples.data());
		tableRevision = revision;
		tableMode = filterMode;
		return true;
	}

	Frame applyTone(const RenderContext& context, const Frame& source, Pass pass, int mode, float mix, float offset = 0.f,
		float option = 0.f, const SignalDraw* signal = nullptr) {
		const auto size = source.texture.size;
		auto& target = targets[0];
		if (!target.resize(size, GL_RGBA16))
			return {{}, "Could not allocate mapped video frame"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		context.program.draw(pass, size, source.texture, table.texture, mode, mix, table.texture.size.width, offset, option, {}, {}, nullptr, signal);
		return {target.texture};
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		table.release();
		VideoNode::onContextDestroy(event);
	}
};

} // namespace video

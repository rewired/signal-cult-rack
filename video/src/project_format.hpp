#pragma once

#include "clock_transport.hpp"
#include "frame_rate.hpp"
#include "video_encoder.hpp"

namespace video {

enum class MediaFit { Fit, Fill, Stretch, Pixels };

inline const std::vector<std::string> mediaFits{"Fit", "Fill", "Stretch", "Pixel 1:1"};
inline constexpr std::array projectRates{
	FrameRate{12}, FrameRate{15}, FrameRate{24000, 1001}, FrameRate{24}, FrameRate{25},
	FrameRate{30000, 1001}, FrameRate{30}, FrameRate{50}, FrameRate{60000, 1001}, FrameRate{60}
};
inline const std::vector<std::string> projectRateLabels{
	"12 fps", "15 fps", "23.976 fps", "24 fps", "25 fps", "29.97 fps", "30 fps", "50 fps", "59.94 fps", "60 fps"
};
inline constexpr int defaultProjectRate = 6;

struct ProjectFormat {
	int64_t master = -1;
	Size size;
	FrameRate rate{0};
	MediaFit fit = MediaFit::Fit;
	double clock = -1.;
	bool halfPreview = false;

	bool operator==(const ProjectFormat& other) const {
		return master == other.master && size == other.size && rate == other.rate && fit == other.fit && halfPreview == other.halfPreview;
	}

	Size canvas(Size fallback) const { return master >= 0 ? size : fallback; }
};

struct ExportSettings {
	inline static const std::vector<std::string> codecs{
		"MKV · FFV1", "MP4 · HEVC (CPU)", "MOV · ProRes 422 HQ", "MOV · ProRes 4444 + Alpha",
		"MKV · FFV1 + Alpha", "MP4 · HEVC (NVENC)", "WebM · VP9", "WebM · VP9 + Alpha"};
	inline static constexpr std::array extensions{".mkv", ".mp4", ".mov", ".mov", ".mkv", ".mp4", ".webm", ".webm"};
	int size=1, codec=1;
	bool twelve=false, automatic=false, gate=false, monitor=false;
	FrameRate rate{24};
	RecordingCodec encoding() const { return RecordingCodec(codec); }
	bool fixed() const { return encoding()==RecordingCodec::Vp9Alpha || isProRes(encoding()) || encoding()==RecordingCodec::HevcNvenc; }
	int bits() const { return !fixed() && twelve ? 12 : 10; }
	int displayBits() const { return encoding()==RecordingCodec::Vp9Alpha ? 8 : bits(); }
};

struct FormatMaster : StyledModule {
	enum CableStyle { Native, Markers, Spiral };
	std::atomic<int> cableStyle{Spiral};
	bool halfPreview=false;

	json_t* dataToJson() override {
		json_t* root = StyledModule::dataToJson();
		json_object_set_new(root, "digitalCables", json_boolean(cableStyle.load() != Native));
		json_object_set_new(root, "videoCableStyle", json_integer(cableStyle.load()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		StyledModule::dataFromJson(root);
		auto* style = json_object_get(root, "videoCableStyle");
		auto* legacy = json_object_get(root, "digitalCables");
		if (json_is_integer(style) && json_integer_value(style) >= Native && json_integer_value(style) <= Spiral)
			cableStyle.store(int(json_integer_value(style)));
		else
			cableStyle.store(json_is_false(legacy) ? Native : Spiral);
	}

	enum { RESOLUTION, FREE_WIDTH, FREE_HEIGHT, RATE, MEDIA_FIT, OUTPUT_SIZE, OUTPUT_RATE, CODEC, DEPTH, AUTO_RENDER, GATE, SHOW_RENDER, PARAMS };
	enum { CLOCK, RESET, INPUTS };
	ClockTransport transport;
	dsp::SchmittTrigger reset;

	FormatMaster() {
		config(PARAMS, INPUTS, 0, 0);
		configParam(RESOLUTION, 0.f, freeMode, 0.f, "Resolution preset")->snapEnabled = true;
		configParam(FREE_WIDTH, 1.f, dimensionLimit, 1280.f, "Free width", " px")->snapEnabled = true;
		configParam(FREE_HEIGHT, 1.f, dimensionLimit, 720.f, "Free height", " px")->snapEnabled = true;
		configSwitch(RATE, 0.f, projectRates.size() - 1, defaultProjectRate, "Project frame rate", projectRateLabels);
		configSwitch(MEDIA_FIT, 0.f, mediaFits.size() - 1, 0.f, "Default media sizing", mediaFits);
		configSwitch(OUTPUT_SIZE, 0, 1, 0, "Offline resolution", {"1080p", "4K UHD"});
		configSwitch(OUTPUT_RATE, 0, projectRates.size()-1, 3, "Take frame rate", projectRateLabels);
		configSwitch(CODEC, 0, ExportSettings::codecs.size()-1, 1, "Export codec", ExportSettings::codecs);
		configSwitch(DEPTH, 0, 1, 0, "Export precision", {"10 bit","12 bit"});
		configSwitch(AUTO_RENDER, 0, 1, 0, "After stop", {"Save take only","Save and render"});
		configSwitch(GATE, 0, 1, 0, "Record control", {"Manual / trigger","Arm for RUN gate"});
		configSwitch(SHOW_RENDER, 0, 1, 0, "Monitor export", {"Off","On"});
		for(int i=OUTPUT_SIZE;i<PARAMS;++i) getParamQuantity(i)->randomizeEnabled=false;
		configInput(CLOCK, "Project media clock");
		configInput(RESET, "Reset project clock phase");
	}

	void onReset(const ResetEvent& event) override {
		StyledModule::onReset(event);
		transport.restart();
	}

	void process(const ProcessArgs& args) override {
		if (reset.process(getInput(RESET).getVoltage(), .1f, 1.f))
			transport.restart();
		transport.process(getInput(CLOCK), args.sampleTime);
	}

	ExportSettings outputSettings() {
		auto index=[this](int p,int max){ return clamp(int(std::round(getParam(p).getValue())),0,max); };
		ExportSettings out;
		out.size=1+index(OUTPUT_SIZE,1);
		out.rate=projectRates[index(OUTPUT_RATE,projectRates.size()-1)];
		out.codec=index(CODEC,ExportSettings::codecs.size()-1);
		out.twelve=index(DEPTH,1);
		out.automatic=index(AUTO_RENDER,1);
		out.gate=index(GATE,1);
		out.monitor=index(SHOW_RENDER,1);
		return out;
	}
	int resolutionMode() { return clamp(static_cast<int>(getParam(RESOLUTION).getValue()), 0, freeMode); }
	Size freeSize() {
		return {clamp(static_cast<int>(getParam(FREE_WIDTH).getValue()), 1, dimensionLimit),
			clamp(static_cast<int>(getParam(FREE_HEIGHT).getValue()), 1, dimensionLimit)};
	}
	Size resolution() {
		const int mode = resolutionMode();
		return mode == freeMode ? freeSize() : presets[mode].size;
	}
	int rateIndex() { return clamp(static_cast<int>(getParam(RATE).getValue()), 0, static_cast<int>(projectRates.size()) - 1); }
	int fitIndex() { return clamp(static_cast<int>(getParam(MEDIA_FIT).getValue()), 0, static_cast<int>(mediaFits.size()) - 1); }
};

struct ProjectFrame {
	ProjectFormat format;
	double time = 0.;
};

inline FormatMaster* activeFormatMaster() {
	auto* context=contextGet();
	if (!context || !context->scene || !context->scene->rack) return nullptr;
	FormatMaster* master = nullptr;
	for (auto* panel : context->scene->rack->getModules()) {
		auto* candidate = dynamic_cast<FormatMaster*>(panel->module);
		if (candidate && candidate->id >= 0 && !candidate->isBypassed() && (!master || candidate->id < master->id))
			master = candidate;
	}
	return master;
}

inline ProjectFrame projectFrameAt(double now) {
	struct Clock {
		Context* context = nullptr;
		double windowFrame = std::numeric_limits<double>::quiet_NaN();
		double slot = 0.;
		ProjectFrame frame;
	};
	thread_local Clock clock;
	auto* context = contextGet();
	if (!context || !context->scene || !context->scene->rack)
		return {{}, now};
	if (clock.context == context && clock.windowFrame == now)
		return clock.frame;

	auto* master = activeFormatMaster();
	ProjectFormat format = master
		? ProjectFormat{master->id, master->resolution(), projectRates[master->rateIndex()], static_cast<MediaFit>(master->fitIndex()),
			master->transport.position.load(std::memory_order_relaxed)}
		: ProjectFormat{};
	format.halfPreview=master && master->halfPreview;
	if(format.halfPreview)
		format.size={std::max(1,format.size.width/2),std::max(1,format.size.height/2)};
	const double slot = master ? std::floor(now * format.rate.fps() + 1e-8) : now;
	// All consumers use the first Rack frame sampled in a project slot. A late
	// repaint skips slots while clip playback and generator phase keep real time.
	if (clock.context != context || !(clock.frame.format == format) || clock.slot != slot || now < clock.windowFrame)
		clock.frame = {format, now};
	else
		clock.frame.format.clock = format.clock;
	clock.context = context;
	clock.windowFrame = now;
	clock.slot = slot;
	return clock.frame;
}

inline ProjectFormat currentProjectFormat() {
	auto* context = contextGet();
	return context && context->window ? projectFrameAt(context->window->getFrameTime()).format : ProjectFormat{};
}

struct MediaPlacement {
	float scaleX = 1.f, scaleY = 1.f;
	float offsetX = 0.f, offsetY = 0.f;
};

inline MediaPlacement placeMedia(Size source, Size canvas, MediaFit fit) {
	if (fit == MediaFit::Pixels) {
		const float x = (canvas.width - source.width) * .5f;
		const float y = (canvas.height - source.height) * .5f;
		return {float(canvas.width) / source.width, float(canvas.height) / source.height,
			(x - std::floor(x)) / source.width, (y - std::floor(y)) / source.height};
	}
	const float ratio = (float(canvas.width) * source.height) / (float(canvas.height) * source.width);
	if (fit == MediaFit::Fit)
		return {std::max(1.f, ratio), std::max(1.f, 1.f / ratio)};
	if (fit == MediaFit::Fill)
		return {std::min(1.f, ratio), std::min(1.f, 1.f / ratio)};
	return {};
}

} // namespace video

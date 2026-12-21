// Build instead of plugin.cpp with SC_PERF_TEST in the isolated Rack test host.
// SC_PROFILE_WIDTH selects 960/1920 live or 3840 for numbered take fixtures.
#define SC_CHAIN_PROFILE
#include "../src/plugin.cpp"
#include <fstream>

namespace video {
#ifdef SC_PERF_TEST
void runPerformanceTests() {} // The batch host calls profileGraph explicitly.
#endif
namespace {
struct Request {
	GraphOutput source;
	GraphInput dest;
	int parent;
	size_t begin, end;
	int draws;
	Size size;
};

struct Trace {
	GpuMeter clock;
	std::vector<std::pair<const char*, size_t>> stages;
	std::vector<Request> requests;
	int current = -1;
	void begin() {
		requests.clear();
		stages.clear();
		clock.used = 0;
		clock.stamp();
	}
	void finish(std::ostream& out, int frame) {
		clock.stamp();
		glFinish();
		if (glGetError() != GL_NO_ERROR) throw std::runtime_error("GL error");
		std::vector<GLuint64> times(clock.used);
		for (size_t i = 0; i < times.size(); ++i)
			glGetQueryObjectui64v(clock.queries[i], GL_QUERY_RESULT, &times[i]);
		if (!std::is_sorted(times.begin(), times.end())) throw std::runtime_error("timestamp order");
		out << "FRAME " << frame << " " << times.back() - times.front() << "\n";
		for (size_t i = 1; i < stages.size(); ++i) {
			auto prior = stages[i - 1];
			if (std::strcmp(prior.first, "end") != 0)
				out << (std::strncmp(prior.first, "fm.", 3) == 0 ? "BROKENFM " : "RUPTURE ") << prior.first << " " << times[stages[i].second] - times[prior.second] << "\n";
		}
		for (const auto& r : requests)
			out << "NODE " << r.parent << " " << r.source.module << " " << r.source.port
				<< " " << r.dest.module << " " << r.dest.port << " " << r.size.width << " "
				<< r.size.height << " " << r.draws << " " << times[r.end] - times[r.begin] << "\n";
	}
};
thread_local Trace* activeTrace = nullptr;
}

static void profileRuptureStage(const char* stage) {
	if (!activeTrace) return;
	activeTrace->stages.emplace_back(stage, activeTrace->clock.used);
	activeTrace->clock.stamp();
}

static void profileFmBoundary(const char* stage) {
	profileRuptureStage(stage);
}

static const char* profileFmPass(Pass pass) {
	if (!activeTrace) return nullptr;
	switch (pass) {
		case Pass::BrokenFmSeed: return "fm.seed";
		case Pass::ScanPrefix:
			// Field Oscillator uses the same scan program.
			if (activeTrace->current < 0 || !profilingFm) return nullptr;
			return "fm.prefix";
		case Pass::BrokenFm: return "fm.render";
		case Pass::FmHistoryTap: return "fm.tap";
		case Pass::FmHistory: return "fm.history";
		case Pass::FmPersistence: return "fm.persistence";
		case Pass::FmMix: return "fm.mix";
		default: return nullptr;
	}
}

static Frame profileRender(VideoEvaluator* node, const RenderContext& context,
		GraphOutput source, GraphInput dest) {
	if (!activeTrace) return node->render(context, source.port);
	auto& t = *activeTrace;
	int index = int(t.requests.size());
	t.requests.push_back({source, dest, t.current, t.clock.used, 0, 0, {}});
	t.current = index;
	auto before = stats.passes;
	t.clock.stamp();
	auto image = node->render(context, source.port);
	auto& r = t.requests[index];
	r.end = t.clock.used;
	t.clock.stamp();
	r.size = image.texture.size;
	r.draws = int(stats.passes - before);
	t.current = r.parent;
	return image;
}
} // namespace video

extern "C" __declspec(dllexport) void profileGraph() {
	using namespace video;
	ScopedGlState guard;
	static int index = 0;
	++index;
	std::ofstream out(asset::user("result.txt"));
	Trace trace;
	try {
		if (!GLEW_ARB_timer_query) throw std::runtime_error("no GPU timestamps");
		const char* setting = std::getenv("SC_PROFILE_WIDTH");
		int w = setting ? std::atoi(setting) : 1920;
		out << "GPU " << glGetString(GL_RENDERER) << " " << glGetString(GL_VERSION) << "\n";
		out << "WIDTH " << w << "\n";
		std::vector<MonitorPanel*> monitors;
		std::vector<VideoToSignalPanel*> taps;
		for (auto* panel : APP->scene->rack->getModules()) {
			if (auto* m = dynamic_cast<MonitorPanel*>(panel)) monitors.push_back(m);
			if (auto* t = dynamic_cast<VideoToSignalPanel*>(panel)) taps.push_back(t);
			auto* m = panel->module;
			if (m->model->slug == "PatchMaster") m->params.at(0).setValue(1.f);
			out << "MODEL " << m->id << " " << m->model->slug << "\n";
		}
		if (monitors.empty()) throw std::runtime_error("no monitor");
		while (glGetError()) {}
		trace.requests.reserve(128);
		if (w == 3840) {
			std::string base = asset::user("take" + std::to_string(index));
			RecordingFormat fmt;
			// Raster Loop has a fixed, native 64x36 signal output.
			fmt.size = index == 15 ? Size{64,36} : Size{3840,2160};
			fmt.bits = 10;
			fmt.codec = RecordingCodec::Ffv1;
			performance::Export job(base + ".sctake", base + ".mkv", fmt);
			for (auto& n : job.nodes) {
				auto* m = static_cast<StyledModule*>(n.module());
				out << "MODEL " << m->graphId() << " " << m->model->slug << "\n";
			}
			while (true) {
				auto frame = job.frame;
				trace.begin();
				activeTrace = &trace;
				bool done = job.next();
				activeTrace = nullptr;
				if (done) break;
				if (job.frame == frame) {
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
					continue;
				}
				trace.finish(out, int(frame));
			}
		} else {
			VideoProgram shader;
			if (!shader.initialize()) throw std::runtime_error("shader");
			for (int f = 0; f < 60; ++f) {
				APP->engine->stepBlock(2000);
				RenderContext ctx(shader, 10. + f / 24.);
				ctx.time = 10. + f / 24.;
				ctx.format.master = 0;
				ctx.format.size = {w, w * 9 / 16};
				ctx.format.rate = {24};
				ctx.format.clock = f / 24.;
				chainProfileFormat = ctx.format;
				trace.begin();
				activeTrace = &trace;
				for (auto* tap : taps) tap->sink.readSignal(ctx.time, tap->sink.converter->rasterMode());
				for (auto* monitor : monitors) {
					auto image = readVideo(monitor->preview->input, ctx);
					if (image.error || !image.texture.id)
						throw std::runtime_error(image.error ? image.error : "missing texture");
				}
				activeTrace = nullptr;
				trace.finish(out, f);
			}
		}
		out << "PASS\n";
	} catch (const std::exception& e) {
		activeTrace = nullptr;
		out << "FAIL " << e.what() << "\n";
	}
}

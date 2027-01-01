#pragma once
#include "vector_motion_core.hpp"
#include <sc/passive_display.hpp>

namespace video {

struct VectorMotion : VectorControls<5> {
	enum { JITTER, SPEED, RADIUS, RATE, HANDLES };
	TimedValue<double> ticks, turns;
	double tick = 0., turn = 0.;
	VectorMotion() : VectorControls({{
		{"Jitter",0,.25f,0}, {"Jitter speed",0,24,3},
		{"Orbit radius",0,.25f,0}, {"Orbit speed",-8,8,.5f},
		{"Handle motion",0,1,0}
	}}, true,false,false,{},0,1) {
		configInput(resetIn,"Restart motion");
		for (int id : {SPEED,RATE}) paramQuantities[id]->unit = " Hz";
	}
	void onReset(const ResetEvent& e) override {
		VectorControls::onReset(e);
		tick = turn = 0.;
	}
	void process(const ProcessArgs& args) override {
		const bool wasHigh = resetGate.isHigh();
		VectorControls::process(args);
		if (!wasHigh && resetGate.isHigh()) tick = turn = 0.;
		ticks.store(tick,std::memory_order_relaxed);
		turns.store(turn,std::memory_order_relaxed);
		if (args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load()) {
			ticks.sampleAt(args.frame);
			turns.sampleAt(args.frame);
		}
		tick += value(SPEED)*args.sampleTime;
		turn += value(RATE)*args.sampleTime;
		if (turn >= 1.) turn -= 1.;
		if (turn < 0.) turn += 1.;
	}
};

struct VectorMotionState : VectorState {
	static constexpr int outputCount = 1;
	uint64_t points = 0, counted = 0;
	VectorMotionState() : VectorState(VectorMotion::vecIn) {}
	void countInput(const scv::Scene& scene) {
		if (counted == scene.revisions().topology) return;
		points = motion::count(scene.topology());
		counted = scene.revisions().topology;
	}
	void releaseState() override {
		VectorState::releaseState();
		points = counted = 0;
	}
	Frame evaluateVector(const RenderContext&, int, const scv::Scene* scene) override {
		countInput(*scene);
		auto& m = *static_cast<VectorMotion*>(module);
		const double jitter = m.value(VectorMotion::JITTER);
		const double radius = m.value(VectorMotion::RADIUS);
		if (!points || (!jitter && !radius))
			return {{},nullptr,sourceVersion,std::make_shared<const scv::Scene>(*scene)};
		motion::Motion move{jitter, jitter ? m.ticks.load(std::memory_order_relaxed) : 0.,
			radius, radius ? m.turns.load(std::memory_order_relaxed) : 0.,m.value(VectorMotion::HANDLES)};
		keyScratch.assign({move.jitter,move.tick,move.radius,move.turn,move.handles});
		if (sourceVersion && cache[0].matches(sourceVersion,keyScratch)) return cache[0].frame;
		return cache[0].store(sourceVersion,keyScratch,result(scene->deformPaths(move)));
	}
};

struct VectorMotionPanel : EvaluationPanel<VectorPanel,VectorMotionState> {
	using Adapter = EvaluationPanel<VectorPanel,VectorMotionState>;
	VideoProgram probe;
	double nextProbe = 0.;
	explicit VectorMotionPanel(VectorMotion* m) : Adapter(m,"Vector Motion") {
		rows<5>(m, {"JITTER","JITTER HZ","ORBIT","ORBIT HZ","HANDLES"});
		ports(VectorMotion::vecIn,true);
		auto* glass = new sc::ui::PassiveDisplay;
		glass->box = {{inset,242},{156,34}};
		glass->plot = [this,m](NVGcontext* vg,Vec) {
			bool active = m && !m->isBypassed() && m->inputs[VectorMotion::vecIn].isConnected();
			auto n = active ? renderer.points : 0;
			bool warn = n >= motion::warning;
			auto label = active ? std::to_string(n)+(n == 1 ? " anchor" : " anchors") : std::string("VEC");
			drawText(vg,{78, warn ? 10.f : 17.f},label,11,NVG_ALIGN_CENTER,sc::gray(235));
			if (warn) {
				bool high = n >= motion::highLoad;
				drawText(vg,{78,24},high ? "HIGH LOAD RISK" : "DENSE INPUT",9,NVG_ALIGN_CENTER,
					sc::kAccentColors[high ? 0 : 1].bright);
			}
		};
		addChild(glass);
	}
	void step() override {
		Adapter::step();
		if (!module || module->isBypassed() || !module->inputs[VectorMotion::vecIn].isConnected()) {
			renderer.counted = renderer.points = 0;
			return;
		}
		if (module->outputs[0].isConnected()) {
			if (outlets[0].frame.error) renderer.counted = renderer.points = 0;
			return;
		}
		// Give feedback before a renderer or scanner is connected.
		const double now = APP->window->getFrameTime();
		if (now < nextProbe || !glfwGetCurrentContext()) return;
		nextProbe = now+.25;
		ScopedGlState guard;
		if (!probe.initialize()) return;
		RenderContext context(probe,now);
		auto input = readGraphInput(renderer.getInput(VectorMotion::vecIn),context,nullptr);
		if (input.scene) renderer.countInput(*input.scene);
		else renderer.counted = renderer.points = 0;
	}
	void onContextDestroy(const widget::Widget::ContextDestroyEvent& e) override {
		probe.release();
		Adapter::onContextDestroy(e);
	}
};

} // namespace video

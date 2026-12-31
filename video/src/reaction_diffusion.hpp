#pragma once
#include "map_panel.hpp"

namespace video {

struct ReactionDiffusion : MapControls<12> {
	enum { FEED, KILL, DIFF_A, DIFF_B, SPEED, CELLS, DENSITY, SEED, INJECT, DRIFT, LEVEL, EDGE,
		TRIGGER_BUTTON, HOLD_BUTTON, RESET_BUTTON };
	enum { INITIAL, INK, MASK, FLOW, TRIGGER, HOLD, RESET, MAPS };
	enum { GROWTH, A, B, EDGES };
	inline static constexpr std::array controls{
		EffectControl{"FEED", "Feed A", 0, .1f, .029f},
		EffectControl{"KILL", "Remove B", .025f, .08f, .057f},
		EffectControl{"DIFF A", "Diffusion A", 0, 1, 1},
		EffectControl{"DIFF B", "Diffusion B", 0, 1, .5f},
		EffectControl{"SPEED", "Simulation speed", 0, 480, 180, " steps/s"},
		EffectControl{"CELLS", "Grid height", 48, 512, 180, " cells"},
		EffectControl{"DENSITY", "Seed density", 0, 1, .36f, "%", 100},
		EffectControl{"SEED", "Random seed", 0, 999, 17},
		EffectControl{"INJECT", "Injected amount", 0, 1, .9f, "%", 100},
		EffectControl{"DRIFT", "Flow advection", -.35f, .35f, .06f, " cells/step"},
		EffectControl{"LEVEL", "Output gain", 0, 6, 2.5f, "×"},
		EffectControl{"EDGE", "Edge gain", 0, 16, 5, "×"}
	};
	dsp::SchmittTrigger reset, trigger;
	dsp::BooleanTrigger buttonReset, buttonTrigger;
	TimedValue<unsigned> resets, injections;
	TimedValue<bool> frozen;
	unsigned resetCount = 0, pulseCount = 0;

	ReactionDiffusion() : MapControls(controls, MAPS, 4, (1u<<CELLS) | (1u<<SEED), 3) {
		configButton(TRIGGER_BUTTON, "Inject B");
		configSwitch(HOLD_BUTTON, 0, 1, 0, "Freeze simulation", {"Run","Hold"});
		configButton(RESET_BUTTON, "Reseed simulation");
		const char* inputs[] = {"Initial seed", "Trigger ink", "Reaction mask", "Flow vector (RG)",
			"Inject trigger", "Freeze gate", "Reset trigger"};
		for (int i=0; i<MAPS; ++i) configInput(i, inputs[i]);
		configOutput(GROWTH, "Growth");
		configOutput(A, "Concentration A");
		configOutput(B, "Concentration B");
		configOutput(EDGES, "Growth edges");
		configBypass(INITIAL, GROWTH);
	}
	void processVideo(const ProcessArgs& args) override {
		MapControls::processVideo(args);
		const bool rst = reset.process(getInput(RESET).getVoltage(), .1f, 1.f);
		const bool trig = trigger.process(getInput(TRIGGER).getVoltage(), .1f, 1.f);
		if (buttonReset.process(getParam(RESET_BUTTON).getValue() > .5f) || rst)
			resets.store(++resetCount, std::memory_order_relaxed);
		if (buttonTrigger.process(getParam(TRIGGER_BUTTON).getValue() > .5f) || trig)
			injections.store(++pulseCount, std::memory_order_relaxed);
		frozen.store(getParam(HOLD_BUTTON).getValue() > .5f || getInput(HOLD).getVoltage() >= 1.f,
			std::memory_order_relaxed);
	}
	void snapshotMotion(int64_t at) override {
		resets.sampleAt(at);
		injections.sampleAt(at);
		frozen.sampleAt(at);
	}
	void onReset(const ResetEvent& event) override {
		MapControls::onReset(event);
		resets.store(++resetCount, std::memory_order_relaxed);
	}
};

struct ReactionDiffusionState : MapState {
	using R = ReactionDiffusion;
	static constexpr int outputCount = 4;
	bool accepts(int port) const { return port < 4; }
	RenderTarget state[2];
	int front = 0;
	double lastTime = -1, remainder = 0;
	unsigned seenReset = 0, seenPulse = 0, injectionIndex = 0;
	void resetVideo() override {
		lastTime = -1;
		remainder = 0;
	}
	void releaseState() override {
		for (auto& s : state) s.release();
		resetVideo();
		MapState::releaseState();
	}

	static constexpr const char* fragment = R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D previous, source, maskMap, flowMap;
uniform bool hasSource, masked, advect;
uniform int operation, outlet;
uniform vec2 pixel, diffusion;
uniform float feed, kill, drift, seed, density, amount, gain, edgeGain;
float luma(vec4 c) {
	return clamp(dot(c.rgb,vec3(.2126,.7152,.0722))*c.a,0.,1.);
}
float hash(vec2 p) {
	vec3 v = fract(vec3(p.x,p.y,seed) * vec3(.1031,.11369,.13787));
	v += dot(v,v.yzx+19.19);
	return fract((v.x+v.y)*v.z);
}
float spots() {
	vec2 cell = uv / pixel / 15.;
	vec2 id = floor(cell);
	vec2 center = .25+.5*vec2(hash(id+13.),hash(id+37.));
	return hash(id)<density ? 1.-smoothstep(.17,.24,length(fract(cell)-center)) : 0.;
}
vec2 ab(vec2 p) { return texture2D(previous,fract(p)).rg; }
void main() {
	vec2 dx = vec2(pixel.x,0.), dy = vec2(0.,pixel.y);
	if (operation == 3) {
		vec2 s = ab(uv);
		float value = outlet == 0 ? s.y*gain : outlet == 1 ? s.x : s.y;
		if (outlet == 3) {
			vec2 slope = vec2(ab(uv+dx).y-ab(uv-dx).y,ab(uv+dy).y-ab(uv-dy).y);
			value = length(slope)*edgeGain;
		}
		gl_FragColor = vec4(vec3(clamp(value,0.,1.)),1.);
		return;
	}
	vec2 rest = vec2(1.,0.);
	vec2 s;
	if (operation < 2) {
		float ink = hasSource ? luma(texture2D(source,uv)) : spots();
		s = operation == 0 ? rest : ab(uv);
		s = mix(s,vec2(.45,.55),ink*(operation == 0 ? 1. : amount));
	} else if (operation == 2) {
		vec2 p = uv;
		if (advect) p -= drift*pixel*(texture2D(flowMap,uv).rg*2.-1.);
		s = ab(p);
		// Isotropic nine-point Laplacian. One fixed Gray-Scott step per pass.
		vec2 lap = .2*(ab(p+dx)+ab(p-dx)+ab(p+dy)+ab(p-dy))
		         + .05*(ab(p+dx+dy)+ab(p+dx-dy)+ab(p-dx+dy)+ab(p-dx-dy))-s;
		float reaction = s.x*s.y*s.y;
		s += diffusion*lap + vec2(feed*(1.-s.x)-reaction,reaction-(kill+feed)*s.y);
	} else s = ab(uv);
	if (masked) s = mix(rest,s,luma(texture2D(maskMap,uv)));
	gl_FragColor = vec4(clamp(s,0.,1.),0.,1.);
}
)GLSL";

	// All outputs share one simulation. Only the first traversal of a frame advances it.
	const char* advance(const RenderContext& context, R& m, Size grid) {
		const unsigned revision = m.resets.load(std::memory_order_relaxed);
		const unsigned pulse = m.injections.load(std::memory_order_relaxed);
		const bool init = lastTime < 0 || context.time < lastTime || revision != seenReset;
		const bool inject = pulse != seenPulse;
		const bool resize = state[front].texture.size != grid;
		const double elapsed = init ? 0. : context.time-lastTime;
		double pending = init ? 0. : remainder;
		if (!m.frozen.load(std::memory_order_relaxed))
			pending += std::min(elapsed,.25)*m.value(R::SPEED);
		int steps = int(std::floor(pending+1e-8));
		Frame source, mask, flow;
		if (init) source = readSampledVideo(getInput(R::INITIAL),context);
		if (source.error) return source.error;
		Frame ink;
		if (inject) ink = readSampledVideo(getInput(R::INK),context);
		if (ink.error) return ink.error;
		if (init || inject || steps || resize) mask = readSampledVideo(getInput(R::MASK),context);
		if (mask.error) return mask.error;
		if (steps && m.value(R::DRIFT) != 0) flow = readSampledVideo(getInput(R::FLOW),context);
		if (flow.error) return flow.error;

		unsigned index = init ? 0 : injectionIndex;
		if (inject) ++index;
		auto pass = [&](int op, Texture input, int repeats = 1) {
			auto& dest = state[1-front];
			// Private state contains only A and B. Public maps stay RGBA.
			const bool compact = !pointwise::useReference && (GLEW_VERSION_3_0 || GLEW_ARB_texture_rg);
			if (!(compact && start("reactionDiffusion",fullscreenVertex,fragment,dest,grid,GL_RG16F))
				&& !start("reactionDiffusion",fullscreenVertex,fragment,dest,grid)) return false;
			bindMap("previous",0,state[front].texture);
			bindMap("source",1,input);
			bindMap("maskMap",2,mask.texture);
			bindMap("flowMap",3,flow.texture);
			glUniform1i(location("hasSource"),input.id != 0);
			glUniform1i(location("masked"),mask.texture.id != 0);
			glUniform1i(location("advect"),flow.texture.id != 0);
			glUniform1i(location("operation"),op);
			glUniform2f(location("pixel"),1.f/grid.width,1.f/grid.height);
			glUniform2f(location("diffusion"),m.value(R::DIFF_A),m.value(R::DIFF_B));
			glUniform1f(location("feed"),m.value(R::FEED));
			glUniform1f(location("kill"),m.value(R::KILL));
			glUniform1f(location("drift"),m.value(R::DRIFT));
			glUniform1f(location("seed"),m.value(R::SEED)+(op == 1 ? index : 0));
			glUniform1f(location("density"),m.value(R::DENSITY));
			glUniform1f(location("amount"),m.value(R::INJECT));
#ifdef SC_CHAIN_PROFILE
			profileDrawBoundary(op == 2 ? "gl.ReactionStep" : "gl.ReactionSetup");
#endif
			fullscreenQuad();
#ifdef SC_CHAIN_PROFILE
			profileDrawBoundary("end");
#endif
			front = 1-front;
			// Only the two grid attachments change between fixed steps.
			if (repeats > 1) glActiveTexture(GL_TEXTURE0);
			for (int i=1; i<repeats; ++i) {
				glBindFramebuffer(GL_FRAMEBUFFER,state[1-front].fbo);
				glBindTexture(GL_TEXTURE_2D,state[front].texture.id);
#ifdef SC_CHAIN_PROFILE
				profileDrawBoundary("gl.ReactionStep");
#endif
				fullscreenQuad();
#ifdef SC_CHAIN_PROFILE
				profileDrawBoundary("end");
#endif
				front = 1-front;
			}
			return true;
		};
		const char* error = "Reaction Diffusion shader or grid unavailable";
		if (init && !pass(0,source.texture)) return error;
		if (resize && !init && !pass(4,{})) return error;
		if (inject && !pass(1,ink.texture)) return error;
		if (steps && !pass(2,{},steps)) return error;
		lastTime = context.time;
		remainder = std::max(0.,pending-steps);
		seenReset = revision;
		seenPulse = pulse;
		injectionIndex = index;
		return nullptr;
	}

	Frame renderNode(const RenderContext& context, int output) override {
		auto& m = *static_cast<R*>(module);
		if (m.isBypassed()) {
			resetVideo();
			return readVideo(getInput(R::INITIAL),context);
		}
		const Size canvas = context.format.canvas({1280,720});
		const int h = int(m.value(R::CELLS));
		Size grid{clamp(int(std::round(double(h)*canvas.width/canvas.height)),1,1536),h};
		ScopedGlState restore;
		if (context.time != lastTime || !state[front].texture.id) {
			if (auto error = advance(context,m,grid)) return {{},error};
		}
		auto& out = targets[output];
		if (!start("reactionDiffusion",fullscreenVertex,fragment,out,canvas))
			return {{}, "Reaction Diffusion output unavailable"};
		bindMap("previous",0,state[front].texture);
		glUniform1i(location("operation"),3);
		glUniform1i(location("outlet"),output);
		glUniform2f(location("pixel"),1.f/grid.width,1.f/grid.height);
		glUniform1f(location("gain"),m.value(R::LEVEL));
		glUniform1f(location("edgeGain"),m.value(R::EDGE));
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("gl.ReactionMap");
#endif
		fullscreenQuad();
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("end");
#endif
		return {out.texture,nullptr};
	}
};

struct ReactionDiffusionPanel : EvaluationPanel<MapPanel, ReactionDiffusionState> {
	using Adapter = EvaluationPanel<MapPanel, ReactionDiffusionState>;
	using R = ReactionDiffusion;

	struct Recipe { const char* name; float feed, kill; };
	inline static constexpr Recipe recipes[] = {
		{"Labyrinth", .029f, .057f}, {"Turbulent ribbons", .022f, .051f},
		{"Coral", .025f, .055f}, {"Branches", .037f, .060f},
		{"Spots", .050f, .065f}, {"Thick walls", .055f, .062f},
		{"Islands", .078f, .061f}
	};

	void recipesMenu(ui::Menu* menu) {
		menu->addChild(createMenuLabel("Set chemistry and reseed"));
		if (!module) return;
		const int64_t id = module->id;
		for (auto recipe : recipes) {
			menu->addChild(createMenuItem(recipe.name, "", [id, recipe] {
				auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
				auto* self = dynamic_cast<ReactionDiffusionPanel*>(w);
				auto* target = sc::findModule<R>(id);
				if (!self || !target) return;
				auto* change = new history::ModuleChange;
				change->name = "set reaction chemistry";
				change->moduleId = id;
				change->oldModuleJ = self->toJson();
				target->getParamQuantity(R::FEED)->setValue(recipe.feed);
				target->getParamQuantity(R::KILL)->setValue(recipe.kill);
				target->getParamQuantity(R::DIFF_A)->setValue(1.f);
				target->getParamQuantity(R::DIFF_B)->setValue(.5f);
				change->newModuleJ = self->toJson();
				APP->history->push(change);
				self->resetVideo();
			}));
		}
	}

	explicit ReactionDiffusionPanel(R* m) : Adapter(m,24,"Reaction Diffusion") {
		float pitch = columnPitch(2);
		bank(m,0,6,0,pitch,"REACTION");
		bank(m,6,6,pitch,pitch,"PATTERN");
		controlBank(inset,box.size.x - 2*inset,1,nullptr,240);
		const char* labels[] = {"INJECT","HOLD","RESET"};
		for (int i=0; i<3; ++i) {
			float x = portOffset + 112*i;
			addInput(createInputCentered<CvPort>(Vec(x,254),m,R::TRIGGER+i));
			auto* button = createParamCentered<MapSwitch>(Vec(x+29,254),m,R::TRIGGER_BUTTON+i);
			button->momentary = i != 1;
			addParam(button);
			addChild(new Caption(Vec(x+44,254),labels[i],NVG_ALIGN_LEFT));
		}
		inputSection(4);
		videoIn(R::INITIAL,0,"SEED");
		videoIn(R::INK,1,"INK");
		videoIn(R::MASK,2,"MASK");
		videoIn(R::FLOW,3,"FLOW");
		auto* looks = new Choice;
		looks->box = math::Rect(Vec(151,303),Vec(58,24));
		looks->label = [] { return "LOOKS"; };
		looks->open = [this] { if (module) recipesMenu(createMenu()); };
		addChild(looks);
		outputSection(4);
		videoOutput(R::GROWTH,0,4,"OUT");
		videoOutput(R::A,1,4,"A");
		videoOutput(R::B,2,4,"B");
		videoOutput(R::EDGES,3,4,"EDGE");
	}
};

} // namespace video

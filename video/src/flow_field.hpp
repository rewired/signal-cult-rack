#pragma once
#include "map_panel.hpp"

namespace video {

struct FlowField : MapControls<12> {
	enum { MODE, STRENGTH, ROTATE, RATE, PHASE, TWIST, X, Y, FREQUENCY, RADIUS, NORMALIZE, CUTOFF };
	enum { IMAGE, RESET, MAPS };
	enum { FLOW, ANGLE, MAG };
	inline static constexpr const char* names[] = {
		"Vortex", "Radial", "Waves", "Curl", "Uniform", "Gradient", "Contour", "Angle map", "RG vector"
	};
	inline static constexpr std::array controls{
		EffectControl{"MODE", "Field mode", 0, 8, 0},
		EffectControl{"STRENGTH", "Vector strength", 0, 4, 1, "%", 100},
		EffectControl{"ROTATE", "Direction offset", -180, 180, 0, "°"},
		EffectControl{"RATE", "Phase rate", -2, 2, 0, " Hz"},
		EffectControl{"PHASE", "Phase", 0, 1, 0, "°", 360},
		EffectControl{"TWIST", "Twist per image height", -4, 4, 0, " turns"},
		EffectControl{"CENTER X", "Center X", 0, 1, .5, "%", 100},
		EffectControl{"CENTER Y", "Center Y", 0, 1, .5, "%", 100},
		EffectControl{"FREQ", "Wave and curl frequency", .25, 16, 2},
		EffectControl{"RADIUS", "Gradient radius", 1, 64, 5, " px"},
		EffectControl{"NORMALIZE", "Normalize direction", 0, 1, 1, "%", 100},
		EffectControl{"CUTOFF", "Minimum source magnitude", 0, 1, .002, "%", 100}
	};
	FlowField() : MapControls(controls, MAPS, 3, 1u << MODE) {
		configInput(IMAGE, "Source image or map");
		configInput(RESET, "Reset animation phase");
		configOutput(FLOW, "Flow vector (RG)");
		configOutput(ANGLE, "Direction in turns");
		configOutput(MAG, "Vector magnitude");
	}
	double phase = 0;
	dsp::SchmittTrigger reset;
	TimedValue<float> motion{0.f};
	void processVideo(const ProcessArgs& args) override {
		MapControls::processVideo(args);
		if (reset.process(getInput(RESET).getVoltage(), .1f, 1.f)) phase = 0;
		else phase += args.sampleTime * value(RATE);
		phase -= std::floor(phase);
		motion.store(float(phase), std::memory_order_relaxed);
	}
	void snapshotMotion(int64_t at) override { motion.sampleAt(at); }
	void onReset(const ResetEvent& event) override {
		MapControls::onReset(event);
		phase = 0;
		motion.store(0, std::memory_order_relaxed);
	}
};

struct FlowFieldState : MapState {
	static constexpr int outputCount = 3;
	bool accepts(int port) const { return port < 1; }
	Frame renderNode(const RenderContext& context, int output) override {
		static constexpr const char* fragment = R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D image;
uniform vec2 center, radius;
uniform float aspect, strength, rotation, phase, twist, frequency, unitMix, cutoff;
uniform int mode, outlet;
const float tau = 6.28318530718;
float heightAt(vec2 p) {
	vec4 c = texture2D(image, clamp(p, 0., 1.));
	return dot(c.rgb, vec3(.2126,.7152,.0722)) * c.a;
}
void main() {
	vec2 p = (uv - center) * vec2(aspect, 1.);
	vec2 q = p * frequency * tau;
	float t = phase * tau;
	vec2 v = vec2(0.);
	if (mode == 0) v = vec2(-p.y,p.x);
	else if (mode == 1) v = p;
	else if (mode == 2) v = vec2(cos(q.y+t),sin(q.x-t));
	else if (mode == 3) {
		// Perpendicular gradient of a sum of three travelling waves.
		float k = .6 * cos(q.x + q.y - t);
		v = vec2(cos(q.y+t)+k,-cos(q.x+t)-k)*.5;
	}
	else if (mode == 4) v = vec2(1.,0.);
	else if (mode <= 6) {
		vec2 dx = vec2(radius.x,0.), dy = vec2(0.,radius.y);
		v = vec2(heightAt(uv+dx)-heightAt(uv-dx),heightAt(uv+dy)-heightAt(uv-dy));
		if (mode == 6) v = vec2(-v.y,v.x);
	}
	else if (mode == 7) {
		float a = heightAt(uv)*tau;
		v = vec2(cos(a),sin(a));
	}
	else v = texture2D(image,uv).rg * 2. - 1.;
	float n = length(v);
	float mag = n <= max(.00001,cutoff) ? 0. : min(1.,strength*mix(n,1.,unitMix));
	float a = rotation + tau*twist*length(p);
	if (mode != 2 && mode != 3) a += t;
	vec2 dir = mat2(cos(a),sin(a),-sin(a),cos(a))*v/max(n,.00001);
	float angle = mag == 0. ? 0. : fract(atan(dir.y,dir.x)/tau + 1.);
	vec3 result = outlet == 0 ? vec3(.5+.5*dir*mag,.5) : vec3(outlet == 1 ? angle : mag);
	gl_FragColor = vec4(result,1.);
}
)GLSL";
		auto& f = *static_cast<FlowField*>(module);
		if (f.isBypassed())
			return readVideo(getInput(f.IMAGE), context);
		int mode = int(f.value(f.MODE));
		Frame src;
		if (mode >= 5) {
			src = readSampledVideo(getInput(f.IMAGE), context);
			if (src.error) return src;
			if (!src.texture.id) return {{}, "Connect IN or choose a generator"};
		}
		Size size = context.format.canvas(src.texture.id ? src.texture.size : Size{1280,720});
		ScopedGlState restore;
		auto& out = targets[output];
		if (!start("flowField", fullscreenVertex, fragment, out, size))
			return {{}, "Flow Field shader or target unavailable"};
		bindMap("image", 0, src.texture);
		glUniform1i(location("mode"), mode);
		glUniform1i(location("outlet"), output);
		glUniform1f(location("aspect"), float(size.width)/size.height);
		glUniform2f(location("center"), f.value(f.X), f.value(f.Y));
		glUniform2f(location("radius"), f.value(f.RADIUS)/size.width, f.value(f.RADIUS)/size.height);
		glUniform1f(location("strength"), f.value(f.STRENGTH));
		glUniform1f(location("rotation"), f.value(f.ROTATE)*.017453293f);
		glUniform1f(location("phase"), f.value(f.PHASE)+f.motion.load(std::memory_order_relaxed));
		glUniform1f(location("twist"), f.value(f.TWIST));
		glUniform1f(location("frequency"), f.value(f.FREQUENCY));
		glUniform1f(location("unitMix"), f.value(f.NORMALIZE));
		glUniform1f(location("cutoff"), f.value(f.CUTOFF));
		fullscreenQuad();
		return {out.texture,nullptr};
	}
};

struct FlowFieldPanel : EvaluationPanel<MapPanel, FlowFieldState> {
	using Adapter = EvaluationPanel<MapPanel, FlowFieldState>;
	explicit FlowFieldPanel(FlowField* m) : Adapter(m, 24, "Flow Field") {
		float pitch = columnPitch(2);
		bank(m, 0, 6, 0, pitch, "DIRECTION");
		bank(m, 6, 6, pitch, pitch, "FIELD");
		auto* mode = static_cast<CvKnob*>(getParam(FlowField::MODE));
		mode->speed = 4;
		mode->forceLinear = mode->cycleOnClick = true;
		inputSection(2);
		videoIn(FlowField::IMAGE);
		signalIn(FlowField::RESET, 1, "RST");
		outputSection(3);
		videoOutput(0, 0, 3, "FLOW");
		videoOutput(1, 1, 3, "ANGLE");
		videoOutput(2, 2, 3, "MAG");
	}

	void draw(const DrawArgs& args) override {
		MapPanel::draw(args);
		auto* m = static_cast<FlowField*>(module);
		int mode = m ? int(m->value(m->MODE)) : 0;
		std::string name = string::uppercase(FlowField::names[mode]);
		drawText(args.vg, Vec(180,254), (mode < 5 ? "GENERATOR   /   " : "IMAGE   /   ") + name,
			13, NVG_ALIGN_CENTER, panelInk(), "ShareTechMono-Regular.ttf");
	}
};

} // namespace video

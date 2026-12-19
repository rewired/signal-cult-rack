#pragma once

namespace video {

template<size_t N>
struct MapControls : CvModule<N> {
	const std::array<EffectControl, N>& specs;
	const int firstCV;
	const unsigned stepped;
	dsp::ClockDivider divider;

	MapControls(const std::array<EffectControl, N>& controls, int maps, int outputs, unsigned steps)
		: specs(controls), firstCV(maps), stepped(steps) {
		this->config(N, maps + N, outputs, 0);
		for (int i = 0; i < int(N); ++i) {
			const auto& c = specs[i];
			this->configParam(i, c.min, c.max, c.initial, c.name, c.unit, 0.f, c.displayScale)
				->snapEnabled = steps & (1u << i);
			this->configInput(maps + i, std::string(c.name) + " CV");
		}
		divider.setDivision(16);
	}

	float value(int i) {
		float v = this->cv[i].value(this->getParam(i).getValue());
		return (stepped & (1u << i)) ? std::round(clamp(v, specs[i].min, specs[i].max)) : v;
	}

	void processVideo(const engine::Module::ProcessArgs&) override {
		if (!divider.process()) return;
		for (int i = 0; i < int(N); ++i) {
			const auto& c = specs[i];
			this->cv[i].update(this->getParam(i).getValue(), this->getInput(firstCV + i),
				(c.max - c.min) * .1f, c.min, c.max, false, stepped & (1u << i));
		}
	}
};

struct VideoQuantizer : MapControls<4> {
	enum { STEPS, GAIN, OFFSET, CHANNEL };
	enum { LOW, HIGH, FULL };
	inline static constexpr const char* channels[] = {"RGB", "LUMA", "RED", "GREEN", "BLUE", "ALPHA"};
	inline static constexpr std::array controls{
		EffectControl{"STEPS", "Steps", 2, 64, 4},
		EffectControl{"GAIN", "Input gain", 0, 4, 1, "%", 100},
		EffectControl{"OFFSET", "Input offset", -1, 1, 0, "%", 100},
		EffectControl{"CHANNEL", "Channel", 0, 5, 0}
	};
	VideoQuantizer() : MapControls(controls, 1, 3, (1u << STEPS) | (1u << CHANNEL)) {
		configInput(0, "Video or map");
		configOutput(LOW, "Lower edges (zero to below one)");
		configOutput(HIGH, "Upper edges (above zero to one)");
		configOutput(FULL, "Full range (zero to one)");
		for (int i = 0; i < 3; ++i) configBypass(0, i);
	}
};

struct TileSampler : MapControls<12> {
	enum { COLS, ROWS, SIZE, ANGLE, DENSITY, OPACITY, SCALE, TURN, TINT, FLOW, JITTER, SEED };
	enum { SOURCE, SCALE_MAP, ROTATE_MAP, DENSITY_MAP, COLOR_MAP, MASK, VECTOR_MAP, MAPS };
	inline static constexpr std::array controls{
		EffectControl{"COLUMNS", "Columns", 1, 96, 16},
		EffectControl{"ROWS", "Rows", 1, 96, 9},
		EffectControl{"SIZE", "Size", 0, 3, 1, "%", 100},
		EffectControl{"ANGLE", "Angle", -180, 180, 0, "°"},
		EffectControl{"DENSITY", "Density", 0, 1, 1, "%", 100},
		EffectControl{"OPACITY", "Opacity", 0, 1, 1, "%", 100},
		EffectControl{"SCALE", "Scale map amount", 0, 1, 1, "%", 100},
		EffectControl{"TURN", "Rotation map span", -360, 360, 360, "°"},
		EffectControl{"TINT", "Color map amount", 0, 1, 1, "%", 100},
		EffectControl{"FLOW", "Vector orientation", -1, 1, 1, "%", 100},
		EffectControl{"JITTER", "Position jitter", 0, 1, 0, "%", 100},
		EffectControl{"SEED", "Random seed", 0, 65535, 0}
	};
	TileSampler() : MapControls(controls, MAPS, 1, (1u<<COLS) | (1u<<ROWS) | (1u<<SEED)) {
		const char* ports[] = {"Tile source", "Scale map", "Rotation map", "Density map",
			"Color map", "Opacity mask", "Flow vector (RG)"};
		for (int i = 0; i < MAPS; ++i) configInput(i, ports[i]);
		configOutput(0, "Tiled video");
		configBypass(SOURCE, 0);
	}
};

struct MapPanel : VideoNode {
	using VideoNode::VideoNode;
	std::shared_ptr<LinkedProgram> linked;

	template<class T>
	void bank(T* effect, int offset, int rows, float left, float width, const char* heading) {
		controlBank(inset + left, width - inset, rows, heading);
		for (int row = 0; row < rows; ++row) {
			int i = offset + row;
			cvRow(effect, i, (effect ? effect->firstCV : 0) + i, effect ? &effect->cv[i] : nullptr,
				row, T::controls[i].caption, 1.f, left);
		}
	}

	bool start(const char* key, const char* vertex, const char* fragment, RenderTarget& target, Size size) {
		if (!linked)
			linked = LinkedProgram::acquire(key, [=]{ return VideoProgram::link(vertex, fragment); });
		if (!linked->id || !target.resize(size, GL_RGBA16F)) return false;
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		glUseProgram(linked->id);
		return true;
	}

	GLint location(const char* key) { return glGetUniformLocation(linked->id, key); }

	void bindMap(const char* key, int index, Texture texture) {
		glActiveTexture(GL_TEXTURE0 + index);
		glBindTexture(GL_TEXTURE_2D, texture.id);
		glUniform1i(location(key), index);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		linked.reset();
		VideoNode::onContextDestroy(event);
	}
};

struct VideoQuantizerPanel : MapPanel {
	explicit VideoQuantizerPanel(VideoQuantizer* effect) : MapPanel(effect, 14, "Video Quantizer") {
		bank(effect, 0, 4, 0, columnPitch(1), "QUANTIZATION");
		auto* selector = static_cast<CvKnob*>(getParam(VideoQuantizer::CHANNEL));
		selector->forceLinear = true;
		selector->speed = 4.f;
		selector->cycleOnClick = true;
		inputSection(1);
		videoIn(0);
		outputSection(3);
		videoOutput(0, 0, 3, "LOW");
		videoOutput(1, 1, 3, "HIGH");
		videoOutput(2, 2, 3, "FULL");
	}

	void draw(const DrawArgs& args) override {
		MapPanel::draw(args);
		auto* q = static_cast<VideoQuantizer*>(module);
		int steps = q ? int(q->value(q->STEPS)) : 4;
		float gain = q ? q->value(q->GAIN) : 1.f;
		float offset = q ? q->value(q->OFFSET) : 0.f;
		auto* vg = args.vg;
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 15, 181, 180, 86, 4);
		nvgFillColor(vg, rgb(0x171719));
		nvgFill(vg);
		nvgBeginPath(vg);
		float last = 0;
		for (int x = 0; x <= 156; ++x) {
			float input = clamp((x / 156.f - .5f) * gain + .5f + offset, 0.f, 1.f);
			float y = 229 - 37 * std::min(int(input * steps), steps - 1) / float(steps - 1);
			if (x) nvgLineTo(vg, 27 + x, last);
			else nvgMoveTo(vg, 27, y);
			nvgLineTo(vg, 27 + x, y);
			last = y;
		}
		nvgStrokeColor(vg, brandRed(true));
		nvgStrokeWidth(vg, 1.6f);
		nvgStroke(vg);
		int channel = q ? int(q->value(q->CHANNEL)) : 0;
		drawText(vg, Vec(105,249), string::f("%s    /    %d STEPS", VideoQuantizer::channels[channel], steps),
			11, NVG_ALIGN_CENTER, rgb(0xefefed), "ShareTechMono-Regular.ttf");
		nvgRestore(vg);
	}

	Frame renderNode(const RenderContext& context, int output) override {
		static constexpr const char* vertex = R"GLSL(
#version 120
varying vec2 uv;
void main() {
	gl_Position = gl_Vertex;
	uv = gl_Vertex.xy * .5 + .5;
}
)GLSL";
		static constexpr const char* fragment = R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D image;
uniform float steps, gain, bias;
uniform int mode, channel;
void main() {
	vec4 c = texture2D(image, uv);
	vec3 v = c.rgb;
	if (channel == 1) v = vec3(dot(c.rgb, vec3(.2126, .7152, .0722)));
	else if (channel >= 2) v = vec3(c[channel - 2]);
	v = clamp((v - .5) * gain + .5 + bias, 0., 1.);
	vec3 k = min(floor(v * steps), steps - 1.);
	vec3 levels = mode == 0 ? k / steps : mode == 1 ? (k + 1.) / steps : k / (steps - 1.);
	gl_FragColor = vec4(levels, channel == 5 ? 1. : c.a);
}
)GLSL";
		auto& q = *static_cast<VideoQuantizer*>(module);
		auto source = readVideo(getInput(0), context);
		if (source.error || !source.texture.id || q.isBypassed()) return source;
		ScopedGlState restore;
		auto& target = targets[output];
		if (!start("videoQuantizer", vertex, fragment, target, source.texture.size))
			return {{}, "Video Quantizer shader or target unavailable"};
		bindMap("image", 0, source.texture);
		glUniform1i(location("mode"), output);
		glUniform1i(location("channel"), int(q.value(q.CHANNEL)));
		glUniform1f(location("steps"), q.value(q.STEPS));
		glUniform1f(location("gain"), q.value(q.GAIN));
		glUniform1f(location("bias"), q.value(q.OFFSET));
		glBegin(GL_QUADS);
		glVertex2f(-1,-1); glVertex2f(1,-1); glVertex2f(1,1); glVertex2f(-1,1);
		glEnd();
		return {target.texture, nullptr};
	}
};

struct TileSamplerPanel : MapPanel {
	explicit TileSamplerPanel(TileSampler* effect) : MapPanel(effect, 24, "Tile Sampler") {
		float pitch = columnPitch(2);
		bank(effect, 0, 6, 0, pitch, "GRID");
		bank(effect, 6, 6, pitch, pitch, "MAPS");
		inputSection(TileSampler::MAPS);
		const char* ports[] = {"SRC", "SCL", "ROT", "DEN", "RGB", "MASK", "FLOW"};
		for (int i = 0; i < TileSampler::MAPS; ++i) videoIn(i, i, ports[i]);
		videoOut();
	}

	void draw(const DrawArgs& args) override {
		MapPanel::draw(args);
		auto* t = static_cast<TileSampler*>(module);
		int cols = t ? int(t->value(t->COLS)) : 16, rows = t ? int(t->value(t->ROWS)) : 9;
		drawText(args.vg, Vec(180,254), string::f("%d x %d   /   %d TILES", cols, rows, cols * rows),
			13, NVG_ALIGN_CENTER, panelInk(), "ShareTechMono-Regular.ttf");
	}

	Frame renderNode(const RenderContext& context, int) override {
		static constexpr const char* vertex = R"GLSL(
#version 120
uniform sampler2D scaleMap, rotationMap, densityMap, colorMap, maskMap, flowMap;
uniform vec2 dims[7], grid, fit;
uniform float baseSize, angle, density, opacity, scaleAmount, turn, tint, flow, jitter;
varying vec2 uv;
varying vec4 color;
// Snap to texel centers so linear texture filtering cannot invent intermediate steps.
vec4 sampleCell(sampler2D tex, vec2 dim, vec2 center) {
	if (dim.x == 0.) return vec4(1.);
	return clamp(texture2DLod(tex, (floor(center * dim) + .5) / dim, 0.), 0., 1.);
}
float level(vec4 c) {
	return dot(c.rgb, vec3(.2126, .7152, .0722));
}
void main() {
	vec2 cell = gl_Vertex.xy;
	vec2 center = (cell + .5) / grid;
	vec3 randoms = gl_MultiTexCoord1.xyz;
	uv = gl_MultiTexCoord0.xy;
	float probability = density * level(sampleCell(densityMap, dims[3], center));
	float size = baseSize * mix(1., level(sampleCell(scaleMap, dims[1], center)), scaleAmount);
	if (randoms.z >= probability || size <= 0.) {
		gl_Position = vec4(2.,2.,0.,1.);
		color = vec4(0.);
		return;
	}
	float degreesTotal = angle;
	if (dims[2].x > 0.) degreesTotal += turn * level(sampleCell(rotationMap, dims[2], center));
	if (dims[6].x > 0.) {
		vec2 v = sampleCell(flowMap, dims[6], center).rg * 2. - 1.;
		if (dot(v,v) > 1e-8) degreesTotal += flow * degrees(atan(v.y,v.x));
	}
	float a = radians(degreesTotal);
	vec2 local = (uv - .5) * size * fit;
	vec2 rotated = mat2(cos(a),sin(a),-sin(a),cos(a)) * local;
	vec2 pos = center + (randoms.xy - .5) * jitter / grid + rotated / dims[0];
	gl_Position = vec4(pos * 2. - 1., 0., 1.);
	color.rgb = mix(vec3(1.), sampleCell(colorMap, dims[4], center).rgb, tint);
	color.a = opacity * level(sampleCell(maskMap, dims[5], center));
}
)GLSL";
		static constexpr const char* fragment = R"GLSL(
#version 120
uniform sampler2D source;
uniform bool builtin;
varying vec2 uv;
varying vec4 color;
void main() {
	vec4 c;
	if (builtin) {
		float edge = .4 * (1. - uv.x) - abs(uv.y - .5);
		c = vec4(1., 1., 1., clamp(edge / max(fwidth(edge), .00001) + .5, 0., 1.));
	} else c = clamp(texture2D(source, uv), 0., 1.);
	c *= color;
	gl_FragColor = vec4(c.rgb * c.a, c.a);
}
)GLSL";
		auto& t = *static_cast<TileSampler*>(module);
		std::array<Texture, TileSampler::MAPS> maps{};
		for (int i = 0; i < t.MAPS; ++i) {
			auto frame = readVideo(getInput(i), context);
			if (frame.error || t.isBypassed()) return frame;
			maps[i] = frame.texture;
		}
		const auto image = maps[0].id ? maps[0].size : Size{1,1};
		const Size canvas = context.format.canvas(maps[0].id ? image : Size{1280,720});
		ScopedGlState restore;
		auto& layer = targets[0];
		auto& result = targets[1];
		if (!result.resize(canvas, GL_RGBA16) || !start("tileSampler", vertex, fragment, layer, canvas))
			return {{}, "Tile Sampler shader or target unavailable"};
		const char* samplers[] = {"source", "scaleMap", "rotationMap", "densityMap", "colorMap", "maskMap", "flowMap"};
		GLfloat dims[t.MAPS * 2] = {float(canvas.width), float(canvas.height)};
		for (int i = 0; i < t.MAPS; ++i) {
			bindMap(samplers[i], i, maps[i]);
			if (i && maps[i].id) {
				dims[2*i] = maps[i].size.width;
				dims[2*i+1] = maps[i].size.height;
			}
		}
		glUniform2fv(location("dims[0]"), t.MAPS, dims);
		glUniform1i(location("builtin"), !maps[0].id);
		const int cols = int(t.value(t.COLS)), rows = int(t.value(t.ROWS));
		const float fit = std::min(float(canvas.width) / cols / image.width, float(canvas.height) / rows / image.height);
		glUniform2f(location("grid"), cols, rows);
		glUniform2f(location("fit"), image.width * fit, image.height * fit);
		const char* params[] = {"baseSize", "angle", "density", "opacity", "scaleAmount", "turn", "tint", "flow", "jitter"};
		for (int i = t.SIZE; i < t.SEED; ++i) glUniform1f(location(params[i-t.SIZE]), t.value(i));
		glClearColor(0,0,0,0);
		glClear(GL_COLOR_BUFFER_BIT);
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		const unsigned seed = unsigned(t.value(t.SEED));
		glBegin(GL_QUADS);
		for (int y = 0; y < rows; ++y) {
			std::mt19937 rng(seed + 65536u * y);
			auto sample = [&]{ return (rng() >> 8u) * (1.f / 16777216.f); };
			for (int x = 0; x < cols; ++x) {
				const float dx = sample(), dy = sample(), presence = sample();
				glMultiTexCoord3f(GL_TEXTURE1, dx, dy, presence);
				for (Vec uv : {Vec(0,0), Vec(1,0), Vec(1,1), Vec(0,1)}) {
					glTexCoord2f(uv.x, uv.y);
					glVertex2f(x, rows - 1 - y);
				}
			}
		}
		glEnd();
		glDisable(GL_BLEND);
		glActiveTexture(GL_TEXTURE0);
		glBindFramebuffer(GL_FRAMEBUFFER, result.fbo);
		context.program.draw(Pass::ScatterResolve, canvas, layer.texture);
		return {result.texture, nullptr};
	}
};

} // namespace video

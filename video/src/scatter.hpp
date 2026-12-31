#pragma once

#include <random>

namespace video {

struct Scatter : ResettableEffect<CvModule<8>> {
	enum { COUNT, COLUMNS, DISTRIBUTION, SIZE, VARIATION, ROTATION, SEED, OPACITY, PARAMS };
	enum { VIDEO, FIRST_CV, RESET = FIRST_CV + PARAMS, INPUTS };
	inline static constexpr std::array controls{
		EffectControl{"COUNT", "Copies", 1.f, 128.f, 16.f},
		EffectControl{"COLUMNS", "Grid columns", 1.f, 16.f, 4.f},
		EffectControl{"SCATTER", "Grid to random", 0.f, 1.f, .35f, "%", 100.f},
		EffectControl{"SIZE", "Copy size", .05f, 2.f, .8f, "%", 100.f},
		EffectControl{"SIZE VAR", "Size variation", 0.f, 1.f, .25f, "%", 100.f},
		EffectControl{"ROT VAR", "Rotation variation", 0.f, 180.f, 0.f, "°"},
		EffectControl{"SEED", "Random seed", 0.f, 65535.f, 0.f},
		EffectControl{"OPACITY", "Copy opacity", 0.f, 1.f, 1.f, "%", 100.f},
	};
	dsp::ClockDivider divider;

	Scatter() {
		config(PARAMS, INPUTS, 1, 0);
		configInput(VIDEO, "Source video");
		configInput(RESET, "Reset effect trigger");
		configOutput(0, "Scattered RGBA video");
		configBypass(VIDEO, 0);
		for (int i = 0; i < PARAMS; ++i) {
			const auto& control = controls[i];
			configParam(i, control.min, control.max, control.initial, control.name, control.unit, 0.f, control.displayScale)
				->snapEnabled = stepped(i);
			configInput(FIRST_CV + i, std::string(control.name) + " CV");
		}
		divider.setDivision(16);
	}

	static bool stepped(int i) { return i == COUNT || i == COLUMNS || i == SEED; }
	float value(int i) { return cv[i].value(getParam(i).getValue()); }

	void processVideo(const ProcessArgs&) override {
		effectReset.process(getInput(RESET));
		if (!divider.process())
			return;
		for (int i = 0; i < PARAMS; ++i) {
			const auto& control = controls[i];
			cv[i].update(getParam(i).getValue(), getInput(FIRST_CV + i),
				(control.max - control.min) * .1f, control.min, control.max, false, stepped(i));
		}
	}
};

struct ScatterState : SampledState {
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port < 1; }
	std::shared_ptr<LinkedProgram> linked;
	GLuint shader = 0;
	GLint opacity = -1;
	bool failed = false;

	~ScatterState() { releaseShader(); }

	bool initialize() {
		if (shader || failed)
			return shader != 0;
		static constexpr const char* vertex = R"GLSL(
#version 120
varying vec2 uv;
void main() {
	gl_Position = gl_Vertex;
	uv = gl_MultiTexCoord0.xy;
}
)GLSL";
		static constexpr const char* fragment = R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D source;
uniform float opacity;
void main() {
	vec4 pixel = clamp(texture2D(source, uv), 0.0, 1.0);
	float a = pixel.a * opacity;
	gl_FragColor = vec4(pixel.rgb * a, a);
}
)GLSL";
		linked=LinkedProgram::acquire("scatter",[]{return VideoProgram::link(vertex,fragment);});
		shader=linked->id;
		failed = !shader;
		if (!shader)
			return false;
		glUseProgram(shader);
		glUniform1i(glGetUniformLocation(shader, "source"), 0);
		opacity = glGetUniformLocation(shader, "opacity");
		return true;
	}

	void releaseShader() {
		linked.reset();
		shader = 0;
		failed = false;
	}

	Frame renderNode(const RenderContext& context, int) override {
		auto& effect = *static_cast<Scatter*>(module);
		if (effect.isBypassed())
			return readVideo(getInput(Scatter::VIDEO), context);
		const auto source = readSampledVideo(getInput(Scatter::VIDEO), context);
		if (source.error || !source.texture.id)
			return source;
		if (!initialize())
			return {{}, "Could not start Scatter shader"};
		const Size canvas = context.format.canvas(source.texture.size);
		auto& layer = targets[0];
		auto& result = targets[1];
		if (!layer.resize(canvas, GL_RGBA16) || !result.resize(canvas, GL_RGBA16))
			return {{}, "Could not allocate Scatter frame"};

		ScopedGlState restore;
		glBindFramebuffer(GL_FRAMEBUFFER, layer.fbo);
		glViewport(0, 0, canvas.width, canvas.height);
		glClearColor(0.f, 0.f, 0.f, 0.f);
		glClear(GL_COLOR_BUFFER_BIT);
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		glUseProgram(shader);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, source.texture.id);
		glUniform1f(opacity, effect.value(Scatter::OPACITY));
		drawCopies(effect, source.texture.size, canvas);
		glDisable(GL_BLEND);
		glBindFramebuffer(GL_FRAMEBUFFER, result.fbo);
		context.program.draw(Pass::ScatterResolve, canvas, layer.texture);
		return {result.texture, nullptr};
	}

	void drawCopies(Scatter& effect, Size image, Size canvas) {
		const int count = std::max(1, static_cast<int>(std::round(effect.value(Scatter::COUNT))));
		const int columns = std::max(1, std::min(count, static_cast<int>(std::round(effect.value(Scatter::COLUMNS)))));
		const int rows = (count + columns - 1) / columns;
		const float cellWidth = float(canvas.width) / columns;
		const float cellHeight = float(canvas.height) / rows;
		const float fit = std::min(cellWidth / image.width, cellHeight / image.height);
		const float size = effect.value(Scatter::SIZE) * fit;
		const float distribution = effect.value(Scatter::DISTRIBUTION);
		const float variation = effect.value(Scatter::VARIATION);
		const float rotation = effect.value(Scatter::ROTATION) * 0.017453293f;
		std::mt19937 random(static_cast<uint32_t>(effect.value(Scatter::SEED)));
		const auto next = [&] { return (random() >> 8u) * (1.f / 16777216.f); };

		glBegin(GL_QUADS);
		for (int i = 0; i < count; ++i) {
			const float gridX = (i % columns + .5f) * cellWidth;
			const float gridY = canvas.height - (i / columns + .5f) * cellHeight;
			const float x = crossfade(gridX, next() * canvas.width, distribution);
			const float y = crossfade(gridY, next() * canvas.height, distribution);
			const float scale = size * (1.f + (2.f * next() - 1.f) * variation);
			const float angle = (2.f * next() - 1.f) * rotation;
			const float cosine = std::cos(angle), sine = std::sin(angle);
			for (const Vec uv : {Vec(0, 0), Vec(1, 0), Vec(1, 1), Vec(0, 1)}) {
				const float horizontal = (uv.x - .5f) * image.width * scale;
				const float vertical = (uv.y - .5f) * image.height * scale;
				glTexCoord2f(uv.x, uv.y);
				glVertex2f(2.f * (x + horizontal * cosine - vertical * sine) / canvas.width - 1.f,
					2.f * (y + horizontal * sine + vertical * cosine) / canvas.height - 1.f);
			}
		}
		glEnd();
	}

	void releaseState() override {
		releaseShader();
	}
};

struct ScatterPanel : EvaluationPanel<VideoNode, ScatterState> {
	using Adapter = EvaluationPanel<VideoNode, ScatterState>;
	explicit ScatterPanel(Scatter* effect) : Adapter(effect, 24, "Scatter") {
		const float column = columnPitch(2);
		controlBank(inset, column - inset, 4, "LAYOUT");
		controlBank(inset + column, column - inset, 4, "VARIATION");
		for (int i = 0; i < Scatter::PARAMS; ++i) {
			cvRow(effect, i, Scatter::FIRST_CV + i, effect ? &effect->cv[i] : nullptr,
				i % 4, Scatter::controls[i].caption, 1.f, i < 4 ? 0.f : column);
		}
		inputSection(2);
		videoIn(Scatter::VIDEO);
		resetIn(effect, Scatter::RESET, 1);
		videoOut();
	}
};

} // namespace video

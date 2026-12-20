#pragma once

namespace video {

template<size_t N>
struct MapControls : CvModule<N> {
	const std::array<EffectControl, N>& specs;
	const int firstCV;
	const unsigned stepped;
	dsp::ClockDivider divider;

	MapControls(const std::array<EffectControl, N>& controls, int maps, int outputs, unsigned steps, int extraParams = 0)
		: specs(controls), firstCV(maps), stepped(steps) {
		this->config(N + extraParams, maps + N, outputs, 0);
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

struct MapSwitch : app::Switch {
	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		auto* q = getParamQuantity();
		nvgBeginPath(vg);
		nvgCircle(vg,12,12,10);
		nvgFillColor(vg,themed(0xc8c8c8,0x353535));
		nvgFill(vg);
		nvgStrokeColor(vg,themed(0x707070,0x111111));
		nvgStrokeWidth(vg,1);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgCircle(vg,12,12,4);
		nvgFillColor(vg,q && q->getValue() > .5f ? brandRed(true) : themed(0x707070,0xaaaaaa));
		nvgFill(vg);
	}
	MapSwitch() { box.size = Vec(24,24); }
};

struct MapPanel : VideoNode {
	using VideoNode::VideoNode;
	std::shared_ptr<LinkedProgram> linked;
	static constexpr const char* fullscreenVertex = R"GLSL(
#version 120
varying vec2 uv;
void main() {
	gl_Position = gl_Vertex;
	uv = gl_Vertex.xy * .5 + .5;
}
)GLSL";

	static void fullscreenQuad() {
		glBegin(GL_QUADS);
		glVertex2f(-1,-1); glVertex2f(1,-1); glVertex2f(1,1); glVertex2f(-1,1);
		glEnd();
	}

	template<class T>
	void bank(T* effect, int offset, int rows, float left, float width, const char* heading) {
		controlBank(inset + left, width - inset, rows, heading);
		for (int row = 0; row < rows; ++row) {
			int i = offset + row;
			// Rack also builds browser previews without a module. Reserve the map ports there too.
			cvRow(effect, i, T::MAPS + i, effect ? &effect->cv[i] : nullptr,
				row, T::controls[i].caption, 1.f, left);
		}
	}

	bool start(const char* key, const char* vertex, const char* fragment, RenderTarget& target, Size size, GLint format = GL_RGBA16F) {
		if (!linked)
			linked = LinkedProgram::acquire(key, [=]{ return VideoProgram::link(vertex, fragment); });
		if (!linked->id || !target.resize(size, format)) return false;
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

} // namespace video

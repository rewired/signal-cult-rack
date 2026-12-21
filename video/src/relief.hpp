#pragma once
#include "map_panel.hpp"

namespace video {

struct Relief : MapControls<8> {
	enum { HEIGHT, ROUGHNESS, SPECULAR, CONTRAST, AZIMUTH, ELEVATION, INTENSITY, AMBIENT };
	enum { HEIGHT_MAP, NORMAL_MAP, COLOR_MAP, ROUGH_MAP, MASK, MAPS };
	enum { OUT, NORMAL_OUT, DIFFUSE_OUT, SPECULAR_OUT, SHADE, OUTPUTS };
	inline static constexpr std::array controls{
		EffectControl{"HEIGHT", "Height at 720p", -128, 128, 24, " px"},
		EffectControl{"ROUGHNESS", "Roughness", 0, 1, .34f, "%", 100},
		EffectControl{"SPECULAR", "Specular strength", 0, 2, .65f, "%", 100},
		EffectControl{"CONTRAST", "Diffuse contrast", 0, 2, 1, "%", 100},
		EffectControl{"AZIMUTH", "Light azimuth", 0, 360, 135, "°"},
		EffectControl{"ELEVATION", "Light elevation", 0, 90, 38, "°"},
		EffectControl{"INTENSITY", "Light intensity", 0, 3, 1, "%", 100},
		EffectControl{"AMBIENT", "Ambient light", 0, 1, .12f, "%", 100}
	};
	Relief() : MapControls(controls, MAPS, OUTPUTS, 0) {
		configInput(HEIGHT_MAP, "Surface height (luminance)");
		configInput(NORMAL_MAP, "Surface normals (RGB, overrides height)");
		configInput(COLOR_MAP, "Surface color and alpha");
		configInput(ROUGH_MAP, "Local roughness");
		configInput(MASK, "Lighting mask");
		configOutput(OUT, "Lit image");
		configOutput(NORMAL_OUT, "Surface normals (RGB)");
		configOutput(DIFFUSE_OUT, "Diffuse light");
		configOutput(SPECULAR_OUT, "Specular highlights");
		configOutput(SHADE, "Ambient and diffuse light");
	}
};

struct ReliefState : MapState {
	bool samplesOnly(int port) const override {
		return port>=0 && port<Relief::MAPS && module && !module->isBypassed();
	}
	static constexpr int outputCount = Relief::OUTPUTS;
	bool accepts(int port) const { return port < Relief::MAPS; }
	RenderTarget shadeTarget;
	void releaseState() override {
		shadeTarget.release();
		MapState::releaseState();
	}

	Frame renderNode(const RenderContext& context, int output) override {
		static constexpr const char* fragment = R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D heightTex, normalTex, colorTex, roughTex, maskTex;
uniform bool hasHeight, hasNormal, hasColor, hasRough, hasMask;
uniform vec2 pixel;
uniform vec3 light;
uniform float heightScale, roughness, specular, contrast, intensity, ambient;
uniform int outlet;
float level(vec4 c) {
	return clamp(dot(c.rgb,vec3(.2126,.7152,.0722))*c.a,0.,1.);
}
float heightAt(vec2 p) {
	return level(texture2D(heightTex,clamp(p,pixel*.5,1.-pixel*.5)));
}
vec3 surface() {
	if (hasNormal) {
		vec3 n = texture2D(normalTex,uv).rgb*2.-1.;
		return dot(n,n) > .0001 ? normalize(n) : vec3(0.,0.,1.);
	}
	if (!hasHeight) return vec3(0.,0.,1.);
	vec2 dx = vec2(pixel.x,0.), dy = vec2(0.,pixel.y);
	vec2 slope = vec2(heightAt(uv+dx)-heightAt(uv-dx),heightAt(uv+dy)-heightAt(uv-dy));
	return normalize(vec3(-.5*heightScale*slope,1.));
}
void main() {
	vec3 n = surface();
	if (outlet == 1) {
		gl_FragColor = vec4(.5+.5*n,1.);
		return;
	}
	float nl = max(dot(n,light),0.);
	float diffuse = intensity*clamp((nl-.5)*contrast+.5,0.,1.);
	float shade = ambient+diffuse;
	float highlight = 0.;
	if (outlet == 0 || outlet == 3) {
		float rough = roughness;
		if (hasRough) rough = clamp(rough+level(texture2D(roughTex,uv))-.5,0.,1.);
		vec3 halfDir = normalize(light+vec3(0.,0.,1.));
		highlight = intensity*specular*nl*pow(max(dot(n,halfDir),0.),exp2(9.-7.*rough));
	}
	if (outlet == 0) {
		vec4 base = hasColor ? texture2D(colorTex,uv) : vec4(1.);
		float wet = hasMask ? level(texture2D(maskTex,uv)) : 1.;
		gl_FragColor = vec4(mix(base.rgb,base.rgb*shade+highlight,wet),base.a);
	} else gl_FragColor = vec4(vec3(outlet==2 ? diffuse : outlet==3 ? highlight : shade),1.);
}
)GLSL";
		auto& m = *static_cast<Relief*>(module);
		if (m.isBypassed()) {
			auto color = readVideo(getInput(m.COLOR_MAP),context);
			return color.texture.id || color.error ? color : readVideo(getInput(m.HEIGHT_MAP),context);
		}
		std::array<Texture,Relief::MAPS> maps{};
		Size source{1280,720};
		// Read only the dependencies of the requested pass. NORM can feed a color processor upstream of OUT.
		for (int i : {m.NORMAL_MAP,m.HEIGHT_MAP,m.COLOR_MAP,m.ROUGH_MAP,m.MASK}) {
			if (i==m.HEIGHT_MAP && maps[m.NORMAL_MAP].id) continue;
			if ((i==m.COLOR_MAP || i==m.MASK) && output!=m.OUT) continue;
			if (i==m.ROUGH_MAP && output!=m.OUT && output!=m.SPECULAR_OUT) continue;
			auto frame = readSampledVideo(getInput(i),context);
			if (frame.error) return frame;
			maps[i] = frame.texture;
		}
		for (int i : {m.NORMAL_MAP,m.HEIGHT_MAP,m.COLOR_MAP}) {
			if (maps[i].id) { source = maps[i].size; break; }
		}
		Size size = context.format.canvas(source);
		ScopedGlState restore;
		auto& target = output==m.SHADE ? shadeTarget : targets[output];
		if (!start("relief",fullscreenVertex,fragment,target,size))
			return {{}, "Relief shader or target unavailable"};
		const char* textures[] = {"heightTex","normalTex","colorTex","roughTex","maskTex"};
		const char* flags[] = {"hasHeight","hasNormal","hasColor","hasRough","hasMask"};
		for (int i=0;i<m.MAPS;++i) {
			bindMap(textures[i],i,maps[i]);
			glUniform1i(location(flags[i]),maps[i].id!=0);
		}
		float az=m.value(m.AZIMUTH)*.017453293f, el=m.value(m.ELEVATION)*.017453293f;
		glUniform3f(location("light"),std::cos(az)*std::cos(el),std::sin(az)*std::cos(el),std::sin(el));
		glUniform2f(location("pixel"),1.f/source.width,1.f/source.height);
		glUniform1f(location("heightScale"),m.value(m.HEIGHT)*source.height/720.f);
		glUniform1f(location("roughness"),m.value(m.ROUGHNESS));
		glUniform1f(location("specular"),m.value(m.SPECULAR));
		glUniform1f(location("contrast"),m.value(m.CONTRAST));
		glUniform1f(location("intensity"),m.value(m.INTENSITY));
		glUniform1f(location("ambient"),m.value(m.AMBIENT));
		glUniform1i(location("outlet"),output);
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("gl.Relief");
#endif
		fullscreenQuad();
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("end");
#endif
		return {target.texture,nullptr};
	}
};

struct ReliefPanel : EvaluationPanel<MapPanel, ReliefState> {
	using Adapter = EvaluationPanel<MapPanel, ReliefState>;
	explicit ReliefPanel(Relief* m) : Adapter(m,24,"Relief",nullptr,Relief::OUTPUTS) {
		float pitch = columnPitch(2);
		bank(m,0,4,0,pitch,"SURFACE");
		bank(m,4,4,pitch,pitch,"LIGHT");
		inputSection(Relief::MAPS);
		outputSection(Relief::OUTPUTS);
		const char* inputs[] = {"HGT","NORM","COLOR","RGH","MASK"};
		const char* outputs[] = {"OUT","NORM","DIFF","SPEC","SHADE"};
		for (int i=0; i<Relief::MAPS; ++i) videoIn(i,i,inputs[i]);
		for (int i=0; i<Relief::OUTPUTS; ++i) videoOutput(i,i,Relief::OUTPUTS,outputs[i]);
	}

	void draw(const DrawArgs& args) override {
		MapPanel::draw(args);
		auto* m = static_cast<Relief*>(module);
		auto value = [m](int i){ return m ? m->value(i) : Relief::controls[i].initial; };
		float az = value(Relief::AZIMUTH), el = value(Relief::ELEVATION);
		float a = az * .017453293f, r = 34 * std::cos(el * .017453293f);
		auto* vg = args.vg;
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg,12,181,336,94,5);
		nvgFillColor(vg,nvgRGB(19,19,21));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgCircle(vg,65,228,34);
		nvgMoveTo(vg,25,228); nvgLineTo(vg,105,228);
		nvgMoveTo(vg,65,188); nvgLineTo(vg,65,268);
		nvgStrokeWidth(vg,1);
		nvgStrokeColor(vg,nvgRGB(90,90,94)); nvgStroke(vg);
		float x = 65+r*std::cos(a), y = 228-r*std::sin(a);
		nvgBeginPath(vg); nvgMoveTo(vg,65,228); nvgLineTo(vg,x,y);
		nvgStrokeColor(vg,brandRed(true)); nvgStroke(vg);
		nvgBeginPath(vg); nvgCircle(vg,x,y,4); nvgFillColor(vg,brandRed(true)); nvgFill(vg);
		bool normal = m && m->inputs[Relief::NORMAL_MAP].isConnected();
		bool height = m && m->inputs[Relief::HEIGHT_MAP].isConnected();
		drawText(vg,Vec(126,207),normal?"NORMAL MAP":height?"HEIGHT MAP":"FLAT SURFACE",13,NVG_ALIGN_LEFT,brandRed(true),"ShareTechMono-Regular.ttf");
		drawText(vg,Vec(126,232),string::f("AZ %03.0f     EL %02.0f",az,el),17,NVG_ALIGN_LEFT,nvgRGB(238,238,238),"ShareTechMono-Regular.ttf");
		drawText(vg,Vec(126,253),string::f("DIRECT %.0f%%   AMB %.0f%%",100*value(Relief::INTENSITY),100*value(Relief::AMBIENT)),12,NVG_ALIGN_LEFT,nvgRGB(190,190,192),"ShareTechMono-Regular.ttf");
		nvgRestore(vg);
	}
};

} // namespace video

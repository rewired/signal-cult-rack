#pragma once
#include "map_panel.hpp"
#include "island_labels.hpp"

namespace video {

struct Islands : MapControls<8> {
	enum { THRESHOLD, MIN_AREA, ROWS, SEED, SIZE_GAIN, ANGLE, SPREAD, WIDTH,
		DIAGONAL, INVERT, TRACK, RESET_BUTTON };
	enum { MASK, RESET, MAPS };
	enum { ID_MAP, RANDOM_MAP, COLOR_MAP, AREA_MAP, CENTER_MAP, UV_MAP, GRADIENT, EDGE, OUTPUTS };
	inline static constexpr std::array controls{
		EffectControl{"THRESHOLD","Mask threshold",0,1,.5f,"%",100},
		EffectControl{"MIN AREA","Minimum area",1,4096,4," cells"},
		EffectControl{"ROWS","Analysis rows",48,1080,360," rows"},
		EffectControl{"SEED","Random seed",0,65535,17},
		EffectControl{"SIZE GAIN","Area gain",1,512,32,"×"},
		EffectControl{"ANGLE","Gradient direction",-180,180,0,"°"},
		EffectControl{"SPREAD","Random direction spread",0,180,0,"°"},
		EffectControl{"WIDTH","Inner edge width",1,8,1," cells"}
	};
	dsp::SchmittTrigger reset;
	dsp::BooleanTrigger button;
	TimedValue<unsigned> resets;
	unsigned generation = 0;

	Islands() : MapControls(controls,MAPS,OUTPUTS,(1u<<MIN_AREA)|(1u<<ROWS)|(1u<<SEED)|(1u<<WIDTH),4) {
		configInput(MASK,"Video mask (luminance times alpha)");
		configInput(RESET,"Reset tracking");
		configSwitch(DIAGONAL,0,1,0,"Connectivity",{"4 neighbors","8 neighbors"});
		configSwitch(INVERT,0,1,0,"Mask polarity",{"Bright","Dark"});
		configSwitch(TRACK,0,1,1,"Track overlapping regions",{"Off","On"});
		configButton(RESET_BUTTON,"Reset tracking");
		const char* names[] = {"Region ID","Random grayscale","Random color","Region area",
			"Centroid (RG)","Local coordinates (RG)","Local gradient","Inner edge mask"};
		for (int i=0;i<OUTPUTS;++i) configOutput(i,names[i]);
	}
	void processVideo(const ProcessArgs& args) override {
		MapControls::processVideo(args);
		bool pulse=reset.process(getInput(RESET).getVoltage(),.1f,1.f);
		if (button.process(getParam(RESET_BUTTON).getValue()>.5f) || pulse)
			resets.store(++generation,std::memory_order_relaxed);
	}
	void snapshotMotion(int64_t at) override { resets.sampleAt(at); }
	void onReset(const ResetEvent& e) override {
		MapControls::onReset(e);
		resets.store(++generation,std::memory_order_relaxed);
	}
};

struct IslandsState : MapState {
	using M = Islands;
	static constexpr int outputCount = M::OUTPUTS;
	bool accepts(int port) const { return port < 1; }
	IslandLabels analysis;
	RenderTarget binary, indices, table, extra[4];
	std::vector<uint8_t> pixels;
	std::vector<float> records;
	double analyzedAt=-1;
	unsigned seenReset=0;
	Size canvas{};
	bool ready=false;
	void resetVideo() override {
		analysis.reset();
		ready=false;
	}
	void releaseState() override {
		binary.release(); indices.release(); table.release();
		for (auto& target : extra) target.release();
		resetVideo();
		MapState::releaseState();
	}

	static float randomUnit(uint32_t x) {
		x ^= x>>16; x *= 0x7feb352du;
		x ^= x>>15; x *= 0x846ca68bu;
		x ^= x>>16;
		return float(x>>8)/16777216.f;
	}

	// Four adjacent RGBA texels per component. Integer positions and IDs
	// are exact in this table even on grids wider than a half-float mantissa.
	void buildTable(M& m) {
		records.resize(1024*table.texture.size.height*4);
		float* p=records.data();
		uint32_t seed=uint32_t(m.value(M::SEED))<<16;
		for (const auto& region : analysis.regions) {
			uint32_t key=seed|region.id;
			*p++=float(region.left); *p++=float(region.bottom);
			*p++=float(region.right); *p++=float(region.top);
			*p++=float((double(region.sumX)/region.area+.5)/analysis.width);
			*p++=float((double(region.sumY)/region.area+.5)/analysis.height);
			*p++=float(region.area)/(analysis.width*analysis.height);
			// Odd multiplication permutes the 16-bit codes and leaves zero for background.
			*p++=float((region.id*40503u)&65535u)/65535.f;
			*p++=randomUnit(key);
			*p++=randomUnit(key^0x9e3779b9u)*2-1;
			*p++=0; *p++=0;
			float hue=6*randomUnit(key^0x85ebca6bu);
			for (float offset : {0.f,4.f,2.f})
				*p++=.14f+.86f*clamp(std::abs(std::fmod(hue+offset,6.f)-3.f)-1.f,0.f,1.f);
			*p++=1;
		}
	}

	struct PixelTransfer {
		PixelTransfer() {
			glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
			glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
			glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
			for (auto key : {GL_PACK_ALIGNMENT,GL_UNPACK_ALIGNMENT}) glPixelStorei(key,1);
			for (auto key : {GL_PACK_ROW_LENGTH,GL_UNPACK_ROW_LENGTH,GL_PACK_SKIP_PIXELS,
				GL_UNPACK_SKIP_PIXELS,GL_PACK_SKIP_ROWS,GL_UNPACK_SKIP_ROWS}) glPixelStorei(key,0);
		}
		~PixelTransfer() { glPopClientAttrib(); }
	};

	Frame renderNode(const RenderContext& context,int output) override {
		static constexpr const char* fragment=R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D image, lookup;
uniform int outlet, thickness;
uniform bool invertMask;
uniform float threshold, tableHeight, gain, angle, spread;
uniform vec2 grid;
float labelAt(vec2 cell) {
	if (min(cell.x,cell.y)<0. || any(greaterThanEqual(cell,grid))) return 0.;
	return floor(texture2D(image,(cell+.5)/grid).r*65535.+.5);
}
void main() {
	if (outlet<0) {
		vec4 c=texture2D(image,uv);
		bool on=dot(c.rgb,vec3(.2126,.7152,.0722))*c.a>=threshold;
		gl_FragColor=vec4(on!=invertMask ? 1. : 0.);
		return;
	}
	vec2 cell=floor(uv*grid);
	float label=labelAt(cell);
	if (label==0.) {gl_FragColor=vec4(0.,0.,0.,1.);return;}
	if (outlet==7) {
		float edge=0.;
		for(int j=1;j<=8;j++) {
			if(j>thickness) break;
			vec2 d=vec2(float(j),0.);
			if(labelAt(cell+d)!=label || labelAt(cell-d)!=label ||
			   labelAt(cell+d.yx)!=label || labelAt(cell-d.yx)!=label) {edge=1.;break;}
		}
		gl_FragColor=vec4(vec3(edge),1.);
		return;
	}
	vec2 pos=vec2(mod(label-1.,256.)*4.+.5,floor((label-1.)/256.)+.5)/vec2(1024.,tableHeight);
	vec2 dx=vec2(1./1024.,0.);
	// Each region-wide map needs just one table texel.
	vec3 result;
	if (outlet==1) result=vec3(texture2D(lookup,pos+2.*dx).x);
	else if (outlet==2) result=texture2D(lookup,pos+3.*dx).rgb;
	else if (outlet<=4) {
		vec4 info=texture2D(lookup,pos+dx);
		if (outlet==0) result=vec3(info.w);
		else if (outlet==3) result=vec3(min(1.,info.z*gain));
		else result=vec3(info.xy,0.);
	}
	else {
		vec4 bounds=texture2D(lookup,pos);
		vec2 local=(uv*grid-bounds.xy)/(bounds.zw-bounds.xy+1.);
		if (outlet==5) {gl_FragColor=vec4(local,0.,1.);return;}
		float a=angle+spread*texture2D(lookup,pos+2.*dx).y;
		vec2 dir=vec2(cos(a),sin(a));
		float ramp=.5+dot(local-.5,dir)/(abs(dir.x)+abs(dir.y));
		result=vec3(ramp);
	}
	gl_FragColor=vec4(result,1.);
}
)GLSL";
		auto& m=*static_cast<M*>(module);
		if (m.isBypassed()) {
			resetVideo();
			return readSampledVideo(getInput(M::MASK),context);
		}
		const bool update=!ready || analyzedAt!=context.time;
		Frame src;
		if (update) {
			src=readSampledVideo(getInput(M::MASK),context);
			if (src.error || !src.texture.id) {
				resetVideo();
				return src.error ? src : Frame{{},"Connect MASK"};
			}
		}
		ScopedGlState restore;
		if (update) {
			canvas=context.format.canvas(src.texture.size);
			double scale=std::min({1.,double(m.value(M::ROWS))/canvas.height,2048./canvas.width});
			Size grid{std::max(1,int(std::round(canvas.width*scale))),std::max(1,int(std::round(canvas.height*scale)))};
			unsigned reset=m.resets.load(std::memory_order_relaxed);
			if (reset!=seenReset || context.time<analyzedAt) resetVideo();
			seenReset=reset;
			ready=false;
			PixelTransfer transfer;
			if (!start("islands",fullscreenVertex,fragment,binary,grid,GL_R8))
				return {{}, "Islands mask analysis unavailable"};
			bindMap("image",0,src.texture);
			glUniform1i(location("outlet"),-1);
			glUniform1i(location("invertMask"),m.params[M::INVERT].getValue()>.5f);
			glUniform1f(location("threshold"),m.value(M::THRESHOLD));
#ifdef SC_CHAIN_PROFILE
			profileDrawBoundary("gl.IslandMask");
#endif
			fullscreenQuad();
			pixels.resize(grid.width*grid.height);
#ifdef SC_CHAIN_PROFILE
			// Timestamps can include the CPU stall. Record host time independently.
			profileDrawBoundary("gl.IslandReadAndLabel");
			auto startRead = PerfClock::now();
#endif
			glReadPixels(0,0,grid.width,grid.height,GL_RED,GL_UNSIGNED_BYTE,pixels.data());
#ifdef SC_CHAIN_PROFILE
			profileCpuInterval("IslandRead", startRead);
			auto startLabels = PerfClock::now();
#endif
			analysis.analyze(pixels,grid.width,grid.height,int(m.value(M::MIN_AREA)),
				m.params[M::DIAGONAL].getValue()>.5f,m.params[M::TRACK].getValue()>.5f);
#ifdef SC_CHAIN_PROFILE
			profileCpuInterval("IslandLabels", startLabels);
			profileDrawBoundary("gl.IslandUpload");
#endif
			int rows=std::max(1,(int(analysis.regions.size())+255)/256);
			if (!indices.resize(grid,GL_R16) || !table.resize({1024,rows},GL_RGBA32F))
				return {{}, "Islands map allocation failed"};
			buildTable(m);
			for (auto texture : {indices.texture,table.texture}) {
				glBindTexture(GL_TEXTURE_2D,texture.id);
				glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
			}
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D,indices.texture.id);
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,grid.width,grid.height,GL_RED,GL_UNSIGNED_SHORT,analysis.labels.data());
			glBindTexture(GL_TEXTURE_2D,table.texture.id);
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1024,rows,GL_RGBA,GL_FLOAT,records.data());
#ifdef SC_CHAIN_PROFILE
			profileDrawBoundary("end");
#endif
			analyzedAt=context.time;
			ready=true;
		}
		auto& target=output<4 ? targets[output] : extra[output-4];
		const bool gray = output==M::ID_MAP || output==M::RANDOM_MAP || output==M::AREA_MAP
			|| output==M::GRADIENT || output==M::EDGE;
		// All readers share one cached outlet. One raw reader requires RGBA for everyone.
		const bool compact = gray && !pointwise::useReference && RenderTarget::supportsGraySampling()
			&& context.sampledOnly({m.graphId(),output});
		const bool configure = target.internalFormat!=GL_R16 || !(target.texture.size==canvas);
		if (compact && start("islands",fullscreenVertex,fragment,target,canvas,GL_R16)) {
			if (configure) target.sampleAsOpaqueGray();
		}
		else if (!start("islands",fullscreenVertex,fragment,target,canvas,GL_RGBA16))
			return {{}, "Islands output unavailable"};
		bindMap("image",0,indices.texture);
		bindMap("lookup",1,table.texture);
		glUniform1i(location("outlet"),output);
		glUniform2f(location("grid"),float(analysis.width),float(analysis.height));
		glUniform1f(location("tableHeight"),float(table.texture.size.height));
		glUniform1f(location("gain"),m.value(M::SIZE_GAIN));
		glUniform1f(location("angle"),m.value(M::ANGLE)*.017453293f);
		glUniform1f(location("spread"),m.value(M::SPREAD)*.017453293f);
		glUniform1i(location("thickness"),int(m.value(M::WIDTH)));
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("gl.IslandMap");
#endif
		fullscreenQuad();
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("end");
#endif
		Frame result{target.texture,nullptr};
		result.opaqueGray = gray;
		result.compactGray = target.internalFormat==GL_R16;
		return result;
	}
};

struct IslandsPanel : EvaluationPanel<MapPanel, IslandsState> {
	using Adapter = EvaluationPanel<MapPanel, IslandsState>;
	using M=Islands;
	explicit IslandsPanel(M* m) : Adapter(m,24,"Islands",nullptr,M::OUTPUTS) {
		float pitch=columnPitch(2);
		bank(m,0,4,0,pitch,"REGIONS");
		bank(m,4,4,pitch,pitch,"MAPS");
		controlBank(inset,box.size.x-2*inset,1,nullptr,240);
		const char* buttons[]={"8-WAY","INVERT","TRACK","RESET"};
		for (int i=0;i<4;++i) {
			float x=31+84*i;
			auto* sw=createParamCentered<MapSwitch>(Vec(x,254),m,M::DIAGONAL+i);
			sw->momentary=i==3;
			addParam(sw);
			addChild(new Caption(Vec(x+15,254),buttons[i],NVG_ALIGN_LEFT));
		}
		inputSection(2);
		videoIn(M::MASK,0,"MASK");
		signalIn(M::RESET,1,"RST");
		outputSection(M::OUTPUTS);
		const char* names[]={"ID","RAND","COLOR","SIZE","CTR","UV","GRAD","EDGE"};
		for (int i=0;i<M::OUTPUTS;++i)
			videoOutput(i,i,M::OUTPUTS,names[i],i==M::EDGE ? VideoKind::Mask : VideoKind::Image);
	}

	void draw(const DrawArgs& args) override {
		MapPanel::draw(args);
		auto* vg=args.vg;
		nvgBeginPath(vg);
		nvgRoundedRect(vg,12,181,336,47,5);
		nvgFillColor(vg,nvgRGB(19,19,21)); nvgFill(vg);
		auto count=this->renderer.analysis.regions.size();
		std::string left=this->renderer.ready ? string::f("%u ISLANDS",unsigned(count)) : "WAITING FOR VIDEO";
		auto* m=static_cast<M*>(module);
		bool eight=m && m->params[M::DIAGONAL].getValue()>.5f;
		std::string right=this->renderer.ready ? string::f("%d x %d   %d-WAY",this->renderer.analysis.width,this->renderer.analysis.height,eight?8:4) : "MASK > MAP";
		drawText(vg,Vec(23,205),left,15,NVG_ALIGN_LEFT,brandRed(true),"ShareTechMono-Regular.ttf");
		drawText(vg,Vec(337,205),this->renderer.analysis.overflow ? "REGION LIMIT" : right,12,NVG_ALIGN_RIGHT,nvgRGB(235,235,235),"ShareTechMono-Regular.ttf");
	}
};

} // namespace video

#pragma once

namespace video {

struct VectorScope : VideoSynthControls<24,18,1,18,6,24,0,3> {
	enum { FREQ_X, FREQ_Y, FREQ_Z, DRIFT, SIZE, POS_X, POS_Y, ROTATE, WIDTH, HALO, HUE, PHASE, ASPECT, TILT_X, TILT_Y, PERSPECTIVE, TRAIL, LIGHT, TIME, GAIN, LEVEL, EDGE, FILL, SMOOTH };
	enum { MODE = AFTER_FORMAT, PARAMS = MODE+7, INPUT_COUNT = 0, EXT_X=18, EXT_Y, EXT_Z };
	enum { TRACE, GLOW, ENV_X, ENV_Y, ENV_Z, OUTPUT_COUNT };

	enum { XY, XYZ, WAVE, STEREO, RADIAL, SPIRAL, RIBBON, DRUMS };
	inline static const std::vector<std::string> modes{"XY","XYZ","Waveform","Stereo","Radial","Spiral","Ribbon","Drums"};
	inline static constexpr std::array specs{
		EffectControl{"FREQ X", "Horizontal frequency", 1.f, 12.f, 3.f, " cycles"},
		EffectControl{"FREQ Y", "Vertical frequency", 1.f, 12.f, 2.f, " cycles"},
		EffectControl{"FREQ Z", "Depth frequency", 0.f, 12.f, 0.f, " cycles"},
		EffectControl{"DRIFT", "Phase drift", -1.f, 1.f, .075f, " Hz"},
		EffectControl{"SIZE", "Radius", .05f, .6f, .34f, " heights"},
		EffectControl{"POS X", "Horizontal position", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"POS Y", "Vertical position", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"ROTATE", "Rotation", -180.f, 180.f, 0.f, "°"},
		EffectControl{"WIDTH", "Beam width", .5f, 12.f, 2.f, " px"},
		EffectControl{"HALO", "Halo intensity", 0.f, 1.f, .5f, "%", 100.f},
		EffectControl{"HUE", "Beam hue", 0.f, 1.f, .53f, "°", 360.f},
		EffectControl{"PHASE", "Horizontal phase", 0.f, 1.f, .125f, "°", 360.f},
		EffectControl{"ASPECT", "Trace aspect", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"TILT X","X rotation",-180,180,0},
		EffectControl{"TILT Y","Y rotation",-180,180,0},
		EffectControl{"DEPTH","Perspective",0,1,.22f},
		EffectControl{"TRAIL","Afterglow half life",0,6,0," s"},
		EffectControl{"LIGHT","Beam brightness",0,2,1},
		EffectControl{"TIME","Time window",1,100,2048.f/48.f," ms"},
		EffectControl{"GAIN","Input gain",0,4,1,"×"},
		EffectControl{"TRIG LVL","Trigger level",-5,5,0," V"},
		EffectControl{"EDGE","Trigger edge",0,2,0},
		EffectControl{"FILL","Fill opacity",0,1,0,"%",100.f},
		EffectControl{"SMOOTH","Smoothing",0,1,0,"%",100.f},
	};

	// Keep enough history for a complete triggered sweep at high sample rates.
	static constexpr int window=32768;
	std::atomic<float> rate{48000};
	TimedValue<float> levels[3];
	float env[3]{}, release[3]{};
	double beat=0;
	int lastMask=-1;
	float lastRate=0;
	
	using SampleBuffer = std::array<std::atomic<float>, 3 * 16 * window>;
	std::unique_ptr<SampleBuffer> samples = std::make_unique<SampleBuffer>();
	std::atomic<int> head{0}, voices{1}, patched{0};
	TimedValue<int> cursor{0};
	double drift = 0.0;
	TimedValue<float> frameDrift{0.f};
	void snapshotMotion(int64_t frame) override { frameDrift.sampleAt(frame);cursor.sampleAt(frame);for(auto& level:levels)level.sampleAt(frame); }

	VectorScope() : VideoSynthControls(specs, PARAMS, INPUT_COUNT, OUTPUT_COUNT, (1u << ROTATE) | (1u << HUE) | (1u << PHASE),1u<<EDGE,3) {
		configureFields(1u<<LIGHT);
		configSwitch(MODE,XY,DRUMS,XYZ,"Display mode",modes);
		configSwitch(knobParam(EDGE),0,2,0,"Trigger edge",{"Free","Rising","Falling"});
		for(int j=0;j<3;j++)configOutput(ENV_X+j,std::string(1,'X'+j)+" envelope 0–10 V");
		for(auto& f:*samples)f.store(0);
		configInput(EXT_X,"X signal ±5 V");configInput(EXT_Y,"Y signal ±5 V");configInput(EXT_Z,"Z signal ±5 V");
		configOutput(TRACE, "Monochrome beam");
		configOutput(GLOW, "Colored beam and halo");
	}

	void processVideo(const ProcessArgs& args) override {
		int mask=0,count=1;
		for(int j=0;j<3;j++){
			auto& in=getInput(EXT_X+j);
			if(in.isConnected())mask|=1<<j;
			count=std::max(count,int(in.getChannels()));
		}
		if(lastRate!=args.sampleRate){
			lastRate=args.sampleRate;
			rate.store(lastRate);
			for(int j=0;j<3;j++)release[j]=std::exp(-args.sampleTime/(.14f-.045f*j));
		}
		if(lastMask!=mask){beat=0;lastMask=mask;}
		// With no inputs Drums supplies a silent 120 BPM test rhythm.
		bool demo=!mask && getParam(MODE).getValue()==DRUMS;
		int step=int(beat*8);
		beat=demo?std::fmod(beat+args.sampleTime,2.):0.;
		for(int j=0;j<3;j++){
			float peak=0;
			for(int v=0;v<getInput(EXT_X+j).getChannels();v++){
				const float raw=getInput(EXT_X+j).getVoltage(v);
				if(std::isfinite(raw))
					peak=std::max(peak,std::abs(raw)*.2f);
			}
			if(demo && (beat<args.sampleTime*1.1 || step!=int(beat*8))){
				int n=int(beat*8);
				peak=j==0?(n==0||n==7||n==10):j==1?(n==4||n==12):(n%2?.38f:.92f);
			}
			env[j]=std::max(std::min(1.f,peak),env[j]*release[j]);
			levels[j].store(env[j],std::memory_order_relaxed);
			getOutput(ENV_X+j).setVoltage(10.f*env[j]);
		}
		if(mask){
			int h=head.load(std::memory_order_relaxed);
			for(int v=0;v<count;v++)for(int j=0;j<3;j++){
				const float raw=getInput(EXT_X+j).getPolyVoltage(v);
				const float safe=std::isfinite(raw)?raw:0.f;
				(*samples)[(v*3+j)*window+h].store(clamp(safe*.2f,-1.f,1.f),std::memory_order_relaxed);
			}
			h=(h+1)%window;
			head.store(h,std::memory_order_release);cursor.store(h,std::memory_order_relaxed);
		}
		patched.store(mask,std::memory_order_relaxed);voices.store(count,std::memory_order_relaxed);
		if (!updateControls())
			return;
		drift += value(DRIFT) * sampleControls.getDivision() * static_cast<double>(args.sampleTime);
		drift -= std::floor(drift);
		frameDrift.store(static_cast<float>(drift), std::memory_order_relaxed);
	}
};

struct VectorScopeState : SynthState<VectorScope> {
	static constexpr int outputCount = 2;
	struct Point { Vec pixel; float tint; };
	struct Vertex {float x,y,distance,tint;};
	std::vector<Vertex> vertices;
	GLuint stream=0;
	std::vector<Point> points;
	std::vector<Vec> base;
	int fillUniform=-1;
	int strips=1;
	std::array<double,2> last{{-1,-1}};
	std::array<int,2> index{};
	RenderTarget beam;
	void resetVideo() override { last.fill(-1); }
	std::shared_ptr<LinkedProgram> linked;
	GLuint program = 0;
	GLint beamUniform = -1;
	GLint colorUniform = -1;
	bool failed = false;
	double preparedAt = std::numeric_limits<double>::quiet_NaN();

	~VectorScopeState() { release(); }

	void release() {
		if(stream)glDeleteBuffers(1,&stream);
		stream=0;
		linked.reset();
		program = 0;
		failed = false;
	}

	bool initialize() {
		if (program || failed)
			return program != 0;
		static constexpr const char* vertex = R"GLSL(
#version 120
varying vec2 beamCoord;
void main() {
	gl_Position = gl_Vertex;
	beamCoord = gl_MultiTexCoord0.xy;
}
)GLSL";
		static constexpr const char* fragment = R"GLSL(
#version 120
varying vec2 beamCoord;
uniform vec3 beam; // Half-width, halo size, halo amount.
uniform bool colored;
uniform float filling;
void main() {
	float dist = abs(beamCoord.x);
	float core = 1.0 - smoothstep(max(0.0, beam.x - 0.55), beam.x + 0.65, dist);
	if (filling>=0.0) core=filling;
	if (!colored) {
		gl_FragColor = vec4(vec3(core), 1.0);
		return;
	}
	vec3 hue = clamp(abs(fract(beamCoord.y + vec3(0.0, 0.6666667, 0.3333333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
	float spread = max(0.0, dist - beam.x) / beam.y;
	float halo = filling>=0.0 ? 0.0 : exp(-spread * spread) * beam.z * 0.58;
	gl_FragColor = vec4(max(mix(hue, vec3(1.0), 0.30) * core, hue * halo), 1.0);
}
)GLSL";
		linked=LinkedProgram::acquire("scope",[]{return VideoProgram::link(vertex,fragment);});
		program=linked->id;
		failed = !program;
		if (program) {
			beamUniform = glGetUniformLocation(program, "beam");
			fillUniform=glGetUniformLocation(program,"filling");
			colorUniform = glGetUniformLocation(program, "colored");
		}
		return program != 0;
	}

	void prepare(VectorScope& trace, const RenderContext& context) {
		preparedAt = context.time;
		currentSize = context.format.canvas(trace.resolution());
		constexpr float tau = 6.283185307f;
		const float xFreq = trace.value(VectorScope::FREQ_X);
		const float yFreq = trace.value(VectorScope::FREQ_Y);
		const float zFreq = trace.value(VectorScope::FREQ_Z);
		const float phase = tau * (trace.value(VectorScope::PHASE) + trace.frameDrift.load(std::memory_order_relaxed));
		const float angle = trace.value(VectorScope::ROTATE) * 0.017453293f;
		const float sine = std::sin(angle), cosine = std::cos(angle);
		const float radius = trace.value(VectorScope::SIZE) * currentSize.height;
		const float aspect = trace.value(VectorScope::ASPECT);
		const float radiusX = radius * std::exp2(aspect);
		const float radiusY = radius * std::exp2(-aspect);
		const Vec center(currentSize.width * (.5f + trace.value(VectorScope::POS_X)),
			currentSize.height * (.5f - trace.value(VectorScope::POS_Y)));
		const float hue = trace.value(VectorScope::HUE);
		const int segments = clamp(static_cast<int>(std::ceil(std::max({xFreq, yFreq, zFreq}) *
			std::max(80.f, currentSize.height * .04f))), 768, 3072);
		using V=VectorScope;
		const int mode=trace.choice(V::MODE);
		const int mask=trace.patched.load(),h=trace.cursor.load(std::memory_order_acquire);
		const int voices=mask?trace.voices.load():1;
		const int lanes=mode==V::STEREO?2:mode==V::DRUMS?3:1;
		strips=mode==V::DRUMS?3:voices*lanes;
		const float gain=trace.value(V::GAIN),smooth=trace.value(V::SMOOTH);
		const int span=clamp(int(std::round(trace.rate.load()*trace.value(V::TIME)*.001f)),4,V::window-2);
		const int count=mode==V::DRUMS?769:mask?std::min(span,3072):segments+1;
		points.resize(count*strips);base.resize(points.size());
		const float ax=trace.value(V::TILT_X)*.017453293f,ay=trace.value(V::TILT_Y)*.017453293f;
		const float perspective=trace.value(V::PERSPECTIVE);
		auto project=[&](float u,float w,float z){
			float y=w*std::cos(ax)-z*std::sin(ax),d=w*std::sin(ax)+z*std::cos(ax);
			float x=u*std::cos(ay)+d*std::sin(ay),depth=d*std::cos(ay)-u*std::sin(ay);
			float zoom=1.f/std::max(.2f,1.f+perspective*depth);
			return center.plus(Vec(x*radiusX*cosine+y*radiusY*sine,-x*radiusX*sine+y*radiusY*cosine).mult(zoom));
		};
		auto read=[&](int voice,int axis,int pos){
			return (*trace.samples)[(3*voice+axis)*V::window+(pos&(V::window-1))].load(std::memory_order_relaxed);
		};
		// All voices and both stereo lanes share the latest complete triggered sweep.
		int start=h-span;
		int primary=mask&1?0:1,edge=int(std::round(trace.value(V::EDGE)));
		if((mask&3)&&edge&&mode!=V::DRUMS){
			float threshold=trace.value(V::LEVEL)*.2f;
			float b=read(0,primary,start);
			for(int n=0;n<std::min(span*2,V::window-span-1);n++){
				float a=read(0,primary,start-n-1);
				if(edge==1?(a<threshold&&b>=threshold):(a>threshold&&b<=threshold)){start-=n;break;}
				b=a;
			}
		}
		for(int strip=0;strip<strips;strip++){
			const int v=mode==V::DRUMS?0:strip/lanes,lane=strip%lanes;
			float filtered[3]{};
			const float pulse=mode==V::DRUMS?std::min(1.f,gain*trace.levels[lane].load(std::memory_order_relaxed)):0;
			for(int i=0;i<count;i++){
				float f=float(i)/(count-1),t=tau*f;
				const int pos=start+int(std::round(f*(span-1)));
				auto sample=[&](int axis,float fallback){
					float val=mask&(1<<axis)?read(v,axis,pos):fallback;
					float& prev=filtered[axis];
					prev=i?prev+(val-prev)/(1.f+32.f*smooth*smooth):val;
					return prev*gain;
				};
				float u=sample(0,std::sin(t*xFreq+phase)),w=sample(1,std::sin(t*yFreq));
				float z=mode==V::XYZ?sample(2,std::sin(t*zFreq)):0;
				float bx=0,by=0,signal=primary==0?u:w;
				if(mode==V::DRUMS){
					float snare=std::sin(29*t+phase)*std::cos(17*t);
					float ticks=std::pow(std::max(0.f,std::cos(48*t)),4.f);
					float r=lane==0?.14f+.36f*pulse:lane==1?.76f+.21f*pulse*snare*(1-smooth):1.02f+.34f*pulse*ticks;
					u=r*std::cos(t);w=r*std::sin(t);
					if(lane){bx=(lane==1?.55f:1.f)*std::cos(t);by=(lane==1?.55f:1.f)*std::sin(t);}
				}else if(mode==V::RADIAL||mode==V::SPIRAL){
					float a=t*(mode==V::RADIAL?1.f:4.f)+phase;
					float r=mode==V::RADIAL?.78f:.12f+f*.98f;
					bx=r*std::cos(a);by=r*std::sin(a);
					r+=signal*(mode==V::RADIAL?.42f:.15f);
					u=r*std::cos(a);w=r*std::sin(a);
				}else if(mode>=V::WAVE){
					float left=u;
					u=bx=(2*f-1)*float(currentSize.width)/currentSize.height;
					if(mode==V::STEREO){
						by=lane?-.58f:.58f;
						w=by+.5f*((mask&3)==3||!mask?(lane?w:left):signal);
					}else if(mode==V::RIBBON){
						w=.025f+std::abs(signal);by=-w;
					}else w=signal;
				}
				const int index=strip*count+i;
				points[index]={project(u,w,z),hue+.22f*f+.055f*z+float(strip)/strips};
				base[index]=project(bx,by,z);
			}
		}
	}

	Frame renderNode(const RenderContext& context, int output) override {
		auto& trace = *static_cast<VectorScope*>(module);
		if (trace.isBypassed())
			return {};
		if (preparedAt != context.time)
			prepare(trace, context);
		if (!initialize())
			return {{}, "Could not start Vector Scope shader"};
		SignalDraw sig;
		auto f=fieldFor(trace,sig,context);if(f.error)return f;
		auto& target=beam;
		if (!target.resize(currentSize, GL_RGBA16))
			return {{}, "Could not allocate Vector Scope frame"};
		ScopedGlState restore;
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, currentSize.width, currentSize.height);
		glClearColor(0.f, 0.f, 0.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		glUseProgram(program);
		const bool colored = output == VectorScope::GLOW;
		const float halfWidth = trace.value(VectorScope::WIDTH) * .5f;
		const float halo = colored ? trace.value(VectorScope::HALO) : 0.f;
		const float spread = 1.f + (2.f + halfWidth * 2.f) * halo;
		const float reach = halfWidth + (halo > 0.f ? 3.f * spread : 1.f);
		glUniform3f(beamUniform, halfWidth, spread, halo);
		glUniform1i(colorUniform, colored);
		glEnable(GL_BLEND);
		glBlendEquation(GL_MAX);
		size_t count=points.size()/strips;
		float fill=trace.value(VectorScope::FILL);
		if(trace.choice(VectorScope::MODE)==VectorScope::RIBBON)fill=.2f+.8f*fill;
		vertices.clear();
		vertices.reserve(points.size()*(fill>0?4:2));
		if(fill>0){
			for(int v=0;v<strips;v++){
				for(size_t i=v*count;i<(v+1)*count;i++){
					for(auto vertex:{base[i],points[i].pixel})
						vertices.push_back({2.f*vertex.x/currentSize.width-1.f,2.f*vertex.y/currentSize.height-1.f,0,points[i].tint});
				}
			}
		}
		for(int v=0;v<strips;v++){
		for (size_t i=v*count;i<(v+1)*count;++i) {
			const auto& point = points[i];
			const Vec tangent = points[std::min(i + 1, (v+1)*count - 1)].pixel.minus(points[i>v*count?i-1:i].pixel);
			const float norm = tangent.norm();
			const Vec normal = norm > .0001f ? Vec(-tangent.y, tangent.x).div(norm) : Vec(0.f, 1.f);
			for (int side : {-1, 1}) {
				const Vec vertex = point.pixel.plus(normal.mult(side * reach));
				vertices.push_back({2.f*vertex.x/currentSize.width-1.f,2.f*vertex.y/currentSize.height-1.f,side*reach,point.tint});
			}
		}
		}
		glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
		if(!stream)glGenBuffers(1,&stream);
		glBindBuffer(GL_ARRAY_BUFFER,stream);
		glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STREAM_DRAW);
		glClientActiveTexture(GL_TEXTURE0);
		glEnableClientState(GL_VERTEX_ARRAY);
		glEnableClientState(GL_TEXTURE_COORD_ARRAY);
		glVertexPointer(2,GL_FLOAT,sizeof(Vertex),nullptr);
		glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,distance)));
		int first=0;
		auto drawStrips=[&](float level){
			glUniform1f(fillUniform,level);
			for(int v=0;v<strips;v++){
				glDrawArrays(GL_TRIANGLE_STRIP,first,2*count);
				first+=2*count;
			}
		};
		if(fill>0)drawStrips(fill);
		drawStrips(-1.f);
		glPopClientAttrib();
		glDisable(GL_BLEND);
		auto& prior=targets[output*2+index[output]];
		index[output]^=1;
		auto& dest=targets[output*2+index[output]];
		if(!dest.resize(currentSize,GL_RGBA16))return {{},"Trail allocation failed"};
		double dt=context.time-last[output];
		float halfLife=trace.value(16);
		float decay=last[output]>=0 && dt>=0 && halfLife>0 && prior.texture.size==currentSize?std::exp2(-dt/halfLife):0.;
		last[output]=context.time;
		glBindFramebuffer(GL_FRAMEBUFFER,dest.fbo);
		context.program.draw(Pass::ScopeTrail,currentSize,target.texture,prior.texture,0,decay,0,0,0,{},{},nullptr,&sig);
		return {dest.texture,nullptr};
	}

	void releaseState() override {
		release();beam.release();resetVideo();
		preparedAt = std::numeric_limits<double>::quiet_NaN();
	}
};

struct VectorScopePanel : EvaluationPanel<VideoSynthPanel<VectorScope>, VectorScopeState> {
	using Adapter = EvaluationPanel<VideoSynthPanel<VectorScope>, VectorScopeState>;
	explicit VectorScopePanel(VectorScope* trace) : Adapter(trace, "Vector Scope",36,3,true) {
		using V=VectorScope;
		const char* titles[]={"SIGNAL / POSITION","BEAM / SPACE","TRACE / TRIGGER"};
		for(int c=0;c<3;c++)controlBank(inset+180*c,156,8,titles[c]);
		for(int i=0;i<24;i++){
			float x=180*(i/8);
			cvRow(trace,V::knobParam(i),V::cvIndex(i),trace?&trace->cv[i]:nullptr,i%8,
				i==V::EDGE?nullptr:V::specs[i].caption,1.f,x);
			if(i==V::EDGE){
				struct EdgeLabel : Caption {
					V* source=nullptr;
					using Caption::Caption;
					void step() override {
						int n=source?int(std::round(source->value(V::EDGE))):0;
						text=n==1?"↑ RISE":n==2?"↓ FALL":"FREE";
					}
				};
				auto* label=new EdgeLabel(Vec(x+sc::ui::kCvCaptionX,rowY(i%8)),"FREE",NVG_ALIGN_LEFT);
				label->source=trace;addChild(label);
			}
		}
		inputSection(7);
		for(int i=0;i<3;i++)signalIn(V::EXT_X+i,i,i==0?"X":i==1?"Y":"Z");
		fieldPorts(trace,21,3);
		selectionButton(*this,Vec(249,286),Vec(106,24),[trace]{return V::modes[trace?trace->choice(V::MODE):V::XYZ];},
			[trace]{if(trace)parameterMenu(trace,V::MODE,V::modes);});
		selectionButton(*this,Vec(249,315),Vec(106,24),[trace]{
			auto project=currentProjectFormat();
			auto size=project.master>=0?project.size:trace?trace->resolution():presets[0].size;
			return string::f("%d×%d",size.width,size.height);
		},[trace]{if(trace&&currentProjectFormat().master<0)openResolutions(trace);});
		outputSection(5);
		for(int i=0;i<3;i++){
			float x=outputX(i,5);
			addOutput(createOutputCentered<PJ301MPort>(Vec(x,portY),trace,V::ENV_X+i));
			portCaption(x,i==0?"X ENV":i==1?"Y ENV":"Z ENV",true);
		}
		videoOutput(V::TRACE,3,5,"TRACE");
		videoOutput(V::GLOW,4,5,"GLOW");
	}
};

} // namespace video

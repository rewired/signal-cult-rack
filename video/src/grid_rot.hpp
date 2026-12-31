#pragma once
#include "grid_areas.hpp"

namespace video {
namespace gr = grid_rot;

struct GridRot : ResettableEffect<PresetCvModule<gr::controls>> {
	enum { GUIDE=gr::controls, PAUSE, PARAMS };
	enum { IMAGE, RESET, FIRST_CV };
	inline static const std::vector<std::string> moves{"Step right","Step left","Random","LFO","Random drops"};
	inline static const std::vector<std::string> directions{"All","Horizontal","Vertical","Route"};
	inline static const std::vector<std::string> shapes{"Rect","Shards","Voronoi"};
	inline static const std::vector<std::string> flags{"Off","On"};
	static const std::vector<std::string>* choices(int i) {
		if (i==gr::motion) return &moves;
		if (i==29) return &directions;
		if (i==30) return &shapes;
		if (gr::kParameterDescriptors[i].kind==gr::ParameterKind::Boolean) return &flags;
		return nullptr;
	}
	GridRot() {
		config(PARAMS,FIRST_CV+gr::controls,1,0);
		configInput(IMAGE,"Video");
		configInput(RESET,"Reset motion and cell memory");
		configOutput(0,"Grid Rot");
		configBypass(IMAGE,0);
		const auto& initial=gr::kFactoryPresets[10]; // Random Drops
		for (int i=0;i<gr::controls;++i) {
			std::string name="Movement";
			if (i<gr::motion) {
				const auto& f=gr::kParameterDescriptors[i];
				name=f.label;
				if (i>=41) {
					name.clear();
					for (const char* c=f.id+2;*c;++c) {
						if (*c>='A' && *c<='Z' && !name.empty()) name+=' ';
						name+=*c;
					}
				}
				if (auto labels=choices(i))
					configSwitch(i,f.minimum,f.maximum,initial.values[i],name,*labels);
				else
					configParam(i,f.minimum,f.maximum,initial.values[i],name,i==5 || i==27?" s":"")->snapEnabled=f.kind==gr::ParameterKind::Integer;
			} else configSwitch(i,0,4,initial.mode,name,moves);
			configInput(FIRST_CV+i,name+" CV");
		}
		configSwitch(GUIDE,0,1,0,"Show grid",flags);
		configSwitch(PAUSE,0,1,0,"Pause motion",flags);
	}
	void processVideo(const ProcessArgs& args) override {
		effectReset.process(getInput(RESET));
		if (args.frame%32) return;
		for (int i=0;i<gr::controls;++i) {
			const auto& f=gr::kParameterDescriptors[i==gr::motion?0:i];
			float lo=i==gr::motion?0:f.minimum, hi=i==gr::motion?4:f.maximum;
			cv[i].update(getParam(i).getValue(),getInput(FIRST_CV+i),.1f*(hi-lo),lo,hi,false,
				i==gr::motion || f.kind!=gr::ParameterKind::Double);
		}
	}
	float value(int i) {
		float x=cv[i].value(getParam(i).getValue());
		if (i==gr::motion) return clamp(std::round(x),0.f,4.f);
		const auto& f=gr::kParameterDescriptors[i];
		return clamp(f.kind==gr::ParameterKind::Double?x:std::round(x),f.minimum,f.maximum);
	}
	void apply(const gr::FactoryPreset& p) {
		for (int i=0;i<gr::controls;++i)
			if (!cv[i].locked.load(std::memory_order_relaxed))
				getParamQuantity(i)->setImmediateValue(i==gr::motion?p.mode:p.values[i]);
		effectReset.revision.fetch_add(1,std::memory_order_relaxed);
	}
	std::string look() {
		for (auto& p:gr::kFactoryPresets) {
			if (p.mode!=getParam(gr::motion).getValue()) continue;
			int i=0;
			while (i<gr::motion && std::abs(getParam(i).getValue()-p.values[i])<1e-5f) ++i;
			if (i==gr::motion) return p.name;
		}
		return "Custom";
	}
};

struct GridRotState : SampledState {
	using G = GridRot;
	// History uses a framebuffer blit, which ignores texture swizzles.
	static int historyDepth(float temporal,float motion,float bias) {
		return temporal ? 32 : (motion>0 && bias>0 ? 2 : 1);
	}
	bool samplesOnly(int port) const override {
		if (!SampledState::samplesOnly(port)) return false;
		auto* fx=static_cast<G*>(module);
		return historyDepth(fx->value(17),fx->value(39),fx->value(40))==1;
	}
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port < 1; }
	gr::Areas areas;
	double time=0,last=-1;
	std::shared_ptr<LinkedProgram> linked;
	GLuint shader=0, historyTex=0, readFbo=0;
	std::array<GLuint,32> layerFbos{};
	int capacity=0,idleHistory=0;
	int head=-1, count=0, layers=0;
	Size historySize{}, sourceSize{};
	bool failed=false;

	void resetVideo() override {
		head=-1; count=0; last=-1; time=0;
		areas={};
	}
	void releaseHistory() {
		if(historyTex){
			auto bytes=uint64_t(historySize.width)*historySize.height*capacity*8;
			if (account) *account-=bytes;
			stats.bytes-=bytes;
			glDeleteTextures(1,&historyTex);
		}
		if(capacity)glDeleteFramebuffers(layerFbos.size(),layerFbos.data());
		layerFbos.fill(0);
		capacity=0;
		historyTex=0; layers=0; head=-1; count=0;
	}
	void release() {
		releaseHistory();
		linked.reset();
		if (readFbo) glDeleteFramebuffers(1,&readFbo);
		shader=readFbo=0; failed=false;
	}
	~GridRotState() override { release(); }
	void releaseState() override {
		release(); resetVideo();
	}
	struct Uniforms {
		GLint image=-1, history=-1, grid=-1, size=-1, regions=-1, traits=-1;
		GLint regionCount=-1, timeline=-1, historyHead=-1, historyCount=-1, historyLayers=-1, historyRate=-1;
		GLint temporalRange=-1, temporalModes=-1, temporalSmear=-1, overlay=-1;
		GLint opWeights=-1, opStrengths=-1, opSettings=-1, opTotal=-1;
		GLint params[6]{-1,-1,-1,-1,-1,-1};
		GLint fields[17]{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
	} u;
	bool initShader() {
		if (failed || shader) return shader!=0;
		linked=LinkedProgram::acquire("grid",[&]() -> GLuint {
			std::ifstream in(std::filesystem::u8path(asset::plugin(pluginInstance,"res/grid-rot/effect.frag")));
			std::ostringstream frag;
			frag<<in.rdbuf();
			return VideoProgram::link("#version 130\nout vec2 uv; void main(){gl_Position=gl_Vertex; uv=gl_Vertex.xy*.5+.5;}",frag.str().c_str());
		});
		shader=linked->id;
		failed=!shader;
		if (failed) return false;
		auto loc=[this](const char* key){return glGetUniformLocation(shader,key);};
		u.image=loc("image"); u.history=loc("history"); u.grid=loc("grid"); u.size=loc("size");
		u.regions=loc("regions[0]"); u.traits=loc("traits[0]");
		u.regionCount=loc("regionCount"); u.timeline=loc("timeline");
		u.historyHead=loc("historyHead"); u.historyCount=loc("historyCount");
		u.historyLayers=loc("historyLayers"); u.historyRate=loc("historyRate");
		u.temporalRange=loc("temporalRange"); u.temporalModes=loc("temporalModes"); u.temporalSmear=loc("temporalSmear");
		for (int i=11;i<=16;++i) u.params[i-11]=loc(gr::kParameterDescriptors[i].id);
		static constexpr const char* fieldNames[17]={"infectionAmount","infectionRadius","infectionSpeed","infectionDecay","infectionMutation","infectionDirection",
			"topologyType","topologyJitter","topologySkew","topologyWarp","topologyWarpSpeed",
			"targetUniform","targetBright","targetDark","targetEdges","targetMotion","targetBias"};
		for (int i=0;i<17;++i) u.fields[i]=loc(fieldNames[i]);
		u.overlay=loc("overlay");
		u.opWeights=loc("opWeights[0]"); u.opStrengths=loc("opStrengths[0]"); u.opSettings=loc("opSettings[0]"); u.opTotal=loc("opTotal");
		glGenFramebuffers(1,&readFbo);
		return true;
	}
	// Bound the history allocation separately from the full-size live image.
	bool remember(Texture src,int depth,bool push) {
		// Reset logical history immediately. Keep storage briefly through zero crossings.
		if(depth==1 && capacity>1 && idleHistory<30){
			++idleHistory;layers=1;head=-1;count=0;
			glBindTexture(GL_TEXTURE_2D_ARRAY,historyTex);
			return true;
		}
		idleHistory=0;
		if(layers!=depth){head=-1;count=0;}
		double ratio=depth==1?0.:std::min(1.,std::sqrt(double(192u<<20)/(8.*depth*src.size.width*src.size.height)));
		Size sz{std::max(1,int(src.size.width*ratio)),std::max(1,int(src.size.height*ratio))};
		if (depth!=capacity || sz!=historySize || src.size!=sourceSize) {
			releaseHistory();
			historySize=sz; sourceSize=src.size;
			glGenTextures(1,&historyTex);
			glBindTexture(GL_TEXTURE_2D_ARRAY,historyTex);
			glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
			glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA16,sz.width,sz.height,depth,0,GL_RGBA,GL_UNSIGNED_SHORT,nullptr);
			capacity=depth;
			auto bytes=uint64_t(sz.width)*sz.height*depth*8;
			if (account) *account+=bytes;
			stats.bytes+=bytes;
			++stats.allocations;
		} else glBindTexture(GL_TEXTURE_2D_ARRAY,historyTex);
		layers=depth;
		if (depth==1 || (!push && count)) return true;
		int next=(head+1)%depth;
		glBindFramebuffer(GL_READ_FRAMEBUFFER,readFbo);
		glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,src.id,0);
		struct DetachRead {
			GLuint fbo;
			~DetachRead() {
				glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);
				glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
			}
		} detachRead{readFbo};
		auto& fbo=layerFbos[next];
		if(!fbo){
			glGenFramebuffers(1,&fbo);
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
			glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,historyTex,0,next);
			if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
				releaseHistory();
				return false;
			}
		}else glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
		if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
		glBlitFramebuffer(0,0,src.size.width,src.size.height,0,0,sz.width,sz.height,GL_COLOR_BUFFER_BIT,GL_LINEAR);
		glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
		head=next; count=std::min(count+1,depth);
		return true;
	}
	Frame renderNode(const RenderContext& context,int) override {
		auto* fx = static_cast<G*>(module);
		if (fx->isBypassed()) { resetVideo(); return readVideo(getInput(G::IMAGE),context); }
		auto src=readSampledVideo(getInput(G::IMAGE),context);
		if (!src.texture.id) { resetVideo(); return src; }
		if (!initShader()) return {{},"Grid Rot shader failed"};
		auto size=src.texture.size;
		gr::Values v{};
		for (int i=0;i<gr::controls;++i) v[i]=fx->value(i);
		bool pause=fx->getParam(G::PAUSE).getValue()>.5f;
		if (last>=0 && !pause) time+=std::max(0.,context.time-last);
		last=context.time;
		areas.update(size.width,size.height,v,time);
		auto& target=targets[0];
		if (!target.resize(size,GL_RGBA16)) return {{},"Grid Rot frame unavailable"};
		const int depth=historyDepth(v[17],v[39],v[40]);
		if (depth>1 && src.compactGray) {
			src=GrayExpansion{}.forward(src,targets[1]);
			if (src.error) return src;
		} else targets[1].release();
		glActiveTexture(GL_TEXTURE1);
		GLint oldArray=0;
		glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY,&oldArray);
		if (!remember(src.texture,depth,!pause)) {
			glBindTexture(GL_TEXTURE_2D_ARRAY,oldArray);
			return {{},"Grid Rot memory unavailable"};
		}
		glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
		glViewport(0,0,size.width,size.height);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D,src.texture.id);
		glUseProgram(shader);
		glUniform1i(u.image,0);
		glUniform1i(u.history,1);
		glUniform2f(u.grid,areas.cols,areas.rows);
		glUniform2f(u.size,size.width,size.height);
		glUniform4fv(u.regions,16,&areas.rect[0][0]);
		glUniform2fv(u.traits,16,&areas.traits[0][0]);
		glUniform1f(u.regionCount,areas.count);
		glUniform1f(u.timeline,time);
		glUniform1f(u.historyHead,head); glUniform1f(u.historyCount,count); glUniform1f(u.historyLayers,layers);
		glUniform1f(u.historyRate,context.format.master>=0?context.format.rate.fps():30.);
		glUniform1f(u.temporalRange,v[18]);
		glUniform4f(u.temporalModes,v[17]*v[19],v[17]*v[20],v[17]*v[21],v[17]*v[22]);
		glUniform1f(u.temporalSmear,v[17]*v[23]);
		for (int i=11;i<=16;++i) glUniform1f(u.params[i-11],v[i]);
		for (int i=24;i<=40;++i) glUniform1f(u.fields[i-24],v[i]);
		glUniform1f(u.overlay,v[16]>0?fx->getParam(G::GUIDE).getValue():0.f);
		float weights[13]{},strength[13]{},settings[26]{},total=0;
		for (int i=0;i<13;++i) {
			int id=gr::operators[i];
			weights[i]=v[id]*v[id+1];
			total+=weights[i];
			strength[i]=v[id+2];
			if (i!=8) settings[i*2]=v[id+3];
		}
		settings[1]=v[45];
		glUniform1fv(u.opWeights,13,weights);
		glUniform1fv(u.opStrengths,13,strength);
		glUniform2fv(u.opSettings,13,settings);
		glUniform1f(u.opTotal,total);
		glBegin(GL_TRIANGLE_STRIP);
		glVertex2f(-1,-1); glVertex2f(1,-1); glVertex2f(-1,1); glVertex2f(1,1);
		glEnd();
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D_ARRAY,oldArray);
		glActiveTexture(GL_TEXTURE0);
		return {target.texture,nullptr};
	}
};

struct GridRotPanel : EvaluationPanel<VideoNode, GridRotState> {
	using Adapter = EvaluationPanel<VideoNode, GridRotState>;
	using G=GridRot;
	G* fx;
	struct Map : widget::TransparentWidget {
		gr::Areas* a=nullptr;
		void draw(const DrawArgs& args) override {
			auto vg=args.vg;
			float w=box.size.x,h=box.size.y-16,dx=w/a->cols,dy=h/a->rows;
			nvgBeginPath(vg); nvgRect(vg,0,0,w,h);
			nvgFillColor(vg,themed(0xcfcfce,0x101010)); nvgFill(vg);
			for (int k=0;k<a->count;++k) {
				auto r=a->rect[k];
				auto c=brandRed(); c.a=a->traits[k][0];
				for (int i=0;i<2;++i) for (int j=0;j<2;++j) {
					float x=r[0]*dx-i*w,y=r[1]*dy-j*h;
					float right=std::min(w,x+r[2]*dx),bottom=std::min(h,y+r[3]*dy);
					if (right<=0 || bottom<=0) continue;
					x=std::max(0.f,x); y=std::max(0.f,y);
					nvgBeginPath(vg); nvgRect(vg,x,y,right-x,bottom-y);
					nvgFillColor(vg,c); nvgFill(vg);
				}
			}
			auto ink=panelInk(); ink.a=.25f;
			nvgBeginPath(vg);
			if (dx>=3) for (int i=1;i<a->cols;++i) {nvgMoveTo(vg,i*dx,0); nvgLineTo(vg,i*dx,h);}
			if (dy>=3) for (int i=1;i<a->rows;++i) {nvgMoveTo(vg,0,i*dy); nvgLineTo(vg,w,i*dy);}
			nvgStrokeColor(vg,ink); nvgStrokeWidth(vg,.5f); nvgStroke(vg);
			drawText(vg,Vec(w/2,h+9),string::f("%d x %d",a->cols,a->rows),9,NVG_ALIGN_CENTER);
		}
	};

	void control(int id,int row,float left,const char* name) {
		auto* k=cvRow<LockableCvKnob>(fx,id,G::FIRST_CV+id,fx?&fx->cv[id]:nullptr,row,name,1.f,left);
		if (auto options=G::choices(id)) {
			k->cycleOnClick=true;
			k->forceLinear=true;
			k->speed=options->size()==2?40.f:18.f;
		}
	}
	void button(int id,float x,float y,float width,const char* label) {
		auto b=createWidget<BlendStripButton>(Vec(x,y));
		b->box.size=Vec(width,18);
		b->text=label;
		b->glow=true;
		b->lit=[this,id]{return fx && (id<G::GUIDE?fx->value(id):fx->getParam(id).getValue())>.5f;};
		b->fire=[this,id]{
			if (fx && (id>=G::GUIDE || !fx->cv[id].locked.load()))
				setVideoParamWithHistory(*fx,id,fx->getParam(id).getValue()<.5f);
		};
		addChild(b);
	}

	GridRotPanel(G* m): Adapter(m,122,"Grid Rot"),fx(m) {
		const char* titles[]={"GRID / DAMAGE","DROPS / CLUSTER","FRACTURE / SHAPE","CELL MEMORY","INFECTION","TARGETING"};
		const int banks[][8]={{0,1,2,3,93,13,14,15},{4,5,6,7,8,9,10,16},{11,12,30,31,32,33,34,-1},
			{17,18,19,20,21,22,23,-1},{24,25,26,27,28,29,-1,-1},{35,36,37,38,39,40,-1,-1}};
		const char* labels[]={"GRID","WIDTH","HEIGHT","SPEED","COUNT","LIFE","VARIATION","SEED","CLUSTER","CENTERS","RADIUS",
			"DEPTH","SPREAD","SHIFT","SPLIT","CRUSH","AMOUNT","MEMORY","RANGE","HOLD","DELAY","STUTTER","REVERSE","SMEAR",
			"AMOUNT","RADIUS","SPEED","DECAY","MUTATE","DIRECTION","SHAPE","JITTER","SKEW","WARP","RATE",
			"UNIFORM","BRIGHT","DARK","EDGES","MOTION","BIAS"};
		for (int col=0;col<6;++col) {
			float x=148*col;
			controlBank(x+12,141,8-col/2,titles[col]);
			for (int row=0;row<8;++row) {
				int i=banks[col][row];
				if (i>=0) control(i,row,x,i==gr::motion?"MOVE":labels[i]);
			}
		}
		const char* pairs[]={"OFFSET / NOISE","MIRROR / HOLD","ROTATE / DELAY","ZOOM / STUTTER","NEIGHBOR / REVERSE","CHANNEL / SMEAR","BLACKOUT / MAP"};
		const char* ops[]={"OFFSET","MIRROR","ROTATE","ZOOM","NEIGH.","RGB","BLACK","NOISE","HOLD","DELAY","STUT.","REV.","SMEAR"};
		const char* settings[]={"DIST","AXIS","TURNS","SCALE","RADIUS","ORDER","LEVEL","SCALE","","TIME","TIME","TIME","TIME"};
		for (int i=0;i<13;++i) {
			float x=891+132*(i%7);
			int row=i<7?0:4, id=gr::operators[i];
			controlBank(x+12,127,4,i<7?pairs[i]:nullptr,rowTop(row));
			control(id,row,x,nullptr);
			button(id,x+48,rowTop(row)+4.5f,56,ops[i]);
			control(id+1,row+1,x,"WGT");
			control(id+2,row+2,x,"STR");
			if (i!=8) control(id+3,row+3,x,settings[i]);
		}
		cvRow<LockableCvKnob>(m,45,G::FIRST_CV+45,m?&m->cv[45]:nullptr,0,"OFFSET ANGLE",1.f,891,footerChoiceY-2);
		inputSection(2); videoIn(G::IMAGE); resetIn(m,G::RESET,1); videoOut();
		selectionButton(*this,Vec(88,footerChoiceY),Vec(240,24),[m]{return m?m->look():std::string("Random Drops");},[this] {
			if (!fx) return;
			const int64_t id = fx->id;
			auto menu=createMenu();
			for (const auto& p:gr::kFactoryPresets) {
				const auto* preset = &p;
				menu->addChild(createMenuItem(p.name,"",[id,preset] {
					auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
					auto* self = dynamic_cast<GridRotPanel*>(w);
					auto* target = sc::findModule<G>(id);
					if (!self || !target) return;
					auto change=new history::ModuleChange;
					change->name="load Grid Rot preset";
					change->moduleId=id;
					change->oldModuleJ=self->toJson();
					target->apply(*preset);
					change->newModuleJ=self->toJson();
					APP->history->push(change);
				}));
			}
		});
		int index=0;
		for (int id:{gr::motion,30,29}) {
			auto opts=G::choices(id);
			selectionButton(*this,Vec(340+index++*184,footerChoiceY),Vec(174,24),
				[m,id,opts]{return (*opts)[m?int(m->value(id)):id==gr::motion?4:0];},
				[m,id,opts]{if (m && !m->cv[id].locked.load()) parameterMenu(m,id,*opts);});
		}
		button(G::GUIDE,754,237,62,"GRID");
		button(G::PAUSE,821,237,62,"PAUSE");
		auto stepButton=createWidget<BlendStripButton>(Vec(605,237));
		stepButton->box.size=Vec(61,20);
		stepButton->text="STEP";
		stepButton->fire=[this]{
			if (!fx) return;
			if (!fx->getParam(G::PAUSE).getValue()) setVideoParamWithHistory(*fx,G::PAUSE,1.f);
			renderer.time+=fx->value(gr::motion)==4?.125:1./std::max(.1f,fx->value(3));
		};
		addChild(stepButton);
		auto clear=createWidget<BlendStripButton>(Vec(671,237));
		clear->box.size=Vec(68,20);
		clear->text="RESET";
		clear->fire=[this]{resetVideo();};
		addChild(clear);
		auto map=createWidget<Map>(Vec(1696,176));
		map->box.size=Vec(120,101);
		map->a=&renderer.areas;
		addChild(map);
	}
};
} // namespace video

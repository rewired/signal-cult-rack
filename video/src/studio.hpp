#pragma once
namespace video {
template<int N,int Inputs>
struct StudioEffect : VideoSynthControls<N> {
	enum { INPUT_COUNT=Inputs,RESET=N+Inputs,MODE=N,SCALE=N+1,PARAMS=N+1+(Inputs==2) };
	EffectReset effectReset;
	StudioEffect(const std::array<EffectControl,N>& knobs,const std::vector<std::string>& labels,unsigned steps=0):
		VideoSynthControls<N>(knobs,PARAMS,Inputs,1,0,steps,1,false){
		this->configInput(0,"Source video");
		this->configInput(RESET,"Reset trigger");
		this->configOutput(0,"Processed video");
		this->configBypass(0,0);
		this->configSwitch(MODE,0,labels.size()-1,0,"Mode",labels);
	}
	void processVideo(const Module::ProcessArgs&) override {
		effectReset.process(this->getInput(RESET));
		this->updateControls();
	}
};

struct TimeField : StudioEffect<12,2> {
	static constexpr const char* title="Time Field";
	inline static const std::vector<std::string> modes{"Linear","Radial","Angular"};
	inline static constexpr std::array specs{
		EffectControl{"HISTORY","History length",1,64,16," frames"},
		EffectControl{"TIME","Base delay",0,1,0},
		EffectControl{"DEPTH","Scan depth",-1,1,1},
		EffectControl{"ANGLE","Scan angle",-180,180,0,"°"},
		EffectControl{"CURVE","Time curve",-4,4,0},
		EffectControl{"INTERP","Interpolate",0,1,1},
		EffectControl{"FEEDBACK","History feedback",0,.995f,0},
		EffectControl{"RED","Red delay",-1,1,0},
		EffectControl{"GREEN","Green delay",-1,1,0},
		EffectControl{"BLUE","Blue delay",-1,1,0},
		EffectControl{"MIX","Wet mix",0,1,1},
		EffectControl{"FREEZE","Freeze history",0,1,0}
	};
	inline static const std::vector<std::string> scales{"Full","Half","Quarter"};
	TimeField():StudioEffect(specs,modes,1|(1<<5)|(1<<11)){
		configInput(1,"Time map");
		configSwitch(SCALE,0,2,0,"History resolution",scales);
		configureFields(~(1u<<11));
	}
};
struct Filter : StudioEffect<6,1> {
	static constexpr const char* title="Filter";
	inline static const std::vector<std::string> modes{"Gaussian blur","Sharpen","High pass","Sobel","Emboss","Median","Directional blur"};
	inline static constexpr std::array specs{
		EffectControl{"RADIUS","Kernel radius",0,48,3," px"},
		EffectControl{"GAIN","Filter gain",0,4,1},
		EffectControl{"ANGLE","Filter angle",-180,180,0,"°"},
		EffectControl{"ASPECT","Secondary axis scale",0,2,1},
		EffectControl{"THRESH","Edge threshold",0,1,.01f},
		EffectControl{"MIX","Wet mix",0,1,1}
	};
	Filter():StudioEffect(specs,modes){}
};
struct Composite : StudioEffect<12,1> {
	static constexpr const char* title="Composite";
	inline static const std::vector<std::string> modes{"PAL","NTSC"};
	inline static constexpr std::array specs{
		EffectControl{"LUMA BW","Luma bandwidth",.08f,1,.62f},
		EffectControl{"CHROMA BW","Chroma bandwidth",.06f,1,.36f},
		EffectControl{"DELAY","Chroma delay",-24,24,2," px"},
		EffectControl{"PHASE","Phase error",-180,180,8,"°"},
		EffectControl{"SAT","Chroma gain",0,2,1},
		EffectControl{"CRAWL","Dot crawl",0,1,1},
		EffectControl{"X COLOR","Cross color",0,2,.48f},
		EffectControl{"X LUMA","Cross luma",0,2,.65f},
		EffectControl{"DRIFT","Sync drift",0,64,1," px"},
		EffectControl{"JITTER","Line jitter",0,48,.5f," px"},
		EffectControl{"NOISE","Signal noise",0,1,.035f},
		EffectControl{"MIX","Wet mix",0,1,1}
	};
	Composite():StudioEffect(specs,modes){}
};

template<class T>
struct StudioState : SynthState<T> {
	bool samplesOnly(int port) const override {
		return std::is_same_v<T,TimeField> && port==1 && this->module && !this->module->isBypassed();
	}
	static constexpr int outputCount = 1;
	ScratchTarget filterScratch;
	double start=-1;
	int cursor=-1,filled=0,columns=0,rows=0;
	Size tile{};
	void resetVideo() override {cursor=-1;filled=0;start=-1;}
	void releaseState() override {
		filterScratch.release();resetVideo();tile={};
	}
	Frame renderNode(const RenderContext& context,int) override {
		auto& m=*static_cast<T*>(this->module);
		auto src=readVideo(this->getInput(0),context);
		if(!src.texture.id||m.isBypassed()){resetVideo();return src;}
		SignalDraw sig;
		auto f=this->fieldFor(m,sig,context);if(f.error)return f;
		auto size=src.texture.size;
		auto& out=this->targets[0];
		if(!out.resize(size,GL_RGBA16F))return {{},"Frame allocation failed"};
		if(start<0||context.time<start){resetVideo();start=context.time;}
		int mode=m.choice(T::MODE);
		auto draw=[&](Pass pass,Texture image,Texture aux={},float x=0,Texture map={}){
			context.program.draw(pass,size,image,aux,mode,x,0,0,0,map,{},nullptr,&sig);
		};
		glViewport(0,0,size.width,size.height);
		if constexpr(std::is_same_v<T,TimeField>){
			auto& temp=this->targets[1];
			auto map=readSampledVideo(this->getInput(1),context);if(map.error)return map;
			int shift=m.choice(T::SCALE);
			Size small{std::max(1,size.width>>shift),std::max(1,size.height>>shift)};
			if(!(tile==small)||!temp.texture.id){
				const Size size=small;
				GLint limit=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
				int cap=std::min<int64_t>(64,(256ll<<20)/(8ll*size.width*size.height));
				columns=rows=0;
				for(int x=1;x<=std::min(cap,limit/size.width);x++){
					int y=std::min(cap/x,limit/size.height);
					if(x*y>columns*rows){columns=x;rows=y;}
				}
				if(!rows||!temp.resize({size.width*columns,size.height*rows},GL_RGBA16F)){
					tile={};return {{},"Time history allocation failed"};
				}
				tile=size;cursor=-1;filled=0;
			}
			int capacity=columns*rows;
			if(filled==0||m.value(11)<.5f){
				cursor=(cursor+1)%capacity;
				glBindFramebuffer(GL_FRAMEBUFFER,temp.fbo);
				glViewport(cursor%columns*tile.width,cursor/columns*tile.height,tile.width,tile.height);
				draw(Pass::TimeStore,src.texture,filled?out.texture:Texture{});
				filled=std::min(capacity,filled+1);
			}
			sig.values={float(cursor),float(capacity),float(filled),0};
			sig.details={float(columns),float(rows),float(tile.width),float(tile.height)};
			glBindFramebuffer(GL_FRAMEBUFFER,out.fbo);
			glViewport(0,0,size.width,size.height);
			draw(Pass::TimeRead,src.texture,temp.texture,0,map.texture);
		}
		if constexpr(std::is_same_v<T,Filter>){
			Texture filtered=src.texture;
			if(mode<3){
				auto* temp=filterScratch.get(size,0);
				if(!temp)return {{},"Filter buffer allocation failed"};
				filtered=temp->texture;
				glBindFramebuffer(GL_FRAMEBUFFER,temp->fbo);
				draw(Pass::Filter,src.texture,{},1);
			}
			glBindFramebuffer(GL_FRAMEBUFFER,out.fbo);
			draw(Pass::Filter,filtered,mode<3?src.texture:Texture{});
		}
		if constexpr(std::is_same_v<T,Composite>){
			glBindFramebuffer(GL_FRAMEBUFFER,out.fbo);
			draw(Pass::Composite,src.texture,{},float(std::floor((context.time-start)*(context.format.master>=0?context.format.rate.fps():30.)+.00001)));
		}
		return {out.texture,nullptr};
	}
};

template<class T>
struct StudioPanel : EvaluationPanel<VideoSynthPanel<T>, StudioState<T>> {
	using Adapter = EvaluationPanel<VideoSynthPanel<T>, StudioState<T>>;
	explicit StudioPanel(T* m): Adapter(m,T::title,24,2){
		if constexpr(std::is_same_v<T,TimeField>)this->selector(m,T::SCALE,T::scales,1,2,"",230);
		this->selector(m,T::MODE,T::modes,0,T::INPUT_COUNT,"",T::specs.size()==6?170:230);
		this->inputSection(T::INPUT_COUNT+5);
		this->videoIn(0,0,"IN");
		if(T::INPUT_COUNT==2)this->videoIn(1,1,"MAP");
		this->fieldPorts(m,T::RESET+1,T::INPUT_COUNT);
		this->resetIn(m,T::RESET,T::INPUT_COUNT+4);
		this->videoOut();
	}
	void draw(const widget::Widget::DrawArgs& args) override {
		Panel::draw(args);
		if constexpr(std::is_same_v<T,TimeField>){
			std::string info=this->renderer.columns?string::f("%d / %d FRAMES  ·  %d × %d",this->renderer.filled,this->renderer.columns*this->renderer.rows,this->renderer.tile.width,this->renderer.tile.height):"HISTORY  ·  UP TO 64 FRAMES";
			drawText(args.vg,Vec(180,268),info,10,NVG_ALIGN_CENTER,brandRed(true),"ShareTechMono-Regular.ttf");
		}
	}
};
} // namespace video

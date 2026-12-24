#pragma once
namespace video {
// The pivot is specified relative to the canvas centre. Scale and rotation
// act around it before translation, independently of the source shapes.
inline constexpr std::array finalTransform{
	EffectControl{"SCALE X","Output scale X",0,3,1,"%",100},
	EffectControl{"SCALE Y","Output scale Y",0,3,1,"%",100},
	EffectControl{"POS X","Output horizontal position",-1,1,0,"%",100},
	EffectControl{"POS Y","Output vertical position",-1,1,0,"%",100},
	EffectControl{"ROTATE","Output rotation",-180,180,0,"°"},
	EffectControl{"PIVOT X","Output pivot X",-.5f,.5f,0,"%",100},
	EffectControl{"PIVOT Y","Output pivot Y",-.5f,.5f,0,"%",100}
};

template<class T>
void packOutputScale(T& m,SignalDraw& s){
	if(!m.choice(T::LINK_OUT))return;
	const int i=T::FINAL;
	s.parameters[i+1]=s.parameters[i];
	s.routing[i+1]=s.routing[i];
	s.source[i+1]=s.source[i];
}

template<class T>
struct OutputLink : BlendStripButton {

	Caption *x=nullptr,*y=nullptr;
	ParamWidget* yKnob=nullptr;
	int previous=-1;
	explicit OutputLink(T* m){
		box.size=Vec(112,18);
		text="LINK OUT XY";
		glow=true;
		lit=[m]{return !m||m->choice(T::LINK_OUT);};
		fire=[m]{
			if(!m)return;
			bool linked=m->choice(T::LINK_OUT);
			auto* group=new history::ComplexAction;
			group->name="link output axes";
			auto set=[&](int id,float v){
				auto* change=new history::ParamChange;
				change->moduleId=m->id;change->paramId=id;
				change->oldValue=m->getParam(id).getValue();
				change->newValue=v;
				m->getParam(id).setValue(v);
				group->push(change);
			};
			if(linked&&!m->cv[T::FINAL+1].locked.load())
				set(T::knobParam(T::FINAL+1),m->getParam(T::knobParam(T::FINAL)).getValue());
			set(T::LINK_OUT,linked?0.f:1.f);
			APP->history->push(group);
		};
	}
	void step() override {
		BlendStripButton::step();
		int linked=lit();
		if(previous==linked)return;
		previous=linked;
		x->text=linked?"SCALE XY":"SCALE X";
		y->text=linked?"Y = X":"SCALE Y";
		yKnob->setVisible(!linked);
	}
};

template<class PanelType,class T>
void outputControls(PanelType& p,T* m,float left,float width){
	p.controlBank(12+left,width,8,"OUTPUT TRANSFORM");
	auto* link=new OutputLink<T>(m);
	link->box.pos=Vec(left+12+(width-112)/2,119);
	for(int k=0;k<7;k++){
		int i=T::FINAL+k;
		auto* knob=p.cvRow(m,T::knobParam(i),T::INPUT_COUNT+T::cvIndex(i),m?&m->cv[i]:nullptr,
			k+(k>=2),T::specs[i].caption,1.f,left);
		if(k==0)link->x=static_cast<Caption*>(p.children.back());
		if(k==1){link->yKnob=knob;link->y=static_cast<Caption*>(p.children.back());}
	}
	p.addChild(link);
	link->step();
}
inline const std::vector<std::string> sdfFitModes{"Fit Off","Fit X","Fit Y","Fit X&Y"};
struct DistanceField : VideoSynthControls<53,18,3,18,11,45,2> {
	enum { INPUT_COUNT = 2, FINAL=46 };
	enum { TYPE = AFTER_FORMAT, SECOND, OP, LINK_A=51, LINK_B, B_SPIN, LINK_OUT=61, FIT, PARAMS };
	inline static constexpr const char* title="Distance Field";
	inline static constexpr Pass pass=Pass::DistanceField;
	inline static constexpr int hp=72;
	inline static constexpr std::array specs{
		EffectControl{"SIZE", "Size", 0.f, 3.f, .72f, "%", 100.f},
		EffectControl{"ASPECT", "Aspect", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"SOFT", "Edge softness", 0.f, 1.f, .06f, "%", 100.f},
		EffectControl{"SIDES", "Sides or petals", 3.f, 12.f, 5.f},
		EffectControl{"A ROTATE", "A rotation", -180.f, 180.f, 0.f, "°"},
		EffectControl{"A SPIN", "A spin", -1.f, 1.f, 0.f, " Hz"},
		EffectControl{"A POS X", "A horizontal position", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"A POS Y", "A vertical position", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"RINGS", "Ring count", 1.f, 40.f, 6.f},
		EffectControl{"ROUND","Corner rounding",0,1,0},
		EffectControl{"SHELL","Shell width",0,1,0},
		EffectControl{"INNER","Inner feather",0,1,0},
		EffectControl{"OUTER","Outer feather",0,1,0},
		EffectControl{"MORPH","Shape morph",0,1,0},
		EffectControl{"B SIZE","B scale",0,3,.65f},
		EffectControl{"B POS X","B horizontal position",-1,1,.12f},
		EffectControl{"B POS Y","B vertical position",-1,1,0},
		EffectControl{"SMOOTH","Boolean smoothing",0,1,.2f},
		EffectControl{"EXPAND","Expansion",-1,1,0.0f},
		EffectControl{"BEVEL","Bevel width",0,1,0.0f},
		EffectControl{"REPEAT X","Horizontal repetitions",1,16,1.0f},
		EffectControl{"REPEAT Y","Vertical repetitions",1,16,1.0f},
		EffectControl{"POLAR","Polar repetitions",1,24,1.0f},
		EffectControl{"SHEAR","Horizontal shear",-2,2,0.0f},
		EffectControl{"TWIST","Twist in turns",-2,2,0.0f},
		EffectControl{"B ROTATE","B rotation",-180,180,0.0f},
		EffectControl{"A P0 X","A point 0 X",-2,2,-0.85f},
		EffectControl{"A P0 Y","A point 0 Y",-2,2,-0.45f},
		EffectControl{"A P1 X","A point 1 X",-2,2,0.85f},
		EffectControl{"A P1 Y","A point 1 Y",-2,2,-0.45f},
		EffectControl{"A P2 X","A point 2 X",-2,2,0.0f},
		EffectControl{"A P2 Y","A point 2 Y",-2,2,0.95f},
		EffectControl{"A WIDTH","A shape width",0,1,0.36f},
		EffectControl{"A BEND","A shape bend",0,1,0.64f},
		EffectControl{"B P0 X","B point 0 X",-2,2,-0.85f},
		EffectControl{"B P0 Y","B point 0 Y",-2,2,-0.45f},
		EffectControl{"B P1 X","B point 1 X",-2,2,0.85f},
		EffectControl{"B P1 Y","B point 1 Y",-2,2,-0.45f},
		EffectControl{"B P2 X","B point 2 X",-2,2,0.0f},
		EffectControl{"B P2 Y","B point 2 Y",-2,2,0.95f},
		EffectControl{"B WIDTH","B shape width",0,1,0.36f},
		EffectControl{"B BEND","B shape bend",0,1,0.64f},
		EffectControl{"A SIZE Y","A vertical scale",0,3,.72f,"%",100},
		EffectControl{"B SIZE Y","B vertical scale",0,3,.65f,"%",100},
		EffectControl{"B SIDES","B sides",3,12,5},
		EffectControl{"B SPIN","B spin",-1,1,0," Hz"},
		finalTransform[0],finalTransform[1],finalTransform[2],finalTransform[3],
		finalTransform[4],finalTransform[5],finalTransform[6]
	};
	inline static constexpr std::array<const char*,INPUT_COUNT> inputLabels{"X","Y"};
	inline static constexpr std::array<const char*,4> outputLabels{"KEY","GRAD","RINGS","DIST"};
	inline static const std::vector<std::string> TYPEChoices{"Circle", "Diamond", "Square", "Polygon", "Star", "Flower", "Cross", "Superellipse", "Capsule", "Heart", "Spiral", "Gear", "Arc", "Sector", "Ring", "Rounded Rectangle", "Triangle", "Trapezoid", "Segment", "Tapered Line", "Wave", "Vesica", "Crescent", "Egg", "Horseshoe", "Arch", "Arrow", "Fish Scale", "Octagon Dot", "Bezier", "Metaballs", "Supershape", "Rose", "Hypotrochoid", "Drop", "Blob", "Rounded Star"};
	inline static const std::vector<std::string> &SECONDChoices=TYPEChoices;
	inline static const std::vector<std::string> OPChoices{"Morph", "Union", "Intersection", "Subtract", "XOR", "Smooth union","Smooth subtract","Smooth intersection"};
	DistanceField() : VideoSynthControls(specs,PARAMS,INPUT_COUNT,outputLabels.size(),(1ull<<4)|(1ull<<25)|(1ull<<50),(1ull<<44)|(1u<<3)|(1u<<8)|(7u<<20)) {
		configureFields(~((1ull<<5)|(1ull<<45)));
		configInput(0,"Horizontal coordinate video");
		configInput(1,"Vertical coordinate video");
		configOutput(0,"Shape key");
		configOutput(1,"Shape gradient");
		configOutput(2,"Shape rings");
		configOutput(3,"Signed distance centered at 50%");
		configSwitch(LINK_OUT,0,1,1,"Link output axes",{"Independent","Linked"});
		configSwitch(FIT,0,3,0,"Fit combined contour",sdfFitModes);
		configSwitch(LINK_A,0,1,1,"Link A axes",{"Independent","Linked"});
		configSwitch(LINK_B,0,1,1,"Link B axes",{"Independent","Linked"});
		for(int i:{9,10,11,12,13,15,16,17,18,19}){
			auto* q=getParamQuantity(knobParam(i));
			q->unit="%";q->displayMultiplier=100;
		}
		getParamQuantity(knobParam(24))->unit="°";
		getParamQuantity(knobParam(24))->displayMultiplier=360;
		configSwitch(TYPE,0,36,0,"Shape A",TYPEChoices);
		configSwitch(SECOND,0,36,2,"Shape B",SECONDChoices);
		configSwitch(OP,0,7,0,"Combination",OPChoices);
	}
	double turns=0,turnsB=0;
	TimedValue<float> angle{0.f},angleB{0.f};
	void snapshotMotion(int64_t f) override {angle.sampleAt(f);angleB.sampleAt(f);}
	void processVideo(const ProcessArgs& args) override {
		if(!updateControls())return;
		const double dt=sampleControls.getDivision()*args.sampleTime;
		turnsB+=value(45)*dt;
		turnsB-=std::floor(turnsB);
		angleB.store(float(turnsB),std::memory_order_relaxed);
		turns+=value(5)*dt;
		turns-=std::floor(turns);
		angle.store(float(turns),std::memory_order_relaxed);
	}
	auto operation() {
		return pointwise::DistanceField{{}, choice(TYPE), choice(SECOND), choice(OP),
			angle.load(std::memory_order_relaxed) * 6.2831853f, angleB.load(std::memory_order_relaxed) * 6.2831853f};
	}
	SignalDraw settings(Size size){
		SignalDraw draw;
		draw.details[1]=angle.load(std::memory_order_relaxed)*6.2831853f;
		draw.details[2]=angleB.load(std::memory_order_relaxed)*6.2831853f;
		draw.options[1]=choice(SECOND);draw.options[2]=choice(OP);
		return draw;
	}
	struct Label {
		std::string text;
		const char* unit = "%";
		float scale = 100.f, offset = 0.f;
	};

	// Convert normalized shader parameters to their geometric values.
	// Lengths are percentages of the local unit radius.
	static Label labelFor(int kind, int slot) {
		if (slot == 8) {
			switch(kind) {
				case 3: return {"SIDES","",1};
				case 4: case 36: return {"POINTS","",1};
				case 5: case 32: return {"PETALS","",1};
				case 7: return {"EXPONENT","",1};
				case 10: return {"TURNS","",1};
				case 11: return {"TEETH","",1};
				case 20: return {"FREQ"," rad",1};
				case 31: return {"SYMMETRY","",1};
				case 33: case 35: return {"LOBES","",1};
			}
			return {};
		}
		if (slot < 6) {
			int i=slot/2;
			std::string axis=slot%2?" Y":" X";
			if(kind==16||kind==30)
				return {std::to_string(i+1)+axis,"%",kind==30?63.f:100.f};
			if((i<2 && (kind==18||kind==19||kind==26))||kind==29)
				return {std::string(i==0?"START":i==1?"END":"CTRL")+axis};
			return {};
		}
		bool w=slot==6;
		switch(kind) {
			case 12: case 13:
				if(!w)return {"ANGLE","°",360};
				return kind==12?Label{"STROKE","%",84,5}:Label{};
			case 14: return w?Label{"STROKE","%",84,5}:Label{};
			case 15: return w?Label{"CORNER","%",40}:Label{"HEIGHT","%",60,40};
			case 17: return w?Label{"TOP","%",90,10}:Label{"BOTTOM","%",95,25};
			case 18: case 29: return w?Label{"STROKE","%",84,5}:Label{};
			case 19: return w?Label{"START W","%",84,5}:Label{"END W","%",90,2};
			case 20: return w?Label{"STROKE","%",84*.55f/.65f,5*.55f/.65f}:Label{"AMP"};
			case 21: return w?Label{}:Label{"OVERLAP"};
			case 22: return w?Label{"CUT X","%",100,12}:Label{"CUT RAD","%",60,50};
			case 23: return w?Label{}:Label{"TAPER","%",-60,60};
			case 24: case 25:
				if(!w)return {"RADIUS","%",65,30};
				return kind==24?Label{"STROKE","%",84,5}:Label{};
			case 26: return w?Label{"SHAFT","%",84,5}:Label{"HEAD","%",70};
			case 27: return w?Label{"STROKE","%",50.4f,3}:Label{};
			case 28: return w?Label{"DOT RAD","%",60}:Label{};
			case 30: return w?Label{"RADIUS","%",50,23}:Label{"BLEND"};
			case 31: return w?Label{"POWER","",7,1}:Label{"EXPONENT","",4,.7f};
			case 32: return w?Label{"CORE","%",15}:Label{"PETAL","%",45,45};
			case 33: return w?Label{"STROKE","%",33.6f,2}:Label{"ORBIT","%",58};
			case 34: return w?Label{"TIP X","%",100,-36}:Label{"TIP Y","%",68,55};
			case 35: return w?Label{"AMOUNT"}:Label{"PHASE","°",343.77468f};
			case 36: return w?Label{"ROUND","%",20}:Label{"INNER","%",65,20};
		}
		return {};
	}
	void pack(SignalDraw& s) {
		VideoSynthControls::pack(s);
		packOutputScale(*this,s);
		// Copy the complete modulation route, including per-pixel fields.
		for(int j=0;j<2;j++) if(choice(LINK_A+j)){
			int x=j?14:0, y=42+j;
			s.parameters[y]=s.parameters[x];
			s.routing[y]=s.routing[x];
			s.source[y]=s.source[x];
		}
	}
	void paramsFromJson(json_t* root) override {
		VideoSynthControls::paramsFromJson(root);
		size_t i; json_t* item;
		json_array_foreach(root,i,item)
			if(json_integer_value(json_object_get(item,"id"))==knobParam(44))return;
		getParam(knobParam(44)).setValue(getParam(3).getValue());
	}
	struct Labels : widget::TransparentWidget {
		DistanceField* field=nullptr;
		std::array<Caption*,46> captions{};
		std::array<ParamWidget*,46> knobsUI{};
		int last[2]={-1,-1};
		void step() override {
			for(int j=0;j<2;j++){
				int kind=field?field->choice(j?SECOND:TYPE):j*2;
				bool link=!field||field->choice(LINK_A+j);
				int key=kind*2+int(link);
				if(last[j]==key)continue;
				last[j]=key;
				std::string prefix=j?"B ":"A ";
				auto apply=[&](int i,Label info){
					bool used=!info.text.empty();
					captions[i]->text=prefix+(used?info.text:"—");
					knobsUI[i]->setVisible(used);
					if(!field)return;
					auto* q=field->getParamQuantity(knobParam(i));
					q->name=prefix+(used?info.text:"UNUSED");
					q->unit=used?info.unit:"";
					q->displayMultiplier=info.scale;
					q->displayOffset=info.offset;
					field->getInputInfo(INPUT_COUNT+cvIndex(i))->name=q->name+" CV";
				};
				for(int k=0;k<8;k++)apply(26+j*8+k,labelFor(kind,k));
				apply(j?44:3,labelFor(kind,8));
				apply(j?14:0,{link?"SIZE XY":"SIZE X"});
				apply(42+j,{link?"Y = X":"SIZE Y"});
				knobsUI[42+j]->setVisible(!link);
			}
		}
	};
	static void toggleLink(DistanceField& m,int j){
		auto* group=new history::ComplexAction;
		group->name="link scale axes";
		auto set=[&](int id,float v){
			auto* change=new history::ParamChange;
			change->moduleId=m.id;change->paramId=id;
			change->oldValue=m.getParam(id).getValue();
			change->newValue=v;
			m.getParam(id).setValue(v);
			group->push(change);
		};
		bool linked=m.choice(LINK_A+j);
		if(linked && !m.cv[42+j].locked.load())
			set(knobParam(42+j),m.getParam(knobParam(j?14:0)).getValue());
		set(LINK_A+j,linked?0.f:1.f);
		APP->history->push(group);
	}
	template<class PanelType> static void menus(PanelType& p,DistanceField* m){
		auto* labels=new Labels;
		labels->field=m;
		constexpr int grid[6][8]={
			{0,42,-1,6,7,4,5,3},{32,33,26,27,28,29,30,31},
			{14,43,-1,15,16,25,45,44},{40,41,34,35,36,37,38,39},
			{1,20,21,22,23,24,13,17},{2,9,10,11,12,18,19,8}
		};
		const char* titles[]={"TRANSFORM A","SHAPE A","TRANSFORM B","SHAPE B","SPACE / MIX","EDGE / OUTPUT"};
		for(int c=0;c<6;c++){
			float left=154.f*c;
			p.controlBank(12+left,134,8,titles[c]);
			for(int row=0;row<8;row++){
				int i=grid[c][row];
				if(i<0)continue;
				labels->knobsUI[i]=p.cvRow(m,knobParam(i),INPUT_COUNT+cvIndex(i),m?&m->cv[i]:nullptr,row,specs[i].caption,1.f,left);
				labels->captions[i]=static_cast<Caption*>(p.children.back());
			}
		}
		for(int j=0;j<2;j++){
			auto* b=createWidget<BlendStripButton>(Vec(23+308*j,119));
			b->box.size=Vec(112,18);
			b->text=j?"LINK B XY":"LINK A XY";
			b->glow=true;
			b->lit=[m,j]{return !m||m->choice(LINK_A+j);};
			b->fire=[m,j]{if(m)toggleLink(*m,j);};
			p.addChild(b);
		}
		outputControls(p,m,924,134);
		p.addChild(labels);
		labels->step();
		auto menu=[&](float x,float y,int id,const std::vector<std::string>& choices,const char* prefix){
			selectionButton(p,Vec(x,y),Vec(234,23),[m,id,&choices,prefix]{
				return std::string(prefix)+choices[m?m->choice(id):int(id==SECOND)*2];
			},[m,id,&choices]{if(m)parameterMenu(m,id,choices);});
		};
		menu(226,286,TYPE,TYPEChoices,"A ");
		menu(468,286,SECOND,SECONDChoices,"B ");
		menu(226,316,OP,OPChoices,"");
		menu(468,316,FIT,sdfFitModes,"");
		selectionButton(p,Vec(710,301),Vec(212,23),[m]{
			auto project=currentProjectFormat();
			if(project.master>=0)return "Master  "+sizeLabel(project.size);
			int mode=m?m->resolutionMode():0;
			return std::string(mode==freeMode?"Free":presets[mode].ratio)+"  "+sizeLabel(m?m->resolution():presets[0].size);
		},[m]{if(m&&currentProjectFormat().master<0)openResolutions(m);});
	}
};
struct Coordinates : VideoSynthControls<10> {
	enum { INPUT_COUNT = 0 };
	enum { TYPE = AFTER_FORMAT, EDGE, PARAMS };
	inline static constexpr const char* title="Coordinates";
	inline static constexpr Pass pass=Pass::Coordinates;
	inline static constexpr int hp=36;
	inline static constexpr std::array specs{
		EffectControl{"X OFFSET", "Horizontal offset", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"Y OFFSET", "Vertical offset", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"ROTATE", "Rotation", -180.f, 180.f, 0.f, "°"},
		EffectControl{"SCALE", "Scale", .1f, 10.f, 1.f, "×"},
		EffectControl{"REPEAT X","Horizontal repeats",1,32,1},
		EffectControl{"REPEAT Y","Vertical repeats",1,32,1},
		EffectControl{"SECTORS","Kaleidoscope sectors",1,32,6},
		EffectControl{"TILT X","Horizontal perspective",-1,1,0},
		EffectControl{"TILT Y","Vertical perspective",-1,1,0},
		EffectControl{"LOG","Logarithmic strength",0,32,5},
	};
	inline static constexpr std::array<const char*,INPUT_COUNT> inputLabels{};
	inline static constexpr std::array<const char*,4> outputLabels{"X","Y","RAD","ANG"};
	inline static const std::vector<std::string> TYPEChoices{"Cartesian", "Polar", "Log polar", "Log Cartesian", "Kaleidoscope"};
	inline static const std::vector<std::string> EDGEChoices{"Clamp", "Repeat", "Mirror"};
	Coordinates() : VideoSynthControls(specs,PARAMS,INPUT_COUNT,outputLabels.size(),1u<<2,1u<<6) {
		configureFields(~0u);
		configOutput(0,"Horizontal");
		configOutput(1,"Vertical");
		configOutput(2,"Radial");
		configOutput(3,"Angle");
		configSwitch(TYPE,0,4,0,"Coordinate space",TYPEChoices);
		configSwitch(EDGE,0,2,0,"Edge mode",EDGEChoices);
	}

	void processVideo(const ProcessArgs& args) override {
		if(!updateControls())return;

	}
	auto operation() {
		using Op = pointwise::Coordinates;
		return Op{{}, Op::Space(choice(TYPE)), Op::Edge(choice(EDGE))};
	}
	SignalDraw settings(Size size){
		SignalDraw draw;
		draw.options[1]=choice(EDGE);
		return draw;
	}
	template<class PanelType> static void menus(PanelType& p,Coordinates* m){
		p.selector(m,TYPE,TYPEChoices,0,2,"");
		p.selector(m,EDGE,EDGEChoices,1,2,"");
	}
};
struct InterferenceField : VideoSynthControls<14> {
	enum { INPUT_COUNT = 2 };
	enum { TYPE = AFTER_FORMAT, A, B, COMBINE, PARAMS };
	inline static constexpr const char* title="Interference Field";
	inline static constexpr Pass pass=Pass::InterferenceField;
	inline static constexpr int hp=36;
	inline static constexpr std::array specs{
		EffectControl{"FREQ A", "Frequency A", 4.f, 200.f, 48.f, " / height"},
		EffectControl{"DISTANCE", "Distance between centers", 0.f, .5f, .075f, " heights"},
		EffectControl{"ORBIT", "Orbit speed", -1.f, 1.f, .09f, " Hz"},
		EffectControl{"DETUNE", "Second ring density offset", -.5f, .5f, .03f, "%", 100.f},
		EffectControl{"PHASE", "Second ring phase", 0.f, 1.f, 0.f, "°", 360.f},
		EffectControl{"FREQ B","Frequency B",.25f,200,48},
		EffectControl{"PHASE A","First phase",0,1,0},
		EffectControl{"ANGLE A","First angle",-180,180,0},
		EffectControl{"ANGLE B","Second angle",-180,180,0},
		EffectControl{"RGB","Channel phase spread",0,1,0},
		EffectControl{"SIDES","Polygon sides",3,16,6},
		EffectControl{"SPIRAL","Spiral turns",-12,12,2},
		EffectControl{"RATE A","Travel A",-4,4,0},
		EffectControl{"RATE B","Travel B",-4,4,0},
	};
	inline static constexpr std::array<const char*,INPUT_COUNT> inputLabels{"OFF X","OFF Y"};
	inline static constexpr std::array<const char*,4> outputLabels{"OUT","A","B","BEAT"};
	inline static const std::vector<std::string> TYPEChoices{"Soft", "Sharp"};
	inline static const std::vector<std::string> AChoices{"Ring", "Linear", "Spiral", "Polygon", "Hyperbolic"};
	inline static const std::vector<std::string> BChoices{"Ring", "Linear", "Spiral", "Polygon", "Hyperbolic"};
	inline static const std::vector<std::string> COMBINEChoices{"Multiply", "Add", "Subtract"};
	InterferenceField() : VideoSynthControls(specs,PARAMS,INPUT_COUNT,outputLabels.size(),(1u<<4)|(1u<<6),1u<<10) {
		configureFields(~((1u<<2)|(3u<<12)));
		configInput(0,"Horizontal offset video");
		configInput(1,"Vertical offset video");
		configOutput(0,"Interference");
		configOutput(1,"First field");
		configOutput(2,"Second field");
		configOutput(3,"Difference phase envelope");
		configSwitch(TYPE,0,1,0,"Profile",TYPEChoices);
		configSwitch(A,0,4,0,"Field A",AChoices);
		configSwitch(B,0,4,0,"Field B",BChoices);
		configSwitch(COMBINE,0,2,0,"Combine",COMBINEChoices);
	}
	double phases[3]{};
	TimedValue<float> angles[3];
	void snapshotMotion(int64_t f) override {for(auto& a:angles)a.sampleAt(f);}
	void processVideo(const ProcessArgs& args) override {
		if(!updateControls())return;
		for(int i=0;i<3;i++){
			phases[i]+=value(i?11+i:2)*args.sampleTime*sampleControls.getDivision();
			phases[i]-=floor(phases[i]);angles[i].store(float(phases[i]),std::memory_order_relaxed);
		}
	}
	auto operation() {
		using Op = pointwise::Interference;
		return Op{{}, choice(TYPE) != 0, Op::Field(choice(A)), Op::Field(choice(B)), Op::Combine(choice(COMBINE)),
			angles[0].load(std::memory_order_relaxed), angles[1].load(std::memory_order_relaxed),
			angles[2].load(std::memory_order_relaxed)};
	}
	SignalDraw settings(Size size){
		SignalDraw draw;
		draw.options={0,choice(A),choice(B),choice(COMBINE)};
		for(int i=0;i<3;i++)draw.details[i]=angles[i].load(std::memory_order_relaxed);
		return draw;
	}
	template<class PanelType> static void menus(PanelType& p,InterferenceField* m){
		p.selector(m,TYPE,TYPEChoices,0,4,"");
		p.selector(m,A,AChoices,1,4,"A ");
		p.selector(m,B,BChoices,2,4,"B ");
		p.selector(m,COMBINE,COMBINEChoices,3,4,"");
	}
};
struct Noise : VideoSynthControls<18> {
	enum { INPUT_COUNT = 2 };
	enum { TYPE = AFTER_FORMAT, TILE, PARAMS };
	inline static constexpr const char* title="Noise";
	inline static constexpr Pass pass=Pass::Noise;
	inline static constexpr int hp=36;
	inline static constexpr std::array specs{
		EffectControl{"FREQ", "Spatial frequency", .5f, 128.f, 12.f, " / height"},
		EffectControl{"OCTAVES", "Octave count", 1.f, 8.f, 4.f},
		EffectControl{"RATE", "Animation rate", 0.f, 2.f, .35f, " Hz"},
		EffectControl{"STRETCH", "Anisotropy", -1.f, 1.f, 0.f, "%", 100.f},
		EffectControl{"CONTRAST", "Contrast", 0.f, 2.f, 1.f, "×"},
		EffectControl{"WARP", "Displacement strength", 0.f, 2.f, .4f, "×"},
		EffectControl{"SCROLL", "Vertical scroll", -2.f, 2.f, 0.f, " heights/s"},
		EffectControl{"SEED", "Seed", 0.f, 999.f, 0.f},
		EffectControl{"ROTATE", "Rotation", -180.f, 180.f, 0.f, "°"},
		EffectControl{"LACUNARITY", "Octave frequency ratio", 1.f, 4.f, 2.f, "×"},
		EffectControl{"ROUGHNESS", "Octave amplitude ratio", 0.f, 1.f, .5f, "%", 100.f},
		EffectControl{"DISTORT", "Distortion", 0.f, 8.f, 0.f},
		EffectControl{"DETAIL SCALE", "Distortion frequency", .01f, 4.f, .25f, "×"},
		EffectControl{"PHASE", "Phase offset", 0.f, 1.f, 0.f, "°", 360.f},
		EffectControl{"DOMAIN","Domain warp",0,4,0},
		EffectControl{"LOOP","Loop duration",0,60,0," s"},
		EffectControl{"GABOR","Gabor frequency",.25f,8,2},
		EffectControl{"GAIN","Fractal gain",0,2,1},
	};
	inline static constexpr std::array<const char*,INPUT_COUNT> inputLabels{"WARP X","WARP Y"};
	inline static constexpr std::array<const char*,2> outputLabels{"OUT","COLOR"};
	inline static const std::vector<std::string> TYPEChoices{"Value Noise", "Fractal (fBm)", "Ridged fBm", "Voronoi", "White Noise", "Banded Noise", "Gradient Noise", "Turbulence", "Voronoi Edges", "Bands · Sine", "Bands · Saw", "Bands · Triangle", "Rings · Sine", "Rings · Saw", "Rings · Triangle", "Simplex", "Gabor", "Curl", "Hybrid fBm", "Multifractal", "Billow"};
	inline static const std::vector<std::string> TILEChoices{"Open", "Tile XY"};
	Noise() : VideoSynthControls(specs,PARAMS,INPUT_COUNT,outputLabels.size(),1u<<8,(1u<<1)|(1u<<7)) {
		configureFields(~((1u<<2)|(1u<<6)|(1u<<15)));
		configInput(0,"Horizontal warp video");
		configInput(1,"Vertical warp video");
		configOutput(0,"Grayscale noise");
		configOutput(1,"Independent color channels");
		configSwitch(TYPE,0,20,1,"Noise type",TYPEChoices);
		configSwitch(TILE,0,1,0,"Tiling",TILEChoices);
	}
	double time=0,scroll=0,cycle=0;
	TimedValue<double> t{0.},y{0.},loop{0.};
	void snapshotMotion(int64_t f) override {t.sampleAt(f);y.sampleAt(f);loop.sampleAt(f);}
	void processVideo(const ProcessArgs& args) override {
		if(!updateControls())return;
		double dt=args.sampleTime*sampleControls.getDivision();
		time=fmod(time+dt*value(2),512.);
		scroll=fmod(scroll+dt*value(6),512.);
		cycle=value(15)>0?fmod(cycle+dt/std::max(.01f,value(15)),1.):0.;
		t.store(time,std::memory_order_relaxed);y.store(scroll,std::memory_order_relaxed);loop.store(cycle,std::memory_order_relaxed);
	}
	auto operation() {
		const double u = loop.load(std::memory_order_relaxed) * 6.28318530718;
		const float period = value(15);
		const double motion = period > 0 ? period * sin(u) / 6.28318530718 : 0;
		return pointwise::Noise{{}, choice(TYPE), choice(TILE) != 0,
			float(period > 0 ? motion * value(2) : t.load(std::memory_order_relaxed)),
			float(period > 0 ? period * (1 - cos(u)) * value(2) / 6.28318530718 : 0),
			float(period > 0 ? motion * value(6) : y.load(std::memory_order_relaxed))};
	}
	SignalDraw settings(Size size){
		SignalDraw draw;
		double u=loop.load(std::memory_order_relaxed)*6.28318530718;
		double motion=value(15)>0?value(15)*sin(u)/6.28318530718:0;
		draw.details={float(value(15)>0?motion*value(2):t.load(std::memory_order_relaxed)),float(value(15)>0?value(15)*(1-cos(u))*value(2)/6.28318530718:0),float(value(15)>0?motion*value(6):y.load(std::memory_order_relaxed)),0};
		draw.options[2]=choice(TILE);
		return draw;
	}
	template<class PanelType> static void menus(PanelType& p,Noise* m){
		p.selector(m,TYPE,TYPEChoices,0,2,"");
		p.selector(m,TILE,TILEChoices,1,2,"");
	}
};
struct ColorSynth : VideoSynthControls<16> {
	enum { INPUT_COUNT = 7 };
	enum { TYPE = AFTER_FORMAT, MAP0, MAP1, MAP2, MAP3, PARAMS };
	inline static constexpr const char* title="Color Synth";
	inline static constexpr Pass pass=Pass::ColorSynth;
	inline static constexpr int hp=36;
	inline static constexpr std::array specs{
		
		EffectControl{"C1","Channel 1",0,1,0},
		EffectControl{"C2","Channel 2",0,1,1},
		EffectControl{"C3","Channel 3",0,1,1},
		EffectControl{"ALPHA","Opacity",0,1,1},
		EffectControl{"SHIFT","Hue shift",-.5f,.5f,0},
		EffectControl{"RANGE","Hue range",0,1,1},
		EffectControl{"GLITCH","Hue glitch",-1,1,0},
		EffectControl{"SPIN","Hue spin",-1,1,0},
		EffectControl{"GAMMA 1","Gamma 1",.1f,5,1},
		EffectControl{"GAMMA 2","Gamma 2",.1f,5,1},
		EffectControl{"GAMMA 3","Gamma 3",.1f,5,1},
		EffectControl{"GAMMA A","Gamma alpha",.1f,5,1},
		EffectControl{"STEPS 1","Levels 1",1,64,1},
		EffectControl{"STEPS 2","Levels 2",1,64,1},
		EffectControl{"STEPS 3","Levels 3",1,64,1},
		EffectControl{"STEPS A","Levels alpha",1,64,1},
	};
	inline static constexpr std::array<const char*,INPUT_COUNT> inputLabels{"1","2","3","A","BACK","H MOD","COLOR"};
	inline static constexpr std::array<const char*,3> outputLabels{"OUT","SYNTH","ALPHA"};
	inline static const std::vector<std::string> TYPEChoices{"HSV", "HSL", "RGB", "Lab"};
	inline static const std::vector<std::string> MAP0Choices{"1", "2", "3", "A", "Red", "Green", "Blue", "Alpha", "–1", "–2", "–3", "–A", "–Red", "–Green", "–Blue", "–Alpha"};
	inline static const std::vector<std::string> MAP1Choices{"1", "2", "3", "A", "Red", "Green", "Blue", "Alpha", "–1", "–2", "–3", "–A", "–Red", "–Green", "–Blue", "–Alpha"};
	inline static const std::vector<std::string> MAP2Choices{"1", "2", "3", "A", "Red", "Green", "Blue", "Alpha", "–1", "–2", "–3", "–A", "–Red", "–Green", "–Blue", "–Alpha"};
	inline static const std::vector<std::string> MAP3Choices{"1", "2", "3", "A", "Red", "Green", "Blue", "Alpha", "–1", "–2", "–3", "–A", "–Red", "–Green", "–Blue", "–Alpha"};
	ColorSynth() : VideoSynthControls(specs,PARAMS,INPUT_COUNT,outputLabels.size(),1u<<4,15u<<12) {
		configureFields(~(1u<<7));
		configInput(0,"Channel one video");
		configInput(1,"Channel two video");
		configInput(2,"Channel three video");
		configInput(3,"Opacity video");
		configInput(4,"Background video");
		configInput(5,"Hue shift video");
		configInput(6,"RGBA Color Source video");
		configOutput(0,"RGBA with background");
		configOutput(1,"Opaque synthesis");
		configOutput(2,"Alpha matte");
		configSwitch(TYPE,0,3,0,"Color model",TYPEChoices);
		configSwitch(MAP0,0,15,0,"Channel 1 routing",MAP0Choices);
		configSwitch(MAP1,0,15,1,"Channel 2 routing",MAP1Choices);
		configSwitch(MAP2,0,15,2,"Channel 3 routing",MAP2Choices);
		configSwitch(MAP3,0,15,3,"Channel 4 routing",MAP3Choices);
	}
	double turns=0;
	TimedValue<float> angle{0.f};
	void snapshotMotion(int64_t f) override {angle.sampleAt(f);}
	void processVideo(const ProcessArgs& args) override {
		if(!updateControls())return;
		turns+=value(7)*sampleControls.getDivision()*args.sampleTime;
		turns-=std::floor(turns);
		angle.store(float(turns),std::memory_order_relaxed);
	}
	auto operation() {
		return pointwise::ColorSynth{pointwise::ColorSynth::Model(choice(TYPE)),
			choice(MAP0), choice(MAP1), choice(MAP2), choice(MAP3), angle.load(std::memory_order_relaxed)};
	}
	SignalDraw settings(Size size){
		SignalDraw draw;
		draw.details[3]=angle.load(std::memory_order_relaxed);
		draw.controls={float(choice(MAP0)),float(choice(MAP1)),float(choice(MAP2)),float(choice(MAP3))};
		return draw;
	}
	template<class PanelType> static void menus(PanelType& p,ColorSynth* m){
		p.selector(m,TYPE,TYPEChoices,0,5,"");
		p.selector(m,MAP0,MAP0Choices,1,5,"1 ← ");
		p.selector(m,MAP1,MAP1Choices,2,5,"2 ← ");
		p.selector(m,MAP2,MAP2Choices,3,5,"3 ← ");
		p.selector(m,MAP3,MAP3Choices,4,5,"A ← ");
	}
};

struct SdfBoolean : VideoSynthControls<20,20,4> {
	enum { INPUT_COUNT=4, FINAL=13, TYPE=AFTER_FORMAT, OP_C, OP_D, LINK_OUT, FIT, PARAMS };
	inline static constexpr const char* title="SDF Boolean";
	inline static constexpr Pass pass=Pass::SdfBoolean;
	inline static constexpr int hp=36;
	inline static constexpr std::array specs{
		EffectControl{"B SMOOTH","B smoothing",0,1,.1f,"%",100},
		EffectControl{"B MORPH","B morph",0,1,.5f,"%",100},
		EffectControl{"C SMOOTH","C smoothing",0,1,.1f,"%",100},
		EffectControl{"C MORPH","C morph",0,1,.5f,"%",100},
		EffectControl{"D SMOOTH","D smoothing",0,1,.1f,"%",100},
		EffectControl{"D MORPH","D morph",0,1,.5f,"%",100},
		EffectControl{"EXPAND","Expansion",-1,1,0,"%",100},
		EffectControl{"SHELL","Shell width",0,1,0,"%",100},
		EffectControl{"SOFT","Edge softness",0,1,.06f,"%",100},
		EffectControl{"INNER","Inner feather",0,1,0,"%",100},
		EffectControl{"OUTER","Outer feather",0,1,0,"%",100},
		EffectControl{"BEVEL","Bevel width",0,1,0,"%",100},
		EffectControl{"RINGS","Ring count",1,40,6},
		finalTransform[0],finalTransform[1],finalTransform[2],finalTransform[3],
		finalTransform[4],finalTransform[5],finalTransform[6]
	};
	inline static constexpr std::array<const char*,4> inputLabels{"A","B","C","D"};
	inline static constexpr auto outputLabels=DistanceField::outputLabels;
	SdfBoolean():VideoSynthControls(specs,PARAMS,INPUT_COUNT,4,1ull<<17,1ull<<12){
		for(int i=0;i<4;i++){
			configInput(i,std::string("Signed distance ")+inputLabels[i]);
			configOutput(i,outputLabels[i]);
			if(i)configSwitch(TYPE+i-1,0,7,1,std::string("Combine ")+inputLabels[i],DistanceField::OPChoices);
		}
		configSwitch(FIT,0,3,0,"Fit combined contour",sdfFitModes);
		configSwitch(LINK_OUT,0,1,1,"Link output axes",{"Independent","Linked"});
	}
	void processVideo(const ProcessArgs&) override {updateControls();}
	void pack(SignalDraw& s){
		VideoSynthControls::pack(s);
		packOutputScale(*this,s);
	}
	auto operation() {
		return pointwise::SdfBoolean{{}, choice(TYPE), choice(OP_C), choice(OP_D)};
	}
	SignalDraw settings(Size){
		SignalDraw draw;
		draw.options[1]=choice(TYPE);
		draw.options[2]=choice(OP_C);
		draw.options[3]=choice(OP_D);
		return draw;
	}
	template<class PanelType> static void menus(PanelType& p,SdfBoolean* m){
		p.controlBank(12,156,6,"COMBINE");
		p.controlBank(192,156,7,"EDGE / OUTPUT");
		for(int i=0;i<FINAL;i++)
			p.cvRow(m,i,INPUT_COUNT+i,m?&m->cv[i]:nullptr,i<6?i:i-6,specs[i].caption,1.f,i<6?0:180);
		outputControls(p,m,360,156);
		selectionButton(p,Vec(12,224),Vec(156,23),[m]{return sdfFitModes[m?m->choice(FIT):0];},
			[m]{if(m)parameterMenu(m,FIT,sdfFitModes);});
		// Keep the last column clear for the pivot controls.
		for(int i=0;i<3;i++){
			const int id=TYPE+i;
			selectionButton(p,Vec(12.f+116.f*i,254),Vec(110,23),[m,id,i]{
				return std::string(i==0?"B  ":i==1?"C  ":"D  ")+DistanceField::OPChoices[m?m->choice(id):0];
			},[m,id]{if(m)parameterMenu(m,id,DistanceField::OPChoices);});
		}
	}
};

template <typename Generator>
struct VideoGeneratorState : SynthState<Generator> {
	static constexpr int outputCount = Generator::outputLabels.size();
	std::array<Texture, Generator::INPUT_COUNT> inputs{};
	SignalDraw drawSettings;
	OptionalCacheTarget seedGrid;
	std::array<float, 3> gridKey{};
	Frame status;
	double preparedAt = std::numeric_limits<double>::quiet_NaN();
	int type = 0;

	// One grid for both outlets. All three channels store the hashes at the
	// current and next integer time, so fractional motion needs no new draw.
	void prepareSeedGrid(const RenderContext& context) {
		bool eligible = !pointwise::useReference && GLEW_VERSION_3_0 && !status.error
			&& (type == 3 || type == 8);
		for (auto field : drawSettings.fields)
			if (field.id) eligible = false;
		if (!eligible) {
			seedGrid.release();
			return;
		}

		const auto& params = drawSettings.parameters;
		const float row = std::floor(drawSettings.details[2] * params[0][0]
			* std::exp2(-2.f * params[3][0]));
		const std::array<float, 3> key{row, params[7][0],
			std::floor(drawSettings.details[0] + params[13][0])};
		drawSettings.details[3] = row;
		if (!seedGrid.texture.id || key != gridKey) {
			if (!seedGrid.resize({192,64}, GL_RGBA32F)) return;
			glBindFramebuffer(GL_FRAMEBUFFER, seedGrid.fbo);
			glViewport(0,0,192,64);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, seedGrid.texture.id);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			drawSettings.options[3] = 1;
			context.program.draw(Pass::Noise, this->currentSize, {}, {}, -1,
				0.f, 0.f, 0.f, 0.f, {}, {}, nullptr, &drawSettings);
			gridKey = key;
		}
		drawSettings.options[3] = 2;
		drawSettings.auxiliary[0] = seedGrid.texture;
	}

	static constexpr bool isSdf=std::is_same<Generator,DistanceField>::value||std::is_same<Generator,SdfBoolean>::value;
	// Keep the measurement on the GPU. The four outputs reuse one reduction per frame.
	std::vector<std::unique_ptr<RenderTarget>> fitLevels;
	Frame measureContour(const RenderContext& context){
		// Bounds use alpha for max Y. Mixing with the previous frame corrupts it.
		ScopedGlState state;
		Size sz=this->currentSize;
		Texture previous;
		for(int level=0;;level++){
			if(level==int(fitLevels.size()))fitLevels.emplace_back(new RenderTarget);
			auto& target=*fitLevels[level];
			if(!target.resize(sz,GL_RGBA16))return {{},"Cannot allocate contour bounds"};
			glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
			glViewport(0,0,sz.width,sz.height);
			if(level==0){
				drawSettings.options[0]=4;
				context.program.draw(Generator::pass,sz,inputs[0],inputs[1],type,0,0,0,0,
					inputs.size()>2?inputs[2]:Texture{},inputs.size()>3?inputs[3]:Texture{},nullptr,&drawSettings);
			}else{
				context.program.draw(Pass::SdfBounds,sz,previous,{},level==1?0:1,
					float(previous.size.width),float(previous.size.height));
				if(sz.width==1&&sz.height==1)return {target.texture,nullptr};
			}
			previous=target.texture;
			sz={(sz.width+7)/8,(sz.height+7)/8};
		}
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (this->readingInputs)
			return {{}, "Cable loop. Use Feedback for frame history."};
		auto& generator = *static_cast<Generator*>(this->module);
		if (generator.isBypassed())
			return {};
		if (preparedAt != context.time) {
			preparedAt = context.time;
			status = this->readInputs(context, generator.resolution(), inputs.data(), inputs.size());
			if (!status.error) {
				if (pointwise::useReference) {
					type = generator.choice(Generator::TYPE);
					drawSettings = generator.settings(this->currentSize);
				} else {
					drawSettings = {};
					type = pointwise::configure(drawSettings, generator.operation());
				}
				status=this->fieldFor(generator,drawSettings,context);
				if constexpr (std::is_same_v<Generator, Noise>)
					prepareSeedGrid(context);
				if constexpr(isSdf){
					int fit=generator.choice(Generator::FIT);
					if(!status.error&&fit){
						drawSettings.values[3]=float(fit);
						auto bounds=measureContour(context);
						if(bounds.error)status=bounds;
						else drawSettings.auxiliary[0]=bounds.texture;
					}else fitLevels.clear();
				}
				for(size_t i=4;i<inputs.size();i++)drawSettings.auxiliary[i-4]=inputs[i];
			}
		}
		if (status.error)
			return status;
		const Size size = this->currentSize;
		auto& target = this->targets[output];
		using Operation = decltype(generator.operation());
		if (!target.resize(size, pointwise::useReference ? GL_RGBA16 : pointwise::format<Operation>()))
			return {{}, "Could not allocate generator frame"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		drawSettings.options[0] = output;
		const auto& controls = drawSettings.controls;
		context.program.draw(Generator::pass, size, inputs.size()?inputs[0]:Texture{}, inputs.size()>1?inputs[1]:Texture{}, type,
			controls[0], controls[1], controls[2], controls[3], inputs.size()>2?inputs[2]:Texture{}, inputs.size()>3?inputs[3]:Texture{}, nullptr, &drawSettings);
		return {target.texture, nullptr};
	}

	void releaseState() override {
		preparedAt = std::numeric_limits<double>::quiet_NaN();
		fitLevels.clear();
		seedGrid.release();
	}
};

template <typename Generator>
struct VideoGeneratorPanel : EvaluationPanel<VideoSynthPanel<Generator>, VideoGeneratorState<Generator>> {
	using Adapter = EvaluationPanel<VideoSynthPanel<Generator>, VideoGeneratorState<Generator>>;
	static constexpr bool isSdf = VideoGeneratorState<Generator>::isSdf;
	explicit VideoGeneratorPanel(Generator* generator) : Adapter(generator, Generator::title,Generator::hp,0,isSdf) {
		Generator::menus(*this,generator);
		this->inputSection(Generator::INPUT_COUNT+4);
		this->fieldPorts(generator,Generator::fieldIndex(Generator::INPUT_COUNT),Generator::INPUT_COUNT);
		for (size_t i = 0; i < Generator::inputLabels.size(); ++i) {
			auto* port = this->videoIn(i, i, Generator::inputLabels[i]);
			if constexpr (std::is_same_v<Generator, SdfBoolean>)
				port->kind = VideoKind::Distance;
			if constexpr (std::is_same_v<Generator, ColorSynth>)
				if (i < 4) port->kind = VideoKind::Channel;
		}
		this->outputSection(Generator::outputLabels.size());
		for (size_t i = 0; i < Generator::outputLabels.size(); ++i) {
			auto kind = VideoKind::Image;
			if constexpr (isSdf) {
				if (i == 0) kind = VideoKind::Mask;
				if (i == 3) kind = VideoKind::Distance;
			}
			if constexpr (std::is_same_v<Generator, ColorSynth>)
				if (i == 2) kind = VideoKind::Channel;
			this->videoOutput(i, i, Generator::outputLabels.size(), Generator::outputLabels[i], kind);
		}
	}
};

} // namespace video

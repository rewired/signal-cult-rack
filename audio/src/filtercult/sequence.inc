    CvFrame messages[2];
    std::atomic<int> length{0}, cursor{0}, jump{-1};
    std::atomic<bool> running{false};
    std::atomic<float> auxCv[4]{};
    std::atomic<bool> plugged[4]{};
    std::atomic<int> fallback{Smooth};
    std::string listName="Changing Textures", listTags;
    sc::SchmittGate stepGate,rstTrigger;
    Channel alternate[32];
    TailState tails[16];
    int selectedStep() const {int n=length.load();return running&&n>0?std::clamp(cursor.load(),0,n-1):-1;}
    int modelAt(int n){
        return std::clamp(int(std::round(params[n<0?TYPE:SLOTS+n*STRIDE].getValue())),0,ModeCount-1);
    }
    StepData readStep(int n){
        StepData s;s.mode=modelAt(n);
        if(n>=0){s.kind=int(params[SLOTS+n*STRIDE+1].getValue());s.ms=int(params[SLOTS+n*STRIDE+2].getValue());}
        for(int i=0;i<4;i++){
            s.base[i]=params[auxParam(n,i)].getValue();
            s.amount[i]=params[auxParam(n,i,true)].getValue();
        }
        return s;
    }
    void writeStep(int n,const StepData& s){
        if(n>=0){
            params[SLOTS+n*STRIDE+1].setValue(s.kind);
            params[SLOTS+n*STRIDE+2].setValue(s.ms);
        }
        for(int i=0;i<4;i++){
            params[auxParam(n,i)].setValue(s.base[i]);
            params[auxParam(n,i,true)].setValue(s.amount[i]);
        }
        params[n<0?TYPE:SLOTS+n*STRIDE].setValue(s.mode);
    }
    Playlist snapshot(){
        Playlist l{listName,listTags,{}};
        for(int n=0;n<length;n++)l.steps.push_back(readStep(n));
        return l;
    }
    void install(const Playlist& l,int at=0){
        int count=int(std::min<size_t>(l.steps.size(),MaxSteps));
        if(!count)return;
        listName=l.name;listTags=l.tags;
        for(int i=0;i<count;i++)writeStep(i,l.steps[i]);
        length=count;
        cursor=jump=std::clamp(at,0,count-1);
    }
    void initSequence(){
        leftExpander.producerMessage=&messages[0];leftExpander.consumerMessage=&messages[1];
        for(int i=0;i<4;i++)configParam(MORE+i,i<2?0:-1,1,i<2?.5f:0.f,std::string(i%2?"D":"C")+(i<2?"":" Influence")," %",0,100);
        for(int n=0;n<MaxSteps;n++){
            int id=SLOTS+n*STRIDE;
            auto prefix=string::f("Step %02d ",n+1);
            configParam(id,0,ModeCount-1,7,prefix+"model")->snapEnabled=true;
            configParam(id+1,0,4,0,prefix+"exit")->snapEnabled=true;
            configParam(id+2,10,10000,250,prefix+"duration"," ms");
            for(int i=0;i<8;i++)configParam(id+3+i,i<4?0:-1,1,i<4?.5f:0.f,prefix+char('A'+i%4)+(i<4?"":" Influence")," %",0,100);
            for(int i=0;i<STRIDE;i++)getParamQuantity(id+i)->randomizeEnabled=false;
        }
        install(factoryLists()[0]);
    }
    CvFrame controlFrame(){
        CvFrame cv{};
        if(leftExpander.module&&leftExpander.module->model==controlModel&&!leftExpander.module->isBypassed())
            cv=*static_cast<CvFrame*>(leftExpander.consumerMessage);
        return cv;
    }
    static float modulatedAux(const StepData& step, int i, const CvFrame& cv) {
        return safeClamp(step.base[i] + cv.cv[i] * step.amount[i] * .1f, 0.f, 1.f);
    }
    int advanceList(const CvFrame& cv){
        for(int i=0;i<4;i++){
            auxCv[i].store(cv.cv[i],std::memory_order_relaxed);
            plugged[i].store(cv.connected[i],std::memory_order_relaxed);
        }
        const int count=length.load();
        const bool rst=rstTrigger.process(cv.rst),step=stepGate.process(cv.step);
        if(!running||!count)return -1;
        int n=std::clamp(cursor.load(),0,count-1);
        int request=jump.exchange(-1);
        if(rst)n=0;
        else if(request>=0)n=std::clamp(request,0,count-1);
        else if(cv.addressed)n=std::clamp(int(std::clamp(cv.address,0.f,10.f)*count*.1f),0,count-1);
        else if(step)n=(n+1)%count;
        cursor.store(n,std::memory_order_relaxed);
        return n;
    }

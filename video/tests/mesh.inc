// Include inside namespace video after the performance.cpp chain helpers.
static void checkMesh(PortWidget* input, RenderContext& context, std::ostream& log) {
    ChainFixture chain;
    auto* panel=chain.add("Mesh");
    chain.connect(panel,input);
    auto& mesh=*static_cast<Mesh*>(panel->module);
    context.format.master=0;
    context.format.size={1920,1080};
    for (int i=0;i<4;i++) {
        context.time+=1.;
        mesh.params[1].setValue(i==0 ? -28.f : i==1 ? 0.f : i==2 ? 65.f : -12.f);
        mesh.params[7].setValue(i==3 ? -42.f : 0.f);
        mesh.params[9].setValue(i==3 ? 48.f : 0.f);
        mesh.params[14].setValue(i==3 ? 32.f : 0.f);
        mesh.params[0].setValue(i==1 ? 0.f : 12.f);
        const auto image=readVideo(input,context);
        check(!image.error && image.texture.id && image.texture.size==context.format.size,"Mesh render");
        std::vector<unsigned char> data(1920*1080*4);
        glBindTexture(GL_TEXTURE_2D,image.texture.id);
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
        check(!data[3] && data[4*(540*1920+960)+3],"Mesh alpha");
        if (i==0) {
            bool brightEdge=false;
            for (size_t k=0;k<data.size();k+=4) {
                if (data[k+3]>=32 && data[k+3]<=160 &&
                    std::max({data[k],data[k+1],data[k+2]})>int(data[k+3])+24) {
                    brightEdge=true;
                    break;
                }
            }
            check(brightEdge,"Mesh supersampled edges should be straight alpha");
        }
        check(glGetError()==GL_NO_ERROR,"Mesh GL state");
        std::ofstream out(std::filesystem::u8path(asset::user("mesh"+std::to_string(i)+".rgba")),std::ios::binary);
        out.write(reinterpret_cast<char*>(data.data()),data.size());
    }
    log<<"PASS Mesh 1080p and alpha"<<std::endl;
    {
        glUseProgram(0);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        ScopedGlState restore;
        auto frames=compareChain(chain,input,context,0,[&](int i){
            mesh.params[1].setValue(-35.f+10.f*i);
            mesh.params[4].setValue(12.f*i);
            mesh.params[7].setValue(i*6.f);
            mesh.params[9].setValue(-i*7.f);
            mesh.params[14].setValue(i*4.f);
        });
        check(frames.front()!=frames.back(),"Mesh rotation did not change");
    }
    log<<"PASS Mesh eight live/replay frames"<<std::endl;

    ChainFixture textured;
    auto* pattern=textured.add("Pattern");
    auto* logo=textured.add("Mesh");
    auto* port=logo->getInput(Mesh::VIDEO);
    auto& params=pattern->module->params;
    params[Pattern::FREQUENCY].setValue(5.f);
    params[Pattern::HUE].setValue(.54f);
    params[Pattern::SPEED].setValue(0.f);
    textured.connect(logo,input);
    context.format.size={1920,1080};
    auto read=[&] {
        context.time+=1.;
        check(glGetError()==GL_NO_ERROR,"GL state before Mesh texture");
        auto image=readVideo(input,context);
        check(!image.error && image.texture.id && image.texture.size==context.format.size,"Mesh texture");
        std::vector<unsigned char> data(1920*1080*4);
        glBindTexture(GL_TEXTURE_2D,image.texture.id);
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
        auto error=glGetError();
        if(error) log<<"OpenGL error "<<error<<std::endl;
        check(error==GL_NO_ERROR,"Mesh GL error");
        check(!data[3],"Mesh texture background");
        return data;
    };
    auto original=read();
    textured.connect(pattern,port);
    auto mapped=read();
    check(mapped!=original,"Mesh ignored its texture");
    std::ofstream out(std::filesystem::u8path(asset::user("mapped.rgba")),std::ios::binary);
    out.write(reinterpret_cast<char*>(mapped.data()),mapped.size());
    APP->scene->rack->clearCablesOnPort(port);
    check(read()==original,"Mesh disconnect did not restore paint");
    textured.connect(pattern,port);
    check(read()==mapped,"Mesh reconnect");
    {
        glUseProgram(0);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        ScopedGlState restore;
        auto result=compareChain(textured,input,context,1,[&](int i){
            params[Pattern::HUE].setValue(i<2 ? .54f : .12f);
            params[Pattern::SPEED].setValue(i<3 ? 0.f : .75f);
            if (i>=5) logo->module->params[7].setValue(9.f*i);
        });
        check(result[0]==result[1] && result[1]!=result[2] && result[3]!=result[4],"Mesh texture cache");
    }
    // Direct 1-frame optical feedback loop (Mesh OUT -> Mesh VIDEO) must break cycles when delay is 1
    // and diagnose cycles when delay is 0.
    {
        ChainFixture loop;
        auto* selfMesh=loop.add("Mesh");
        auto& m=*static_cast<Mesh*>(selfMesh->module);
        loop.connect(selfMesh,input);
        loop.connect(selfMesh,selfMesh->getInput(Mesh::VIDEO));
        context.time+=1.;
        check(readVideo(input,context).error!=nullptr,"Zero-delay self loop should report cycle");
        auto next=m.selection; next.videoDelay=1;
        m.apply(next);
        context.time+=1.;
        const auto f0=readVideo(input,context);
        check(!f0.error && f0.texture.id,"1-frame delayed self loop failed on frame 0");
        context.time+=1.;
        const auto f1=readVideo(input,context);
        check(!f1.error && f1.texture.id,"1-frame delayed self loop failed on frame 1");
    }
    log<<"PASS Pattern -> Mesh, disconnect, reconnect, 1-frame feedback and eight live/replay frames"<<std::endl;
    // Optional external fixture. The model is not part of the plugin distribution.
    const char* path=std::getenv("SC_MESH_BISHOPS");
    if(!path) return;
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    ScopedGlState restore;
    ChainFixture imported;
    auto* model=imported.add("Mesh");
    auto* feed=imported.add("Pattern");
    auto& object=*static_cast<Mesh*>(model->module);
    object.params[0].setValue(0);
    object.params[1].setValue(0);
    object.params[3].setValue(.94f);
    feed->module->params[Pattern::HUE].setValue(.35f);
    feed->module->params[Pattern::FREQUENCY].setValue(5.f);
    imported.connect(model,input);
    imported.connect(feed,model->getInput(Mesh::VIDEO));
    context.format.size={1920,1080};
    auto capture=[&](int part,int target,std::string name){
        object.apply({path,part,target});
        check(object.scene && object.scene->parts.size()==4 && object.scene->materials.size()==4 &&
            object.scene->images.size()==8,"Bishops scene");
        auto data=read();
        std::ofstream file(std::filesystem::u8path(asset::user(name+".rgba")),std::ios::binary);
        file.write(reinterpret_cast<char*>(data.data()),data.size());
        return data;
    };
    auto all=capture(-1,-1,"all");
    auto replaced=capture(-1,0,"target");
    check(all!=replaced && capture(-1,-1,"restored")==all,"GLB video target or restore");
    for(int i=0;i<4;i++) {
        auto solo=capture(i,-1,"solo"+std::to_string(i));
        check(solo!=all,"Solo did not change");
        check(capture(i,(i+1)%4,"other"+std::to_string(i))==solo,"Untargeted GLB material changed");
        check(capture(i,i,"mapped"+std::to_string(i))!=solo,"Selected GLB material unchanged");
    }
    log<<"PASS four GLB solos, diffuse and normal maps, target isolation and restore"<<std::endl;
    auto glossy=capture(0,-1,"glossy");
    object.apply({path,0,-1,{1.f,0.f}});
    check(read()==glossy,"A different material affected the visible reflection");
    object.apply({path,0,-1,{0.f,1.5f}});
    auto matte=read();
    check(matte!=glossy,"Material reflections did not invalidate Mesh");
    auto* saved=object.dataToJson();
    object.apply({path,0,-1});
    check(read()==glossy,"Default reflection changed");
    object.dataFromJson(saved);
    json_decref(saved);
    check(read()==matte && object.selection.reflection(1)==1.5f,"Material reflection round trip");
    object.apply({path,2,2});
    auto glbFrames=compareChain(imported,input,context,1,[&](int i){
        object.params[1].setValue(i*6.f);
    });
    check(glbFrames.front()!=glbFrames.back(),"GLB replay static");
    const auto beforeReload=object.scene;
    object.apply(object.selection,false,true);
    check(object.scene && object.scene!=beforeReload,"GLB explicit reload did not refresh scene");
    Module::ResetEvent resetEvent;
    object.onReset(resetEvent);
    check(!object.scene && object.selection.path.empty() && object.selection.reflections.empty(),"Mesh onReset did not restore logo");
    log<<"PASS GLB selection, reload, reset and eight live/replay frames"<<std::endl;
}

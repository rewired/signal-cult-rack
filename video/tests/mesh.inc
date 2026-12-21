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
        check(glGetError()==GL_NO_ERROR,"Mesh GL state");
        std::ofstream out(std::filesystem::u8path(asset::user("mesh"+std::to_string(i)+".rgba")),std::ios::binary);
        out.write(reinterpret_cast<char*>(data.data()),data.size());
    }
    log<<"PASS Mesh 1080p and alpha"<<std::endl;
    auto frames=compareChain(chain,input,context,0,[&](int i){
        mesh.params[1].setValue(-35.f+10.f*i);
        mesh.params[4].setValue(12.f*i);
        mesh.params[7].setValue(i*6.f);
        mesh.params[9].setValue(-i*7.f);
        mesh.params[14].setValue(i*4.f);
    });
    check(frames.front()!=frames.back(),"Mesh rotation did not change");
    log<<"PASS Mesh eight live/replay frames"<<std::endl;
}

// Run from the isolated Rack test host with Fundamental installed.
static void checkGeometryInputs(std::ostream& log) {
    auto* engine = APP->engine;
    VideoProgram shader;
    check(shader.initialize(), "Geometry test shader");
    {
        auto decoder = std::make_unique<LumaDriveState>();
        auto capture = std::make_unique<AnalogCapture>();
        RenderContext ctx(shader, APP->window->getFrameTime());
        engine::Input in;
        in.channels = 3;
        for (int mode : {geometryInput::Gated, geometryInput::Open}) {
            for (int i = 0; i < luma::count; ++i) {
                in.setVoltage(10.f*i/luma::count, 0);
                in.setVoltage(-5.f, 1);
                // Between the two thresholds, the pen must retain the previous state.
                in.setVoltage(i==0 || i==90 ? 1.1f : i==40 ? 0.f : .5f, 2);
                capture->accept(in, {48000, 1.f/48000, i+1}, mode, 2, 0);
            }
            auto frame = decoder->renderAnalog(ctx,*capture,mode,{192,108});
            check(frame.scene && frame.scene->size()==1,"XY capture");
            const auto& paths = frame.scene->topology().library[0].paths;
            check(paths.size()==size_t(mode==geometryInput::Gated ? 2 : 1) && !paths[0].closed,"Pen lift");
            check(std::abs(paths[0].start.y+.5)<1e-6,"XY range");
            if (mode==geometryInput::Gated) check(paths[0].segments.size()==39,"Pen hysteresis");
        }
        in.channels = 1;
        for (int i = 0; i < luma::count; ++i)
            capture->accept(in, {48000, 1.f/48000, i+1}, geometryInput::Closed, 0, 0);
        auto missing = decoder->renderAnalog(ctx,*capture,geometryInput::Closed,{192,108});
        check(!missing.scene && missing.error,"Mono input must not reuse stale XY");
        log<<"PASS open path, pen gate, range, mono rejection"<<std::endl;
    }
    for (bool xy : {true, false}) {
        ChainFixture chain;
        auto* shape = chain.add("VectorShape");
        shape->module->params[1].setValue(.6f);
        auto* source = shape;
        if (!xy) {
            source = chain.add("VectorRender");
            chain.connect(shape, source->getInput(VectorRender::vecIn));
        }
        auto* gain = chain.add("VCA-1", "Fundamental");
        int signal = -1;
        for (auto* info : gain->module->inputInfos) {
            if (info && info->getName().find("CV") == std::string::npos) signal = info->portId;
        }
        check(signal >= 0, "VCA signal input");
        auto* consumer = xy ? chain.add("VectorRender") : chain.add("SdfToVec");
        auto* input = dynamic_cast<VideoPort*>(consumer->getInput(xy ? VectorRender::vecIn : SdfToVec::vecIn));
        check(input && input->acceptsAnalog(), "Missing geometry input");
        auto* render = consumer;
        if (!xy) {
            render = chain.add("VectorRender");
            chain.connect(consumer, render->getInput(VectorRender::vecIn));
        }
        auto* recorder = chain.add("Recorder");
        auto* dest = recorder->getInput(Recorder::IMAGE);
        chain.connect(render, dest);
        int output = xy ? 0 : 3;
        chain.connect(source, gain->getInput(signal), output);
        chain.connect(gain, input);
        auto* lane = dynamic_cast<VideoPorts*>(consumer->module)->wire(input->portId, false, true);
        lane->settings = 1 << 6; // one additional Rack cable
        RenderContext ctx(shader, APP->window->getFrameTime());
        ctx.format.master = 0;
        ctx.format.size = {192, 108};
        auto settle = [&] {
            for (int i = 0; i < 9; ++i) {
                source->getOutput(output)->step();
                glFinish();
                input->step();
                engine->stepBlock(luma::count);
            }
            ctx.time += 1.;
        };
        auto pixels = [](const Frame& f) {
            check(f.texture.id && !f.error, "Geometry raster unavailable");
            std::vector<float> p(f.texture.size.width * f.texture.size.height);
            glBindTexture(GL_TEXTURE_2D, f.texture.id);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_FLOAT, p.data());
            return p;
        };
        for (float level : {1.f, .5f}) {
            gain->module->params[0].setValue(level);
            settle();
            auto frame = readSignal(input,ctx,nullptr);
            log << (xy ? "XY" : "DIST") << " gain " << level << " channels "
                << consumer->module->inputs[input->portId].getChannels() << " "
                << (frame.error ? frame.error : "ready") << std::endl;
            if (xy) {
                check(frame.scene && frame.scene->size()==1,"XY scene");
                auto& path = frame.scene->topology().library[0].paths[0];
                log << "radius " << path.start.length() << std::endl;
                check(path.closed && std::abs(path.start.length() - .6*level)<.002,"XY gain");
                check(readSignal(input,ctx,nullptr).scene==frame.scene,"Repeated XY read");
            } else {
                auto p = pixels(frame);
                check(p.size()==1296,"DIST resolution");
                log << "outside " << p.front() << " center " << p[648] << std::endl;
                check(std::abs(p.front()-(.5+.5*level))<.002 && std::abs(p[648]-(.5-.5*level))<.002,
                      "DIST polarity or gain");
            }
            auto image = pixels(readSignal(dest,ctx,nullptr));
            check(*std::max_element(image.begin(),image.end())>.1f,"Empty downstream render");
        }
        const auto base = asset::user("geometry-"+std::to_string(rack::random::u64()));
        const performance::fs::path file=base+".sctake", movie=base+".mkv";
        {
            auto* m=dynamic_cast<Recorder*>(recorder->module);
            auto& take=m->take;
            take.start(m,dest,file,{24},file.parent_path());
            for(int i=0;i<80;i++) engine->stepBlock(100);
            take.stop();
            take.join();
            check(take.state==performance::Capture::State::Saved,"Geometry take");
        }
        ctx.time+=1.;
        auto reference=pixels(readSignal(dest,ctx,nullptr));
        gain->disconnect();
        input->step();
        check(!readSignal(input,ctx,nullptr).scene && !readSignal(input,ctx,nullptr).texture.id,"Stale cable");
        chain.connect(source,input,output);
        input->step();
        check(!static_cast<AnalogReceiver*>(lane)->enabled,"Native route did not recover");
        chain.clear();
        {
            RecordingFormat fmt;
            fmt.size={192,108};
            fmt.bits=10;
            fmt.codec=RecordingCodec::Ffv1;
            performance::Export replay(file,movie,fmt);
            while(!replay.next()) std::this_thread::yield();
            auto result=pixels(replay.preview);
            check(result==reference,"Geometry live / take pixel mismatch");
        }
        performance::fs::remove(file);
        performance::fs::remove(movie);
        log<<"PASS geometry replay "<<(xy?"VEC":"DIST")<<std::endl;
    }
}

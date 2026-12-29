void checkAscend(RenderContext ctx, std::ostream& log) {
    using A = Ascend;
    auto first = std::make_unique<A>(), second = std::make_unique<A>();
    for (auto* m : {first.get(), second.get()}) {
        m->params[A::RESPONSE].setValue(2);
        m->params[12 + A::BEND].setValue(.12f);
        m->params[A::KEYS].setValue(49);
        m->params[A::LOW].setValue(36);
        for (int id : {A::PITCH, A::GATE, A::BEND})
            m->inputs[id].channels = 16;
        for (int i = 0; i < 96000; i++) {
            for (int c = 0; c < 16; c++) {
                m->inputs[A::PITCH].setVoltage((c - 8) * .2f, c);
                m->inputs[A::GATE].setVoltage(i > c * 5000 && i < 30000 + c * 6500 ? 10 : 0, c);
                m->inputs[A::BEND].setVoltage(3 * sin(i * .0002 + c), c);
            }
            m->process({48000, 1.f / 48000, i});
        }
    }
    ctx.format.master = 99;
    ctx.format.size = {640, 360};
    ModuleEvaluator<AscendState> live(first.get());
    auto replay = performance::makeModuleEvaluator(second.get());
    requireVector(bool(replay), "Ascend replay evaluator");
    ReplayRoutes routes;
    VectorRender downstream;
    downstream.replayId = 102;
    auto render = performance::makeModuleEvaluator(&downstream);
    second->replayId = 101;
    routes.nodes = {{101, replay.get()}, {102, render.get()}};
    requireVector(routes.graph.connect({102, downstream.scenePort()}, {101, 3}), "Ascend VEC route");
    auto offline = ctx;
    offline.offline = &routes;
    std::set<std::vector<unsigned char>> images;
    for (int mode = 0; mode < 8; mode++) {
        first->params[A::MODE].setValue(mode);
        second->params[A::MODE].setValue(mode);
        offline.time = ++ctx.time;
        auto vec = live.render(ctx, 3);
        requireVector(vec.scene && vec.scene->size() >= 16, "Missing note geometry");
        auto image = pixelsOf(live.render(ctx, 0));
        // glGetTexImage starts at the bottom. Sample inside the first white key.
        if (mode != A::RADIAL) {
            const bool rain = mode == A::RAIN;
            const auto opacity = [&](int row) { return image[4 * (row * 640 + 6) + 3]; };
            requireVector(opacity(rain ? 356 : 3) == 255 && opacity(rain ? 3 : 356) == 0,
                          "Ascend keyboard orientation");
        }
        auto mask = pixelsOf(live.render(ctx, 1));
        auto alpha = pixelsOf(live.render(ctx, 2));
        requireVector(alpha == pixelsOf(replay->render(offline, 2)) &&
                          mask == pixelsOf(replay->render(offline, 1)) &&
                          image == pixelsOf(replay->render(offline, 0)),
                      "Ascend replay pixels");
        requireVector(vec.scene == live.render(ctx, 3).scene, "Ascend duplicate evaluation");
        bool covered = false;
        for (size_t i = 0; i < image.size(); i += 4) {
            requireVector(image[i + 3] == alpha[i], "Ascend alpha mismatch");
            covered |= mask[i] > 0;
        }
        requireVector(covered && mask != alpha, "Ascend mask");
        requireVector(mask == pixelsOf(render->render(offline, 1)), "Ascend VEC coverage");
        std::ofstream(asset::user("mode" + std::to_string(mode) + ".rgba"), std::ios::binary)
            .write(reinterpret_cast<const char*>(image.data()), image.size());
        images.insert(image);
        log << A::options[0][mode] << " " << vec.scene->size() << " rows" << std::endl;
    }
    requireVector(images.size() == 8, "Duplicate Ascend modes");
    routes.graph.disconnect({102, downstream.scenePort()});
    offline.time++;
    requireVector(!render->render(offline, 0).texture.id, "Ascend disconnect");
    requireVector(routes.graph.connect({102, downstream.scenePort()}, {101, 3}), "Ascend reconnect");
    offline.time++;
    requireVector(render->render(offline, 0).texture.id, "Ascend reconnected image");
    auto& m = *first;
    m.inputs[A::RESET_IN].channels = 1;
    m.inputs[A::RESET_IN].setVoltage(10);
    m.process({48000, 1.f / 48000, 96000});
    ctx.time++;
    requireVector(live.render(ctx, 3).scene->size() == 0, "Ascend reset");
    m.inputs[A::RESET_IN].setVoltage(0);
    m.inputs[A::GATE].channels = 1;
    m.inputs[A::PITCH].channels = 1;
    m.inputs[A::GATE].setVoltage(10);
    m.process({48000, 1.f / 48000, 96001});
    m.inputs[A::GATE].setVoltage(0);
    m.process({48000, 1.f / 48000, 96002});
    ctx.time++;
    requireVector(live.render(ctx, 3).scene->size() > 0, "Ascend one-sample gate");
    log << "Reset, short gate, VEC mask and reconnect OK" << std::endl;
    for (int response = 0; response < 3; response++) {
        auto voice = std::make_unique<A>();
        voice->inputs[A::GATE].channels = 1;
        voice->inputs[A::PITCH].channels = 2;
        voice->inputs[A::HUE].channels = 2;
        voice->params[12 + A::HUE].setValue(1);
        voice->params[A::RESPONSE].setValue(response);
        for (int frame = 0; frame < 2000; frame++) {
            voice->inputs[A::GATE].setVoltage(frame ? 10 : 0);
            voice->inputs[A::HUE].setVoltage(frame > 400 ? 3 : 0, 1);
            voice->process({48000, 1.f / 48000, frame});
        }
        AscendState state;
        state.prepare(*voice, {640, 360});
        const auto& rows = state.art->notes;
        requireVector(rows.size() >= 6, "Ascend mono gate broadcast");
        std::set<float> hues;
        for (auto& item : rows)
            hues.insert(item.color.r);
        requireVector(hues.size() == size_t(response == 0 ? 1 : 2), "Ascend per-voice modulation");
        requireVector((rows.size() > 6) == (response == 2), "Ascend trace segments");
        log << A::options[1][response] << " OK" << std::endl;
    }
}

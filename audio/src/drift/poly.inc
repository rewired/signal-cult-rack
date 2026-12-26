namespace driftio {
template <bool input> void PolyUnit<input>::process(const ProcessArgs& a) {
    auto* host = input ? rightExpander.module : leftExpander.module;
    bool link = matches(host, hostModel);
    connected.store(link, std::memory_order_relaxed);
    int ids[8];
    mapping(ids);
    if constexpr (input) {
        if (!link)
            return;
        auto& sink = host->leftExpander;
        auto& packet = static_cast<Drift::Receiver*>(sink.producerMessage)->poly;
        packet.frame = a.frame;
        packet.source = id;
        std::fill_n(packet.lane, Inputs, 0);
        for (int i = 0; i < 8; i++) {
            packet.lane[ids[i]] = i + 1;
            packet.channels[i] = std::min(8, inputs[i].getChannels());
            for (int t = 0; t < packet.channels[i]; t++)
                packet.cv[i][t] = Drift::safeVoltage(inputs[i].getVoltage(t), -10, 10);
        }
        sink.requestMessageFlip();
    } else {
        const auto& packet = *static_cast<Outgoing*>(leftExpander.consumerMessage);
        bool valid = link && packet.source == host->id && packet.frame == a.frame - 1;
        for (int i = 0; i < 8; i++) {
            outputs[i].setChannels(8);
            for (int t = 0; t < 8; t++)
                outputs[i].setVoltage(valid ? packet.cv[ids[i]][t] : 0.f, t);
        }
    }
}
} // namespace driftio

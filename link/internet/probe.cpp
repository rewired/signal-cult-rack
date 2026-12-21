#include "engine.hpp"
#include <iostream>
using namespace std::chrono_literals;
void Engine::clockLoop() {}
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    bool first = argv[1][0] == 'A';
    Engine node;
    node.setSessionKey("PROCESS-TEST-SHARED-KEY-2026");
    auto& tx = *node.addSend();
    tx.configure(1, "Kick", Trigger);
    tx.signal[0].volts[0] = first ? 2.25f : -4.5f;
    if (!node.start()) return 3;
    bool sent = false;
    for (int i = 0; i < 1500; ++i) {
        std::this_thread::sleep_for(10ms);
        auto banks = node.available();
        if (banks.size() != 1 || !node.subscribers) continue;
        auto& rx = *banks.front();
        if (rx.signal[0].volts[0] != (first ? -4.5f : 2.25f)) continue;
        if (!sent) {
            tx.signal[2].events[0]++;
            tx.signal[1].events[0] += first ? 8 : 3;
            sent = true;
        }
        if (rx.signal[2].volts[0] == 10 && rx.signal[1].events[0] == (first ? 3u : 8u)) {
            std::cout << argv[1] << " received CV, gate and triggers" << std::endl;
            std::this_thread::sleep_for(500ms);
            return 0;
        }
    }
    return 4;
}

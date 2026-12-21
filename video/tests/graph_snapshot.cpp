// Standalone C++17 test. No Rack host or graphics context required.
#include "../src/graph_snapshot.hpp"
#include <cassert>

int main() {
	using namespace video;
	constexpr int64_t large = (1LL << 48) + 7;
	const std::vector<int64_t> ids{large, 0, 7};
	const GraphInput dest{large, 1};
	const GraphOutput source{0, 4};
	GraphSnapshot live, replay;
	assert(live.connect(dest, source));
	assert(replay.connectWire({0, 1, 1, 4}, ids));
	assert(replay.source(dest) && *replay.source(dest) == *live.source(dest));
	assert(!replay.source({7, 1}));
	assert(!replay.source({large, 2}));

	// Multiple readers and feedback are legal. Two writers per input are not.
	assert(replay.connectWire({2, 1, 1, 4}, ids));
	assert(replay.connectWire({1, 2, 1, 4}, ids));
	assert(!replay.connectWire({0, 1, 2, 0}, ids));
	assert(*replay.source(dest) == source);
	assert(!replay.connectWire({-1, 0, 0, 0}, ids));
	assert(!replay.connectWire({0, 0, 3, 0}, ids));
	assert(!replay.connectWire({0, -1, 2, 0}, ids));
	assert(!replay.connectWire({0, 0, 1, -1}, ids));
	assert(!replay.connectWire({0, 0, 1, 0}, {large, -1}));

	// Require the initiating edge and every reader of that exact output.
	auto sampled = [](GraphInput input) { return input.port == 1; };
	assert(live.allConsumersAccept(dest, source, sampled));
	assert(!replay.allConsumersAccept(dest, source, sampled));
	assert(!replay.allConsumersAccept({7, 1}, source, sampled));
	assert(!live.allConsumersAccept({7, 1}, source, sampled));
	assert(!live.allConsumersAccept(dest, {0, 3}, sampled));
	assert(live.connected(source) && !live.connected({0, 3}));
	live.disconnect(dest);
	assert(!live.connected(source));
	replay.disconnect({0, 2});
	assert(replay.connect({0, 2}, {0, 3}));
	assert(replay.allConsumersAccept(dest, source, sampled));
	assert(replay.allConsumersAccept({7, 1}, source, sampled));

	const auto captured = replay;
	replay.disconnect(dest);
	assert(!replay.source(dest));
	assert(*captured.source(dest) == source);
	assert(*replay.source({7, 1}) == source);
	assert(replay.connectWire({2, 1, 0, 4}, {0, 7, large}));
	assert(*replay.source(dest) == source);
}

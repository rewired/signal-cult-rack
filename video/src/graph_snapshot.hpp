#pragma once

#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

namespace video {

// The take encodes [destination node, input, source node, output]. Node
// indices are local to the take. Never use them as live Rack module IDs.
struct TakeWire {
	int destination, input, source, output;
};

struct GraphInput {
	int64_t module;
	int port;
	bool operator<(const GraphInput& b) const {
		return std::tie(module, port) < std::tie(b.module, b.port);
	}
};

struct GraphOutput {
	int64_t module;
	int port;
	bool operator==(const GraphOutput& b) const {
		return module == b.module && port == b.port;
	}
};

// Value-only routing. Build a new snapshot before publishing it to readers.
class GraphSnapshot {
	std::map<GraphInput, GraphOutput> routes;
public:
	bool connect(GraphInput input, GraphOutput output) {
		if (input.module < 0 || output.module < 0 || input.port < 0 || output.port < 0)
			return false;
		return routes.emplace(input, output).second;
	}

	bool connectWire(TakeWire wire, const std::vector<int64_t>& ids) {
		if (wire.destination < 0 || wire.source < 0 ||
			std::size_t(wire.destination) >= ids.size() || std::size_t(wire.source) >= ids.size())
			return false;
		return connect({ids[wire.destination], wire.input}, {ids[wire.source], wire.output});
	}

	const GraphOutput* source(GraphInput input) const {
		auto it = routes.find(input);
		return it == routes.end() ? nullptr : &it->second;
	}

	bool connected(GraphOutput output) const {
		for (const auto& route : routes)
			if (route.second == output) return true;
		return false;
	}

	template<class Accept>
	bool allConsumersAccept(GraphInput input, GraphOutput output, Accept accept) const {
		const auto* selected = source(input);
		if (!selected || !(*selected == output)) return false;
		for (const auto& route : routes)
			if (route.second == output && !accept(route.first)) return false;
		return true;
	}

	void disconnect(GraphInput input) { routes.erase(input); }
};

} // namespace video

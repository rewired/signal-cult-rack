#pragma once

namespace video {

// Tests also use detached modules with ID -1 and procedural sources without
// a Rack module. Assign these fixtures local identities for this test only.
struct TestRoutes : ReplayRoutes {
	int64_t next = 1LL << 55;

	int64_t id(Module* module) {
		auto* m = dynamic_cast<StyledModule*>(module);
		if (!m) throw std::logic_error("Expected a video test module");
		if (m->graphId() < 0) m->replayId = next++;
		return m->graphId();
	}

	void connect(Module* dest, int port, VideoNode* src, int output) {
		GraphInput key{id(dest), port};
		int64_t source = src->module ? id(src->module) : next++;
		nodes[source] = src;
		graph.disconnect(key);
		if (!graph.connect(key, {source, output}))
			throw std::logic_error("Invalid test wire");
	}

	void clear() { graph = {}; nodes.clear(); }
	void disconnect(Module* dest, int port) { graph.disconnect({id(dest), port}); }
};

} // namespace video

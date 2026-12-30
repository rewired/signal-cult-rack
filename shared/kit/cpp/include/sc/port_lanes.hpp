#pragma once

#include <rack.hpp>
#include <atomic>

namespace sc {

// A lane adds a sample stream to an existing Rack jack. Its concrete codec
// lives in the consumer. tick() runs on the engine, never on a widget.
struct PortLane {
	int port;
	bool output;
	std::atomic<int> settings{0};
	PortLane* next = nullptr;
	// Only the engine touches the active chain, including cable callbacks.
	PortLane* activeNext = nullptr;
	virtual void connectionChanged() {}
	virtual ~PortLane() = default;
	virtual void tick(rack::engine::Module&, const rack::engine::Module::ProcessArgs&) = 0;
};

class PortLanes {
	PortLane* observed = nullptr;
	PortLane* active = nullptr;

protected:
	void connectionChanged(int port, bool output) {
		observed = nullptr;
		if (auto* lane = wire(port, output)) lane->connectionChanged();
	}
	rack::engine::Module& owner;
	std::atomic<PortLane*> wires{nullptr};
	virtual PortLane* makeLane(bool output) = 0;

public:
	explicit PortLanes(rack::engine::Module& module) : owner(module) {}
	PortLanes(const PortLanes&) = delete;
	PortLanes& operator=(const PortLanes&) = delete;
	virtual ~PortLanes() {
		auto* p = wires.load();
		while (p) {
			auto* next = p->next;
			delete p;
			p = next;
		}
	}

	// Single writer (UI or JSON construction before insertion). Publish only
	// fully constructed nodes. Disconnect disables a lane without freeing it.
	PortLane* wire(int port, bool output, bool create = false) {
		if (port < 0 || port >= (output ? owner.getNumOutputs() : owner.getNumInputs()))
			return nullptr;
		auto* head = wires.load(std::memory_order_acquire);
		for (auto* p = head; p; p = p->next)
			if (p->port == port && p->output == output) return p;
		if (!create) return nullptr;
		auto* p = makeLane(output);
		p->port = port;
		p->output = output;
		p->next = head;
		wires.store(p, std::memory_order_release);
		return p;
	}

	void tickWires(const rack::engine::Module::ProcessArgs& args) {
		// Rebuild only after publication or a connection change. Rack
		// serializes port events with processing. No allocations or locks.
		auto* head = wires.load(std::memory_order_acquire);
		if (head != observed) {
			active = nullptr;
			for (auto* p = head; p; p = p->next) {
				const bool connected = p->output ? owner.outputs[p->port].isConnected()
				                                 : owner.inputs[p->port].isConnected();
				if (!connected) continue;
				p->activeNext = active;
				active = p;
			}
			observed = head;
		}
		for (auto* p = active; p; p = p->activeNext) p->tick(owner, args);
	}
};

// Preserve the chosen Rack base and its dataToJson/dataFromJson overrides.
template<class Base, class Ports>
struct WithPortLanes : Base, Ports {
	WithPortLanes() : Ports(static_cast<Base&>(*this)) {}
	void onPortChange(const rack::engine::Module::PortChangeEvent& e) override {
		this->connectionChanged(e.portId, e.type == rack::engine::Port::OUTPUT);
		Base::onPortChange(e);
	}
	json_t* toJson() override {
		auto* root = Base::toJson();
		this->savePortSettings(root);
		return root;
	}
	void fromJson(json_t* root) override {
		Base::fromJson(root);
		this->loadPortSettings(root);
	}
};

// Wrap the concrete model so an override of process() cannot skip its lanes.
template<class M>
struct LivePortModule : M {
	void process(const rack::engine::Module::ProcessArgs& args) override {
		M::process(args);
		this->tickWires(args);
	}
};

} // namespace sc

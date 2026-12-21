#pragma once

namespace video {

// The panel owns a live instance. Replay constructs the same state directly.
// Only the live adapter uses Rack widgets, capture timing and GPU metering.
struct EvaluationState {
	uint64_t* account = nullptr;
	StyledModule* module = nullptr;
	std::array<RenderTarget, 4> targets;
	GraphInput getInput(int port) const { return {module->graphId(), port}; }
	virtual ~EvaluationState() = default;
	virtual bool samplesOnly(int) const { return false; }
	virtual Frame renderNode(const RenderContext&, int) = 0;
	virtual void resetVideo() {}
	virtual void releaseState() {}
};

// Only opt in after auditing all accepted inputs for raw copies and forwarding.
// Bypass and inactive effects must leave raw storage available to every reader.
struct SampledState : EvaluationState {
	bool samplesOnly(int) const override { return module && !module->isBypassed(); }
};

template<class State>
struct ModuleEvaluator final : CachedVideoEvaluator<State::outputCount> {
	State state;
	const EffectReset* reset = nullptr;
	unsigned revision = 0;

	template<class M>
	explicit ModuleEvaluator(M* m) {
		state.module = m;
		reset = resetFor(m, 0);
	}
	template<class M>
	static auto resetFor(M* m, int) -> decltype(&m->effectReset) {
		return m ? &m->effectReset : nullptr;
	}
	static const EffectReset* resetFor(...) { return nullptr; }
	bool samplesOnly(int port, const GraphSnapshot&) const override { return state.module && acceptsVideoInput(port) && state.samplesOnly(port); }
	bool acceptsVideoInput(int port) const override { return port >= 0 && state.accepts(port); }
	Frame evaluate(const RenderContext& context, int output) override {
		if (context.offline && reset) {
			auto next = reset->revision.load(std::memory_order_relaxed);
			if (next != revision) {
				revision = next;
				state.resetVideo();
			}
		}
		return state.renderNode(context, output);
	}
};

template<class Base, class State>
struct EvaluationPanel : Base {
	ModuleEvaluator<State> evaluator;
	State& renderer = evaluator.state;

	template<class M, class... Args>
	EvaluationPanel(M* m, Args&&... args)
		: Base(m, std::forward<Args>(args)...), evaluator(m) { renderer.account = &this->targetBytes; }
	Frame renderNode(const RenderContext& context, int output) override {
		return evaluator.render(context, output);
	}
	bool samplesOnly(int port, const GraphSnapshot& graph) const override { return evaluator.samplesOnly(port,graph); }
	void resetVideo() override { renderer.resetVideo(); }
	void onContextDestroy(const widget::Widget::ContextDestroyEvent& event) override {
		renderer.releaseState();
		for (auto& target : renderer.targets) target.release();
		Base::onContextDestroy(event);
	}
};

} // namespace video

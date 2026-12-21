// SPDX-FileCopyrightText: 2026 Patchport contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "bridge_protocol.hpp"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstunits.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/utility/stringconvert.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace worker {

using namespace Steinberg;
using namespace Steinberg::Vst;

class ParameterEdits final : public IComponentHandler {
	struct PendingValue {
		std::atomic<ParamValue> value{0.};
		std::atomic<bool> dirty{false};
	};

	static constexpr ParamValue noValue = -1.;
	struct CvParameter {
		const int32 steps;
		ParamValue blockValue = noValue;
		std::atomic<ParamValue> editorValue{noValue};

		explicit CvParameter(int32 count) : steps(count) {}
	};

	std::vector<ParamID> ids;
	std::unordered_map<ParamID, size_t> index;
	std::unordered_map<ParamID, CvParameter> cvParameters;
	static constexpr size_t dirtyQueueSize = 64;
	std::unique_ptr<PendingValue[]> pending;
	std::atomic<size_t> dirtyRing[dirtyQueueSize]{};
	std::atomic<uint32_t> dirtyWrite{0};
	std::atomic<uint32_t> dirtyRead{0};
	std::atomic<bool> dirtyOverflow{false};
	std::atomic<bool> hasEdits{false};
	std::atomic<bool> hasCvUpdates{false};
	ParameterChanges input;
	bridge::Shared* shared = nullptr;
	DWORD editorThread = 0;
	bool syncingCv = false;

public:
	ParameterEdits() { FUNKNOWN_CTOR }
	~ParameterEdits() { FUNKNOWN_DTOR }
	DECLARE_FUNKNOWN_METHODS

	void connectLearn(bridge::Shared& session) {
		shared = &session;
		editorThread = GetCurrentThreadId();
	}

	void prepare(IEditController& controller, bridge::ParameterCatalog& catalog) {
		struct Unit {
			UnitID parent;
			std::string name;
		};
		std::unordered_map<UnitID, Unit> groups;
		if (FUnknownPtr<IUnitInfo> units(&controller); units) {
			const int32 count = units->getUnitCount();
			for (int32 i = 0; i < count; ++i) {
				UnitInfo unit{};
				if (units->getUnitInfo(i, unit) != kResultOk || unit.id == kRootUnitId)
					continue;
				unit.name[std::size(unit.name) - 1] = 0;
				auto name = StringConvert::convert(unit.name);
				std::replace(name.begin(), name.end(), bridge::groupSeparator, ' ');
				groups.emplace(unit.id, Unit{unit.parentUnitId, std::move(name)});
			}
		}
		std::unordered_map<UnitID, std::string> paths;
		const int32 count = controller.getParameterCount();
		for (int32 i = 0; i < count; ++i) {
			ParameterInfo info{};
			if (controller.getParameterInfo(i, info) != kResultOk || !index.emplace(info.id, ids.size()).second)
				continue;
			ids.push_back(info.id);
			if ((info.flags & (ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden | ParameterInfo::kIsProgramChange)) ||
					catalog.count == bridge::maxParameters)
				continue;
			info.title[std::size(info.title) - 1] = 0;
			const auto title = StringConvert::convert(info.title);
			// Some controllers publish private MIDI aliases with a reserved flag instead of kIsHidden.
			if (!(info.flags & ParameterInfo::kCanAutomate) &&
					(title.rfind("MIDI CC helper ", 0) == 0 || title.rfind("MPE_", 0) == 0))
				continue;
			cvParameters.try_emplace(info.id, info.stepCount);
			auto& entry = catalog.entries[catalog.count++];
			entry.id = info.id;
			std::snprintf(entry.title, sizeof(entry.title), "%s", title.c_str());
			auto [path, added] = paths.try_emplace(info.unitId);
			if (added) {
				// Bound the walk and keep complete UTF-8 names, even with malformed unit metadata.
				std::vector<UnitID> visited;
				for (UnitID id = info.unitId; visited.size() < 16;) {
					const auto unit = groups.find(id);
					if (unit == groups.end() || std::find(visited.begin(), visited.end(), id) != visited.end())
						break;
					visited.push_back(id);
					const auto& name = unit->second.name;
					if (!name.empty()) {
						if (name.size() + path->second.size() + 1 >= sizeof(entry.group))
							break;
						if (!path->second.empty())
							path->second.insert(path->second.begin(), bridge::groupSeparator);
						path->second.insert(0, name);
					}
					id = unit->second.parent;
				}
			}
			std::snprintf(entry.group, sizeof(entry.group), "%s", path->second.c_str());
		}
		pending.reset(new PendingValue[ids.size()]);
		input.setMaxParameters(static_cast<int32>(ids.size()));
	}

	tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
	tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
	tresult PLUGIN_API restartComponent(int32) override { return kNotImplemented; }

	tresult queueEdit(ParamID id, ParamValue value) {
		const auto& lookup = index;
		const auto found = lookup.find(id);
		if (found == lookup.end())
			return kInvalidArgument;
		// An editor gesture supersedes CV queued for display until the next CV block.
		const auto cv = cvParameters.find(id);
		if (cv != cvParameters.end())
			cv->second.editorValue.store(noValue, std::memory_order_relaxed);
		auto& edit = pending[found->second];
		edit.value.store(value, std::memory_order_relaxed);
		if (!edit.dirty.exchange(true, std::memory_order_acq_rel)) {
			const uint32_t w = dirtyWrite.load(std::memory_order_relaxed);
			const uint32_t r = dirtyRead.load(std::memory_order_acquire);
			if (w - r < dirtyQueueSize) {
				dirtyRing[w & (dirtyQueueSize - 1)].store(found->second, std::memory_order_relaxed);
				dirtyWrite.store(w + 1, std::memory_order_release);
			}
			else {
				dirtyOverflow.store(true, std::memory_order_release);
			}
		}
		hasEdits.store(true, std::memory_order_release);
		return kResultOk;
	}

	tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override {
		const auto result = queueEdit(id, value);
		if (result == kResultOk && shared && GetCurrentThreadId() == editorThread && !syncingCv &&
				std::isfinite(value) && bridge::read(shared->editorStatus) == bridge::editorOpen &&
				bridge::learnStatus(*shared) == bridge::learnArmed && cvParameters.count(id)) {
			InterlockedCompareExchange64(&shared->learn, bridge::learnedParameter | id, bridge::learnArmed);
		}
		return result;
	}

	IParameterChanges* take() {
		input.clearQueue();
		if (!hasEdits.exchange(false, std::memory_order_acquire))
			return &input;

		const auto pushIndex = [&](size_t i) {
			if (i >= ids.size() || !pending[i].dirty.load(std::memory_order_relaxed))
				return;
			if (!pending[i].dirty.exchange(false, std::memory_order_acquire))
				return;
			int32 queueIndex = 0;
			auto* queue = input.addParameterData(ids[i], queueIndex);
			if (queue) {
				int32 pointIndex = 0;
				queue->addPoint(0, pending[i].value.load(std::memory_order_relaxed), pointIndex);
			}
		};

		if (dirtyOverflow.exchange(false, std::memory_order_acquire)) {
			dirtyRead.store(dirtyWrite.load(std::memory_order_acquire), std::memory_order_release);
			for (size_t i = 0; i < ids.size(); ++i)
				pushIndex(i);
		}
		else {
			uint32_t r = dirtyRead.load(std::memory_order_relaxed);
			const uint32_t w = dirtyWrite.load(std::memory_order_acquire);
			while (r != w) {
				pushIndex(dirtyRing[r & (dirtyQueueSize - 1)].load(std::memory_order_relaxed));
				++r;
			}
			dirtyRead.store(r, std::memory_order_release);
		}
		return &input;
	}

	void applyControls(const bridge::Slot& block) {
		std::array<CvParameter*, bridge::maxControls> changed;
		size_t changedCount = 0;
		for (uint32_t i = 0; i < std::min(block.controlCount, uint32_t(bridge::maxControls)); ++i) {
			const auto& control = block.controls[i];
			const auto found = cvParameters.find(control.id);
			if (found == cvParameters.end() || !std::isfinite(control.value))
				continue;
			auto& parameter = found->second;
			const auto steps = parameter.steps;
			const double normalized = std::clamp<double>(control.value, 0., 1.);
			// Each discrete choice occupies an equal interval in the CV range.
			const double value = steps > 0
				? std::min<double>(steps, std::floor(normalized * (steps + 1.))) / steps
				: normalized;
			int32 queueIndex = 0;
			auto* queue = input.addParameterData(control.id, queueIndex);
			if (queue) {
				int32 pointIndex = 0;
				queue->addPoint(0, value, pointIndex);
			}
			if (parameter.blockValue == noValue)
				changed[changedCount++] = &parameter;
			parameter.blockValue = value;
		}
		// Match the final value in the input queue when multiple cables map to one ID.
		for (size_t i = 0; i < changedCount; ++i) {
			auto& parameter = *changed[i];
			parameter.editorValue.store(parameter.blockValue, std::memory_order_relaxed);
			parameter.blockValue = noValue;
		}
		if (changedCount)
			hasCvUpdates.store(true, std::memory_order_release);
	}

	void syncCvToEditor(IEditController& controller) {
		if (!hasCvUpdates.exchange(false, std::memory_order_acquire))
			return;
		syncingCv = true;
		for (auto& [id, parameter] : cvParameters) {
			if (parameter.editorValue.load(std::memory_order_relaxed) == noValue)
				continue;
			const auto value = parameter.editorValue.exchange(noValue, std::memory_order_relaxed);
			if (value == noValue)
				continue;
			if (std::abs(controller.getParamNormalized(id) - value) > 1e-7)
				controller.setParamNormalized(id, value);
		}
		syncingCv = false;
	}
};

class EditorWindow final : public IPlugFrame {
	static constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
	static constexpr const wchar_t* className = L"PatchportVstEditor";

	IPtr<IPlugView> view;
	HWND window = nullptr;
	bool attached = false;
	bridge::Shared& shared;

	static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
		if (message == WM_NCCREATE) {
			const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
		}
		auto* editor = reinterpret_cast<EditorWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
		if (message == WM_CLOSE && editor) {
			editor->close();
			return 0;
		}
		if (message == WM_NCDESTROY && editor) {
			if (editor->window == hwnd) {
				editor->window = nullptr;
				editor->close();
			}
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
		}
		return DefWindowProcW(hwnd, message, wParam, lParam);
	}

	void close() {
		InterlockedCompareExchange64(&shared.learn, bridge::learnIdle, bridge::learnArmed);
		if (attached) {
			attached = false;
			view->removed();
		}
		if (view) {
			view->setFrame(nullptr);
			view = nullptr;
		}
		if (window) {
			DestroyWindow(window);
			window = nullptr;
		}
		bridge::publish(shared.editorStatus, bridge::editorClosed);
	}

	bool resize(const ViewRect& rect) {
		if (rect.getWidth() <= 0 || rect.getHeight() <= 0)
			return false;
		RECT outer{0, 0, rect.getWidth(), rect.getHeight()};
		if (!AdjustWindowRectEx(&outer, style, FALSE, 0))
			return false;
		return SetWindowPos(window, nullptr, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
			SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
	}

public:
	explicit EditorWindow(bridge::Shared& ipc) : shared(ipc) { FUNKNOWN_CTOR }
	~EditorWindow() { close(); FUNKNOWN_DTOR }
	DECLARE_FUNKNOWN_METHODS

	bool isOpen() const { return attached; }

	tresult PLUGIN_API resizeView(IPlugView* requested, ViewRect* size) override {
		if (!window || view.get() != requested || !size)
			return kInvalidArgument;
		RECT current{};
		if (GetClientRect(window, &current) && current.right == size->getWidth() && current.bottom == size->getHeight())
			return kResultOk;
		return resize(*size) ? view->onSize(size) : kResultFalse;
	}

	void open(IEditController* controller, const std::string& title) {
		if (window) {
			ShowWindow(window, IsIconic(window) ? SW_RESTORE : SW_SHOW);
			SetForegroundWindow(window);
			return;
		}

		view = controller ? owned(controller->createView(ViewType::kEditor)) : nullptr;
		if (!view || view->isPlatformTypeSupported(kPlatformTypeHWND) != kResultOk) {
			close();
			bridge::publish(shared.editorStatus, bridge::editorUnavailable);
			return;
		}

		WNDCLASSW cls{};
		cls.lpfnWndProc = windowProc;
		cls.hInstance = GetModuleHandleW(nullptr);
		cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
		cls.lpszClassName = className;
		RegisterClassW(&cls);
		const auto caption = StringConvert::convert(title + " - Patchport");
		window = CreateWindowExW(0, className, reinterpret_cast<const wchar_t*>(caption.c_str()),
			style, CW_USEDEFAULT, CW_USEDEFAULT, 600, 400, nullptr, nullptr, cls.hInstance, this);

		ViewRect size{};
		if (window) {
			const bool hadSize = view->getSize(&size) == kResultOk && resize(size);
			view->setFrame(this);
			if (view->attached(window, kPlatformTypeHWND) == kResultOk) {
				attached = true;
				if (!hadSize && view->getSize(&size) == kResultOk)
					resize(size);
				ShowWindow(window, SW_SHOWNORMAL);
				SetForegroundWindow(window);
				bridge::publish(shared.editorStatus, bridge::editorOpen);
				return;
			}
		}
		close();
		bridge::publish(shared.editorStatus, bridge::editorUnavailable);
	}
};

} // namespace worker

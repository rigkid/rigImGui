#include "LayersWindow.h"

#include "core/RigKitEngine.h"
#include "core/util/UndoStack.h"
#include "ecs/MEcs.h"
#include "CLayer.h"
#include "CName.h"
#include "CSelection.h"
#include "rigGui.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <vector>

namespace rigkit {
namespace {

void selectOnly(MEcs& ecs, entt::entity e) {
	auto& reg = ecs.registry();
	for (auto ent : reg.view<ecs::CSelection>()) {
		auto& sel = reg.get<ecs::CSelection>(ent);
		sel.isSelected = (ent == e);
		sel.isMultiSelected = false;
		sel.selectionIndex = (ent == e) ? 0 : -1;
	}
	if (e != entt::null && reg.valid(e) && !reg.all_of<ecs::CSelection>(e)) {
		ecs::CSelection sel;
		sel.isSelected = true;
		sel.selectionIndex = 0;
		reg.emplace<ecs::CSelection>(e, sel);
	}
}

entt::entity selectedLayerEntity(MEcs& ecs) {
	auto& reg = ecs.registry();
	for (auto e : reg.view<ecs::CLayer, ecs::CSelection>()) {
		if (reg.get<ecs::CSelection>(e).isSelected) {
			return e;
		}
	}
	return entt::null;
}

std::vector<entt::entity> sortedLayersFrontFirst(MEcs& ecs) {
	auto& reg = ecs.registry();
	std::vector<entt::entity> out;
	for (auto e : reg.view<ecs::CLayer>()) {
		out.push_back(e);
	}
	std::sort(out.begin(), out.end(), [&](entt::entity a, entt::entity b) {
		const int oa = reg.get<ecs::CLayer>(a).order;
		const int ob = reg.get<ecs::CLayer>(b).order;
		if (oa != ob) {
			return oa > ob; // Top = front (higher order drawn first).
		}
		return entt::to_integral(a) > entt::to_integral(b);
	});
	return out;
}

} // namespace

LayersWindow::LayersWindow(const std::string& title) : SlotPanel(title) {
	setCategory("Host");
	PanelSlot hostSlot;
	hostSlot.id = "host.layers";
	hostSlot.label = "Layers";
	hostSlot.order = 100;
	hostSlot.isFallback = true;
	hostSlot.draw = [this]() { renderHostLayers(); };
	hostSlot.drawFooter = [this]() { renderHostLayersFooter(); };
	registerSlot(std::move(hostSlot));
}

void LayersWindow::renderHostLayers() {
	auto* engine = getEngine();
	if (!engine || !engine->getECSManager()) {
		ImGui::TextDisabled("No ECS");
		return;
	}
	auto* ecs = engine->getECSManager();
	auto& reg = ecs->registry();
	auto* shell = guiShell(*engine);
	UndoStack* undo = shell ? shell->undoStack() : nullptr;

	const auto ordered = sortedLayersFrontFirst(*ecs);
	std::vector<gui::LayerRowDesc> rows;
	rows.reserve(ordered.size());
	for (auto e : ordered) {
		const auto& layer = reg.get<ecs::CLayer>(e);
		gui::LayerRowDesc r;
		r.id = static_cast<uint64_t>(entt::to_integral(e));
		r.name = ecs->entityName(e);
		if (r.name.empty()) {
			r.name = "(layer)";
		}
		r.visible = layer.visible;
		r.locked = layer.locked;
		r.selected = reg.all_of<ecs::CSelection>(e) && reg.get<ecs::CSelection>(e).isSelected;
		r.dimmed = !layer.visible;
		r.allowRename = true;
		r.allowDrag = ordered.size() > 1;
		rows.push_back(std::move(r));
	}

	gui::LayerStackCallbacks cb;
	cb.onToggleVisible = [ecs, undo](uint64_t id, bool vis) {
		const auto e = static_cast<entt::entity>(id);
		auto& r = ecs->registry();
		if (!r.valid(e) || !r.all_of<ecs::CLayer>(e)) {
			return;
		}
		const bool prev = r.get<ecs::CLayer>(e).visible;
		r.get<ecs::CLayer>(e).visible = vis;
		if (undo) {
			undo->push(
				"Toggle Layer Visibility",
				[ecs, e, prev]() {
					if (ecs->registry().valid(e) && ecs->registry().all_of<ecs::CLayer>(e)) {
						ecs->registry().get<ecs::CLayer>(e).visible = prev;
					}
				},
				[ecs, e, vis]() {
					if (ecs->registry().valid(e) && ecs->registry().all_of<ecs::CLayer>(e)) {
						ecs->registry().get<ecs::CLayer>(e).visible = vis;
					}
				});
		}
	};
	cb.onToggleLock = [ecs, undo](uint64_t id, bool lck) {
		const auto e = static_cast<entt::entity>(id);
		auto& r = ecs->registry();
		if (!r.valid(e) || !r.all_of<ecs::CLayer>(e)) {
			return;
		}
		const bool prev = r.get<ecs::CLayer>(e).locked;
		r.get<ecs::CLayer>(e).locked = lck;
		if (undo) {
			undo->push(
				"Toggle Layer Lock",
				[ecs, e, prev]() {
					if (ecs->registry().valid(e) && ecs->registry().all_of<ecs::CLayer>(e)) {
						ecs->registry().get<ecs::CLayer>(e).locked = prev;
					}
				},
				[ecs, e, lck]() {
					if (ecs->registry().valid(e) && ecs->registry().all_of<ecs::CLayer>(e)) {
						ecs->registry().get<ecs::CLayer>(e).locked = lck;
					}
				});
		}
	};
	cb.onSelect = [ecs](uint64_t id, bool, bool) {
		selectOnly(*ecs, static_cast<entt::entity>(id));
	};
	cb.onRename = [ecs, undo](uint64_t id, const std::string& newName) {
		const auto e = static_cast<entt::entity>(id);
		auto& r = ecs->registry();
		if (!r.valid(e)) {
			return;
		}
		const std::string prev = ecs->entityName(e);
		r.emplace_or_replace<ecs::CName>(e, ecs::CName{newName});
		if (undo) {
			undo->push(
				"Rename Layer",
				[ecs, e, prev]() {
					if (ecs->registry().valid(e)) {
						ecs->registry().emplace_or_replace<ecs::CName>(e, ecs::CName{prev});
					}
				},
				[ecs, e, newName]() {
					if (ecs->registry().valid(e)) {
						ecs->registry().emplace_or_replace<ecs::CName>(e, ecs::CName{newName});
					}
				});
		}
	};
	cb.onDrop = [ecs, undo, ordered](uint64_t draggedId, uint64_t targetId,
									 gui::LayerDropZone zone) {
		auto& r = ecs->registry();
		const auto dragE = static_cast<entt::entity>(draggedId);
		const auto targE = static_cast<entt::entity>(targetId);
		if (dragE == targE || !r.valid(dragE) || !r.valid(targE)) {
			return;
		}
		// Capture old orders for undo.
		std::vector<std::pair<entt::entity, int>> before;
		for (auto e : ordered) {
			if (r.valid(e) && r.all_of<ecs::CLayer>(e)) {
				before.emplace_back(e, r.get<ecs::CLayer>(e).order);
			}
		}
		std::vector<entt::entity> next = ordered;
		next.erase(std::remove(next.begin(), next.end(), dragE), next.end());
		auto pos = std::find(next.begin(), next.end(), targE);
		if (pos == next.end()) {
			return;
		}
		if (zone == gui::LayerDropZone::After) {
			++pos;
		}
		next.insert(pos, dragE);
		std::vector<std::pair<entt::entity, int>> after;
		const int n = static_cast<int>(next.size());
		for (int i = 0; i < n; ++i) {
			const int newOrder = (n - 1) - i;
			if (r.valid(next[static_cast<size_t>(i)]) &&
				r.all_of<ecs::CLayer>(next[static_cast<size_t>(i)])) {
				r.get<ecs::CLayer>(next[static_cast<size_t>(i)]).order = newOrder;
				after.emplace_back(next[static_cast<size_t>(i)], newOrder);
			}
		}
		if (undo) {
			undo->push(
				"Reorder Layers",
				[ecs, before]() {
					for (const auto& [e, ord] : before) {
						if (ecs->registry().valid(e) && ecs->registry().all_of<ecs::CLayer>(e)) {
							ecs->registry().get<ecs::CLayer>(e).order = ord;
						}
					}
				},
				[ecs, after]() {
					for (const auto& [e, ord] : after) {
						if (ecs->registry().valid(e) && ecs->registry().all_of<ecs::CLayer>(e)) {
							ecs->registry().get<ecs::CLayer>(e).order = ord;
						}
					}
				});
		}
	};

	LayerStackStyle style;
	style.payloadTag = "RIG_HOST_LAYER";
	style.emptyText = "No CLayer entities";
	drawLayerStackBody("hostLayerStack", rows, cb, m_stackState, style);
}

void LayersWindow::renderHostLayersFooter() {
	auto* engine = getEngine();
	auto* ecs = engine ? engine->getECSManager() : nullptr;

	gui::LayerFooterOpts footer;
	footer.canAdd = (ecs != nullptr) || static_cast<bool>(m_onAddLayer);
	footer.onAdd = [this, ecs]() {
		if (m_onAddLayer) {
			m_onAddLayer();
			return;
		}
		if (!ecs) {
			return;
		}
		const auto existing = sortedLayersFrontFirst(*ecs);
		int maxOrder = -1;
		for (auto e : existing) {
			maxOrder = std::max(maxOrder, ecs->registry().get<ecs::CLayer>(e).order);
		}
		char nameBuf[48];
		std::snprintf(nameBuf, sizeof(nameBuf), "Layer %zu", existing.size() + 1);
		const entt::entity created = ecs->createEntity(nameBuf);
		ecs::CLayer L;
		L.order = maxOrder + 1;
		ecs->registry().emplace<ecs::CLayer>(created, L);
		selectOnly(*ecs, created);
	};

	const entt::entity sel = ecs ? selectedLayerEntity(*ecs) : entt::null;
	footer.canDelete = static_cast<bool>(m_onDeleteLayer) || (ecs && sel != entt::null);
	footer.onDelete = [this, ecs, sel]() {
		if (m_onDeleteLayer) {
			m_onDeleteLayer();
			return;
		}
		if (ecs && sel != entt::null && ecs->registry().valid(sel)) {
			ecs->destroyEntity(sel);
		}
	};

	drawLayerStackFooter(footer);
}

} // namespace rigkit

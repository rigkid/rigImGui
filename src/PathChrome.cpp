#include "PathChrome.h"

#include "UiDpi.h"

#include <algorithm>
#include <cmath>

namespace rigkit {
namespace {

float dist2(const glm::vec2& a, const glm::vec2& b) {
	const glm::vec2 d = a - b;
	return d.x * d.x + d.y * d.y;
}

bool isSegmentCmd(ecs::CPath::Cmd type) {
	return type != ecs::CPath::Cmd::MoveTo && type != ecs::CPath::Cmd::Close;
}

int contourClose(const ecs::CPath& path, int commandIndex) {
	const int n = static_cast<int>(path.commands.size());
	for (int i = commandIndex; i < n; ++i) {
		const auto type = path.commands[static_cast<size_t>(i)].type;
		if (type == ecs::CPath::Cmd::Close) {
			return i;
		}
		if (i > commandIndex && type == ecs::CPath::Cmd::MoveTo) {
			return -1;
		}
	}
	return -1;
}

int segmentAfter(const ecs::CPath& path, int ci) {
	const int n = static_cast<int>(path.commands.size());
	if (ci + 1 < n && isSegmentCmd(path.commands[static_cast<size_t>(ci + 1)].type)) {
		return ci + 1;
	}
	if (ci + 1 < n && path.commands[static_cast<size_t>(ci + 1)].type == ecs::CPath::Cmd::Close) {
		int b = ci;
		while (b > 0 && path.commands[static_cast<size_t>(b)].type != ecs::CPath::Cmd::MoveTo) {
			--b;
		}
		if (b + 1 < n && isSegmentCmd(path.commands[static_cast<size_t>(b + 1)].type) &&
			dist2(path.commands[static_cast<size_t>(ci)].p,
				  path.commands[static_cast<size_t>(b)].p) < 1e-8f) {
			return b + 1;
		}
	}
	return -1;
}

bool anchorSegments(const ecs::CPath& path, int ci, int& inIdx, int& outIdx) {
	inIdx = -1;
	outIdx = -1;
	const int n = static_cast<int>(path.commands.size());
	const auto& c = path.commands[static_cast<size_t>(ci)];
	if (c.type == ecs::CPath::Cmd::Close) {
		return false;
	}
	if (c.type == ecs::CPath::Cmd::MoveTo) {
		if (ci + 1 < n && isSegmentCmd(path.commands[static_cast<size_t>(ci + 1)].type)) {
			outIdx = ci + 1;
		}
		const int close = contourClose(path, ci);
		if (close > 0) {
			const auto& last = path.commands[static_cast<size_t>(close - 1)];
			if (isSegmentCmd(last.type) && dist2(last.p, c.p) < 1e-8f) {
				inIdx = close - 1;
			}
		}
		return inIdx >= 0 || outIdx >= 0;
	}
	inIdx = ci;
	outIdx = segmentAfter(path, ci);
	return true;
}

bool endpointIsSmooth(const ecs::CPath& path, int commandIndex) {
	if (commandIndex < 0 || commandIndex >= static_cast<int>(path.commands.size())) {
		return false;
	}
	int inIdx = -1;
	int outIdx = -1;
	if (!anchorSegments(path, commandIndex, inIdx, outIdx)) {
		return false;
	}
	const glm::vec2 p = inIdx >= 0 ? path.commands[static_cast<size_t>(inIdx)].p
								   : path.commands[static_cast<size_t>(commandIndex)].p;
	if (inIdx >= 0) {
		const auto& cin = path.commands[static_cast<size_t>(inIdx)];
		if (cin.type == ecs::CPath::Cmd::QuadTo || cin.type == ecs::CPath::Cmd::ArcTo) {
			return true;
		}
		if (cin.type == ecs::CPath::Cmd::CubicTo && dist2(cin.c2, p) > 1e-8f) {
			return true;
		}
	}
	if (outIdx >= 0) {
		const auto& cout = path.commands[static_cast<size_t>(outIdx)];
		if (cout.type == ecs::CPath::Cmd::QuadTo || cout.type == ecs::CPath::Cmd::ArcTo) {
			return true;
		}
		if (cout.type == ecs::CPath::Cmd::CubicTo && dist2(cout.c1, p) > 1e-8f) {
			return true;
		}
	}
	return false;
}

bool nodeIsSquare(const ecs::CPath& path, int commandIndex, int nodeTypeDisplay) {
	if (nodeTypeDisplay == 1) {
		return false;
	}
	if (nodeTypeDisplay == 2) {
		return true;
	}
	return !endpointIsSmooth(path, commandIndex);
}

bool showHandlesForNode(const PathChromeStyle& style, int selectedCommand, int nodeIndex) {
	if (!style.showHandles) {
		return false;
	}
	if (!style.handlesOnSelectedOnly) {
		return true;
	}
	return nodeIndex == selectedCommand;
}

void drawKnob(ImDrawList* dl, const ImVec2& pt, float r, ImU32 fill, ImU32 outline, bool square) {
	if (square) {
		const ImVec2 a{pt.x - r, pt.y - r};
		const ImVec2 b{pt.x + r, pt.y + r};
		dl->AddRectFilled(a, b, fill);
		if ((outline & IM_COL32_A_MASK) != 0) {
			dl->AddRect(a, b, outline, 0.f, 0, uiPx(1.2f));
		}
	} else {
		dl->AddCircleFilled(pt, r, fill);
		if ((outline & IM_COL32_A_MASK) != 0) {
			dl->AddCircle(pt, r, outline, 0, uiPx(1.2f));
		}
	}
}

void drawNode(ImDrawList* dl, const ImVec2& pt, float r, ImU32 fill, ImU32 outline, bool square) {
	if (square) {
		const ImVec2 a{pt.x - r, pt.y - r};
		const ImVec2 b{pt.x + r, pt.y + r};
		dl->AddRectFilled(a, b, fill);
		dl->AddRect(a, b, outline, 0.f, 0, uiPx(1.5f));
	} else {
		dl->AddCircleFilled(pt, r, fill);
		dl->AddCircle(pt, r, outline, 0, uiPx(1.5f));
	}
}

ImVec2 mapPoint(const CanvasMap2D& map, const glm::vec2& p, const PathLocalXform2D* localXf,
				float ca, float sa) {
	if (!localXf) {
		return map.toScreen(p);
	}
	return map.toScreen(
		{localXf->offset.x + p.x * ca - p.y * sa, localXf->offset.y + p.x * sa + p.y * ca});
}

void drawCubicScreen(ImDrawList* dl, const ImVec2& p0, const ImVec2& c1, const ImVec2& c2,
					 const ImVec2& p3, ImU32 col, float thickness, int steps = 20) {
	ImVec2 prev = p0;
	for (int i = 1; i <= steps; ++i) {
		const float t = static_cast<float>(i) / static_cast<float>(steps);
		const float u = 1.f - t;
		const float b0 = u * u * u;
		const float b1 = 3.f * u * u * t;
		const float b2 = 3.f * u * t * t;
		const float b3 = t * t * t;
		const ImVec2 cur(b0 * p0.x + b1 * c1.x + b2 * c2.x + b3 * p3.x,
						 b0 * p0.y + b1 * c1.y + b2 * c2.y + b3 * p3.y);
		dl->AddLine(prev, cur, col, thickness);
		prev = cur;
	}
}

} // namespace

float pathChromeHitContent(const CanvasMap2D& map, const PathChromeStyle& style) {
	const float scale = (map.scale > 0.05f) ? map.scale : 0.05f;
	return uiPx(style.nodePx + 3.5f) / scale;
}

void drawPathOutline(ImDrawList* dl, const CanvasMap2D& map, const ecs::CPath& path, ImU32 col,
					 float thicknessPx, const PathLocalXform2D* localXf) {
	if (!dl || map.scale <= 0.f || path.commands.empty()) {
		return;
	}
	const float ca = localXf ? std::cos(localXf->angleRad) : 1.f;
	const float sa = localXf ? std::sin(localXf->angleRad) : 0.f;
	using Cmd = ecs::CPath::Cmd;
	ImVec2 contourStart{};
	ImVec2 prev{};
	bool haveStart = false;
	bool havePrev = false;
	for (const auto& cmd : path.commands) {
		switch (cmd.type) {
		case Cmd::MoveTo:
			contourStart = prev = mapPoint(map, cmd.p, localXf, ca, sa);
			haveStart = havePrev = true;
			break;
		case Cmd::LineTo:
		case Cmd::ArcTo: {
			const ImVec2 cur = mapPoint(map, cmd.p, localXf, ca, sa);
			if (havePrev) {
				dl->AddLine(prev, cur, col, thicknessPx);
			}
			prev = cur;
			havePrev = true;
			break;
		}
		case Cmd::CubicTo: {
			const ImVec2 cur = mapPoint(map, cmd.p, localXf, ca, sa);
			if (havePrev) {
				drawCubicScreen(dl, prev, mapPoint(map, cmd.c1, localXf, ca, sa),
								mapPoint(map, cmd.c2, localXf, ca, sa), cur, col, thicknessPx);
			}
			prev = cur;
			havePrev = true;
			break;
		}
		case Cmd::QuadTo: {
			const ImVec2 cur = mapPoint(map, cmd.p, localXf, ca, sa);
			if (havePrev) {
				const ImVec2 q = mapPoint(map, cmd.c1, localXf, ca, sa);
				const ImVec2 c1(prev.x + (q.x - prev.x) * (2.f / 3.f),
								prev.y + (q.y - prev.y) * (2.f / 3.f));
				const ImVec2 c2(cur.x + (q.x - cur.x) * (2.f / 3.f),
								cur.y + (q.y - cur.y) * (2.f / 3.f));
				drawCubicScreen(dl, prev, c1, c2, cur, col, thicknessPx);
			}
			prev = cur;
			havePrev = true;
			break;
		}
		case Cmd::Close:
			if (haveStart && havePrev) {
				dl->AddLine(prev, contourStart, col, thicknessPx);
			}
			haveStart = havePrev = false;
			break;
		}
	}
}

void drawPathAnchors(ImDrawList* dl, const CanvasMap2D& map, const ecs::CPath& path,
					 int selectedCommand, const PathChromeStyle& style, PathChromePart selectedPart,
					 const PathLocalXform2D* localXf) {
	if (!dl || map.scale <= 0.f) {
		return;
	}
	const float ca = localXf ? std::cos(localXf->angleRad) : 1.f;
	const float sa = localXf ? std::sin(localXf->angleRad) : 0.f;
	glm::vec2 prev{};
	int prevCi = -1;
	bool havePrev = false;
	const bool squareHandle = style.handleShape == 1;
	const float handleR = uiPx(style.handlePx);
	const float nodeR = uiPx(style.nodePx);
	const float nodeSelR = uiPx(style.nodePx + 1.5f);
	const float stem = uiPx(1.f);
	for (int ci = 0; ci < static_cast<int>(path.commands.size()); ++ci) {
		const auto& c = path.commands[static_cast<size_t>(ci)];
		if (c.type == ecs::CPath::Cmd::Close) {
			havePrev = false;
			continue;
		}
		const ImVec2 ps = mapPoint(map, c.p, localXf, ca, sa);
		if ((c.type == ecs::CPath::Cmd::CubicTo || c.type == ecs::CPath::Cmd::QuadTo) && havePrev) {
			const ImVec2 prevS = mapPoint(map, prev, localXf, ca, sa);
			const bool showC1 = showHandlesForNode(style, selectedCommand, prevCi);
			const bool showC2 = showHandlesForNode(style, selectedCommand, ci);
			if (c.type == ecs::CPath::Cmd::CubicTo) {
				if (showC1) {
					const ImVec2 c1s = mapPoint(map, c.c1, localXf, ca, sa);
					const bool selC1 =
						(ci == selectedCommand && selectedPart == PathChromePart::Control1);
					dl->AddLine(prevS, c1s, style.handleCol, stem);
					drawKnob(dl, c1s, handleR, selC1 ? style.handleSelected : style.handleFill,
							 style.handleOutline, squareHandle);
				}
				if (showC2) {
					const ImVec2 c2s = mapPoint(map, c.c2, localXf, ca, sa);
					const bool selC2 =
						(ci == selectedCommand && selectedPart == PathChromePart::Control2);
					dl->AddLine(ps, c2s, style.handleCol, stem);
					drawKnob(dl, c2s, handleR, selC2 ? style.handleSelected : style.handleFill,
							 style.handleOutline, squareHandle);
				}
			} else if (showC1 || showC2) {
				const ImVec2 c1s = mapPoint(map, c.c1, localXf, ca, sa);
				const bool selC1 =
					(ci == selectedCommand && selectedPart == PathChromePart::Control1);
				dl->AddLine(prevS, c1s, style.handleCol, stem);
				drawKnob(dl, c1s, handleR, selC1 ? style.handleSelected : style.handleFill,
						 style.handleOutline, squareHandle);
			}
		}
		const bool selected =
			(ci == selectedCommand) &&
			(selectedPart == PathChromePart::Endpoint || selectedPart == PathChromePart::None);
		const float r = selected ? nodeSelR : nodeR;
		const ImU32 fill = selected ? style.nodeSelected : style.nodeFill;
		drawNode(dl, ps, r, fill, style.nodeOutline, nodeIsSquare(path, ci, style.nodeTypeDisplay));
		prev = c.p;
		prevCi = ci;
		havePrev = true;
	}
}

void drawPenPreview(ImDrawList* dl, const CanvasMap2D& map, const glm::vec2* fromContent,
					bool hasOutgoing, const glm::vec2& outgoingContent,
					const glm::vec2& downContent, const glm::vec2& mouseContent, ImU32 curveCol,
					ImU32 handleCol) {
	if (!dl || map.scale <= 0.f) {
		return;
	}
	const glm::vec2 drag = mouseContent - downContent;
	const glm::vec2 c2 = downContent - drag;
	const glm::vec2 outHandle = downContent + drag;

	if (fromContent && glm::length(*fromContent - downContent) > 1e-4f) {
		const glm::vec2 c1 = hasOutgoing
								 ? outgoingContent
								 : (*fromContent + (downContent - *fromContent) * (1.f / 3.f));
		drawCubicScreen(dl, map.toScreen(*fromContent), map.toScreen(c1), map.toScreen(c2),
						map.toScreen(downContent), curveCol, uiPx(1.5f), 24);
		if (hasOutgoing) {
			dl->AddLine(map.toScreen(*fromContent), map.toScreen(c1), handleCol, uiPx(1.f));
			dl->AddCircleFilled(map.toScreen(c1), uiPx(3.f), handleCol);
		}
	}

	const ImVec2 downS = map.toScreen(downContent);
	const ImVec2 outS = map.toScreen(outHandle);
	const ImVec2 c2S = map.toScreen(c2);
	dl->AddLine(downS, outS, handleCol, uiPx(1.f));
	dl->AddLine(downS, c2S, handleCol, uiPx(1.f));
	dl->AddCircleFilled(outS, uiPx(3.5f), handleCol);
	dl->AddCircleFilled(c2S, uiPx(3.5f), handleCol);
	dl->AddCircleFilled(downS, uiPx(4.f), IM_COL32(255, 180, 80, 255));
}

void drawPenRubberBand(ImDrawList* dl, const CanvasMap2D& map, const glm::vec2& fromContent,
					   bool hasOutgoing, const glm::vec2& outgoingContent,
					   const glm::vec2& mouseContent, bool previewCurve, ImU32 curveCol,
					   ImU32 handleCol) {
	if (!dl || map.scale <= 0.f) {
		return;
	}
	const ImVec2 fromS = map.toScreen(fromContent);
	const ImVec2 mouseS = map.toScreen(mouseContent);
	if (hasOutgoing) {
		const glm::vec2 in = fromContent - (outgoingContent - fromContent);
		const ImVec2 outS = map.toScreen(outgoingContent);
		const ImVec2 inS = map.toScreen(in);
		dl->AddLine(fromS, outS, handleCol, uiPx(1.f));
		dl->AddLine(fromS, inS, handleCol, uiPx(1.f));
		dl->AddCircleFilled(outS, uiPx(3.5f), handleCol);
		dl->AddCircleFilled(inS, uiPx(3.5f), handleCol);
	}
	if (previewCurve && hasOutgoing) {
		const glm::vec2 c2 = mouseContent + (fromContent - mouseContent) * (1.f / 3.f);
		drawCubicScreen(dl, fromS, map.toScreen(outgoingContent), map.toScreen(c2), mouseS,
						curveCol, uiPx(1.5f), 20);
	} else {
		dl->AddLine(fromS, mouseS, curveCol, uiPx(1.5f));
	}
	dl->AddCircleFilled(fromS, uiPx(4.f), IM_COL32(255, 180, 80, 255));
}

} // namespace rigkit

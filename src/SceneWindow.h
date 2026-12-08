#pragma once

#include "ImGuiPanel.h"

#include <entt/entt.hpp>

namespace rigkit {

/**
 * @brief Entity list / hierarchy over CRelationship + CSelection.
 * @details TreeNode + parent drag for the host Scene graph. Layer stacks with
 *          eye / lock / preview / mask / footer use LayerStack (and StackListChrome);
 *          do not fork a second row grammar here.
 */
class SceneWindow : public ImGuiPanel {
  public:
	explicit SceneWindow(const std::string& title = "Scene");

  protected:
	void renderContents() override;

  private:
	void selectOnly(entt::entity e);
};

} // namespace rigkit

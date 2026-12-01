#pragma once

#include <string>

namespace rigkit {

class Mui;
class RigKitEngine;

/// Host menu - App / File / Edit / View / Help. Image when the app has some.
/// Tool picks live on the Toolbar rail (View > Toolbar), not a top-level menu.
class HostMenuBar {
  public:
	explicit HostMenuBar(Mui* ui);

	void setEngine(RigKitEngine* engine) { m_engine = engine; }
	void render();

  private:
	Mui* m_ui = nullptr;
	RigKitEngine* m_engine = nullptr;
	bool m_openWorkspaceSavePopup = false;
	char m_workspaceNameBuf[64] = {};

	void renderAppMenu();
	void renderFileMenu();
	void renderEditMenu();
	void renderItemMenu();
	void renderImageMenu();
	void renderViewMenu();
	void renderHelpMenu();
	void renderWorkspaceMenu();
	void renderWorkspaceSavePopup();
};

} // namespace rigkit

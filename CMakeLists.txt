# Read pack name
file(READ "${CMAKE_CURRENT_LIST_DIR}/pack.json" PACK_JSON)
string(JSON PACK_NAME GET "${PACK_JSON}" name)

# Hosts that already link PDF-Writer's bundled FreeType (Relay) must not
# also pull Freetype::Freetype — two FT copies collide at link (FT_Done_Face).
option(RIGIMGUI_SYSTEM_FREETYPE
	"Link system FreeType (OFF: headers only; symbols from PDF-Writer bundled FT)"
	ON)

# Scene / Layers / handles need component headers and PrimitiveBounds.
set(_rigComponent_dir "${CMAKE_CURRENT_LIST_DIR}/../rigComponent")
set(_rigComponent_src "${_rigComponent_dir}/src")
if(NOT EXISTS "${_rigComponent_src}/CRelationship.h")
	message(FATAL_ERROR "rigImGui host shell requires packs/rigComponent next to rigImGui")
endif()
# OrthoViewWindow / CameraViewWindow present through SMeshPresent3D. Optional
# sibling — 2D apps omit it; only TUs that open those panels need the link.
set(_rigRender3D_src "")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../rigRender3D/src/SMeshPresent3D.h")
	set(_rigRender3D_src "${CMAKE_CURRENT_LIST_DIR}/../rigRender3D/src")
elseif(DEFINED RIGKIT_ROOT AND EXISTS "${RIGKIT_ROOT}/packs/rigRender3D/src/SMeshPresent3D.h")
	set(_rigRender3D_src "${RIGKIT_ROOT}/packs/rigRender3D/src")
endif()
set(_rigSystems_src "")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../rigSystems/src/OrbitNav.h")
	set(_rigSystems_src "${CMAKE_CURRENT_LIST_DIR}/../rigSystems/src")
elseif(DEFINED RIGKIT_ROOT AND EXISTS "${RIGKIT_ROOT}/packs/rigSystems/src/OrbitNav.h")
	set(_rigSystems_src "${RIGKIT_ROOT}/packs/rigSystems/src")
endif()
set(_rigSystems_dir "")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../rigSystems/CMakeLists.txt")
	set(_rigSystems_dir "${CMAKE_CURRENT_LIST_DIR}/../rigSystems")
elseif(DEFINED RIGKIT_ROOT AND EXISTS "${RIGKIT_ROOT}/packs/rigSystems/CMakeLists.txt")
	set(_rigSystems_dir "${RIGKIT_ROOT}/packs/rigSystems")
endif()
if(NOT TARGET rigComponent)
	add_subdirectory("${_rigComponent_dir}" "${CMAKE_BINARY_DIR}/packs/rigComponent")
endif()
if(NOT TARGET rigGui)
	if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../rigGui/CMakeLists.txt")
		set(_rigGui_dir "${CMAKE_CURRENT_LIST_DIR}/../rigGui")
	elseif(DEFINED RIGKIT_ROOT AND EXISTS "${RIGKIT_ROOT}/packs/rigGui/CMakeLists.txt")
		set(_rigGui_dir "${RIGKIT_ROOT}/packs/rigGui")
	endif()
	if(_rigGui_dir)
		add_subdirectory("${_rigGui_dir}" "${CMAKE_BINARY_DIR}/packs/rigGui")
	endif()
endif()

# stb_image_write for File to Export PNG (from host GLFW deps).
set(_stb_write_dir "")
if(DEFINED RIGKIT_ROOT AND EXISTS "${RIGKIT_ROOT}/third_party/glfw/deps/stb_image_write.h")
	set(_stb_write_dir "${RIGKIT_ROOT}/third_party/glfw/deps")
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../third_party/glfw/deps/stb_image_write.h")
	set(_stb_write_dir "${CMAKE_CURRENT_LIST_DIR}/../../third_party/glfw/deps")
endif()
if(_stb_write_dir STREQUAL "")
	message(FATAL_ERROR "rigImGui Export PNG needs third_party/glfw/deps/stb_image_write.h")
endif()

# rigImGui host shell - themes/fonts via ImGuiStyleKit
set(PACK_SOURCES
    src/rigImGui.cpp
    src/rigImGui.h
    src/Mui.cpp
    src/MuiHostPanels.cpp
    src/MuiStatusBar.cpp
    src/MuiToolRail.cpp
    src/MuiWorkspaces.cpp
    src/Mui.h
    src/FileThumbnailTypes.h
    src/GizmoOp.h
    src/UiPrefs.h
    src/ImGuiStyleKit.cpp
    src/ImGuiStyleKit.h
    src/MWindow.cpp
    src/MWindow.h
    src/ImGuiPanel.cpp
    src/ImGuiPanel.h
    src/SlotPanel.cpp
    src/SlotPanel.h
    src/HostMenuBar.cpp
    src/HostMenuBar.h
    src/LogWindow.cpp
    src/LogWindow.h
    src/MidiMapWindow.cpp
    src/MidiMapWindow.h
    src/WindowManagerPanel.cpp
    src/WindowManagerPanel.h
    src/ImGuiWindow.cpp
    src/ImGuiWindow.h
    src/DebugPanel.cpp
    src/DebugPanel.h
    src/PropertiesWindow.cpp
    src/PropertiesWindow.h
    src/EntitiesWindow.cpp
    src/EntitiesWindow.h
    src/PresentUiPanels.cpp
    src/PresentUiPanels.h
    src/PropEditors.cpp
    src/PropEditors.h
    src/ImGuiExpr.cpp
    src/ImGuiExpr.h
    src/PreferencesPanel.cpp
    src/PreferencesPanel.h
    src/ThemePanel.cpp
    src/ThemePanel.h
    src/ThemePicker.cpp
    src/ThemePicker.h
    src/TtfKern.cpp
    src/TtfKern.h
    src/ShortcutManager.cpp
    src/ShortcutManager.h
    src/ShortcutsPanel.cpp
    src/ShortcutsPanel.h
    src/StatusBar.cpp
    src/StatusBar.h
    src/SceneWindow.cpp
    src/SceneWindow.h
    src/LayersWindow.cpp
    src/LayersWindow.h
    src/ViewportWindow.cpp
    src/ViewportWindow.h
    src/FileDialogs.cpp
    src/FileDialogs.h
    src/ThumbnailCache.cpp
    src/ThumbnailCache.h
    src/UiDpi.h
    src/FontPicker.cpp
    src/FontPicker.h
    src/PresetBar.cpp
    src/PresetBar.h
    src/ExportPng.cpp
    src/ExportPng.h
    src/PresentImage.h
    src/Rulers.cpp
    src/Rulers.h
    src/Canvas2D.cpp
    src/Canvas2D.h
    src/PathChrome.cpp
    src/PathChrome.h
    src/Gizmo2D.cpp
    src/Gizmo2D.h
    src/CurveEditor.cpp
    src/CurveEditor.h
    src/Handle2D.cpp
    src/Handle2D.h
    src/AnchorPad.cpp
    src/AnchorPad.h
    src/InputSpin.cpp
    src/InputSpin.h
    src/EntityPick.cpp
    src/EntityPick.h
    src/ReorderDragDrop.cpp
    src/ReorderDragDrop.h
    src/ChainEditor.cpp
    src/ChainEditor.h
    src/UiControls.cpp
    src/UiControls.h
    src/DualColorSlots.cpp
    src/DualColorSlots.h
    src/Led.cpp
    src/Led.h
    src/LayerEyeLock.cpp
    src/LayerEyeLock.h
    src/LayerStack.cpp
    src/LayerStack.h
    src/StackListChrome.cpp
    src/StackListChrome.h
    src/SelectableText.cpp
    src/SelectableText.h
    src/ImMidiMapperImpl.cpp
)

add_library(${PACK_NAME} STATIC ${PACK_SOURCES})
target_link_libraries(${PACK_NAME} PUBLIC rigkit glfw rigComponent rigGui)
# One shared optional-UI gate for every pack that links rigImGui (Gate D /
# docs/contract/ui.md). Prefer #if defined(RIGKIT_HAS_RIGIMGUI) over per-pack defines.
target_compile_definitions(${PACK_NAME} PUBLIC RIGKIT_HAS_RIGIMGUI=1)
if(WIN32)
	target_link_libraries(${PACK_NAME} PRIVATE Psapi)
endif()
target_include_directories(${PACK_NAME} PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/src"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/imgui"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/imgui/backends"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/ImMidiMapper"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/IconFontCppHeaders"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/imgui-filebrowser"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/ImGuizmo"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/implot"
    "${CMAKE_CURRENT_LIST_DIR}/fonts"
    "${_rigComponent_src}"
    "${_stb_write_dir}"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/stb"
)
if(_rigRender3D_src)
	target_sources(${PACK_NAME} PRIVATE src/OrthoViewWindow.cpp src/OrthoViewWindow.h)
	target_include_directories(${PACK_NAME} PUBLIC "${_rigRender3D_src}")
	# orbitTruckDelta is header-only; OrthoView pan needs the include even when
	# CameraViewWindow (full OrbitNav link) is omitted.
	if(_rigSystems_src)
		target_include_directories(${PACK_NAME} PUBLIC "${_rigSystems_src}")
		if(_rigSystems_dir AND NOT TARGET rigSystems)
			add_subdirectory("${_rigSystems_dir}" "${CMAKE_BINARY_DIR}/packs/rigSystems")
		endif()
		target_sources(${PACK_NAME} PRIVATE src/CameraViewWindow.cpp src/CameraViewWindow.h)
		if(TARGET rigSystems)
			target_link_libraries(${PACK_NAME} PUBLIC rigSystems)
		endif()
	endif()
endif()

file(GLOB DEP_SOURCES
    "third_party/imgui/*.cpp"
    "third_party/imgui/backends/imgui_impl_glfw.cpp"
    "third_party/imgui/backends/imgui_impl_opengl3.cpp"
)
target_sources(${PACK_NAME} PRIVATE ${DEP_SOURCES}
	"${CMAKE_CURRENT_LIST_DIR}/third_party/implot/implot.cpp"
	"${CMAKE_CURRENT_LIST_DIR}/third_party/implot/implot_items.cpp"
)

# On the host GLES path (Pi native GLES2, desktop ANGLE) the vendored backend
# must build as ES2: without IMGUI_IMPL_OPENGL_ES2 its loader looks for desktop
# GL entry points, ImGui_ImplOpenGL3_Init fails, and Mui runs with no renderer
# backend (shutdown then dereferences the null backend data). Mirrors the
# RIGKIT_GLES selection in the host CMakeLists; the define only affects this
# pack's own translation units.
if(RIGKIT_GLES OR RIGKIT_USE_ANGLE OR
   (NOT APPLE AND (CMAKE_SYSTEM_PROCESSOR MATCHES "arm" OR CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")))
	target_compile_definitions(${PACK_NAME} PRIVATE IMGUI_IMPL_OPENGL_ES2)
endif()

find_package(Freetype QUIET)
# MSYS2's libfreetype.a is a GNU archive (stack protector, libpng, dllimport
# setjmp). clang-cl / lld-link cannot link it. Skip it and use the stb font
# path. A clang-cl or Pi FreeType still links through the branch below.
set(_ft_skip_mingw FALSE)
if(Freetype_FOUND AND FREETYPE_LIBRARY_RELEASE MATCHES "\\.a$"
   AND CMAKE_CXX_COMPILER MATCHES "clang-cl")
	message(STATUS "rigImGui: skipping MinGW FreeType ${FREETYPE_LIBRARY_RELEASE}")
	set(Freetype_FOUND FALSE)
	set(_ft_skip_mingw TRUE)
endif()
if(NOT Freetype_FOUND AND NOT _ft_skip_mingw)
	find_package(PkgConfig QUIET)
	if(PkgConfig_FOUND)
		pkg_check_modules(FREETYPE QUIET IMPORTED_TARGET freetype2)
	endif()
endif()
if((Freetype_FOUND OR TARGET PkgConfig::FREETYPE) AND NOT _ft_skip_mingw)
	target_sources(${PACK_NAME} PRIVATE
		"${CMAKE_CURRENT_LIST_DIR}/third_party/imgui/misc/freetype/imgui_freetype.cpp")
	target_include_directories(${PACK_NAME} PUBLIC
		"${CMAKE_CURRENT_LIST_DIR}/third_party/imgui/misc/freetype")
	target_compile_definitions(${PACK_NAME} PUBLIC IMGUI_ENABLE_FREETYPE)
	if(RIGIMGUI_SYSTEM_FREETYPE)
		if(Freetype_FOUND)
			target_link_libraries(${PACK_NAME} PUBLIC Freetype::Freetype)
		else()
			target_link_libraries(${PACK_NAME} PUBLIC PkgConfig::FREETYPE)
		endif()
		message(STATUS "Configured pack: ${PACK_NAME} (rigImGui host shell, FreeType wght)")
	else()
		# Compile imgui_freetype against system headers; do not link the DLL
		# import lib. Relay resolves FT from PDF-Writer's bundled static lib.
		if(Freetype_FOUND)
			get_target_property(_ft_inc Freetype::Freetype INTERFACE_INCLUDE_DIRECTORIES)
			if(_ft_inc)
				target_include_directories(${PACK_NAME} PRIVATE ${_ft_inc})
			endif()
		elseif(TARGET PkgConfig::FREETYPE)
			target_include_directories(${PACK_NAME} PRIVATE ${FREETYPE_INCLUDE_DIRS})
		endif()
		message(STATUS "Configured pack: ${PACK_NAME} (rigImGui host shell, FreeType headers only)")
	endif()
else()
	message(STATUS "Configured pack: ${PACK_NAME} (rigImGui host shell, no FreeType)")
endif()

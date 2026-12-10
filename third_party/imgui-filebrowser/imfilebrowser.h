#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef _WINBASE_
extern "C" __declspec(dllimport) unsigned long __stdcall GetLogicalDrives(void);
extern "C" __declspec(dllimport) unsigned int __stdcall GetDriveTypeA(const char *);
extern "C" __declspec(dllimport) unsigned long __stdcall GetFileAttributesW(const wchar_t *);
#endif
#endif

#ifndef IMGUI_VERSION
#   error "include imgui.h before this header"
#endif

// CursorPosPrevLine / IsSetPos - cancel-preview overlay must reseat SameLine
// layout without a trailing SetCursorScreenPos (ImGui 1.89+ EndChild assert).
#include "imgui_internal.h"

using ImGuiFileBrowserFlags = std::uint32_t;

enum ImGuiFileBrowserFlags_ : std::uint32_t
{
    ImGuiFileBrowserFlags_SelectDirectory       = 1 << 0,  // select directory instead of regular file
    ImGuiFileBrowserFlags_EnterNewFilename      = 1 << 1,  // allow user to enter new filename when selecting regular file
    ImGuiFileBrowserFlags_NoModal               = 1 << 2,  // file browsing window is modal by default. specify this to use a popup window
    ImGuiFileBrowserFlags_NoTitleBar            = 1 << 3,  // hide window title bar
    ImGuiFileBrowserFlags_NoStatusBar           = 1 << 4,  // hide status bar at the bottom of browsing window
    ImGuiFileBrowserFlags_CloseOnEsc            = 1 << 5,  // close file browser when pressing 'ESC'
    ImGuiFileBrowserFlags_CreateNewDir          = 1 << 6,  // allow user to create new directory
    ImGuiFileBrowserFlags_MultipleSelection     = 1 << 7,  // allow user to select multiple files. this will hide ImGuiFileBrowserFlags_EnterNewFilename
    ImGuiFileBrowserFlags_HideRegularFiles      = 1 << 8,  // hide regular files when ImGuiFileBrowserFlags_SelectDirectory is enabled
    ImGuiFileBrowserFlags_ConfirmOnEnter        = 1 << 9,  // confirm selection when pressing 'ENTER'
    ImGuiFileBrowserFlags_SkipItemsCausingError = 1 << 10, // when entering a new directory, any error will interrupt the process, causing the file browser to fall back to the working directory.
                                                           // with this flag, if an error is caused by a specific item in the directory, that item will be skipped, allowing the process to continue.
    ImGuiFileBrowserFlags_EditPathString        = 1 << 11, // allow user to directly edit the whole path string
};

namespace ImGui
{
    class FileBrowser
    {
    public:

        explicit FileBrowser(
            ImGuiFileBrowserFlags flags = 0,
            std::filesystem::path defaultDirectory = {});

        FileBrowser(const FileBrowser &copyFrom);

        FileBrowser &operator=(const FileBrowser &copyFrom);

        ~FileBrowser();

        // set the window position (in pixels)
        // default is centered
        void SetWindowPos(int posX, int posY) noexcept;

        // set the window size (in pixels)
        // default is (700, 450)
        void SetWindowSize(int width, int height) noexcept;

        // set the window title text
        void SetTitle(std::string title);

        // Ctrl+click, Shift+click, and Ctrl+A. Off for save and single-file dialogs.
        void SetMultipleSelection(bool enabled) noexcept;

        // open the browsing window
        void Open();

        // close the browsing window
        void Close();

        // hide the window / popup without clearing a pending selection
        void Dismiss();

        // the browsing window is opened or not
        bool IsOpened() const noexcept;

        // display the browsing window if opened
        void Display();

        // listing + OK/Cancel inside an already-open ImGui window (IWindow host)
        void DrawContents();

        // true: Dismiss() does not CloseCurrentPopup (host owns the window)
        void SetWindowHosted(bool hosted) noexcept;

        // returns true when there is a selected filename
        bool HasSelected() const noexcept;

        // set current browsing directory
        bool SetDirectory(const std::filesystem::path &dir = {});

        // Jump to a dropped file or folder. A folder becomes the current
        // directory. A file opens its parent and is selected (and, on a save
        // dialog, fills the file name). Does not confirm the dialog.
        void RevealPath(const std::filesystem::path &path);

        // legacy interface. use SetDirectory instead.
        bool SetPwd(const std::filesystem::path &dir = {})
        {
            return SetDirectory(dir);
        }

        // get current browsing directory
        const std::filesystem::path &GetDirectory() const noexcept;

        // legacy interface. use GetDirectory instead.
        const std::filesystem::path &GetPwd() const noexcept
        {
            return GetDirectory();
        }

        // returns selected filename. make sense only when HasSelected returns true
        // when ImGuiFileBrowserFlags_MultipleSelection is enabled, only one of
        // selected filename will be returned
        std::filesystem::path GetSelected() const;

        // returns all selected filenames.
        // when ImGuiFileBrowserFlags_MultipleSelection is enabled, use this
        // instead of GetSelected
        std::vector<std::filesystem::path> GetMultiSelected() const;

        // set selected filename to empty
        void ClearSelected();

        // (optional) set file type filters. eg. { ".h", ".cpp", ".hpp" }
        // ".*" matches any file types
        void SetTypeFilters(const std::vector<std::string> &typeFilters);

        // set currently applied type filter
        // default value is 0 (the first type filter)
        void SetCurrentTypeFilterIndex(int index);

        // current type-filter string (e.g. ".gcode"); empty when none set
        const std::string &GetCurrentTypeFilter() const noexcept;

        // when ImGuiFileBrowserFlags_EnterNewFilename is set
        // this function will pre-fill the input dialog with a filename.
        void SetInputName(std::string_view input);

        // Left quick-access sidebar (RigKit). Empty = no sidebar.
        void ClearQuickAccess();
        void AddQuickAccess(std::string label, std::filesystem::path path);
        void SetQuickAccessWidth(float width) noexcept;

        // User-pinned quick-access folders (RigKit). Fixed entries come from
        // AddQuickAccess; pinned ones are added by right-clicking a folder in
        // the file list and removed via right-click "Unpin" in the sidebar.
        // SetPinnedQuickAccess replaces the pinned set (host restore / mirror).
        void SetPinnedQuickAccess(const std::vector<std::filesystem::path> &paths);
        std::vector<std::filesystem::path> GetPinnedQuickAccess() const;
        // true once after the user pinned or unpinned; host mirrors + persists.
        bool ConsumePinnedQuickAccessChanged();

        enum class ViewMode
        {
            Details = 0,
            Icons   = 1,
        };

        void SetViewMode(ViewMode mode) noexcept;
        ViewMode GetViewMode() const noexcept;
        // true once after the user toggled Details / Icons; host mirrors + persists.
        bool ConsumeViewModeChanged();

        // Dotfiles and the Windows hidden attribute. Off hides them.
        void SetShowHidden(bool show) noexcept;
        bool GetShowHidden() const noexcept;
        // true once after the user toggled Hidden files; host mirrors + persists.
        bool ConsumeShowHiddenChanged();

        // Host supplies image thumbs (id + pixel size for letterboxing).
        // Invalid id draws a file glyph. pending draws a loader on that glyph.
        // Clicking the loader calls the cancel callback for that path.
        struct FileThumbnail
        {
            ImTextureID id      = ImTextureID_Invalid;
            int         w       = 0;
            int         h       = 0;
            bool        pending = false;
            bool        paused  = false;
        };
        void SetThumbnailProvider(
            std::function<FileThumbnail(const std::filesystem::path &)> fn);
        // Click the loader to drop one path. Host keeps it dropped until Refresh.
        void SetThumbnailCancel(std::function<void(const std::filesystem::path &)> fn);
        // Icons toolbar Pause / Resume. paused() is read while drawing; toggle flips it.
        void SetThumbnailPause(std::function<bool()> paused, std::function<void()> toggle);

        // true once after the user pressed Refresh (host may clear thumb failures).
        bool ConsumeListingReload();

    private:
        struct QuickAccessEntry
        {
            std::string           label;
            std::filesystem::path path;
            bool                  pinned = false;
        };

        template <class Functor>
        struct ScopeGuard
        {
            ScopeGuard(Functor&& t) : func(std::move(t)) { }

            ~ScopeGuard() { func(); }

        private:

            Functor func;
        };

        struct FileRecord
        {
            bool                  isDir = false;
            bool                  hidden = false;
            std::filesystem::path name;
            std::string           showName;
            std::filesystem::path extension;
            std::uint64_t         size = 0;
            std::int64_t          lastWriteUnix = 0;
            std::string           sizeText;
            std::string           typeText;
            std::string           dateText;
        };

        static std::string ToLower(const std::string &s);

        void ToolTip(const std::string_view &s);

        /** @brief Button with equal FramePadding.y (avoid ImGui::SmallButton's y=0). */
        static bool ChromeButton(const char *label);

        void UpdateFileRecords();

        static std::vector<FileRecord> CollectFileRecords(
            const std::filesystem::path &dir, ImGuiFileBrowserFlags flags);

        void RequestListing();
        void ReapListing();
        void PumpListing();
        void ShowListingPlaceholder();

        static std::string FormatByteSize(std::uint64_t bytes);

        static std::string FormatFileTime(const std::filesystem::file_time_type &tp);

        static int CompareRecordNames(const FileRecord &a, const FileRecord &b);

        void SortFileRecords(const ImGuiTableSortSpecs *sortSpecs);
        static void SortFileRecords(std::vector<FileRecord> &records, ImGuiID column = 0,
                                    bool descending = false);

        void SetCurrentDirectoryUncatched(const std::filesystem::path &pwd);

        bool SetCurrentDirectoryInternal(
            const std::filesystem::path &dir,
            const std::filesystem::path &preferredFallback);

        void ApplyPendingReveal();

        bool IsExtensionMatched(const std::filesystem::path &extension) const;

        void ClearRangeSelectionState();

        bool HasQuickAccess(const std::filesystem::path &path) const;
        void PinQuickAccess(std::filesystem::path path);

        bool IsRecordVisible(const FileRecord &record) const;
        void ProcessTypeAhead();

        void RebuildVisibleRecords();
        void DisplayDetailsTable(bool &shouldSetNewDir, std::filesystem::path &newDir);
        void DisplayIconsGrid(bool &shouldSetNewDir, std::filesystem::path &newDir);
        void HandleRecordSelection(unsigned rscIndex);
        void HandleRecordActivate(const FileRecord &rsc, bool &shouldSetNewDir,
                                  std::filesystem::path &newDir);
        void HandleRecordContext(const FileRecord &rsc);
        void DrawIconTile(unsigned rscIndex, const ImVec2 &tileSize, const ImVec2 &thumbSize,
                          bool &shouldSetNewDir, std::filesystem::path &newDir);
        // Folder / document / image plate when no thumbnail is ready.
        static void DrawFallbackGlyph(ImDrawList *dl, ImVec2 thumbMin, ImVec2 thumbMax,
                                      const FileRecord &rsc);

        static void AssignToArrayStyleString(std::vector<char> &arr, std::string_view content);

        static int ExpandInputBuffer(ImGuiInputTextCallbackData *callbackData);

#ifdef _WIN32
        static std::uint32_t GetDrivesBitMask();
        void RequestDriveScan(bool force);
        void ReapDriveScan();
#endif

        // for c++17 compatibility

#if defined(__cpp_lib_char8_t)
        static std::string u8StrToStr(std::u8string s);
#endif
        static std::string u8StrToStr(std::string s);

        static std::filesystem::path u8StrToPath(const char *str);

        int width_;
        int height_;
        int posX_;
        int posY_;
        ImGuiFileBrowserFlags flags_;
        std::filesystem::path defaultDirectory_;

        std::string title_;
        std::string openLabel_;

        bool shouldOpen_;
        bool shouldClose_;
        bool isOpened_;
        bool isOk_;
        bool isPosSet_;
        bool windowHosted_;

        std::string statusStr_;

        std::vector<std::string> typeFilters_;
        unsigned int             typeFilterIndex_;
        bool                     hasAllFilter_;

        std::filesystem::path   currentDirectory_;
        std::vector<FileRecord> fileRecords_;
        bool                    needSort_ = true;

        struct ListingResult
        {
            std::uint64_t             generation = 0;
            std::filesystem::path     directory;
            std::vector<FileRecord>   records;
            std::string               error;
        };
        std::filesystem::path     listingPath_;
        std::filesystem::path     listingFallback_;
        std::atomic<std::uint64_t> listingGen_{0};
        std::atomic<bool>         listingBusy_{false};
        std::atomic<bool>         listingStale_{false};
        std::thread               listingThread_;
        std::mutex                listingMutex_;
        ListingResult             listingPending_;

        unsigned int                    rangeSelectionStart_; // enable range selection when shift is pressed
        std::set<std::filesystem::path> selectedFilenames_;
        // File name to select once the listing has finished (OS file drop).
        std::filesystem::path           pendingRevealName_;
        // fileRecords_ is a finished listing. Cleared while a scan is in flight
        // so an old folder is not still on screen under the new path.
        bool                            listingReady_ = false;
        // Next file-list child opens at the top. Set when a scan starts or lands.
        bool                            scrollFileListTop_ = false;

        std::string       openNewDirLabel_;
        std::vector<char> newDirNameBuffer_;
        std::vector<char> inputNameBuffer_;
        std::string       customizedInputName_;

        bool              editDir_;
        bool              setFocusToEditDir_;
        // Frames to keep the path field open until InputText can take focus.
        int               editDirFocusFrames_ = 0;
        std::vector<char> currDirBuffer_;
        // Set when the user presses Refresh; host may clear thumbnail failures.
        bool              listingReload_ = false;

#ifdef _WIN32
        std::uint32_t                 drives_ = 0;
        std::atomic<std::uint32_t>    drivesLive_{0};
        std::atomic<unsigned int>     driveType_[26];
        std::atomic<bool>             driveScanBusy_{false};
        std::thread                   driveScanThread_;
        double                        lastDriveScanTime_ = -1.0;
#endif

        std::vector<QuickAccessEntry> quickAccess_;
        float                         quickAccessWidth_ = 140.f;
        bool                          pinnedQuickAccessChanged_ = false;

        ViewMode viewMode_ = ViewMode::Details;
        bool     viewModeChanged_ = false;
        bool     showHidden_ = false;
        bool     showHiddenChanged_ = false;
        std::function<FileThumbnail(const std::filesystem::path &)> thumbnailProvider_;
        std::function<void(const std::filesystem::path &)>          thumbnailCancel_;
        std::function<bool()>                                       thumbnailPaused_;
        std::function<void()>                                       thumbnailPauseToggle_;
        std::vector<unsigned int> visibleRecords_;

        // Type-to-jump: typed letters select the next matching row.
        std::string typeAheadBuffer_;
        double      typeAheadTime_ = -1.0;
        int         typeAheadIndex_ = -1;    // last jump target (transient highlight)
        bool        typeAheadScroll_ = false; // one-shot scroll to typeAheadIndex_
    };
} // namespace ImGui

inline ImGui::FileBrowser::FileBrowser(ImGuiFileBrowserFlags flags, std::filesystem::path defaultDirectory)
    : width_(700)
    , height_(450)
    , posX_(0)
    , posY_(0)
    , flags_(flags)
    , defaultDirectory_(std::move(defaultDirectory))
    , shouldOpen_(false)
    , shouldClose_(false)
    , isOpened_(false)
    , isOk_(false)
    , isPosSet_(false)
    , windowHosted_(false)
    , rangeSelectionStart_(0)
    , editDir_(false)
    , setFocusToEditDir_(false)
{
    assert(!((flags_ & ImGuiFileBrowserFlags_SelectDirectory) && (flags_ & ImGuiFileBrowserFlags_EnterNewFilename)) &&
           "'EnterNewFilename' doesn't work when 'SelectDirectory' is enabled");
    if(flags_ & ImGuiFileBrowserFlags_CreateNewDir)
    {
        newDirNameBuffer_.resize(32, '\0');
    }

    if(defaultDirectory_.empty())
    {
        std::error_code cwdEc;
        defaultDirectory_ = std::filesystem::current_path(cwdEc);
    }

    SetTitle("file browser");
    SetDirectory(defaultDirectory_);

    typeFilters_.clear();
    typeFilterIndex_ = 0;
    hasAllFilter_ = false;

#ifdef _WIN32
    const std::uint32_t mask = GetDrivesBitMask();
    drives_ = mask;
    drivesLive_.store(mask, std::memory_order_relaxed);
#endif
}

inline ImGui::FileBrowser::FileBrowser(const FileBrowser &copyFrom)
    : FileBrowser()
{
    *this = copyFrom;
}

inline ImGui::FileBrowser &ImGui::FileBrowser::operator=(
    const FileBrowser &copyFrom)
{
    if(listingThread_.joinable())
    {
        listingThread_.join();
    }
#ifdef _WIN32
    ReapDriveScan();
    if(driveScanThread_.joinable())
    {
        driveScanThread_.join();
    }
#endif

    width_  = copyFrom.width_;
    height_ = copyFrom.height_;

    posX_ = copyFrom.posX_;
    posY_ = copyFrom.posY_;

    flags_ = copyFrom.flags_;
    SetTitle(copyFrom.title_);

    shouldOpen_  = copyFrom.shouldOpen_;
    shouldClose_ = copyFrom.shouldClose_;
    isOpened_    = copyFrom.isOpened_;
    isOk_        = copyFrom.isOk_;
    isPosSet_    = copyFrom.isPosSet_;
    windowHosted_ = copyFrom.windowHosted_;

    statusStr_ = "";

    typeFilters_     = copyFrom.typeFilters_;
    typeFilterIndex_ = copyFrom.typeFilterIndex_;
    hasAllFilter_    = copyFrom.hasAllFilter_;

    selectedFilenames_   = copyFrom.selectedFilenames_;
    rangeSelectionStart_ = copyFrom.rangeSelectionStart_;

    currentDirectory_ = copyFrom.currentDirectory_;
    fileRecords_      = copyFrom.fileRecords_;
    needSort_         = true;

    openNewDirLabel_     = copyFrom.openNewDirLabel_;
    newDirNameBuffer_    = copyFrom.newDirNameBuffer_;
    inputNameBuffer_     = copyFrom.inputNameBuffer_;
    customizedInputName_ = copyFrom.customizedInputName_;

    editDir_ = copyFrom.editDir_;
    setFocusToEditDir_ = copyFrom.setFocusToEditDir_;
    editDirFocusFrames_ = 0;
    currDirBuffer_ = copyFrom.currDirBuffer_;
    listingReload_ = false;

#ifdef _WIN32
    ReapDriveScan();
    drives_ = copyFrom.drivesLive_.load(std::memory_order_relaxed);
    drivesLive_.store(drives_, std::memory_order_relaxed);
    for(int i = 0; i < 26; ++i)
    {
        driveType_[i].store(copyFrom.driveType_[i].load(std::memory_order_relaxed),
                            std::memory_order_relaxed);
    }
    lastDriveScanTime_ = copyFrom.lastDriveScanTime_;
#endif

    quickAccess_              = copyFrom.quickAccess_;
    quickAccessWidth_         = copyFrom.quickAccessWidth_;
    pinnedQuickAccessChanged_ = copyFrom.pinnedQuickAccessChanged_;

    viewMode_            = copyFrom.viewMode_;
    viewModeChanged_     = copyFrom.viewModeChanged_;
    showHidden_          = copyFrom.showHidden_;
    showHiddenChanged_   = copyFrom.showHiddenChanged_;
    thumbnailProvider_    = copyFrom.thumbnailProvider_;
    thumbnailCancel_      = copyFrom.thumbnailCancel_;
    thumbnailPaused_      = copyFrom.thumbnailPaused_;
    thumbnailPauseToggle_ = copyFrom.thumbnailPauseToggle_;
    visibleRecords_.clear();

    typeAheadBuffer_.clear();
    typeAheadTime_   = -1.0;
    typeAheadIndex_  = -1;
    typeAheadScroll_ = false;
    pendingRevealName_.clear();
    listingReady_ = copyFrom.listingReady_;
    scrollFileListTop_ = false;

    return *this;
}

inline void ImGui::FileBrowser::SetWindowPos(int posX, int posY) noexcept
{
    posX_ = posX;
    posY_ = posY;
    isPosSet_ = true;
}

inline void ImGui::FileBrowser::SetWindowSize(int width, int height) noexcept
{
    assert(width > 0 && height > 0);
    width_  = width;
    height_ = height;
}

inline void ImGui::FileBrowser::SetTitle(std::string title)
{
    title_ = std::move(title);

    const std::string thisPtrStr = std::to_string(reinterpret_cast<size_t>(this));
    openLabel_ = title_ + "##filebrowser_" + thisPtrStr;
    openNewDirLabel_ = "new dir##new_dir_" + thisPtrStr;
}

inline void ImGui::FileBrowser::SetMultipleSelection(bool enabled) noexcept
{
    if(enabled)
    {
        flags_ |= ImGuiFileBrowserFlags_MultipleSelection;
    }
    else
    {
        flags_ &= ~ImGuiFileBrowserFlags_MultipleSelection;
    }
}

inline void ImGui::FileBrowser::Open()
{
#ifdef _WIN32
    RequestDriveScan(true);
#endif
    listingPath_ = currentDirectory_;
    RequestListing();
    ClearSelected();
    statusStr_ = std::string();
    shouldOpen_ = true;
    shouldClose_ = false;
    if((flags_ & ImGuiFileBrowserFlags_EnterNewFilename) && !customizedInputName_.empty())
    {
        AssignToArrayStyleString(inputNameBuffer_, customizedInputName_);
        selectedFilenames_ = { u8StrToPath(inputNameBuffer_.data()) };
    }
}

inline void ImGui::FileBrowser::Close()
{
    ClearSelected();
    statusStr_ = std::string();
    shouldClose_ = true;
    shouldOpen_ = false;
}

inline void ImGui::FileBrowser::SetWindowHosted(bool hosted) noexcept
{
    windowHosted_ = hosted;
}

inline void ImGui::FileBrowser::Dismiss()
{
    isOpened_ = false;
    shouldClose_ = true;
    if(!windowHosted_)
    {
        CloseCurrentPopup();
    }
}

inline bool ImGui::FileBrowser::IsOpened() const noexcept
{
    return isOpened_;
}

inline void ImGui::FileBrowser::Display()
{
    ScopeGuard exitThis([this]
    {
        shouldOpen_ = false;
        shouldClose_ = false;
    });

    PumpListing();

    if(shouldOpen_)
    {
        OpenPopup(openLabel_.c_str());
    }
    isOpened_ = false;

    // open the popup window

    if(shouldOpen_ && (flags_ & ImGuiFileBrowserFlags_NoModal))
    {
        if(isPosSet_)
        {
            SetNextWindowPos(ImVec2(static_cast<float>(posX_), static_cast<float>(posY_)));
        }
        else if(const ImGuiViewport* vp = GetMainViewport())
        {
            SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        }
        SetNextWindowSize(ImVec2(static_cast<float>(width_), static_cast<float>(height_)));
    }
    else
    {
        // Modal: center on the work viewport unless the host set an explicit
        // corner. Size uses Appearing so hosts can bump DPI-scaled layout on
        // every Open() (FirstUseEver left undersized crumbs stuck in imgui.ini).
        if(isPosSet_)
        {
            SetNextWindowPos(ImVec2(static_cast<float>(posX_), static_cast<float>(posY_)), ImGuiCond_Appearing);
        }
        else if(const ImGuiViewport* vp = GetMainViewport())
        {
            SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        }
        SetNextWindowSize(ImVec2(static_cast<float>(width_), static_cast<float>(height_)), ImGuiCond_Appearing);
    }
    if(flags_ & ImGuiFileBrowserFlags_NoModal)
    {
        if(!BeginPopup(openLabel_.c_str()))
        {
            return;
        }
    }
    else if(!BeginPopupModal(openLabel_.c_str(), nullptr,
                             flags_ & ImGuiFileBrowserFlags_NoTitleBar ? ImGuiWindowFlags_NoTitleBar : 0))
    {
        return;
    }

    isOpened_ = true;
    ScopeGuard endPopup([] { EndPopup(); });
    DrawContents();
}

inline void ImGui::FileBrowser::DrawContents()
{
    PushID(this);
    ScopeGuard exitThis([this]
    {
        shouldOpen_ = false;
        shouldClose_ = false;
        PopID();
    });

    PumpListing();
    isOpened_ = true;

#ifdef _WIN32
    ReapDriveScan();
    drives_ = drivesLive_.load(std::memory_order_acquire);
    RequestDriveScan(false);
#endif

    std::filesystem::path newDir; bool shouldSetNewDir = false;
    bool enteredDirOnEnter = false;
    bool escapeCancelsPathEdit = false;

    auto beginPathEdit = [&]()
    {
        // filesystem::path::u8string is UTF-8. InputText edits those bytes.
        const auto currDirStr = u8StrToStr(currentDirectory_.u8string());
        currDirBuffer_.resize(currDirStr.size() + 1);
        std::memcpy(currDirBuffer_.data(), currDirStr.data(), currDirStr.size());
        currDirBuffer_.back() = '\0';
        editDir_ = true;
        setFocusToEditDir_ = true;
        editDirFocusFrames_ = 2;
    };

    const bool canEditPath = (flags_ & ImGuiFileBrowserFlags_EditPathString) != 0;

    if(editDir_)
    {
        if(setFocusToEditDir_) // Automatically set the text box to be focused on appearing
        {
            SetKeyboardFocusHere();
        }

        const ImGuiStyle &style = GetStyle();
        // Match ChromeButton: width uses vertical pad on both axes.
        const float chromePad = style.FramePadding.y;
        auto buttonW = [&](const char *label)
        {
            return CalcTextSize(label).x + chromePad * 2.0f;
        };
        float reserve = style.ItemSpacing.x * 4.0f + 1.0f;
        if(canEditPath)
        {
            reserve += buttonW("#") + style.ItemSpacing.x;
        }
        reserve += buttonW("Refresh") + style.ItemSpacing.x;
        reserve += buttonW(viewMode_ == ViewMode::Details ? "Icons" : "Details") + style.ItemSpacing.x;
        if(thumbnailPauseToggle_ && viewMode_ == ViewMode::Icons)
        {
            reserve += buttonW("Resume") + style.ItemSpacing.x;
        }
        if(flags_ & ImGuiFileBrowserFlags_CreateNewDir)
        {
            reserve += buttonW("+") + style.ItemSpacing.x;
        }
        reserve += GetFrameHeight() + style.ItemInnerSpacing.x + CalcTextSize("Hidden files").x;
        const float avail = GetContentRegionAvail().x - reserve;
        PushItemWidth(avail > GetFontSize() * 8.0f ? avail : -1.0f);
        const bool enter = InputText(
            "##directory", currDirBuffer_.data(), currDirBuffer_.size(),
            ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll,
            ExpandInputBuffer, &currDirBuffer_);
        PopItemWidth();

        if(enter)
        {
            std::filesystem::path enteredDir = u8StrToPath(currDirBuffer_.data());
            newDir = std::move(enteredDir);
            shouldSetNewDir = true;
            editDir_ = false;
            editDirFocusFrames_ = 0;
            enteredDirOnEnter = true;
        }
        else if(IsKeyPressed(ImGuiKey_Escape))
        {
            editDir_ = false;
            editDirFocusFrames_ = 0;
            escapeCancelsPathEdit = true;
        }
        else if(!IsItemActive() && editDirFocusFrames_ <= 0)
        {
            editDir_ = false;
        }
        if(editDirFocusFrames_ > 0)
        {
            --editDirFocusFrames_;
        }
        setFocusToEditDir_ = false;

        if(canEditPath && editDir_)
        {
            SameLine();
            if(ChromeButton("#"))
            {
                editDir_ = false;
                editDirFocusFrames_ = 0;
            }
            else
            {
                ToolTip("Show crumbs");
            }
        }
    }
    else
    {
        // Crumb path view: single-click a segment to navigate there.

#ifdef _WIN32
        const char currentDrive = static_cast<char>(currentDirectory_.c_str()[0]);
        const char driveStr[] = { currentDrive, ':', '\0' };

        PushItemWidth(4 * GetFontSize());
        if(BeginCombo("##select_drive", driveStr))
        {
            ScopeGuard guard([&] { EndCombo(); });

            for(int i = 0; i < 26; ++i)
            {
                if(!(drives_ & (1 << i)))
                {
                    continue;
                }

                const char driveCh = static_cast<char>('A' + i);
                const char selectableStr[] = { driveCh, ':', '\0' };
                const bool selected = currentDrive == driveCh;

                if(Selectable(selectableStr, selected) && !selected)
                {
                    char newPwd[] = { driveCh, ':', '\\', '\0' };
                    SetDirectory(newPwd);
                }
            }
        }
        PopItemWidth();

        SameLine();
#endif

        int secIdx = 0, newDirLastSecIdx = -1;
        // Address crumbs use the field color so they don't match Refresh.
        PushStyleColor(ImGuiCol_Button, GetStyleColorVec4(ImGuiCol_FrameBg));
        PushStyleColor(ImGuiCol_ButtonHovered, GetStyleColorVec4(ImGuiCol_FrameBgHovered));
        PushStyleColor(ImGuiCol_ButtonActive, GetStyleColorVec4(ImGuiCol_FrameBgActive));
        for(const auto &sec : currentDirectory_)
        {
#ifdef _WIN32
            if(secIdx == 1)
            {
                ++secIdx;
                continue;
            }
#endif

            PushID(secIdx);
            if(secIdx > 0)
            {
                SameLine();
            }
            if(ChromeButton(u8StrToStr(sec.u8string()).c_str()))
            {
                newDirLastSecIdx = secIdx;
            }
            else
            {
                ToolTip("Go to this folder");
            }
            PopID();

            ++secIdx;
        }
        PopStyleColor(3);

        if(newDirLastSecIdx >= 0)
        {
            int i = 0;
            std::filesystem::path dstDir;
            for(const auto &sec : currentDirectory_)
            {
                if(i++ > newDirLastSecIdx)
                {
                    break;
                }
                dstDir /= sec;
            }

#ifdef _WIN32
            if(newDirLastSecIdx == 0)
            {
                dstDir /= "\\";
            }
#endif

            SetDirectory(dstDir);
        }

        if(canEditPath)
        {
            SameLine();
            if(ChromeButton("#"))
            {
                beginPathEdit();
            }
            else
            {
                ToolTip("Edit path");
            }
        }
    }

    // Path crumbs and the action buttons share ChromeButton (equal pad). A gap
    // and a vertical rule keep Refresh from reading as another path segment.
    SameLine(0.0f, GetStyle().ItemSpacing.x * 3.0f);
    {
        const ImVec2 p = GetCursorScreenPos();
        const float h = GetFrameHeight();
        GetWindowDrawList()->AddLine(
            ImVec2(p.x, p.y + 3.0f), ImVec2(p.x, p.y + h - 3.0f),
            GetColorU32(ImGuiCol_Separator), 1.0f);
        Dummy(ImVec2(1.0f, h));
    }
    SameLine();
    if(ChromeButton("Refresh"))
    {
#ifdef _WIN32
        RequestDriveScan(true);
#endif

        listingPath_ = currentDirectory_;
        RequestListing();
        listingReload_ = true;

        std::set<std::filesystem::path> newSelectedFilenames;
        for(auto &name : selectedFilenames_)
        {
            const auto it = std::find_if(
                fileRecords_.begin(), fileRecords_.end(), [&](const FileRecord &record)
                {
                    return name == record.name;
                });
            if(it != fileRecords_.end())
            {
                newSelectedFilenames.insert(name);
            }
        }

        if((flags_ & ImGuiFileBrowserFlags_EnterNewFilename) && !inputNameBuffer_.empty() && inputNameBuffer_[0])
        {
            newSelectedFilenames.insert(u8StrToPath(inputNameBuffer_.data()));
        }
    }
    else
    {
        ToolTip("Refresh");
    }

    SameLine();
    if(viewMode_ == ViewMode::Details)
    {
        if(ChromeButton("Icons"))
        {
            viewMode_ = ViewMode::Icons;
            viewModeChanged_ = true;
        }
        else
        {
            ToolTip("Icon view with image previews");
        }
    }
    else if(ChromeButton("Details"))
    {
        viewMode_ = ViewMode::Details;
        viewModeChanged_ = true;
    }
    else
    {
        ToolTip("Details view");
    }

    if(thumbnailPauseToggle_ && viewMode_ == ViewMode::Icons)
    {
        SameLine();
        const bool paused = thumbnailPaused_ && thumbnailPaused_();
        if(ChromeButton(paused ? "Resume" : "Pause"))
        {
            thumbnailPauseToggle_();
        }
        else
        {
            ToolTip(paused ? "Resume image previews" : "Pause image previews");
        }
    }

    bool focusOnInputText = false;
    if(flags_ & ImGuiFileBrowserFlags_CreateNewDir)
    {
        SameLine();
        if(ChromeButton("+"))
        {
            OpenPopup(openNewDirLabel_.c_str());
            newDirNameBuffer_[0] = '\0';
        }
        else
        {
            ToolTip("Create a new directory");
        }

        if(BeginPopup(openNewDirLabel_.c_str()))
        {
            ScopeGuard endNewDirPopup([] { EndPopup(); });

            InputText(
                "name", newDirNameBuffer_.data(), newDirNameBuffer_.size(),
                ImGuiInputTextFlags_CallbackResize, ExpandInputBuffer, &newDirNameBuffer_);
            focusOnInputText |= IsItemFocused();
            SameLine();

            if(Button("ok") && newDirNameBuffer_[0] != '\0')
            {
                ScopeGuard closeNewDirPopup([] { CloseCurrentPopup(); });
                if(create_directory(currentDirectory_ / u8StrToPath(newDirNameBuffer_.data())))
                {
                    listingPath_ = currentDirectory_;
                    RequestListing();
                }
                else
                {
                    statusStr_ = "failed to create " + std::string(newDirNameBuffer_.data());
                }
            }
        }
    }

    SameLine();
    if(Checkbox("Hidden files", &showHidden_))
    {
        showHiddenChanged_ = true;
    }
    ToolTip("Show hidden files and folders");

    // browse files in a child window

    float reserveHeight = GetFrameHeightWithSpacing();
    if(flags_ & ImGuiFileBrowserFlags_EnterNewFilename)
    {
        reserveHeight += GetFrameHeightWithSpacing();
    }

    {
        const bool showQuick = !quickAccess_.empty();
        if(showQuick)
        {
            BeginChild("##quick_access", ImVec2(quickAccessWidth_, -reserveHeight), true);
            TextDisabled("Quick access");
            Separator();
            int unpinIndex = -1;
            for(int i = 0; i < static_cast<int>(quickAccess_.size()); ++i)
            {
                const auto &entry = quickAccess_[static_cast<size_t>(i)];
                PushID(i);
                const bool selected = currentDirectory_ == entry.path;
                if(Selectable(entry.label.c_str(), selected))
                {
                    SetDirectory(entry.path);
                }
                {
                    const std::string tip = u8StrToStr(entry.path.u8string());
                    ToolTip(tip);
                }
                if(entry.pinned && BeginPopupContextItem())
                {
                    if(MenuItem("Unpin"))
                    {
                        unpinIndex = i;
                    }
                    EndPopup();
                }
                PopID();
            }
            if(unpinIndex >= 0)
            {
                quickAccess_.erase(quickAccess_.begin() + unpinIndex);
                pinnedQuickAccessChanged_ = true;
            }
#ifdef _WIN32
            Separator();
            TextDisabled("Drives");
            for(int i = 0; i < 26; ++i)
            {
                if(!(drives_ & (1 << i)))
                {
                    continue;
                }
                const char driveCh = static_cast<char>('A' + i);
                const char selectableStr[] = { driveCh, ':', '\0' };
                char drivePwd[] = { driveCh, ':', '\\', '\0' };
                const bool selected =
                    !currentDirectory_.empty() &&
                    static_cast<char>(currentDirectory_.c_str()[0]) == driveCh;
                const unsigned int dtype =
                    driveType_[i].load(std::memory_order_relaxed);
                char rowLabel[32];
                if(dtype == 2) // DRIVE_REMOVABLE
                {
                    std::snprintf(rowLabel, sizeof(rowLabel), "%s  Removable", selectableStr);
                }
                else if(dtype == 4) // DRIVE_REMOTE
                {
                    std::snprintf(rowLabel, sizeof(rowLabel), "%s  Network", selectableStr);
                }
                else if(dtype == 5) // DRIVE_CDROM
                {
                    std::snprintf(rowLabel, sizeof(rowLabel), "%s  CD", selectableStr);
                }
                else
                {
                    std::snprintf(rowLabel, sizeof(rowLabel), "%s", selectableStr);
                }
                PushID(100 + i);
                if(Selectable(rowLabel, selected))
                {
                    SetDirectory(drivePwd);
                }
                PopID();
            }
#endif
            EndChild();
            SameLine(0.0f, 0.0f);

            // Draggable splitter between quick access and the file list.
            InvisibleButton("##quick_access_splitter", ImVec2(6.0f, -reserveHeight));
            if(IsItemHovered() || IsItemActive())
            {
                SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }
            if(IsItemActive())
            {
                quickAccessWidth_ += GetIO().MouseDelta.x;
                const float maxWidth = GetWindowWidth() * 0.6f;
                if(quickAccessWidth_ < 48.0f)
                {
                    quickAccessWidth_ = 48.0f;
                }
                else if(quickAccessWidth_ > maxWidth)
                {
                    quickAccessWidth_ = maxWidth;
                }
            }
            {
                const ImVec2 mn = GetItemRectMin();
                const ImVec2 mx = GetItemRectMax();
                const float x = (mn.x + mx.x) * 0.5f;
                const ImU32 col = GetColorU32(
                    IsItemActive() ? ImGuiCol_SeparatorActive
                                   : (IsItemHovered() ? ImGuiCol_SeparatorHovered
                                                      : ImGuiCol_Separator));
                GetWindowDrawList()->AddLine(ImVec2(x, mn.y), ImVec2(x, mx.y), col, 1.0f);
            }
            SameLine(0.0f, 0.0f);
        }

        // NoNav: keyboard nav otherwise scores every row and scrolls the list
        // to follow a moving highlight. That reads as folders flying in.
        // SetScrollY inside the child - SetNextWindowScroll alone can miss when
        // the listing height jumps from empty to full in the same frame.
        BeginChild("ch", ImVec2(0, -reserveHeight), ImGuiChildFlags_Borders,
                   ImGuiWindowFlags_NoNav);
        ScopeGuard endChild([] { EndChild(); });
        if(scrollFileListTop_)
        {
            SetScrollY(0.0f);
        }

        if(needSort_ && viewMode_ == ViewMode::Icons)
        {
            SortFileRecords(nullptr);
            needSort_ = false;
        }

        ProcessTypeAhead();

        // Enter steps into the type-ahead folder while its highlight is
        // visible. Folders beat ConfirmOnEnter, so one Enter never both
        // enters a folder and confirms the dialog.
        if(typeAheadIndex_ >= 0 &&
           typeAheadIndex_ < static_cast<int>(fileRecords_.size()) &&
           GetTime() - typeAheadTime_ < 1.5 &&
           IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
           !GetIO().WantTextInput && IsKeyPressed(ImGuiKey_Enter))
        {
            const FileRecord &rec = fileRecords_[static_cast<size_t>(typeAheadIndex_)];
            if(rec.isDir && rec.name != "..")
            {
                shouldSetNewDir = true;
                newDir = currentDirectory_ / rec.name;
                enteredDirOnEnter = true;
            }
        }

        if(viewMode_ == ViewMode::Icons)
        {
            DisplayIconsGrid(shouldSetNewDir, newDir);
        }
        else
        {
            DisplayDetailsTable(shouldSetNewDir, newDir);
        }
        scrollFileListTop_ = false;
    }

    if(shouldSetNewDir)
    {
        SetDirectory(newDir);
    }

    if(flags_ & ImGuiFileBrowserFlags_EnterNewFilename)
    {
        PushID(this);
        ScopeGuard popTextID([] { PopID(); });

        if(inputNameBuffer_.empty())
        {
            inputNameBuffer_.resize(1, '\0');
        }

        AlignTextToFramePadding();
        TextUnformatted("File name");
        SameLine();

        const bool showFilterHere = !typeFilters_.empty();
        const float filterW = showFilterHere ? 8.0f * GetFontSize() : 0.0f;
        const float gap = showFilterHere ? GetStyle().ItemSpacing.x : 0.0f;
        PushItemWidth(GetContentRegionAvail().x - filterW - gap);
        if(InputTextWithHint(
            "##filename", "File name", inputNameBuffer_.data(), inputNameBuffer_.size(),
            ImGuiInputTextFlags_CallbackResize, ExpandInputBuffer, &inputNameBuffer_) &&
           inputNameBuffer_[0] != '\0')
        {
            selectedFilenames_ = { u8StrToPath(inputNameBuffer_.data()) };
        }
        focusOnInputText |= IsItemFocused();
        PopItemWidth();

        if(showFilterHere)
        {
            SameLine();
            PushItemWidth(filterW);
            if(BeginCombo("##type_filters", typeFilters_[typeFilterIndex_].c_str()))
            {
                ScopeGuard guard([&] { EndCombo(); });
                for(size_t i = 0; i < typeFilters_.size(); ++i)
                {
                    const bool selected = i == typeFilterIndex_;
                    if(Selectable(typeFilters_[i].c_str(), selected) && !selected)
                    {
                        typeFilterIndex_ = static_cast<unsigned int>(i);
                    }
                }
            }
            PopItemWidth();
        }
    }

    if(!focusOnInputText && !editDir_)
    {
        const bool selectAll = (flags_ & ImGuiFileBrowserFlags_MultipleSelection) &&
                               IsKeyPressed(ImGuiKey_A) && (IsKeyDown(ImGuiKey_LeftCtrl) ||
                               IsKeyDown(ImGuiKey_RightCtrl));
        if(selectAll)
        {
            const bool needDir = flags_ & ImGuiFileBrowserFlags_SelectDirectory;
            selectedFilenames_.clear();
            for(size_t i = 1; i < fileRecords_.size(); ++i)
            {
                auto &record = fileRecords_[i];
                if(record.isDir == needDir &&
                   (needDir || IsExtensionMatched(record.extension)))
                {
                    selectedFilenames_.insert(record.name);
                }
            }
        }
    }

    const bool isEnterPressed =
        (flags_ & ImGuiFileBrowserFlags_ConfirmOnEnter) &&
        !enteredDirOnEnter &&
        IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
        IsKeyPressed(ImGuiKey_Enter);

    if(!(flags_ & ImGuiFileBrowserFlags_EnterNewFilename) && !typeFilters_.empty())
    {
        PushItemWidth(8.0f * GetFontSize());
        if(BeginCombo("##type_filters", typeFilters_[typeFilterIndex_].c_str()))
        {
            ScopeGuard guard([&] { EndCombo(); });
            for(size_t i = 0; i < typeFilters_.size(); ++i)
            {
                const bool selected = i == typeFilterIndex_;
                if(Selectable(typeFilters_[i].c_str(), selected) && !selected)
                {
                    typeFilterIndex_ = static_cast<unsigned int>(i);
                }
            }
        }
        PopItemWidth();
        SameLine();
    }

    if(listingBusy_.load(std::memory_order_acquire) &&
       !(flags_ & ImGuiFileBrowserFlags_NoStatusBar))
    {
        AlignTextToFramePadding();
        TextUnformatted("Reading folder...");
        SameLine();
    }
    else if(!statusStr_.empty() && !(flags_ & ImGuiFileBrowserFlags_NoStatusBar))
    {
        AlignTextToFramePadding();
        TextUnformatted(statusStr_.c_str());
        SameLine();
    }
    else if((flags_ & ImGuiFileBrowserFlags_MultipleSelection) &&
            !(flags_ & ImGuiFileBrowserFlags_NoStatusBar))
    {
        AlignTextToFramePadding();
        TextUnformatted("Ctrl+click for several");
        SameLine();
    }

    {
        const ImGuiStyle &st = GetStyle();
        const float minBtnW = GetFontSize() * 6.0f;
        const float okW = (std::max)(minBtnW, CalcTextSize("OK").x + st.FramePadding.x * 2.0f);
        const float cancelW = (std::max)(minBtnW, CalcTextSize("Cancel").x + st.FramePadding.x * 2.0f);
        const float pairW = okW + st.ItemSpacing.x + cancelW;
        SetCursorPosX(GetCursorPosX() + GetContentRegionAvail().x - pairW);

        bool okClicked = false;
        if(!(flags_ & ImGuiFileBrowserFlags_SelectDirectory))
        {
            okClicked = (Button("OK", ImVec2(okW, 0.0f)) || isEnterPressed) &&
                        !selectedFilenames_.empty();
        }
        else
        {
            okClicked = Button("OK", ImVec2(okW, 0.0f)) || isEnterPressed;
        }
        if(okClicked)
        {
            isOk_ = true;
            Dismiss();
        }

        SameLine();
        const bool shouldClose =
            Button("Cancel", ImVec2(cancelW, 0.0f)) || shouldClose_ ||
            ((flags_ & ImGuiFileBrowserFlags_CloseOnEsc) &&
             !escapeCancelsPathEdit &&
             IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
             IsKeyPressed(ImGuiKey_Escape));
        if(shouldClose)
        {
            Dismiss();
        }
    }
}

inline bool ImGui::FileBrowser::HasSelected() const noexcept
{
    return isOk_;
}

inline bool ImGui::FileBrowser::SetDirectory(const std::filesystem::path &dir)
{
    std::filesystem::path target = dir;
    if(target.empty())
    {
        std::error_code cwdEc;
        target = std::filesystem::current_path(cwdEc);
    }
    const std::filesystem::path preferredFallback = this->GetDirectory();
    return SetCurrentDirectoryInternal(target, preferredFallback);
}

inline const std::filesystem::path &ImGui::FileBrowser::GetDirectory() const noexcept
{
    return currentDirectory_;
}

inline std::filesystem::path ImGui::FileBrowser::GetSelected() const
{
    // when isOk_ is true, selectedFilenames_ may be empty if SelectDirectory
    // is enabled. return pwd in that case.
    if(selectedFilenames_.empty())
    {
        return currentDirectory_;
    }
    return currentDirectory_ / *selectedFilenames_.begin();
}

inline std::vector<std::filesystem::path> ImGui::FileBrowser::GetMultiSelected() const
{
    if(selectedFilenames_.empty())
    {
        return { currentDirectory_ };
    }

    std::vector<std::filesystem::path> ret;
    ret.reserve(selectedFilenames_.size());
    for(auto &s : selectedFilenames_)
    {
        ret.push_back(currentDirectory_ / s);
    }

    return ret;
}

inline void ImGui::FileBrowser::ClearSelected()
{
    selectedFilenames_.clear();
    if((flags_ & ImGuiFileBrowserFlags_EnterNewFilename))
    {
        AssignToArrayStyleString(inputNameBuffer_, "");
    }
    isOk_ = false;
}

inline void ImGui::FileBrowser::SetTypeFilters(const std::vector<std::string> &_typeFilters)
{
    typeFilters_.clear();

    // remove duplicate filter names due to case unsensitivity on windows

#ifdef _WIN32

    std::vector<std::string> typeFilters;
    for(auto &rawFilter : _typeFilters)
    {
        std::string lowerFilter = ToLower(rawFilter);
        const auto it = std::find(typeFilters.begin(), typeFilters.end(), lowerFilter);
        if(it == typeFilters.end())
        {
            typeFilters.push_back(std::move(lowerFilter));
        }
    }

#else

    auto &typeFilters = _typeFilters;

#endif

    // insert auto-generated filter
    hasAllFilter_ = false;
    if(typeFilters.size() > 1)
    {
        hasAllFilter_  = true;
        std::string allFiltersName = std::string();
        for(size_t i = 0; i < typeFilters.size(); ++i)
        {
            if(typeFilters[i] == std::string_view(".*"))
            {
                hasAllFilter_ = false;
                break;
            }

            if(i > 0)
            {
                allFiltersName += ",";
            }
            allFiltersName += typeFilters[i];
        }

        if(hasAllFilter_)
        {
            typeFilters_.push_back(std::move(allFiltersName));
        }
    }

    std::copy(typeFilters.begin(), typeFilters.end(), std::back_inserter(typeFilters_));
    typeFilterIndex_ = 0;
}

inline void ImGui::FileBrowser::SetCurrentTypeFilterIndex(int index)
{
    if(typeFilters_.empty())
    {
        typeFilterIndex_ = 0;
        return;
    }
    if(index < 0)
    {
        typeFilterIndex_ = 0;
        return;
    }
    const auto n = static_cast<int>(typeFilters_.size());
    typeFilterIndex_ = static_cast<unsigned int>(index >= n ? n - 1 : index);
}

inline const std::string &ImGui::FileBrowser::GetCurrentTypeFilter() const noexcept
{
    static const std::string empty;
    if(typeFilters_.empty())
    {
        return empty;
    }
    if(static_cast<size_t>(typeFilterIndex_) >= typeFilters_.size())
    {
        return typeFilters_.front();
    }
    return typeFilters_[typeFilterIndex_];
}

inline void ImGui::FileBrowser::ClearQuickAccess()
{
    quickAccess_.clear();
}

inline void ImGui::FileBrowser::AddQuickAccess(std::string label, std::filesystem::path path)
{
    if(label.empty() || path.empty())
    {
        return;
    }
    std::error_code ec;
    if(!std::filesystem::is_directory(path, ec))
    {
        return;
    }
    quickAccess_.push_back(QuickAccessEntry{std::move(label), std::move(path)});
}

inline void ImGui::FileBrowser::SetQuickAccessWidth(float width) noexcept
{
    quickAccessWidth_ = width > 48.f ? width : 48.f;
}

inline void ImGui::FileBrowser::SetPinnedQuickAccess(const std::vector<std::filesystem::path> &paths)
{
    quickAccess_.erase(
        std::remove_if(quickAccess_.begin(), quickAccess_.end(),
                       [](const QuickAccessEntry &e) { return e.pinned; }),
        quickAccess_.end());
    for(const auto &p : paths)
    {
        PinQuickAccess(p);
    }
    // Host-driven replace is not a user edit; do not echo it back.
    pinnedQuickAccessChanged_ = false;
}

inline std::vector<std::filesystem::path> ImGui::FileBrowser::GetPinnedQuickAccess() const
{
    std::vector<std::filesystem::path> ret;
    for(const auto &e : quickAccess_)
    {
        if(e.pinned)
        {
            ret.push_back(e.path);
        }
    }
    return ret;
}

inline bool ImGui::FileBrowser::ConsumePinnedQuickAccessChanged()
{
    const bool changed = pinnedQuickAccessChanged_;
    pinnedQuickAccessChanged_ = false;
    return changed;
}

inline void ImGui::FileBrowser::SetViewMode(ViewMode mode) noexcept
{
    viewMode_ = mode;
}

inline ImGui::FileBrowser::ViewMode ImGui::FileBrowser::GetViewMode() const noexcept
{
    return viewMode_;
}

inline bool ImGui::FileBrowser::ConsumeViewModeChanged()
{
    const bool changed = viewModeChanged_;
    viewModeChanged_ = false;
    return changed;
}

inline void ImGui::FileBrowser::SetShowHidden(bool show) noexcept
{
    showHidden_ = show;
}

inline bool ImGui::FileBrowser::GetShowHidden() const noexcept
{
    return showHidden_;
}

inline bool ImGui::FileBrowser::ConsumeShowHiddenChanged()
{
    const bool changed = showHiddenChanged_;
    showHiddenChanged_ = false;
    return changed;
}

inline void ImGui::FileBrowser::SetThumbnailProvider(
    std::function<FileThumbnail(const std::filesystem::path &)> fn)
{
    thumbnailProvider_ = std::move(fn);
}

inline void ImGui::FileBrowser::SetThumbnailCancel(
    std::function<void(const std::filesystem::path &)> fn)
{
    thumbnailCancel_ = std::move(fn);
}

inline void ImGui::FileBrowser::SetThumbnailPause(std::function<bool()> paused,
                                                  std::function<void()> toggle)
{
    thumbnailPaused_      = std::move(paused);
    thumbnailPauseToggle_ = std::move(toggle);
}

inline bool ImGui::FileBrowser::ConsumeListingReload()
{
    const bool changed = listingReload_;
    listingReload_ = false;
    return changed;
}

inline void ImGui::FileBrowser::RebuildVisibleRecords()
{
    visibleRecords_.clear();
    visibleRecords_.reserve(fileRecords_.size());
    for(unsigned int i = 0; i < fileRecords_.size(); ++i)
    {
        if(IsRecordVisible(fileRecords_[i]))
        {
            visibleRecords_.push_back(i);
        }
    }
}

inline void ImGui::FileBrowser::HandleRecordSelection(unsigned rscIndex)
{
    const FileRecord &rsc = fileRecords_[rscIndex];
    const bool selected = selectedFilenames_.find(rsc.name) != selectedFilenames_.end();
    const bool wantDir = flags_ & ImGuiFileBrowserFlags_SelectDirectory;
    const bool canSelect = rsc.name != ".." && rsc.isDir == wantDir;
    const bool rangeSelect =
        canSelect && GetIO().KeyShift &&
        rangeSelectionStart_ < fileRecords_.size() &&
        (flags_ & ImGuiFileBrowserFlags_MultipleSelection) &&
        IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const bool multiSelect =
        !rangeSelect && GetIO().KeyCtrl &&
        (flags_ & ImGuiFileBrowserFlags_MultipleSelection) &&
        IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

    if(rangeSelect)
    {
        const unsigned int first = (std::min)(rangeSelectionStart_, rscIndex);
        const unsigned int last = (std::max)(rangeSelectionStart_, rscIndex);
        selectedFilenames_.clear();
        for(unsigned int i = first; i <= last; ++i)
        {
            if(fileRecords_[i].isDir != wantDir)
            {
                continue;
            }
            if(!wantDir && !IsExtensionMatched(fileRecords_[i].extension))
            {
                continue;
            }
            selectedFilenames_.insert(fileRecords_[i].name);
        }
    }
    else if(selected)
    {
        if(!multiSelect)
        {
            selectedFilenames_ = { rsc.name };
            rangeSelectionStart_ = rscIndex;
        }
        else
        {
            selectedFilenames_.erase(rsc.name);
        }
        if(flags_ & ImGuiFileBrowserFlags_EnterNewFilename)
        {
            AssignToArrayStyleString(inputNameBuffer_, "");
        }
    }
    else if(canSelect)
    {
        if(multiSelect)
        {
            selectedFilenames_.insert(rsc.name);
        }
        else
        {
            selectedFilenames_ = { rsc.name };
        }
        if(flags_ & ImGuiFileBrowserFlags_EnterNewFilename)
        {
            const auto rscName = u8StrToStr(rsc.name.u8string());
            AssignToArrayStyleString(inputNameBuffer_, rscName);
        }
        rangeSelectionStart_ = rscIndex;
    }
}

inline void ImGui::FileBrowser::HandleRecordActivate(
    const FileRecord &rsc, bool &shouldSetNewDir, std::filesystem::path &newDir)
{
    if(IsMouseDoubleClicked(ImGuiMouseButton_Left) && IsItemHovered(ImGuiHoveredFlags_None))
    {
        if(rsc.isDir)
        {
            shouldSetNewDir = true;
            newDir = (rsc.name != "..") ? (currentDirectory_ / rsc.name) : currentDirectory_.parent_path();
        }
        else if(!(flags_ & ImGuiFileBrowserFlags_SelectDirectory))
        {
            selectedFilenames_ = { rsc.name };
            isOk_ = true;
            Dismiss();
        }
    }
    else if(IsKeyPressed(ImGuiKey_GamepadFaceDown) && IsItemHovered())
    {
        if(rsc.isDir)
        {
            shouldSetNewDir = true;
            newDir = (rsc.name != "..") ? (currentDirectory_ / rsc.name) : currentDirectory_.parent_path();
            SetKeyboardFocusHere(-1);
        }
        else if(!(flags_ & ImGuiFileBrowserFlags_SelectDirectory))
        {
            selectedFilenames_ = { rsc.name };
            isOk_ = true;
            Dismiss();
        }
    }
}

inline void ImGui::FileBrowser::HandleRecordContext(const FileRecord &rsc)
{
    if(rsc.isDir && rsc.name != ".." && BeginPopupContextItem())
    {
        const std::filesystem::path full = currentDirectory_ / rsc.name;
        if(!HasQuickAccess(full))
        {
            if(MenuItem("Pin to Quick access"))
            {
                PinQuickAccess(full);
            }
        }
        else
        {
            MenuItem("Pinned to Quick access", nullptr, false, false);
        }
        EndPopup();
    }
}

inline void ImGui::FileBrowser::DisplayDetailsTable(
    bool &shouldSetNewDir, std::filesystem::path &newDir)
{
    const ImGuiTableFlags tableFlags =
        ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable |
        ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV;
    if(!BeginTable("##files", 4, tableFlags, ImVec2(0.0f, 0.0f)))
    {
        return;
    }
    ScopeGuard endTable([] { EndTable(); });
    if(scrollFileListTop_)
    {
        // ScrollY tables keep their own child. The outer list reset does not
        // reach it, so a new folder would open wherever the last one sat.
        SetScrollY(0.0f);
    }
    TableSetupScrollFreeze(0, 1);
    TableSetupColumn("Name",
                     ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort |
                         ImGuiTableColumnFlags_NoHide,
                     0.0f, 0);
    TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending,
                     GetFontSize() * 5.5f, 1);
    TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, GetFontSize() * 7.0f, 2);
    TableSetupColumn("Date modified",
                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending,
                     GetFontSize() * 10.5f, 3);
    TableHeadersRow();

    if(ImGuiTableSortSpecs *sortSpecs = TableGetSortSpecs())
    {
        if(sortSpecs->SpecsDirty || needSort_)
        {
            SortFileRecords(sortSpecs);
            sortSpecs->SpecsDirty = false;
            needSort_ = false;
        }
    }
    else if(needSort_)
    {
        SortFileRecords(nullptr);
        needSort_ = false;
    }

    ApplyPendingReveal();

    for(unsigned int rscIndex = 0; rscIndex < fileRecords_.size(); ++rscIndex)
    {
        const auto &rsc = fileRecords_[rscIndex];
        if(!IsRecordVisible(rsc))
        {
            continue;
        }

        const bool selected = selectedFilenames_.find(rsc.name) != selectedFilenames_.end();

#if IMGUI_VERSION_NUM >= 19100
        const ImGuiSelectableFlags selectableFlag =
            ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_SpanAllColumns;
#else
        const ImGuiSelectableFlags selectableFlag =
            ImGuiSelectableFlags_DontClosePopups | ImGuiSelectableFlags_SpanAllColumns;
#endif

        TableNextRow();
        if(static_cast<int>(rscIndex) == typeAheadIndex_ && !selected &&
           GetTime() - typeAheadTime_ < 1.5)
        {
            TableSetBgColor(ImGuiTableBgTarget_RowBg1,
                            GetColorU32(ImGuiCol_HeaderHovered, 0.35f));
        }
        TableSetColumnIndex(0);
        if(Selectable(rsc.showName.c_str(), selected, selectableFlag))
        {
            HandleRecordSelection(rscIndex);
        }
        HandleRecordActivate(rsc, shouldSetNewDir, newDir);
        HandleRecordContext(rsc);

        if(typeAheadScroll_ && static_cast<int>(rscIndex) == typeAheadIndex_)
        {
            SetScrollHereY(0.35f);
            typeAheadScroll_ = false;
        }

        TableSetColumnIndex(1);
        if(!rsc.isDir && !rsc.sizeText.empty())
        {
            const float avail = GetContentRegionAvail().x;
            const float tw = CalcTextSize(rsc.sizeText.c_str()).x;
            if(tw < avail)
            {
                SetCursorPosX(GetCursorPosX() + avail - tw);
            }
            TextUnformatted(rsc.sizeText.c_str());
        }
        TableSetColumnIndex(2);
        TextUnformatted(rsc.typeText.c_str());
        TableSetColumnIndex(3);
        TextUnformatted(rsc.dateText.c_str());
    }
}

inline void ImGui::FileBrowser::DrawFallbackGlyph(
    ImDrawList *dl, ImVec2 thumbMin, ImVec2 thumbMax, const FileRecord &rsc)
{
    const float w = thumbMax.x - thumbMin.x;
    const float h = thumbMax.y - thumbMin.y;
    const ImVec2 c((thumbMin.x + thumbMax.x) * 0.5f, (thumbMin.y + thumbMax.y) * 0.5f);

    if(rsc.isDir)
    {
        const float iw = w * 0.64f;
        const float bodyH = h * 0.46f;
        const float tabW = iw * 0.40f;
        const float tabH = bodyH * 0.10f;
        const float totalH = tabH + bodyH;
        // Center the full tab+body silhouette in the plate.
        const float left = c.x - iw * 0.5f;
        const float top = c.y - totalH * 0.5f;
        const ImU32 face = GetColorU32(ImVec4(0.93f, 0.76f, 0.30f, 1.0f));
        const ImU32 lip = GetColorU32(ImVec4(0.80f, 0.60f, 0.18f, 1.0f));
        const ImU32 edge = GetColorU32(ImVec4(0.55f, 0.40f, 0.10f, 0.55f));
        dl->AddRectFilled(ImVec2(left, top), ImVec2(left + tabW, top + tabH + 1.0f), face, 2.0f);
        dl->AddRectFilled(ImVec2(left, top + tabH), ImVec2(left + iw, top + tabH + bodyH), face,
                          4.0f);
        dl->AddRectFilled(ImVec2(left, top + tabH),
                          ImVec2(left + iw, top + tabH + bodyH * 0.20f), lip, 0.0f);
        dl->AddRect(ImVec2(left, top + tabH), ImVec2(left + iw, top + tabH + bodyH), edge, 4.0f, 0,
                    1.0f);
        return;
    }

    std::string ext = u8StrToStr(rsc.extension.u8string());
    if(!ext.empty() && ext.front() == '.')
    {
        ext.erase(0, 1);
    }
    for(char &ch : ext)
    {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    if(ext.size() > 4)
    {
        ext.resize(4);
    }

    const bool imageExt =
        ext == "JPG" || ext == "JPEG" || ext == "PNG" || ext == "BMP" || ext == "GIF" ||
        ext == "TGA" || ext == "WEBP";

    const float iw = w * 0.50f;
    const float ih = h * 0.62f;
    const float left = c.x - iw * 0.5f;
    const float top = c.y - ih * 0.55f;
    const float fold = iw * 0.30f;
    const ImU32 page = GetColorU32(ImGuiCol_ChildBg);
    const ImU32 foldCol = GetColorU32(ImGuiCol_Border);
    const ImU32 ink = GetColorU32(ImGuiCol_Text, 0.55f);
    const ImU32 stroke = GetColorU32(ImGuiCol_Border);

    dl->PathClear();
    dl->PathLineTo(ImVec2(left, top));
    dl->PathLineTo(ImVec2(left + iw - fold, top));
    dl->PathLineTo(ImVec2(left + iw, top + fold));
    dl->PathLineTo(ImVec2(left + iw, top + ih));
    dl->PathLineTo(ImVec2(left, top + ih));
    dl->PathFillConvex(page);
    dl->AddTriangleFilled(ImVec2(left + iw - fold, top), ImVec2(left + iw - fold, top + fold),
                          ImVec2(left + iw, top + fold), foldCol);
    dl->PathClear();
    dl->PathLineTo(ImVec2(left, top));
    dl->PathLineTo(ImVec2(left + iw - fold, top));
    dl->PathLineTo(ImVec2(left + iw, top + fold));
    dl->PathLineTo(ImVec2(left + iw, top + ih));
    dl->PathLineTo(ImVec2(left, top + ih));
    dl->PathStroke(stroke, ImDrawFlags_Closed, 1.0f);

    if(imageExt)
    {
        const float padX = iw * 0.16f;
        const float padY = ih * 0.30f;
        const ImVec2 frameMin(left + padX, top + padY);
        const ImVec2 frameMax(left + iw - padX, top + ih - ih * 0.18f);
        dl->AddRect(frameMin, frameMax, ink, 2.0f, 0, 1.5f);
        const float sunR = (frameMax.x - frameMin.x) * 0.12f;
        dl->AddCircleFilled(ImVec2(frameMin.x + sunR * 2.2f, frameMin.y + sunR * 2.0f), sunR, ink,
                            10);
        dl->PathClear();
        dl->PathLineTo(ImVec2(frameMin.x + 1.0f, frameMax.y - 1.0f));
        dl->PathLineTo(ImVec2(frameMin.x + (frameMax.x - frameMin.x) * 0.38f,
                              frameMin.y + (frameMax.y - frameMin.y) * 0.45f));
        dl->PathLineTo(ImVec2(frameMin.x + (frameMax.x - frameMin.x) * 0.58f,
                              frameMin.y + (frameMax.y - frameMin.y) * 0.70f));
        dl->PathLineTo(ImVec2(frameMax.x - 1.0f, frameMax.y - 1.0f));
        dl->PathFillConvex(GetColorU32(ImGuiCol_Text, 0.40f));
    }
    else
    {
        const float lx0 = left + iw * 0.18f;
        const float lx1 = left + iw * 0.82f;
        for(int i = 0; i < 3; ++i)
        {
            const float y = top + ih * (0.40f + static_cast<float>(i) * 0.14f);
            const float end = (i == 2) ? (lx0 + (lx1 - lx0) * 0.65f) : lx1;
            dl->AddLine(ImVec2(lx0, y), ImVec2(end, y), ink, 1.5f);
        }
    }

    if(!ext.empty())
    {
        const ImVec2 ts = CalcTextSize(ext.c_str());
        const float badgePadX = 4.0f;
        const float badgePadY = 2.0f;
        const float bw = ts.x + badgePadX * 2.0f;
        const float bh = ts.y + badgePadY * 2.0f;
        const ImVec2 bMin(c.x - bw * 0.5f, thumbMax.y - bh - h * 0.06f);
        const ImVec2 bMax(bMin.x + bw, bMin.y + bh);
        dl->AddRectFilled(bMin, bMax, GetColorU32(ImGuiCol_FrameBg), 3.0f);
        dl->AddText(ImVec2(bMin.x + badgePadX, bMin.y + badgePadY), GetColorU32(ImGuiCol_Text),
                    ext.c_str());
    }
}

inline void ImGui::FileBrowser::DrawIconTile(
    unsigned rscIndex, const ImVec2 &tileSize, const ImVec2 &thumbSize,
    bool &shouldSetNewDir, std::filesystem::path &newDir)
{
    const FileRecord &rsc = fileRecords_[rscIndex];
    const bool selected = selectedFilenames_.find(rsc.name) != selectedFilenames_.end();
    const ImVec2 p0 = GetCursorScreenPos();

#if IMGUI_VERSION_NUM >= 19100
    const ImGuiSelectableFlags selectableFlag =
        ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_AllowOverlap;
#else
    const ImGuiSelectableFlags selectableFlag =
        ImGuiSelectableFlags_DontClosePopups | ImGuiSelectableFlags_AllowItemOverlap;
#endif

    const float pad = GetStyle().ItemInnerSpacing.x;
    const ImVec2 thumbMin(p0.x + pad, p0.y + pad);
    const ImVec2 thumbMax(thumbMin.x + thumbSize.x, thumbMin.y + thumbSize.y);
    FileThumbnail thumb;
    if(!rsc.isDir && thumbnailProvider_)
    {
        thumb = thumbnailProvider_(currentDirectory_ / rsc.name);
    }

    PushID(static_cast<int>(rscIndex));
    if(Selectable("##icon", selected, selectableFlag, tileSize))
    {
        HandleRecordSelection(rscIndex);
    }
    HandleRecordActivate(rsc, shouldSetNewDir, newDir);
    HandleRecordContext(rsc);
    if(thumb.pending && thumbnailCancel_)
    {
        const float hit = (std::max)(thumbSize.x * 0.42f, 18.0f);
        const ImVec2 center((thumbMin.x + thumbMax.x) * 0.5f, (thumbMin.y + thumbMax.y) * 0.5f);
        const ImVec2 hitMin(center.x - hit * 0.5f, center.y - hit * 0.5f);
        // Selectable already owns the cell. Overlay the stop-hit, then put
        // SameLine metrics back. Do not SetCursorScreenPos(GetCursorScreenPos())
        // to restore: after ItemSize, CursorPos sits ItemSpacing past
        // CursorMaxPos, and ImGui 1.89+ asserts at EndChild when that is the
        // last call in the file-list child.
        SetCursorScreenPos(hitMin);
        if(InvisibleButton("##preview", ImVec2(hit, hit)))
        {
            thumbnailCancel_(currentDirectory_ / rsc.name);
        }
        else
        {
            ToolTip("Stop this preview");
        }
        ImGuiWindow *window = GetCurrentWindow();
        window->DC.CursorPosPrevLine = ImVec2(p0.x + tileSize.x, p0.y);
        window->DC.PrevLineSize = ImVec2(tileSize.x, tileSize.y);
        window->DC.CurrLineSize = window->DC.PrevLineSize;
        window->DC.CursorPos =
            ImVec2(window->Pos.x + window->DC.Indent.x + window->DC.ColumnsOffset.x,
                   p0.y + tileSize.y + GetStyle().ItemSpacing.y);
        window->DC.IsSetPos = false;
    }
    if(typeAheadScroll_ && static_cast<int>(rscIndex) == typeAheadIndex_)
    {
        SetScrollHereY(0.35f);
        typeAheadScroll_ = false;
    }
    PopID();

    if(static_cast<int>(rscIndex) == typeAheadIndex_ && !selected &&
       GetTime() - typeAheadTime_ < 1.5)
    {
        GetWindowDrawList()->AddRectFilled(
            p0, ImVec2(p0.x + tileSize.x, p0.y + tileSize.y),
            GetColorU32(ImGuiCol_HeaderHovered, 0.35f));
    }

    ImDrawList *dl = GetWindowDrawList();
    const bool showThumb = thumb.id != ImTextureID_Invalid && thumb.w > 0 && thumb.h > 0;
    // Glyphs float on the window. Only thumbs / loaders need a themed well.
    if(showThumb || thumb.pending)
    {
        dl->AddRectFilled(thumbMin, thumbMax, GetColorU32(ImGuiCol_FrameBg), 6.0f);
    }

    if(showThumb)
    {
        const float boxW = thumbSize.x;
        const float boxH = thumbSize.y;
        const float scale = (std::min)(boxW / static_cast<float>(thumb.w),
                                       boxH / static_cast<float>(thumb.h));
        const float drawW = static_cast<float>(thumb.w) * scale;
        const float drawH = static_cast<float>(thumb.h) * scale;
        const ImVec2 imgMin(
            thumbMin.x + (boxW - drawW) * 0.5f,
            thumbMin.y + (boxH - drawH) * 0.5f);
        const ImVec2 imgMax(imgMin.x + drawW, imgMin.y + drawH);
        dl->AddImage(ImTextureRef(thumb.id), imgMin, imgMax);
    }
    else if(thumb.pending)
    {
        const ImVec2 center((thumbMin.x + thumbMax.x) * 0.5f, (thumbMin.y + thumbMax.y) * 0.5f);
        const float radius = (std::max)(thumbSize.y * 0.16f, 6.0f);
        const ImU32 ink = GetColorU32(ImGuiCol_Text);
        if(thumb.paused)
        {
            const float barW = radius * 0.28f;
            const float gap = radius * 0.28f;
            const float h = radius * 1.15f;
            dl->AddRectFilled(ImVec2(center.x - gap - barW, center.y - h * 0.5f),
                              ImVec2(center.x - gap, center.y + h * 0.5f), ink, 1.0f);
            dl->AddRectFilled(ImVec2(center.x + gap, center.y - h * 0.5f),
                              ImVec2(center.x + gap + barW, center.y + h * 0.5f), ink, 1.0f);
        }
        else
        {
            const double spins = GetTime() * 1.5;
            const double turns = spins - static_cast<double>(static_cast<long long>(spins));
            const float a0 = static_cast<float>(turns * 6.28318530718);
            dl->AddCircle(center, radius, GetColorU32(ImGuiCol_Text, 0.35f), 20, 1.5f);
            dl->PathClear();
            dl->PathArcTo(center, radius, a0, a0 + 4.2f, 16);
            dl->PathStroke(ink, 0, 2.0f);
        }
    }
    else
    {
        DrawFallbackGlyph(dl, thumbMin, thumbMax, rsc);
    }

	const ImVec2 nameMin(p0.x + pad, thumbMax.y + GetStyle().ItemInnerSpacing.y);
	const ImVec2 nameMax(p0.x + tileSize.x - pad, p0.y + tileSize.y - pad);
	const char *name = rsc.showName.c_str();
	const ImVec2 textSize = CalcTextSize(name);
	const float nameW = nameMax.x - nameMin.x;
	const float textX = nameMin.x + (nameW - textSize.x) * 0.5f;
	dl->PushClipRect(nameMin, nameMax, true);
	dl->AddText(ImVec2(textX, nameMin.y), GetColorU32(ImGuiCol_Text), name);
	dl->PopClipRect();
}

inline void ImGui::FileBrowser::DisplayIconsGrid(
    bool &shouldSetNewDir, std::filesystem::path &newDir)
{
    ApplyPendingReveal();
    RebuildVisibleRecords();
    if(visibleRecords_.empty())
    {
        return;
    }

    const float font = GetFontSize();
    const float gap = GetStyle().ItemSpacing.x;
    const float tileW = font * 5.5f;
    const float thumb = tileW - GetStyle().ItemInnerSpacing.x * 2.0f;
    const float nameH = font * 2.0f;
    const float tileH = GetStyle().ItemInnerSpacing.y * 3.0f + thumb + nameH;
    const float stride = tileH + gap;

    // Always leave room for the scrollbar. Counting columns from the full
    // width, then again once the bar appears, reflows every tile.
    float avail = GetContentRegionAvail().x;
    if(GetScrollMaxY() <= 0.0f)
    {
        avail -= GetStyle().ScrollbarSize;
    }
    if(avail < tileW)
    {
        avail = GetContentRegionAvail().x;
    }
    int cols = static_cast<int>((avail + gap) / (tileW + gap));
    if(cols < 1)
    {
        cols = 1;
    }
    const int count = static_cast<int>(visibleRecords_.size());
    const int rows = (count + cols - 1) / cols;

    const float gridTop = GetCursorPosY();
    const float scrollY = GetScrollY();
    int rowBegin = static_cast<int>((scrollY - gridTop) / stride) - 1;
    if(rowBegin < 0)
    {
        rowBegin = 0;
    }
    int rowEnd = static_cast<int>((scrollY + GetWindowSize().y - gridTop) / stride) + 2;
    if(rowEnd > rows)
    {
        rowEnd = rows;
    }
    if(typeAheadScroll_ && typeAheadIndex_ >= 0)
    {
        for(int i = 0; i < count; ++i)
        {
            if(static_cast<int>(visibleRecords_[static_cast<size_t>(i)]) == typeAheadIndex_)
            {
                const int row = i / cols;
                if(row < rowBegin)
                {
                    rowBegin = row;
                }
                if(row + 1 > rowEnd)
                {
                    rowEnd = row + 1;
                }
                break;
            }
        }
    }

    // Dummy spacers stand in for off-screen rows. A list clipper seek was
    // moving the cursor between frames, which showed up as tiles sliding in.
    PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    if(rowBegin > 0)
    {
        Dummy(ImVec2(0.0f, rowBegin * stride - gap));
    }
    for(int row = rowBegin; row < rowEnd; ++row)
    {
        for(int col = 0; col < cols; ++col)
        {
            const int vis = row * cols + col;
            if(vis >= count)
            {
                break;
            }
            if(col > 0)
            {
                SameLine();
            }
            DrawIconTile(visibleRecords_[static_cast<size_t>(vis)],
                         ImVec2(tileW, tileH), ImVec2(thumb, thumb),
                         shouldSetNewDir, newDir);
        }
    }
    if(rowEnd < rows)
    {
        const float remain = (rows - rowEnd) * stride - gap;
        if(remain > 0.0f)
        {
            Dummy(ImVec2(0.0f, remain));
        }
    }
    PopStyleVar();
}

inline bool ImGui::FileBrowser::HasQuickAccess(const std::filesystem::path &path) const
{
    for(const auto &e : quickAccess_)
    {
        if(e.path == path)
        {
            return true;
        }
    }
    return false;
}

inline void ImGui::FileBrowser::PinQuickAccess(std::filesystem::path path)
{
    if(path.empty() || HasQuickAccess(path))
    {
        return;
    }
    std::error_code ec;
    if(!std::filesystem::is_directory(path, ec))
    {
        return;
    }
    std::string label = u8StrToStr(path.filename().u8string());
    if(label.empty())
    {
        // Drive roots ("C:\") have no filename component.
        label = u8StrToStr(path.u8string());
    }
    quickAccess_.push_back(QuickAccessEntry{std::move(label), std::move(path), true});
    pinnedQuickAccessChanged_ = true;
}

inline bool ImGui::FileBrowser::IsRecordVisible(const FileRecord &record) const
{
    const bool hideRegularFiles =
        (flags_ & ImGuiFileBrowserFlags_HideRegularFiles) &&
        (flags_ & ImGuiFileBrowserFlags_SelectDirectory);
    if(!record.isDir && hideRegularFiles)
    {
        return false;
    }
    if(!record.isDir && !IsExtensionMatched(record.extension))
    {
        return false;
    }
    if(record.hidden && !showHidden_)
    {
        return false;
    }
    return true;
}

// Type-to-jump like a native file dialog: typed letters select the next row
// whose name starts with the typed prefix. Repeating one letter cycles its
// matches; a short pause resets the prefix. Rows that cannot become the
// selection (folders in a file dialog) still scroll into view + highlight.
inline void ImGui::FileBrowser::ProcessTypeAhead()
{
    if(!IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || GetIO().WantTextInput)
    {
        return;
    }

    const ImGuiIO &io = GetIO();
    std::string typed;
    for(int n = 0; n < io.InputQueueCharacters.Size; ++n)
    {
        const ImWchar c = io.InputQueueCharacters[n];
        if(c >= 32 && c < 127)
        {
            typed.push_back(static_cast<char>(c));
        }
    }
    if(typed.empty())
    {
        return;
    }

    const double now = GetTime();
    if(now - typeAheadTime_ > 0.8)
    {
        typeAheadBuffer_.clear();
    }
    typeAheadTime_ = now;
    const bool continuing = !typeAheadBuffer_.empty();
    typeAheadBuffer_ += typed;

    std::string prefix = ToLower(typeAheadBuffer_);
    const bool repeatedChar =
        prefix.size() > 1 && prefix.find_first_not_of(prefix[0]) == std::string::npos;
    if(repeatedChar)
    {
        prefix.resize(1);
    }

    const int count = static_cast<int>(fileRecords_.size());
    if(count <= 0)
    {
        return;
    }
    int anchor = continuing ? typeAheadIndex_ : -1;
    if(anchor < 0 || anchor >= count)
    {
        anchor = (rangeSelectionStart_ < fileRecords_.size())
            ? static_cast<int>(rangeSelectionStart_) : 0;
    }

    // Wrap over the whole list; a growing prefix may land on the anchor again.
    for(int step = 1; step <= count; ++step)
    {
        const int idx = (anchor + step) % count;
        const FileRecord &rec = fileRecords_[static_cast<size_t>(idx)];
        if(rec.name == ".." || !IsRecordVisible(rec))
        {
            continue;
        }
        if(ToLower(rec.showName).rfind(prefix, 0) != 0)
        {
            continue;
        }

        typeAheadIndex_ = idx;
        typeAheadScroll_ = true;

        const bool wantDir = flags_ & ImGuiFileBrowserFlags_SelectDirectory;
        if(rec.isDir == wantDir)
        {
            selectedFilenames_ = { rec.name };
            rangeSelectionStart_ = static_cast<unsigned int>(idx);
            if(flags_ & ImGuiFileBrowserFlags_EnterNewFilename)
            {
                AssignToArrayStyleString(inputNameBuffer_, u8StrToStr(rec.name.u8string()));
            }
        }
        return;
    }
}

inline void ImGui::FileBrowser::SetInputName(std::string_view input)
{
    assert((flags_ & ImGuiFileBrowserFlags_EnterNewFilename) &&
           "SetInputName can only be called when ImGuiFileBrowserFlags_EnterNewFilename is enabled");
    customizedInputName_ = input;
}

inline std::string ImGui::FileBrowser::ToLower(const std::string &s)
{
    std::string ret = s;
    for(char &c : ret)
    {
        c = static_cast<char>(std::tolower(c));
    }
    return ret;
}

inline void ImGui::FileBrowser::ToolTip(const std::string_view &s)
{
    if (!ImGui::IsItemHovered())
    {
        return;
    }
    ImGui::SetTooltip("%s", s.data());
}

inline bool ImGui::FileBrowser::ChromeButton(const char *label)
{
    // ImGui::SmallButton zeros FramePadding.y - crumbs and toolbar look
    // top-heavy. Equal pad from FramePadding.y keeps vertical margins.
    const float pad = GetStyle().FramePadding.y;
    PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad, pad));
    const bool hit = Button(label);
    PopStyleVar();
    return hit;
}

inline std::string ImGui::FileBrowser::FormatByteSize(std::uint64_t bytes)
{
    if(bytes < 1024ull)
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
        return buf;
    }
    const char *units[] = { "KB", "MB", "GB", "TB" };
    double v = static_cast<double>(bytes);
    int u = -1;
    do
    {
        v /= 1024.0;
        ++u;
    } while(v >= 1024.0 && u < 3);
    char buf[32];
    std::snprintf(buf, sizeof(buf), (v >= 10.0) ? "%.0f %s" : "%.1f %s", v, units[u]);
    return buf;
}

inline std::string ImGui::FileBrowser::FormatFileTime(const std::filesystem::file_time_type &tp)
{
    try
    {
        const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(tp);
        const std::time_t tt = std::chrono::system_clock::to_time_t(sys);
        const std::tm *tmp = std::localtime(&tt);
        if(!tmp)
        {
            return {};
        }
        const std::tm tm = *tmp;
        char buf[32];
        if(std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm) == 0)
        {
            return {};
        }
        return buf;
    }
    catch(...)
    {
        return {};
    }
}

inline int ImGui::FileBrowser::CompareRecordNames(const FileRecord &a, const FileRecord &b)
{
    const auto as = u8StrToStr(a.name.u8string());
    const auto bs = u8StrToStr(b.name.u8string());
    const size_t n = (std::min)(as.size(), bs.size());
    for(size_t i = 0; i < n; ++i)
    {
        const unsigned char ca = static_cast<unsigned char>(as[i]);
        const unsigned char cb = static_cast<unsigned char>(bs[i]);
        const unsigned char la = static_cast<unsigned char>(std::tolower(ca));
        const unsigned char lb = static_cast<unsigned char>(std::tolower(cb));
        if(la != lb)
        {
            return la < lb ? -1 : 1;
        }
        if(ca != cb)
        {
            return ca < cb ? -1 : 1;
        }
    }
    if(as.size() != bs.size())
    {
        return as.size() < bs.size() ? -1 : 1;
    }
    return 0;
}

inline void ImGui::FileBrowser::SortFileRecords(const ImGuiTableSortSpecs *sortSpecs)
{
    ImGuiID column = 0;
    bool descending = false;
    if(sortSpecs && sortSpecs->SpecsCount > 0)
    {
        column = sortSpecs->Specs[0].ColumnUserID;
        descending = sortSpecs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
    }
    SortFileRecords(fileRecords_, column, descending);
}

inline void ImGui::FileBrowser::SortFileRecords(
    std::vector<FileRecord> &records, ImGuiID column, bool descending)
{
    if(records.size() <= 2)
    {
        return;
    }

    std::sort(records.begin() + 1, records.end(),
        [&](const FileRecord &a, const FileRecord &b)
        {
            if(a.isDir != b.isDir)
            {
                return a.isDir;
            }
            int cmp = 0;
            switch(column)
            {
            case 1:
                cmp = (a.size < b.size) ? -1 : (a.size > b.size) ? 1 : 0;
                break;
            case 2:
                cmp = a.typeText.compare(b.typeText);
                break;
            case 3:
                cmp = (a.lastWriteUnix < b.lastWriteUnix) ? -1 : (a.lastWriteUnix > b.lastWriteUnix) ? 1 : 0;
                break;
            default:
                break;
            }
            if(cmp == 0)
            {
                cmp = CompareRecordNames(a, b);
            }
            return descending ? (cmp > 0) : (cmp < 0);
        });
}

inline std::vector<ImGui::FileBrowser::FileRecord> ImGui::FileBrowser::CollectFileRecords(
    const std::filesystem::path &dir, ImGuiFileBrowserFlags flags)
{
    std::vector<FileRecord> records;
    FileRecord parent;
    parent.isDir = true;
    parent.name = "..";
    parent.showName = "..";
    parent.typeText = "Folder";
    records.push_back(std::move(parent));

    // skip_permission_denied: one unreadable entry must not abort the listing
    for(auto &p : std::filesystem::directory_iterator(
            dir, std::filesystem::directory_options::skip_permission_denied))
    {
        FileRecord rcd;
        try
        {
            if(p.is_regular_file())
            {
                rcd.isDir = false;
            }
            else if(p.is_directory())
            {
                rcd.isDir = true;
            }
            else
            {
                continue;
            }

            rcd.name = p.path().filename();
            if(rcd.name.empty())
            {
                continue;
            }

            rcd.extension = p.path().filename().extension();
            rcd.showName = u8StrToStr(p.path().filename().u8string());
#ifdef _WIN32
            {
                // FILE_ATTRIBUTE_HIDDEN. Includes shell junctions such as
                // Documents\My Music; they stay listed once Hidden files is on.
                const unsigned long attrs = GetFileAttributesW(p.path().c_str());
                constexpr unsigned long kFileAttributeHidden = 0x2u;
                if(attrs != 0xFFFFFFFFul && (attrs & kFileAttributeHidden) != 0)
                {
                    rcd.hidden = true;
                }
            }
#endif
            if(!rcd.showName.empty() &&
               (rcd.showName.front() == '.' || rcd.showName.front() == '$'))
            {
                rcd.hidden = true;
            }
            if(rcd.isDir)
            {
                rcd.typeText = "Folder";
            }
            else
            {
                std::string ext = u8StrToStr(rcd.extension.u8string());
                if(ext.empty())
                {
                    rcd.typeText = "File";
                }
                else
                {
                    if(ext.front() == '.')
                    {
                        ext.erase(0, 1);
                    }
                    for(char &c : ext)
                    {
                        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    }
                    rcd.typeText = ext + " File";
                }
            }

            std::error_code ec;
            if(!rcd.isDir)
            {
                const auto sz = p.file_size(ec);
                if(!ec)
                {
                    rcd.size = static_cast<std::uint64_t>(sz);
                    rcd.sizeText = FormatByteSize(rcd.size);
                }
            }
            const auto ft = p.last_write_time(ec);
            if(!ec)
            {
                rcd.dateText = FormatFileTime(ft);
                try
                {
                    const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(ft);
                    rcd.lastWriteUnix = static_cast<std::int64_t>(
                        std::chrono::system_clock::to_time_t(sys));
                }
                catch(...)
                {
                }
            }
        }
        catch(...)
        {
            if(!(flags & ImGuiFileBrowserFlags_SkipItemsCausingError))
            {
                throw;
            }
            continue;
        }
        records.push_back(std::move(rcd));
    }
    return records;
}

inline void ImGui::FileBrowser::ShowListingPlaceholder()
{
    // Empty until the scan lands. A stand-in ".." row made the real folders
    // appear to fly in underneath it a frame later.
    listingReady_ = false;
    fileRecords_.clear();
    needSort_ = true;
    scrollFileListTop_ = true;
}

inline void ImGui::FileBrowser::ReapListing()
{
    if(!listingBusy_.load(std::memory_order_acquire) && listingThread_.joinable())
    {
        listingThread_.join();
    }
}

inline void ImGui::FileBrowser::RequestListing()
{
    listingReady_ = false;
    listingGen_.fetch_add(1, std::memory_order_acq_rel);
    if(listingBusy_.load(std::memory_order_acquire))
    {
        listingStale_.store(true, std::memory_order_release);
        return;
    }
    ReapListing();
    listingStale_.store(false, std::memory_order_release);
    const std::uint64_t gen = listingGen_.load(std::memory_order_acquire);
    const std::filesystem::path dir = listingPath_.empty() ? currentDirectory_ : listingPath_;
    const ImGuiFileBrowserFlags flags = flags_;
    listingBusy_.store(true, std::memory_order_release);
    listingThread_ = std::thread([this, dir, gen, flags]()
    {
        ListingResult r;
        r.generation = gen;
        try
        {
            // Keep the path the user opened. canonical() would replace a
            // symlink or junction with its target and the breadcrumb would
            // leave that folder. List the target only when the link path
            // itself cannot be opened.
            std::error_code absEc;
            std::filesystem::path shown = std::filesystem::absolute(dir, absEc);
            if(absEc)
            {
                shown = dir;
            }
            shown = shown.lexically_normal();

            std::string listError;
            auto collect = [&](const std::filesystem::path &path)
            {
                try
                {
                    r.records = CollectFileRecords(path, flags);
                    listError.clear();
                    return true;
                }
                catch(const std::exception &err)
                {
                    listError = err.what();
                }
                catch(...)
                {
                    listError = "unknown error";
                }
                return false;
            };

            if(!collect(shown))
            {
                const std::string firstError = listError;
                std::error_code canonEc;
                const auto resolved = std::filesystem::canonical(dir, canonEc);
                std::error_code sameEc;
                const bool different = !canonEc && !resolved.empty() &&
                    !(std::filesystem::equivalent(resolved, shown, sameEc) && !sameEc);
                if(!different || !collect(resolved))
                {
                    listError = firstError;
                }
            }
            r.directory = shown;
            if(!listError.empty())
            {
                r.error = std::move(listError);
                r.records.clear();
            }
            else
            {
                // Sort on the worker so PumpListing only swaps pointers on the UI thread.
                SortFileRecords(r.records);
            }
        }
        catch(const std::exception &err)
        {
            r.error = err.what();
        }
        catch(...)
        {
            r.error = "unknown error";
        }
        {
            std::lock_guard<std::mutex> lock(listingMutex_);
            listingPending_ = std::move(r);
        }
        listingBusy_.store(false, std::memory_order_release);
    });
}

inline void ImGui::FileBrowser::PumpListing()
{
    ReapListing();
    ListingResult pending;
    {
        std::lock_guard<std::mutex> lock(listingMutex_);
        if(listingPending_.generation != 0)
        {
            pending = std::move(listingPending_);
            listingPending_ = {};
        }
    }
    if(pending.generation != 0 &&
       pending.generation == listingGen_.load(std::memory_order_acquire))
    {
        if(pending.error.empty())
        {
            currentDirectory_ = std::move(pending.directory);
            fileRecords_ = std::move(pending.records);
            needSort_ = false;
            scrollFileListTop_ = true;
            ClearRangeSelectionState();
            listingReady_ = true;
            statusStr_.clear();
            typeAheadBuffer_.clear();
            typeAheadIndex_ = -1;
            typeAheadScroll_ = false;
        }
        else
        {
            statusStr_ = std::string("error: ") + pending.error;
            pendingRevealName_.clear();
            listingReady_ = false;
            if(!listingFallback_.empty() && listingFallback_ != listingPath_)
            {
                listingPath_ = listingFallback_;
                currentDirectory_ = listingFallback_;
                listingFallback_.clear();
                RequestListing();
            }
        }
    }
    if(!listingBusy_.load(std::memory_order_acquire) &&
       listingStale_.load(std::memory_order_acquire))
    {
        RequestListing();
    }
}

inline void ImGui::FileBrowser::UpdateFileRecords()
{
    listingPath_ = currentDirectory_;
    RequestListing();
}

inline void ImGui::FileBrowser::SetCurrentDirectoryUncatched(const std::filesystem::path &pwd)
{
    pendingRevealName_.clear();
    listingPath_ = pwd;
    currentDirectory_ = pwd;
    ShowListingPlaceholder();

    bool shouldClearInputNameBuffer = true;

    if((flags_ & ImGuiFileBrowserFlags_EnterNewFilename) &&
       selectedFilenames_.size() == 1 &&
       !customizedInputName_.empty() &&
       !inputNameBuffer_.empty() &&
       std::strcmp(inputNameBuffer_.data(), customizedInputName_.data()) == 0)
    {
        shouldClearInputNameBuffer = false;
    }

    if(shouldClearInputNameBuffer)
    {
        selectedFilenames_.clear();
        AssignToArrayStyleString(inputNameBuffer_, "");
    }

    RequestListing();
}

inline bool ImGui::FileBrowser::SetCurrentDirectoryInternal(
    const std::filesystem::path &dir, const std::filesystem::path &preferredFallback)
{
    listingFallback_ = preferredFallback;
    SetCurrentDirectoryUncatched(dir);
    return true;
}

inline void ImGui::FileBrowser::RevealPath(const std::filesystem::path &path)
{
    if(path.empty())
    {
        return;
    }

    std::error_code ec;
    if(!std::filesystem::exists(path, ec) || ec)
    {
        statusStr_ = "cannot open " + u8StrToStr(path.u8string());
        return;
    }

    const bool isDir = std::filesystem::is_directory(path, ec);
    if(ec)
    {
        statusStr_ = "cannot open " + u8StrToStr(path.u8string());
        return;
    }

    std::filesystem::path dir = isDir ? path : path.parent_path();
    if(dir.empty())
    {
        statusStr_ = "cannot open " + u8StrToStr(path.u8string());
        return;
    }

    // Folder dialogs confirm the current directory. Selecting a file there
    // would make OK return that file, so only open its parent.
    std::filesystem::path selectName;
    if(!isDir && !(flags_ & ImGuiFileBrowserFlags_SelectDirectory))
    {
        selectName = path.filename();
        if(!selectName.empty() && !IsExtensionMatched(path.extension()))
        {
            for(unsigned int i = 0; i < static_cast<unsigned int>(typeFilters_.size()); ++i)
            {
                if(typeFilters_[i] == ".*")
                {
                    typeFilterIndex_ = i;
                    break;
                }
            }
        }
    }

    editDir_ = false;
    statusStr_.clear();

    std::error_code sameEc;
    const bool same = std::filesystem::equivalent(currentDirectory_, dir, sameEc) && !sameEc;
    if(!same)
    {
        SetDirectory(dir);
    }
    pendingRevealName_ = std::move(selectName);
}

inline void ImGui::FileBrowser::ApplyPendingReveal()
{
    if(pendingRevealName_.empty() || !listingReady_ ||
       listingBusy_.load(std::memory_order_acquire))
    {
        return;
    }

    const std::filesystem::path want = pendingRevealName_;
    pendingRevealName_.clear();

    const std::string wantText = u8StrToStr(want.u8string());
#ifdef _WIN32
    const std::string wantLower = ToLower(wantText);
#endif

    for(unsigned int i = 0; i < static_cast<unsigned int>(fileRecords_.size()); ++i)
    {
        const FileRecord &rec = fileRecords_[i];
        if(rec.name == "..")
        {
            continue;
        }

        const std::string gotText = u8StrToStr(rec.name.u8string());
        bool match = (rec.name == want) || gotText == wantText;
#ifdef _WIN32
        if(!match)
        {
            match = ToLower(gotText) == wantLower;
        }
#endif
        if(!match)
        {
            continue;
        }

        selectedFilenames_ = { rec.name };
        rangeSelectionStart_ = i;
        typeAheadIndex_ = static_cast<int>(i);
        typeAheadScroll_ = true;
        if(flags_ & ImGuiFileBrowserFlags_EnterNewFilename)
        {
            AssignToArrayStyleString(inputNameBuffer_, gotText);
        }
        return;
    }
}

inline bool ImGui::FileBrowser::IsExtensionMatched(const std::filesystem::path &_extension) const
{
#ifdef _WIN32
    std::filesystem::path extension = ToLower(u8StrToStr(_extension.u8string()));
#else
    auto &extension = _extension;
#endif

    // no type filters
    if(typeFilters_.empty())
    {
        return true;
    }

    // invalid type filter index
    if(static_cast<size_t>(typeFilterIndex_) >= typeFilters_.size())
    {
        return true;
    }

    // all type filters
    if(hasAllFilter_ && typeFilterIndex_ == 0)
    {
        for(size_t i = 1; i < typeFilters_.size(); ++i)
        {
            if(extension == typeFilters_[i])
            {
                return true;
            }
        }
        return false;
    }

    // universal filter
    if(typeFilters_[typeFilterIndex_] == std::string_view(".*"))
    {
        return true;
    }

    // regular filter
    return extension == typeFilters_[typeFilterIndex_];
}

inline void ImGui::FileBrowser::ClearRangeSelectionState()
{
    rangeSelectionStart_ = 9999999;
    const bool dir = flags_ & ImGuiFileBrowserFlags_SelectDirectory;
    for(unsigned int i = 1; i < fileRecords_.size(); ++i)
    {
        if(fileRecords_[i].isDir == dir)
        {
            if(!dir && !IsExtensionMatched(fileRecords_[i].extension))
            {
                continue;
            }
            rangeSelectionStart_ = i;
            break;
        }
    }
}

inline void ImGui::FileBrowser::AssignToArrayStyleString(std::vector<char> &arr, std::string_view content)
{
    if(content.empty())
    {
        if(!arr.empty())
        {
            arr[0] = '\0';
        }
        return;
    }

    if(arr.size() < content.size() + 1)
    {
        arr.resize(content.size() + 1);
    }
    std::memcpy(arr.data(), content.data(), content.size());
    arr[content.size()] = '\0';
}

inline int ImGui::FileBrowser::ExpandInputBuffer(ImGuiInputTextCallbackData *callbackData)
{
    if(callbackData && callbackData->EventFlag & ImGuiInputTextFlags_CallbackResize)
    {
        auto buffer = static_cast<std::vector<char>*>(callbackData->UserData);
        size_t newSize = buffer->size();
        while(newSize < static_cast<size_t>(callbackData->BufSize))
        {
            newSize <<= 1;
        }
        buffer->resize(newSize, '\0');
        callbackData->Buf = buffer->data();
        callbackData->BufDirty = true;
    }
    return 0;
}

#if defined(__cpp_lib_char8_t)
inline std::string ImGui::FileBrowser::u8StrToStr(std::u8string s)
{
    std::string result;
    result.resize(s.length());
    std::memcpy(result.data(), s.data(), s.length());
    return result;
}
#endif

inline std::string ImGui::FileBrowser::u8StrToStr(std::string s)
{
    return s;
}

inline std::filesystem::path ImGui::FileBrowser::u8StrToPath(const char *str)
{
#if defined(__cpp_lib_char8_t)
    // With C++20/23, it's impossible to efficiently convert a `char*` string to a `char8_t*` string without violating
    // the strict aliasing rule. Bad joke!
    const size_t len = std::strlen(str);
    std::u8string u8Str;
    u8Str.resize(len);
    std::memcpy(u8Str.data(), str, len);
    return std::filesystem::path(u8Str);
#else
    // u8path is deprecated in C++20
    return std::filesystem::u8path(str);
#endif
}

inline ImGui::FileBrowser::~FileBrowser()
{
    if(listingThread_.joinable())
    {
        listingThread_.join();
    }
#ifdef _WIN32
    if(driveScanThread_.joinable())
    {
        driveScanThread_.join();
    }
#endif
}

#ifdef _WIN32

inline void ImGui::FileBrowser::ReapDriveScan()
{
    // Never join a running scan on the UI thread — GetDriveTypeA can block
    // for seconds while Windows mounts a USB stick.
    if(!driveScanBusy_.load(std::memory_order_acquire) && driveScanThread_.joinable())
    {
        driveScanThread_.join();
    }
}

inline void ImGui::FileBrowser::RequestDriveScan(bool force)
{
    if(driveScanBusy_.load(std::memory_order_acquire))
    {
        return;
    }
    ReapDriveScan();
    const double now = GetTime();
    if(!force && lastDriveScanTime_ >= 0.0 && (now - lastDriveScanTime_) < 0.5)
    {
        return;
    }
    lastDriveScanTime_ = now;
    driveScanBusy_.store(true, std::memory_order_release);
    driveScanThread_ = std::thread([this]()
    {
        const std::uint32_t mask = GetDrivesBitMask();
        for(int i = 0; i < 26; ++i)
        {
            unsigned int t = 0;
            if(mask & (1u << i))
            {
                const char root[] = { static_cast<char>('A' + i), ':', '\\', '\0' };
                t = GetDriveTypeA(root);
            }
            driveType_[i].store(t, std::memory_order_relaxed);
        }
        drivesLive_.store(mask, std::memory_order_release);
        driveScanBusy_.store(false, std::memory_order_release);
    });
}

inline std::uint32_t ImGui::FileBrowser::GetDrivesBitMask()
{
    // GetLogicalDrives is the assigned-letter mask. std::filesystem::exists("E:\\")
    // throws or returns false for removable volumes that are not fully ready yet,
    // which is why a USB stick often never appeared in the combo / sidebar.
    return static_cast<std::uint32_t>(GetLogicalDrives());
}

#endif

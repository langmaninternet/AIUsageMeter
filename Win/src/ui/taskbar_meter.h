#pragma once

// Taskbar mini meter (docs/05-ui-widget.md#windows-taskbar-and-widgets-board): a layered popup owned by
// Shell_TrayWnd, placed in a free gap of the taskbar. Windows has no API for third-party taskbar content, so this
// relies on Explorer's internal window structure and may break after a Windows update. It is an extra surface only:
// the tray icon is always shown as well.

#include "model/types.h"
#include "ui/graphics.h"
#include "util/slot.h"

#include <windows.h>
#include <UIAutomation.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace aum::ui {

class TaskbarMeter {
public:
    struct Callbacks {
        std::function<void()> onClick;
        std::function<void(POINT screen)> onContextMenu;
    };

    ~TaskbarMeter();

    bool attach(HINSTANCE instance, Callbacks cb);
    void detach();
    bool attached() const;
    bool shown() const { return m_shown && attached(); } // actually visible on the taskbar

    void setSnapshot(const UsageSnapshot& snap);
    void refresh(); // re-measure taskbar buttons, pick a free slot and redraw

private:
    HWND m_hwnd = nullptr;
    HWND m_taskbar = nullptr;
    HWND m_tooltip = nullptr;
    std::wstring m_tipText;
    Callbacks m_cb;
    UsageSnapshot m_snap;
    bool m_hasSnapshot = false;
    bool m_shown = false;
    bool m_hover = false;
    bool m_pressed = false;
    bool m_appBar = false;     // registered as an (empty) appbar to receive ABN_FULLSCREENAPP
    bool m_fullscreen = false; // a full-screen app covers the taskbar's monitor
    std::optional<int> m_center; // x center of the meter while shown (keeps it in the same gap)
    int m_detailIndex = 0;       // detail level currently shown (index into the level list)
    HWINEVENTHOOK m_hook = nullptr;
    HWINEVENTHOOK m_foregroundHook = nullptr;
    ComPtr<IUIAutomation> m_uia;
    std::vector<slot::Interval> m_occupied;
    bool m_haveOccupied = false;

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static void CALLBACK winEventProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG idChild, DWORD, DWORD);
    bool queryOccupied(const RECT& taskbar);
    int measureContentRight(const RECT& widgets, int scanRight, const RECT& taskbar);
    void relayout();
    void render(); // draw using measured button positions (no UIA calls)
    void updateTooltip();
    void unregisterAppBar();
    void hide();
    void raise(); // put the meter back above the taskbar
    static void CALLBACK foregroundProc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
};

} // namespace aum::ui

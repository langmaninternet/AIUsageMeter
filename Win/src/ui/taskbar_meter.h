#pragma once

// Taskbar mini meter (docs/05-ui-widget.md#windows-taskbar-and-widgets-board): a layered popup owned by
// Shell_TrayWnd, placed just left of the system tray area. It relies on Explorer's internal window structure, so
// it may break after a Windows update; if attaching fails, the app shows the tray icon (DisplayManager).

#include "model/types.h"
#include "ui/graphics.h"
#include "util/slot.h"

#include <windows.h>
#include <UIAutomation.h>

#include <functional>
#include <vector>

namespace aum::ui {

class TaskbarMeter {
public:
    struct Callbacks {
        std::function<void()> onClick;
        std::function<void(POINT screen)> onContextMenu;
        std::function<void()> onVisibilityChanged; // meter shown/hidden (e.g. no room left on the taskbar)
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
    Callbacks m_cb;
    UsageSnapshot m_snap;
    bool m_hasSnapshot = false;
    bool m_shown = false;
    HWINEVENTHOOK m_hook = nullptr;
    ComPtr<IUIAutomation> m_uia;
    std::vector<slot::Interval> m_occupied;
    bool m_haveOccupied = false;

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static void CALLBACK winEventProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG idChild, DWORD, DWORD);
    bool queryOccupied(const RECT& taskbar);
    int measureContentRight(const RECT& widgets, int scanRight, const RECT& taskbar);
    void relayout();
    void render(); // draw using measured button positions (no UIA calls)
    void setShown(bool shown);
    void hide();
};

} // namespace aum::ui

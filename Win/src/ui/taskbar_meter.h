#pragma once

// Taskbar mini meter (docs/05-ui-widget.md#windows-taskbar-và-widgets-board): popup layered do
// Shell_TrayWnd sở hữu, đặt ngay bên trái vùng khay hệ thống. Dựa vào cấu trúc cửa sổ nội bộ của Explorer nên
// có thể hỏng sau bản cập nhật Windows; khi gắn thất bại, app tự hiện tray icon (DisplayManager).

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
        std::function<void()> onVisibilityChanged; // meter hiện/ẩn (ví dụ hết chỗ trên taskbar)
    };

    ~TaskbarMeter();

    bool attach(HINSTANCE instance, Callbacks cb);
    void detach();
    bool attached() const;
    bool shown() const { return m_shown && attached(); } // đang thật sự hiện trên taskbar

    void setSnapshot(const UsageSnapshot& snap);
    void refresh(); // đo lại các nút trên taskbar, chọn chỗ trống và vẽ lại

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
    void relayout();
    void render(); // vẽ với các vị trí nút đã đo (không gọi UIA)
    void setShown(bool shown);
    void hide();
};

} // namespace aum::ui

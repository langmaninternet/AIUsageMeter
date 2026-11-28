#pragma once

// Dynamically drawn tray icon: a % ring for the window closest to its limit, details in the tooltip.
// Created/destroyed on demand via Shell_NotifyIcon (docs/05-ui-widget.md#windows-chế-độ-hiển-thị-linh-động).

#include "model/types.h"

#include <windows.h>

#include <optional>
#include <string>

namespace aum::ui {

class TrayIcon {
public:
    ~TrayIcon();

    // callbackMsg: message sent to the owner when the user interacts (NOTIFYICON_VERSION_4).
    bool add(HWND owner, UINT callbackMsg);
    void remove();
    bool added() const { return m_added; }

    // Redraw icon + tooltip from the snapshot. Calls Shell_NotifyIcon only when the content actually changes.
    void update(const UsageSnapshot& snap, SysSeconds now);

    // Balloon notification (shown as a toast on Windows 10/11).
    void notify(const std::wstring& title, const std::wstring& text);

private:
    HWND m_owner = nullptr;
    UINT m_msg = 0;
    bool m_added = false;
    HICON m_icon = nullptr;
    std::optional<int> m_iconPercent; // value currently drawn on the icon (-1 = no data)
    bool m_iconDark = false;
    UINT m_iconSize = 0;
    std::wstring m_tip;

    HICON renderIcon(std::optional<double> percent, UINT size, bool darkTaskbar);
};

} // namespace aum::ui

#pragma once

// Tray icon vẽ động: vòng tròn % của window gần chạm giới hạn nhất, tooltip ghi chi tiết.
// Tạo/hủy động qua Shell_NotifyIcon (docs/05-ui-widget.md#windows-chế-độ-hiển-thị-linh-động).

#include "model/types.h"

#include <windows.h>

#include <optional>
#include <string>

namespace aum::ui {

class TrayIcon {
public:
    ~TrayIcon();

    // callbackMsg: message gửi về owner khi người dùng tương tác (NOTIFYICON_VERSION_4).
    bool add(HWND owner, UINT callbackMsg);
    void remove();
    bool added() const { return m_added; }

    // Vẽ lại icon + tooltip theo snapshot. Chỉ gọi Shell_NotifyIcon khi nội dung thật sự đổi.
    void update(const UsageSnapshot& snap, SysSeconds now);

    // Thông báo dạng balloon (Windows 10/11 hiển thị thành toast).
    void notify(const std::wstring& title, const std::wstring& text);

private:
    HWND m_owner = nullptr;
    UINT m_msg = 0;
    bool m_added = false;
    HICON m_icon = nullptr;
    std::optional<int> m_iconPercent; // giá trị đang vẽ trên icon (-1 = không có số liệu)
    bool m_iconDark = false;
    UINT m_iconSize = 0;
    std::wstring m_tip;

    HICON renderIcon(std::optional<double> percent, UINT size, bool darkTaskbar);
};

} // namespace aum::ui

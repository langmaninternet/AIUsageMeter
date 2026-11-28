# aum.exe: Windows shell (platform services + UI) on top of aum_core.
add_library(aum_platform STATIC
    platform/win_util.cpp
    platform/win_http_client.cpp
    platform/win_services.cpp
    platform/win_autostart.cpp
)
target_include_directories(aum_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# windowsapp: C++/WinRT StartupTask, used only when running packaged (MSIX).
target_link_libraries(aum_platform PUBLIC aum_core winhttp shell32 ole32 windowsapp)

add_executable(aum WIN32
    app/main.cpp
    app/status_cli.cpp
    ui/app_ui.cpp
    ui/format.cpp
    ui/graphics.cpp
    ui/widget_window.cpp
    ui/tray_icon.cpp
    ui/taskbar_meter.cpp
    app/aum.rc
)
target_link_libraries(aum PRIVATE aum_platform d2d1 dwrite windowscodecs dwmapi comctl32)
if(MSVC)
    # Hand-written manifest in aum.rc (Per-Monitor V2 DPI, UTF-8 code page, common controls v6).
    target_link_options(aum PRIVATE /MANIFEST:NO)
endif()

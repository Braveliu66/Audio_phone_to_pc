#pragma once

#include "resource.h"

using namespace winrt::Windows::Data::Json;
using namespace winrt::Windows::Devices::Enumeration;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Media::Audio;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Hosting;
namespace fs = std::filesystem;

constexpr UINT WM_NOTIFYICON = WM_APP + 1;
constexpr UINT WM_CONNECTDEVICE = WM_APP + 2;
constexpr UINT WM_DEVICE_EVENT = WM_APP + 3;
constexpr UINT WM_AUDIO_CHANGED = WM_APP + 4;
constexpr UINT WM_APPLY_LANGUAGE = WM_APP + 5;
constexpr UINT WM_PANEL_REFRESH = WM_APP + 6;
constexpr UINT WM_PANEL_MENU = WM_APP + 7;

enum class LanguageMode
{
	System = 0,
	English = 1,
	ChineseSimplified = 2
};

HINSTANCE g_hInst;
HWND g_hWnd;
HWND g_hWndXaml;
Canvas g_xamlCanvas = nullptr;
MenuFlyout g_xamlMenu = nullptr;
FocusState g_menuFocusState = FocusState::Unfocused;
HICON g_hIconLight = nullptr;
HICON g_hIconDark = nullptr;
NOTIFYICONDATAW g_nid = {
	.cbSize = sizeof(g_nid),
	.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP,
	.uCallbackMessage = WM_NOTIFYICON,
	.uVersion = NOTIFYICON_VERSION_4
};
NOTIFYICONIDENTIFIER g_niid = {
	.cbSize = sizeof(g_niid)
};
UINT WM_TASKBAR_CREATED = 0;
bool g_reconnect = false;
bool g_isShuttingDown = false;
bool g_preferBestLink = false;
bool g_allowMultiDevice = true;
LanguageMode g_languageMode = LanguageMode::System;
bool g_isMenuOpen = false;
bool g_languageRefreshPending = false;
std::vector<std::wstring> g_lastDevices;

#include "Util.hpp"
#include "I18n.hpp"
#include "Direct2DSvg.hpp"

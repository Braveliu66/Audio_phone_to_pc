#include "pch.h"
#include "AudioOutput.hpp"
#include "AudioPlaybackConnector.h"

void OnConnectionsChanged();
#include "Connections.hpp"

Connections g_connections;
AudioOutput g_output;
#include "SettingsUtil.hpp"

LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
void SetupMenu();
void SetupSvgIcon();
void UpdateNotifyIcon();
void SwitchLanguage(LanguageMode mode);
void ShowMenu(POINT position);
#include "TrayPanel.hpp"

namespace
{
	constexpr auto STARTUP_REG_PATH = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
	constexpr auto STARTUP_VALUE_NAME = L"Audio_phone_to_pc";
	DesktopWindowXamlSource desktopSource{ nullptr };
	winrt::com_ptr<IDesktopWindowXamlSourceNative2> desktopNative;
	bool audioStarted = false;
	bool panelRefreshPending = false;
	bool hasConnection = false;
	bool suspended = false;
	LinkState trayState = LinkState::Idle;
}

bool IsStartupEnabled()
{
	wchar_t exePath[MAX_PATH] = {};
	DWORD exePathCch = ARRAYSIZE(exePath);
	if (GetModuleFileNameW(g_hInst, exePath, exePathCch) == 0)
	{
		LOG_LAST_ERROR();
		return false;
	}

	std::wstring command = L"\"";
	command += exePath;
	command += L"\"";

	std::wstring value(1024, L'\0');
	DWORD cbValue = static_cast<DWORD>(value.size() * sizeof(wchar_t));
	auto ret = RegGetValueW(HKEY_CURRENT_USER, STARTUP_REG_PATH, STARTUP_VALUE_NAME, RRF_RT_REG_SZ, nullptr, value.data(), &cbValue);
	if (ret == ERROR_FILE_NOT_FOUND)
	{
		return false;
	}
	if (ret != ERROR_SUCCESS)
	{
		LOG_IF_WIN32_ERROR(ret);
		return false;
	}

	value.resize(cbValue / sizeof(wchar_t));
	while (!value.empty() && value.back() == L'\0')
	{
		value.pop_back();
	}

	return CompareStringOrdinal(value.c_str(), -1, command.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool SetStartupEnabled(bool enabled)
{
	wil::unique_hkey hKey;
	auto ret = RegCreateKeyExW(HKEY_CURRENT_USER, STARTUP_REG_PATH, 0, nullptr, 0, KEY_SET_VALUE, nullptr, hKey.addressof(), nullptr);
	if (ret != ERROR_SUCCESS)
	{
		LOG_IF_WIN32_ERROR(ret);
		return false;
	}

	if (!enabled)
	{
		ret = RegDeleteValueW(hKey.get(), STARTUP_VALUE_NAME);
		if (ret == ERROR_SUCCESS || ret == ERROR_FILE_NOT_FOUND)
		{
			return true;
		}
		LOG_IF_WIN32_ERROR(ret);
		return false;
	}

	wchar_t exePath[MAX_PATH] = {};
	DWORD exePathCch = ARRAYSIZE(exePath);
	if (GetModuleFileNameW(g_hInst, exePath, exePathCch) == 0)
	{
		LOG_LAST_ERROR();
		return false;
	}

	std::wstring command = L"\"";
	command += exePath;
	command += L"\"";

	ret = RegSetValueExW(hKey.get(), STARTUP_VALUE_NAME, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
		static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
	if (ret != ERROR_SUCCESS)
	{
		LOG_IF_WIN32_ERROR(ret);
		return false;
	}
	return true;
}

void RequestPanelRefresh()
{
	if (TrayPanel::Visible() && !panelRefreshPending)
		panelRefreshPending = PostMessageW(g_hWnd, WM_PANEL_REFRESH, 0, 0) != FALSE;
}

void OnConnectionsChanged()
{
	if (g_isShuttingDown)
		return;

	LinkState state = LinkState::Idle;
	for (const auto& device : g_connections.Rows())
	{
		if (device.state == LinkState::Connected)
		{
			state = LinkState::Connected;
			break;
		}
		if (device.state == LinkState::Connecting || device.state == LinkState::Retrying)
			state = LinkState::Connecting;
		else if (state == LinkState::Idle && device.state == LinkState::Failed)
			state = LinkState::Failed;
	}

	bool connected = state == LinkState::Connected && !suspended;
	if (hasConnection != connected)
	{
		hasConnection = connected;
		if (audioStarted)
			g_output.SetConnected(connected);
	}
	if (trayState != state)
	{
		trayState = state;
		SetupSvgIcon();
		UpdateNotifyIcon();
	}
	RequestPanelRefresh();
}

void Shutdown()
{
	if (g_isShuttingDown)
		return;

	g_isShuttingDown = true;
	SaveSettings();
	g_connections.Stop();
	g_output.Stop();
	TrayPanel::Hide();
	Shell_NotifyIconW(NIM_DELETE, &g_nid);
	PostQuitMessage(0);
}

void ApplyThreadLanguage()
{
	LANGID languageId = GetUserDefaultUILanguage();
	switch (g_languageMode)
	{
	case LanguageMode::English:
		languageId = MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
		break;
	case LanguageMode::ChineseSimplified:
		languageId = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED);
		break;
	case LanguageMode::System:
	default:
		break;
	}

	SetThreadUILanguage(languageId);
}

void RefreshLocalizedUi()
{
	ApplyThreadLanguage();
	g_xamlMenu = nullptr;
	UpdateNotifyIcon();
	RequestPanelRefresh();
}

void SwitchLanguage(LanguageMode mode)
{
	if (g_languageMode == mode)
		return;
	g_languageMode = mode;
	SaveSettings();
	if (g_isMenuOpen)
		g_languageRefreshPending = true;
	else
		PostMessageW(g_hWnd, WM_APPLY_LANGUAGE, 0, 0);
}

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ LPWSTR    lpCmdLine,
	_In_ int       nCmdShow)
{
	UNREFERENCED_PARAMETER(hPrevInstance);
	UNREFERENCED_PARAMETER(lpCmdLine);
	UNREFERENCED_PARAMETER(nCmdShow);

	g_hInst = hInstance;
	LoadTranslateData();

	winrt::init_apartment(winrt::apartment_type::single_threaded);
	LoadSettings();
	ApplyThreadLanguage();

	bool supported = false;
	try
	{
		using namespace winrt::Windows::Foundation::Metadata;

		supported = ApiInformation::IsTypePresent(winrt::name_of<DesktopWindowXamlSource>()) &&
			ApiInformation::IsTypePresent(winrt::name_of<AudioPlaybackConnection>());
	}
	catch (winrt::hresult_error const&)
	{
		supported = false;
		LOG_CAUGHT_EXCEPTION();
	}
	if (!supported)
	{
		TaskDialog(nullptr, nullptr, _(L"Unsupported Operating System"), nullptr, _(L"Audio_phone_to_pc is not supported on this operating system version."), TDCBF_OK_BUTTON, TD_ERROR_ICON, nullptr);
		return EXIT_FAILURE;
	}

	WNDCLASSEXW wcex = {
		.cbSize = sizeof(wcex),
		.lpfnWndProc = WndProc,
		.hInstance = hInstance,
		.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_AUDIOPLAYBACKCONNECTOR)),
		.hCursor = LoadCursorW(nullptr, IDC_ARROW),
		.lpszClassName = L"Audio_phone_to_pc",
		.hIconSm = wcex.hIcon
	};

	RegisterClassExW(&wcex);

	g_hWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wcex.lpszClassName, L"Audio_phone_to_pc",
		WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, hInstance, nullptr);
	FAIL_FAST_LAST_ERROR_IF_NULL(g_hWnd);

	SetupSvgIcon();
	g_nid.hWnd = g_niid.hWnd = g_hWnd;
	UpdateNotifyIcon();
	WM_TASKBAR_CREATED = RegisterWindowMessageW(L"TaskbarCreated");
	g_connections.Start(g_hWnd, WM_DEVICE_EVENT, g_allowMultiDevice);
	PostMessageW(g_hWnd, WM_CONNECTDEVICE, 0, 0);

	MSG msg{};
	while (GetMessageW(&msg, nullptr, 0, 0) > 0)
	{
		if (TrayPanel::Visible() && msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
		{
			TrayPanel::Hide();
			continue;
		}
		BOOL processed = FALSE;
		if (desktopNative)
			LOG_IF_FAILED(desktopNative->PreTranslateMessage(&msg, &processed));
		if (!processed)
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}

	g_xamlMenu = nullptr;
	g_xamlCanvas = nullptr;
	desktopNative = nullptr;
	if (desktopSource)
	{
		desktopSource.Close();
		desktopSource = nullptr;
	}
	DestroyWindow(g_hWnd);
	DestroyIcon(g_hIconLight);
	DestroyIcon(g_hIconDark);
	return static_cast<int>(msg.wParam);
}

// Startup restore and device events do not need an XAML island or a render client.
void EnsureXaml()
{
	if (desktopSource)
		return;
	DesktopWindowXamlSource source;
	auto native = source.as<IDesktopWindowXamlSourceNative2>();
	winrt::check_hresult(native->AttachToWindow(g_hWnd));
	winrt::check_hresult(native->get_WindowHandle(&g_hWndXaml));
	g_xamlCanvas = Canvas();
	source.Content(g_xamlCanvas);
	desktopSource = source;
	desktopNative = native;
}

void ShowMenu(POINT position)
{
	EnsureXaml();
	if (!g_xamlMenu)
		SetupMenu();
	TrayPanel::Hide();
	if (g_menuFocusState == FocusState::Unfocused)
		g_menuFocusState = FocusState::Keyboard;

	// Anchor the island on the clicked monitor so the flyout uses that monitor's DPI.
	SetWindowPos(g_hWndXaml, nullptr, 0, 0, 1, 1, SWP_NOZORDER | SWP_SHOWWINDOW);
	SetWindowPos(g_hWnd, HWND_TOPMOST, position.x, position.y, 1, 1, SWP_SHOWWINDOW);
	SetForegroundWindow(g_hWnd);
	g_xamlMenu.ShowAt(g_xamlCanvas, { 0, 0 });
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
try
{
	switch (message)
	{
	case WM_CLOSE:
		Shutdown();
		break;
	case WM_ENDSESSION:
		if (wParam)
			Shutdown();
		break;
	case WM_DEVICE_EVENT:
		g_connections.Dispatch(wParam, lParam);
		break;
	case WM_TIMER:
		if (!g_connections.OnTimer(wParam))
			return DefWindowProcW(hWnd, message, wParam, lParam);
		break;
	case WM_POWERBROADCAST:
		if (wParam == PBT_APMSUSPEND)
		{
			suspended = true;
			g_connections.Suspend();
		}
		else if (wParam == PBT_APMRESUMEAUTOMATIC || (wParam == PBT_APMRESUMESUSPEND && suspended))
		{
			suspended = false;
			g_output.Refresh();
			g_connections.Resume();
		}
		return TRUE;
	case WM_SETTINGCHANGE:
		if (lParam && CompareStringOrdinal(reinterpret_cast<LPCWCH>(lParam), -1, L"ImmersiveColorSet", -1, TRUE) == CSTR_EQUAL)
		{
			UpdateNotifyIcon();
			RequestPanelRefresh();
		}
		break;
	case WM_DPICHANGED:
	case WM_DISPLAYCHANGE:
		RequestPanelRefresh();
		break;
	case WM_ACTIVATEAPP:
		if (!wParam && TrayPanel::Visible())
			TrayPanel::Hide();
		break;
	case WM_PANEL_MENU:
	{
		RECT rect{};
		GetWindowRect(hWnd, &rect);
		g_menuFocusState = FocusState::Pointer;
		ShowMenu({ rect.right - 12, rect.top + 12 });
		break;
	}
	case WM_AUDIO_CHANGED:
		RequestPanelRefresh();
		break;
	case WM_PANEL_REFRESH:
		panelRefreshPending = false;
		if (TrayPanel::Visible())
			TrayPanel::Render(false);
		break;
	case WM_APPLY_LANGUAGE:
		g_languageRefreshPending = false;
		RefreshLocalizedUi();
		break;
	case WM_NOTIFYICON:
		switch (LOWORD(lParam))
		{
		case NIN_SELECT:
		case NIN_KEYSELECT:
			if (TrayPanel::Visible())
				TrayPanel::Hide();
			else
			{
				EnsureXaml();
				if (!audioStarted)
				{
					g_output.Start(g_hWnd, WM_AUDIO_CHANGED);
					audioStarted = true;
					g_output.SetConnected(hasConnection);
				}
				else
					g_output.Refresh();
				TrayPanel::Render(true);
			}
			break;
		case WM_RBUTTONUP:
			g_menuFocusState = FocusState::Pointer;
			break;
		case WM_CONTEXTMENU:
			ShowMenu({ GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam) });
			break;
		}
		break;
	case WM_CONNECTDEVICE:
		if (g_reconnect)
			g_connections.Restore(g_lastDevices);
		g_lastDevices.clear();
		break;
	default:
		if (WM_TASKBAR_CREATED && message == WM_TASKBAR_CREATED)
			UpdateNotifyIcon();
		return DefWindowProcW(hWnd, message, wParam, lParam);
	}
	return 0;
}
catch (winrt::hresult_error const&)
{
	LOG_CAUGHT_EXCEPTION();
	return 0;
}

void SetupMenu()
{
	// https://docs.microsoft.com/en-us/windows/uwp/design/style/segoe-ui-symbol-font
	FontIcon startupIcon;
	startupIcon.Glyph(L"\xE7B7");

	ToggleMenuFlyoutItem startupItem;
	startupItem.Text(_(L"Run at startup"));
	startupItem.Icon(startupIcon);
	startupItem.IsChecked(IsStartupEnabled());
	startupItem.Click([](const auto& sender, const auto&) {
		auto item = sender.as<ToggleMenuFlyoutItem>();
		auto checked = item.IsChecked();
		if (!SetStartupEnabled(checked))
		{
			item.IsChecked(!checked);
		}
	});

	FontIcon multiDeviceIcon;
	multiDeviceIcon.Glyph(L"\xE7B8");

	ToggleMenuFlyoutItem multiDeviceItem;
	multiDeviceItem.Text(_(L"Allow multiple connected devices"));
	multiDeviceItem.Icon(multiDeviceIcon);
	multiDeviceItem.IsChecked(g_allowMultiDevice);
	multiDeviceItem.Click([](const auto& sender, const auto&) {
		auto item = sender.as<ToggleMenuFlyoutItem>();
		g_allowMultiDevice = item.IsChecked();
		g_preferBestLink = !g_allowMultiDevice;
		g_connections.SetMulti(g_allowMultiDevice);
		SaveSettings();
	});

	ToggleMenuFlyoutItem reconnectItem;
	reconnectItem.Text(_(L"Reconnect on next start"));
	reconnectItem.IsChecked(g_reconnect);
	reconnectItem.Click([](const auto& sender, const auto&) {
		g_reconnect = sender.as<ToggleMenuFlyoutItem>().IsChecked();
		SaveSettings();
	});

	FontIcon settingsIcon;
	settingsIcon.Glyph(L"\xE713");

	MenuFlyoutItem settingsItem;
	settingsItem.Text(_(L"Bluetooth Settings"));
	settingsItem.Icon(settingsIcon);
	settingsItem.Click([](const auto&, const auto&) {
		winrt::Windows::System::Launcher::LaunchUriAsync(Uri(L"ms-settings:bluetooth"));
	});

	FontIcon deviceSettingsIcon;
	deviceSettingsIcon.Glyph(L"\xE8B8");

	MenuFlyoutItem deviceSettingsItem;
	deviceSettingsItem.Text(_(L"Device Settings"));
	deviceSettingsItem.Icon(deviceSettingsIcon);
	deviceSettingsItem.Click([](const auto&, const auto&) {
		winrt::Windows::System::Launcher::LaunchUriAsync(Uri(L"ms-settings:devices"));
	});

	FontIcon soundSettingsIcon;
	soundSettingsIcon.Glyph(L"\xE15D");

	MenuFlyoutItem soundSettingsItem;
	soundSettingsItem.Text(_(L"Sound Settings"));
	soundSettingsItem.Icon(soundSettingsIcon);
	soundSettingsItem.Click([](const auto&, const auto&) {
		winrt::Windows::System::Launcher::LaunchUriAsync(Uri(L"ms-settings:sound"));
	});

	FontIcon appVolumeIcon;
	appVolumeIcon.Glyph(L"\xE9E9");

	MenuFlyoutItem appVolumeItem;
	appVolumeItem.Text(_(L"App Volume Settings"));
	appVolumeItem.Icon(appVolumeIcon);
	appVolumeItem.Click([](const auto&, const auto&) {
		winrt::Windows::System::Launcher::LaunchUriAsync(Uri(L"ms-settings:apps-volume"));
	});

	FontIcon linkInfoIcon;
	linkInfoIcon.Glyph(L"\xE946");

	MenuFlyoutItem linkInfoItem;
	linkInfoItem.Text(_(L"Connection Tips"));
	linkInfoItem.Icon(linkInfoIcon);
	linkInfoItem.Click([](const auto&, const auto&) {
		TaskDialog(g_hWnd, nullptr, _(L"Connection Tips"), nullptr,
			_(L"Windows negotiates Bluetooth audio quality. Low latency can only reduce the PC output period and may increase power use. If sound starts to lag, reconnect just that phone."),
			TDCBF_OK_BUTTON, TD_INFORMATION_ICON, nullptr);
	});

	MenuFlyoutSubItem languageItem;
	languageItem.Text(_(L"Language"));

	ToggleMenuFlyoutItem followSystemLanguageItem;
	followSystemLanguageItem.Text(_(L"Follow system language"));
	followSystemLanguageItem.IsChecked(g_languageMode == LanguageMode::System);
	followSystemLanguageItem.Click([](const auto&, const auto&) {
		SwitchLanguage(LanguageMode::System);
	});

	ToggleMenuFlyoutItem englishLanguageItem;
	englishLanguageItem.Text(_(L"English"));
	englishLanguageItem.IsChecked(g_languageMode == LanguageMode::English);
	englishLanguageItem.Click([](const auto&, const auto&) {
		SwitchLanguage(LanguageMode::English);
	});

	ToggleMenuFlyoutItem chineseLanguageItem;
	chineseLanguageItem.Text(_(L"Simplified Chinese"));
	chineseLanguageItem.IsChecked(g_languageMode == LanguageMode::ChineseSimplified);
	chineseLanguageItem.Click([](const auto&, const auto&) {
		SwitchLanguage(LanguageMode::ChineseSimplified);
	});

	languageItem.Items().Append(followSystemLanguageItem);
	languageItem.Items().Append(englishLanguageItem);
	languageItem.Items().Append(chineseLanguageItem);

	FontIcon closeIcon;
	closeIcon.Glyph(L"\xE8BB");

	MenuFlyoutItem exitItem;
	exitItem.Text(_(L"Exit"));
	exitItem.Icon(closeIcon);
	exitItem.Click([](const auto&, const auto&) {
		if (!g_connections.DesiredIds().empty())
		{
			int result{};
			TaskDialog(g_hWnd, nullptr, _(L"Phone audio"), nullptr,
				_(L"All connections will be closed.\nExit anyway?"),
				TDCBF_YES_BUTTON | TDCBF_NO_BUTTON, TD_INFORMATION_ICON, &result);
			if (result != IDYES)
				return;
		}
		PostMessageW(g_hWnd, WM_CLOSE, 0, 0);
	});

	MenuFlyout menu;
	menu.Items().Append(startupItem);
	menu.Items().Append(multiDeviceItem);
	menu.Items().Append(reconnectItem);
	menu.Items().Append(deviceSettingsItem);
	menu.Items().Append(settingsItem);
	menu.Items().Append(soundSettingsItem);
	menu.Items().Append(appVolumeItem);
	menu.Items().Append(linkInfoItem);
	menu.Items().Append(languageItem);
	menu.Items().Append(exitItem);
	menu.Opened([](const auto& sender, const auto&) {
		g_isMenuOpen = true;
		auto menuItems = sender.as<MenuFlyout>().Items();
		if (menuItems.Size() > 0)
		{
			auto startup = menuItems.GetAt(0).try_as<ToggleMenuFlyoutItem>();
			if (startup)
			{
				startup.IsChecked(IsStartupEnabled());
			}
		}
		if (menuItems.Size() > 1)
		{
			auto multiDevice = menuItems.GetAt(1).try_as<ToggleMenuFlyoutItem>();
			if (multiDevice)
			{
				multiDevice.IsChecked(g_allowMultiDevice);
			}
		}

		auto itemsCount = menuItems.Size();
		if (itemsCount > 0)
		{
			menuItems.GetAt(0).Focus(g_menuFocusState);
		}
		g_menuFocusState = FocusState::Unfocused;
	});
	menu.Closed([](const auto&, const auto&) {
		g_isMenuOpen = false;
		if (!TrayPanel::Visible())
			ShowWindow(g_hWnd, SW_HIDE);
		if (g_languageRefreshPending)
		{
			PostMessageW(g_hWnd, WM_APPLY_LANGUAGE, 0, 0);
		}
	});

	g_xamlMenu = menu;
}

void SetupSvgIcon()
{
	auto hRes = FindResourceW(g_hInst, MAKEINTRESOURCEW(1), L"SVG");
	FAIL_FAST_LAST_ERROR_IF_NULL(hRes);

	auto size = SizeofResource(g_hInst, hRes);
	FAIL_FAST_LAST_ERROR_IF(size == 0);

	auto hResData = LoadResource(g_hInst, hRes);
	FAIL_FAST_LAST_ERROR_IF_NULL(hResData);

	auto svgData = reinterpret_cast<const char*>(LockResource(hResData));
	FAIL_FAST_IF_NULL_ALLOC(svgData);

	std::string svg(svgData, size);
	if (trayState != LinkState::Idle)
	{
		const char* fill = trayState == LinkState::Connected ? "#16B884" :
			trayState == LinkState::Connecting ? "#3B93FF" : "#F06B40";
		svg.insert(svg.rfind("</svg>"), std::string("<circle cx=\"1250\" cy=\"1250\" r=\"280\" fill=\"") +
			fill + "\" stroke=\"#FFFFFF\" stroke-width=\"64\"/>");
	}
	if (g_hIconLight) DestroyIcon(g_hIconLight);
	if (g_hIconDark) DestroyIcon(g_hIconDark);
	const int width = GetSystemMetrics(SM_CXSMICON), height = GetSystemMetrics(SM_CYSMICON);

	g_hIconLight = SvgTohIcon(svg, width, height, { 0, 0, 0, 1 });
	g_hIconDark = SvgTohIcon(svg, width, height, { 1, 1, 1, 1 });
}

void UpdateNotifyIcon()
{
	const wchar_t* status = trayState == LinkState::Connected ? _(L"Connected") :
		trayState == LinkState::Connecting ? _(L"Connecting") :
		trayState == LinkState::Failed ? _(L"Connection failed") : _(L"Not connected");
	swprintf_s(g_nid.szTip, L"%s · %s", _(L"Phone audio"), status);
	DWORD value = 0, cbValue = sizeof(value);
	LOG_IF_WIN32_ERROR(RegGetValueW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)", L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &cbValue));
	g_nid.hIcon = value != 0 ? g_hIconLight : g_hIconDark;

	if (!Shell_NotifyIconW(NIM_MODIFY, &g_nid))
	{
		if (Shell_NotifyIconW(NIM_ADD, &g_nid))
		{
			FAIL_FAST_IF_WIN32_BOOL_FALSE(Shell_NotifyIconW(NIM_SETVERSION, &g_nid));
		}
		else
		{
			LOG_LAST_ERROR();
		}
	}
}

#pragma once

// Created only when the tray is opened. Device and audio notifications invalidate
// the visible view, never a periodic UI timer.
namespace TrayPanel
{
	using namespace winrt::Windows::UI::Xaml::Media;
	using winrt::Windows::UI::Xaml::Automation::AutomationProperties;
	using winrt::Windows::UI::Text::FontWeights;
	ScrollViewer viewer{ nullptr };

	bool Visible() { return !!viewer; }

	void Hide()
	{
		if (!viewer)
			return;
		viewer = nullptr;
		ShowWindow(g_hWnd, SW_HIDE);
		g_xamlCanvas.Children().Clear();
	}

	bool DarkTheme()
	{
		DWORD light = 1, size = sizeof(light);
		RegGetValueW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)",
			L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
		return light == 0;
	}

	SolidColorBrush Brush(uint32_t rgb)
	{
		return SolidColorBrush({ 255, static_cast<uint8_t>(rgb >> 16),
			static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb) });
	}

	std::wstring Decimal(double number)
	{
		wchar_t buffer[32];
		swprintf_s(buffer, L"%.2f", number);
		std::wstring value(buffer);
		while (value.back() == L'0') value.pop_back();
		if (value.back() == L'.') value.pop_back();
		return value;
	}

	Grid Pair(FrameworkElement const& left, FrameworkElement const& right, bool equal = false)
	{
		Grid grid;
		ColumnDefinition flexible, trailing;
		flexible.Width({ 1, GridUnitType::Star });
		trailing.Width({ 1, equal ? GridUnitType::Star : GridUnitType::Auto });
		grid.ColumnDefinitions().Append(flexible);
		grid.ColumnDefinitions().Append(trailing);
		grid.ColumnSpacing(8);
		Grid::SetColumn(right, 1);
		grid.Children().Append(left);
		grid.Children().Append(right);
		return grid;
	}

	StackPanel Stack(double gap, bool horizontal = false)
	{
		StackPanel stack;
		stack.Spacing(gap);
		stack.VerticalAlignment(VerticalAlignment::Center);
		if (horizontal)
			stack.Orientation(Orientation::Horizontal);
		return stack;
	}

	struct View
	{
		bool dark = DarkTheme();
		SolidColorBrush background = Brush(dark ? 0x191C23 : 0xF2F5FA);
		SolidColorBrush card = Brush(dark ? 0x242831 : 0xFFFFFF);
		SolidColorBrush text = Brush(dark ? 0xF4F6FD : 0x17213A);
		SolidColorBrush muted = Brush(dark ? 0xB4BDCD : 0x53627B);
		SolidColorBrush line = Brush(dark ? 0x373D49 : 0xDFE5F0);
		SolidColorBrush accent = Brush(dark ? 0x94BDFF : 0x1658C5);
		SolidColorBrush tint = Brush(dark ? 0x223D65 : 0xEAF2FF);
		SolidColorBrush success = Brush(dark ? 0x6BE0B4 : 0x067654);
		SolidColorBrush warning = Brush(dark ? 0xFFAF91 : 0xAA3A0E);

		TextBlock Label(std::wstring_view value, double size, SolidColorBrush const& color, bool bold = false, bool wrap = false)
		{
			TextBlock label;
			label.Text(value);
			label.FontSize(size);
			label.Foreground(color);
			label.VerticalAlignment(VerticalAlignment::Center);
			if (bold)
				label.FontWeight(FontWeights::SemiBold());
			if (wrap)
				label.TextWrapping(TextWrapping::Wrap);
			else
				label.TextTrimming(TextTrimming::CharacterEllipsis);
			return label;
		}

		FontIcon Icon(wchar_t const* glyph, double size, SolidColorBrush const& color)
		{
			FontIcon icon;
			icon.FontFamily(FontFamily(L"Segoe MDL2 Assets"));
			icon.Glyph(glyph);
			icon.FontSize(size);
			icon.Foreground(color);
			icon.VerticalAlignment(VerticalAlignment::Center);
			return icon;
		}

		Border Card(UIElement const& content)
		{
			Border box;
			box.Background(card);
			box.BorderBrush(line);
			box.BorderThickness({ 1, 1, 1, 1 });
			box.CornerRadius({ 12, 12, 12, 12 });
			box.Padding({ 14, 13, 14, 13 });
			box.Child(content);
			return box;
		}

		template<typename Action>
		Button ActionButton(wchar_t const* name, Action action, bool selected = false, wchar_t const* glyph = nullptr)
		{
			Button button;
			button.HorizontalAlignment(HorizontalAlignment::Stretch);
			button.Padding({ 10, 7, 10, 7 });
			button.CornerRadius({ 8, 8, 8, 8 });
			button.BorderThickness({ 1, 1, 1, 1 });
			button.BorderBrush(selected ? accent : line);
			button.Background(selected ? tint : card);
			button.Foreground(selected ? accent : text);
			button.FontSize(13);
			button.FontWeight(FontWeights::SemiBold());
			AutomationProperties::SetName(button, name);
			if (glyph)
			{
				auto contents = Stack(7, true);
				contents.Children().Append(Icon(glyph, 15, selected ? accent : muted));
				contents.Children().Append(Label(name, 13, selected ? accent : text, true));
				button.Content(contents);
			}
			else
				button.Content(winrt::box_value(name));
			button.Click([action](auto const&, auto const&) {
				try { action(); }
				CATCH_LOG();
			});
			return button;
		}

		Grid Header(bool connected)
		{
			auto title = Stack(10, true);
			title.Children().Append(Icon(L"\xE7F6", 23, accent));
			title.Children().Append(Label(_(L"Phone audio"), 21, text, true));
			auto status = Stack(6, true);
			auto color = connected ? success : muted;
			status.Children().Append(Icon(L"\xEA3B", 8, color));
			status.Children().Append(Label(connected ? _(L"Connected") : _(L"Not connected"), 12, color, true));
			auto settings = ActionButton(_(L"Settings"), [] {
				PostMessageW(g_hWnd, WM_PANEL_MENU, 0, 0);
			});
			settings.Content(Icon(L"\xE713", 17, muted));
			settings.Padding({ 7, 6, 7, 6 });
			settings.Background(background);
			settings.BorderThickness({ 0, 0, 0, 0 });
			ToolTipService::SetToolTip(settings, winrt::box_value(_(L"Settings")));
			status.Children().Append(settings);
			return Pair(title, status);
		}

		Grid Device(DeviceRow const& row)
		{
			auto name = Label(row.name.empty() ? _(L"Bluetooth device") : row.name, 15, text, true);
			ToolTipService::SetToolTip(name, winrt::box_value(winrt::hstring(row.name)));
			auto info = Stack(4);
			info.Children().Append(name);
			auto actions = Stack(6, true);
			auto cancel = [id = row.id] { g_connections.Disconnect(id); };
			auto connect = [id = row.id] { g_connections.Connect(id); };
			switch (row.state)
			{
			case LinkState::Connected:
				info.Children().Append(Label(_(L"Audio ready"), 12, success));
				actions.Children().Append(ActionButton(_(L"Reconnect"), [id = row.id] { g_connections.Reconnect(id); }, true));
				actions.Children().Append(ActionButton(_(L"Disconnect"), cancel));
				break;
			case LinkState::Connecting:
			case LinkState::Retrying:
			{
				std::wstring status = _(L"Connecting audio...");
				if (row.state == LinkState::Retrying)
					status = std::wstring(_(L"Retrying")) + L" " + std::to_wstring(row.retry) + L" / 5";
				info.Children().Append(Label(status, 12, accent, false, true));
				actions.Children().Append(ActionButton(_(L"Cancel"), cancel));
				break;
			}
			case LinkState::Failed:
				info.Children().Append(Label(row.error.empty() ? _(L"Connection failed") : row.error, 12, warning, false, true));
				actions.Children().Append(ActionButton(_(L"Retry"), connect, true));
				actions.Children().Append(ActionButton(_(L"Dismiss"), cancel));
				break;
			default:
				if (row.present)
					actions.Children().Append(ActionButton(_(L"Connect"), connect, true));
				else
				{
					info.Children().Append(Label(_(L"Waiting for device"), 12, muted, false, true));
					actions.Children().Append(ActionButton(_(L"Cancel"), cancel));
				}
			}
			return Pair(info, actions);
		}

		Border Devices(std::vector<DeviceRow> const& rows)
		{
			auto stack = Stack(12);
			auto heading = Stack(7, true);
			heading.Children().Append(Icon(L"\xE702", 16, accent));
			heading.Children().Append(Label(_(L"Bluetooth devices"), 14, text, true));
			stack.Children().Append(heading);
			if (rows.empty())
				stack.Children().Append(Label(g_connections.Watching() ?
					_(L"Pair your phone in Bluetooth Settings to see it here.") :
					_(L"Bluetooth unavailable. Check that Bluetooth is on."), 13, muted, false, true));
			for (auto const& row : rows)
				stack.Children().Append(Device(row));
			return Card(stack);
		}

		Border Modes(AudioOutputInfo const& output, bool connected)
		{
			auto stack = Stack(10);
			stack.Children().Append(Label(_(L"Playback mode"), 14, text, true));
			auto quality = ActionButton(_(L"Sound quality"), [] { g_output.SetLowLatency(false); }, !output.lowLatency, L"\xE8D6");
			auto fast = ActionButton(_(L"Low latency"), [] { g_output.SetLowLatency(true); }, output.lowLatency, L"\xE945");
			fast.IsEnabled(connected && output.available && output.canLower);
			stack.Children().Append(Pair(quality, fast, true));

			auto hint = !output.available ? _(L"No default output device is available.") :
				output.failed ? _(L"Could not reduce the output period. Using the system default.") :
				output.lowLatency ? _(L"Shorter PC output period active. Bluetooth delay still applies.") :
				!output.canLower ? _(L"This output cannot use a shorter period.") :
				!connected ? _(L"Connect a phone to enable low latency.") :
				_(L"Windows negotiates audio quality. Low latency may increase power use.");
			stack.Children().Append(Label(hint, 12, output.failed ? warning : muted, false, true));
			return Card(stack);
		}

		Border Output(AudioOutputInfo const& output)
		{
			auto stack = Stack(8);
			auto heading = Stack(7, true);
			heading.Children().Append(Icon(L"\xE767", 16, accent));
			heading.Children().Append(Label(_(L"PC output"), 14, text, true));
			stack.Children().Append(heading);
			auto details = Stack(3);
			auto name = Label(output.name.empty() ? _(L"Unavailable") : output.name, 14, text);
			ToolTipService::SetToolTip(name, winrt::box_value(winrt::hstring(output.name)));
			details.Children().Append(name);
			if (output.available)
			{
				auto channels = output.channels == 2 ? std::wstring(_(L"Stereo")) :
					output.channels == 1 ? std::wstring(_(L"Mono")) : std::to_wstring(output.channels) + L" ch";
				details.Children().Append(Label(Decimal(output.sampleRate / 1000.0) + L" kHz  ·  " + channels, 12, muted));
			}
			auto period = Stack(2);
			auto value = Label(output.periodMs > 0 ? Decimal(output.periodMs) + L" ms" : L"—", 16, text, true);
			value.HorizontalAlignment(HorizontalAlignment::Right);
			period.Children().Append(value);
			period.Children().Append(Label(_(L"Output period"), 12, muted));
			stack.Children().Append(Pair(details, period));
			if (output.available && (output.channels == 1 || output.sampleRate < 44100))
				stack.Children().Append(Label(_(L"For music, check for a stereo output at 44.1 kHz or higher in Sound Settings."), 12, warning, false, true));
			return Card(stack);
		}

		StackPanel Content()
		{
			auto rows = g_connections.Rows();
			auto active = [](auto const& row) { return row.state == LinkState::Connected; };
			bool connected = std::stable_partition(rows.begin(), rows.end(), active) != rows.begin();
			auto output = g_output.Info();
			auto root = Stack(12);
			root.Padding({ 16, 16, 16, 16 });
			root.Children().Append(Header(connected));
			root.Children().Append(Devices(rows));
			root.Children().Append(Modes(output, connected));
			root.Children().Append(Output(output));
			auto bluetooth = ActionButton(_(L"Bluetooth Settings"), [] {
				winrt::Windows::System::Launcher::LaunchUriAsync(Uri(L"ms-settings:bluetooth"));
			}, false, L"\xE702");
			auto sound = ActionButton(_(L"Sound Settings"), [] {
				winrt::Windows::System::Launcher::LaunchUriAsync(Uri(L"ms-settings:sound"));
			}, false, L"\xE995");
			root.Children().Append(Pair(bluetooth, sound, true));
			return root;
		}
	};

	void Render(bool opening)
	{
		RECT icon{};
		if (FAILED(Shell_NotifyIconGetRect(&g_niid, &icon)))
		{
			POINT point{};
			GetCursorPos(&point);
			icon = { point.x, point.y, point.x + 1, point.y + 1 };
		}
		MONITORINFO monitor{ sizeof(monitor) };
		GetMonitorInfoW(MonitorFromRect(&icon, MONITOR_DEFAULTTONEAREST), &monitor);
		auto const& area = monitor.rcWork;
		if (opening)
		{
			SetWindowPos(g_hWnd, HWND_TOPMOST, icon.left, icon.top, 1, 1, SWP_NOACTIVATE);
			viewer = ScrollViewer();
			viewer.HorizontalScrollMode(ScrollMode::Disabled);
			viewer.HorizontalScrollBarVisibility(ScrollBarVisibility::Disabled);
			viewer.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
			g_xamlCanvas.Children().Append(viewer);
		}
		const auto scale = GetDpiForWindow(g_hWnd) / 96.0;
		const LONG gap = static_cast<LONG>(8 * scale);
		const auto width = std::min(384.0, (area.right - area.left - 2 * gap) / scale);
		const auto maxHeight = (area.bottom - area.top - 2 * gap) / scale;
		View view;
		g_xamlCanvas.RequestedTheme(view.dark ? ElementTheme::Dark : ElementTheme::Light);
		g_xamlCanvas.Background(view.background);
		auto content = view.Content();
		if (opening)
		{
			Animation::TransitionCollection transitions;
			Animation::EntranceThemeTransition enter;
			enter.FromHorizontalOffset(0);
			enter.FromVerticalOffset(8);
			transitions.Append(enter);
			content.Transitions(transitions);
		}
		content.Measure({ static_cast<float>(width), INFINITY });
		// XAML applies its themed button templates on the first layout pass.
		// Let the measured content update the height, capped by this monitor's work area.
		auto resize = [=](double contentHeight) {
			const LONG w = static_cast<LONG>(std::ceil(width * scale));
			const LONG h = static_cast<LONG>(std::ceil(std::min<double>(maxHeight, contentHeight) * scale));
			viewer.Width(w / scale);
			viewer.Height(h / scale);
			const LONG x = std::clamp(icon.right - w, area.left + gap, area.right - gap - w);
			const LONG anchor = icon.top - area.top > area.bottom - icon.bottom ? icon.top - gap - h : icon.bottom + gap;
			const LONG y = std::clamp(anchor, area.top + gap, area.bottom - gap - h);
			const int radius = static_cast<int>(24 * scale);
			HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, radius, radius);
			if (region && !SetWindowRgn(g_hWnd, region, FALSE))
				DeleteObject(region);
			SetWindowPos(g_hWndXaml, nullptr, 0, 0, w, h, SWP_NOZORDER | SWP_SHOWWINDOW);
			SetWindowPos(g_hWnd, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW | SWP_NOACTIVATE);
		};
		content.SizeChanged([resize](auto const& sender, auto const& args) {
			if (viewer && viewer.Content() == sender)
				resize(args.NewSize().Height);
		});
		resize(content.DesiredSize().Height);
		viewer.Content(content);
		if (opening)
		{
			SetForegroundWindow(g_hWnd);
			SetFocus(g_hWndXaml);
		}
	}
}

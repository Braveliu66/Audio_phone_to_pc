#include "../pch.h"
#include "../AudioPlaybackConnector.h"
#include <cassert>
#include <cstdio>

static unsigned notifications = 0;
void OnConnectionsChanged() { ++notifications; }
#include "../Connections.hpp"

struct ConnectionTests
{
	static IAsyncAction Done() { co_return; }

	static void Run(HWND window)
	{
		Connections links;
		links.inbox = std::make_shared<Connections::Inbox>();
		links.inbox->window = window;
		links.inbox->message = WM_DEVICE_EVENT;

		links.Restore({ L"A", L"A", L"", L"B" });
		assert(links.DesiredIds().size() == 2);
		assert(!links.Rows().front().present);
		auto& a = links.devices.at(L"A");
		auto& b = links.devices.at(L"B");
		a.present = b.present = true;
		a.state = LinkState::Connecting;
		a.attempt = ++links.generation;
		b.state = LinkState::Connected;
		b.attempt = ++links.generation;

		// Repeated clicks must neither start a second connection nor report success.
		auto attempt = a.attempt;
		links.Connect(L"A");
		assert(a.state == LinkState::Connecting && a.attempt == attempt);
		links.Await(a, Done(), [](auto&, auto&, auto const&) { std::abort(); });
		links.Fail(a, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
		assert(!links.Current(L"A", attempt));
		assert(a.retry == 1 && a.timer && b.state == LinkState::Connected);
		auto staleTimer = a.timer;
		links.Disconnect(L"A");
		assert(!links.OnTimer(staleTimer) && !links.Wanted(L"A"));

		// Replaying a queued completion after cancellation must have no effect.
		auto before = notifications;
		links.Dispatch(0, 0);
		assert(before == notifications);

		// Expire each delay without waiting for the system clock or opening Bluetooth.
		constexpr UINT expected[] = { 1000, 2000, 4000, 8000, 15000 };
		for (size_t i = 0; i < std::size(expected); ++i)
		{
			links.Fail(b, E_FAIL);
			assert(links.delays[i] == expected[i] && b.retry == i + 1);
			assert(b.state == LinkState::Retrying && b.timer);
			links.CancelTimer(b.timer);
		}
		links.Fail(b, E_FAIL);
		assert(b.state == LinkState::Failed && !b.timer && links.Wanted(L"B"));
		links.Remove(L"B");
		assert(!b.present && !b.retry && links.Wanted(L"B"));
		links.Fail(b, E_ACCESSDENIED);
		assert(!links.Wanted(L"B") && !b.timer);

		links.Restore({ L"B", L"C" });
		links.SetMulti(false);
		assert(links.DesiredIds() == std::vector<std::wstring>{ L"B" });
		auto& c = links.devices[L"C"];
		c.id = L"C";
		c.state = LinkState::Connecting;
		c.present = true;
		c.attempt = ++links.generation;
		links.Connect(L"C");
		links.Await(c, Done(), [](auto&, auto& device, auto const&) { device.state = LinkState::Connected; });
		assert(c.state == LinkState::Connecting);
		links.Dispatch(0, 0);
		assert(c.state == LinkState::Connected);

		// Simulate quick alternate selections while a stale completion and retry
		// from the last device are both still waiting in the UI queue.
		for (int i = 0; i < 20; ++i)
		{
			auto& previous = links.devices.at(links.desired.front());
			links.Await(previous, Done(), [](auto&, auto&, auto const&) { std::abort(); });
			links.Fail(previous, E_FAIL);
			auto timer = previous.timer;
			auto& next = i % 2 ? c : a;
			next.state = LinkState::Connecting;
			next.attempt = ++links.generation;
			links.Connect(next.id);
			assert(links.desired.size() == 1 && links.desired.front() == next.id);
			assert(previous.state == LinkState::Disconnected && !links.OnTimer(timer));
			links.Await(next, Done(), [](auto&, auto& d, auto const&) { d.state = LinkState::Connected; });
			links.Dispatch(0, 0);
			assert(next.state == LinkState::Connected && previous.state == LinkState::Disconnected);
		}
		links.Suspend();
		links.Restore({ L"A" });
		assert(links.DesiredIds() == std::vector<std::wstring>{ L"C" });
		assert(links.Rows().size() == 1);
		auto box = links.inbox;
		links.Stop();
		box->Post([](Connections&) { return true; });
		assert(box->updates.empty() && links.Rows().empty());
	}

	// Optional hardware check. Enumerate twice without selecting any device.
	static void Watch(HWND window)
	{
		Connections links;
		links.Start(window, WM_DEVICE_EVENT, true);
		for (int run = 0; run < 2; ++run)
		{
			auto deadline = GetTickCount64() + 5000;
			while (GetTickCount64() < deadline)
			{
				MSG msg{};
				while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
				{
					if (msg.message == WM_DEVICE_EVENT)
						links.Dispatch(msg.wParam, msg.lParam);
					else if (msg.message != WM_TIMER || !links.OnTimer(msg.wParam))
						DispatchMessageW(&msg);
				}
				if (links.watcher && links.watcher.Status() == DeviceWatcherStatus::EnumerationCompleted)
					break;
				MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
			}
			std::printf("Watcher active %d, devices %zu\n", links.Watching(), links.Rows().size());
			assert(links.DesiredIds().empty());
			links.Suspend();
			assert(!links.Watching());
			if (run == 0)
				links.Resume();
		}
		links.Stop();
	}
};

int main(int argc, char** argv)
{
	winrt::init_apartment(winrt::apartment_type::single_threaded);
	auto window = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
	assert(window);
	ConnectionTests::Run(window);
	if (argc == 2 && std::string_view(argv[1]) == "--watch")
		ConnectionTests::Watch(window);
	DestroyWindow(window);
	winrt::uninit_apartment();
	std::puts("Connection tests passed");
}

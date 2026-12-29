#define WIN32_LEAN_AND_MEAN
#include "../AudioOutput.hpp"
#include <cstdio>

using audio_output::ShorterPeriod;

// Frames must be an integral multiple of the fundamental period, within the
// driver's range and strictly below the engine's current period.
static_assert(ShorterPeriod(48000, 480, 1, 480, 480) == 0);
static_assert(ShorterPeriod(48000, 480, 48, 96, 480) == 240);
static_assert(ShorterPeriod(44100, 448, 4, 48, 448) == 220);
static_assert(ShorterPeriod(48000, 240, 48, 96, 480) == 192);
static_assert(ShorterPeriod(48000, 480, 48, 288, 480) == 288);
static_assert(ShorterPeriod(48000, 480, 48, 96, 192) == 192);
static_assert(ShorterPeriod(48000, 240, 48, 193, 480) == 0);
static_assert(ShorterPeriod(48000, 480, 0, 96, 480) == 0);
static_assert(ShorterPeriod(48000, 0, 48, 96, 480) == 0);
static_assert(ShorterPeriod(0, 480, 48, 96, 480) == 0);

int main()
{
	// Without a target period Begin must return before allocating a stream or event.
	audio_output::Endpoint fixed;
	if (fixed.Begin() || fixed.ready || fixed.render)
		return 5;

	auto watcher = winrt::make_self<audio_output::Watcher>();
	watcher->OnDefaultDeviceChanged(eCapture, eMultimedia, nullptr);
	watcher->OnDefaultDeviceChanged(eRender, eCommunications, nullptr);
	if (WaitForSingleObject(watcher->changed.get(), 0) != WAIT_TIMEOUT)
		return 6;
	watcher->OnDefaultDeviceChanged(eRender, eMultimedia, nullptr);
	if (WaitForSingleObject(watcher->changed.get(), 0) != WAIT_OBJECT_0)
		return 7;

	constexpr UINT changed = WM_APP + 1;
	HWND window = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
	if (!window)
		return 1;

	AudioOutput output;
	for (int i = 0; i < 2; ++i)
	{
		output.Start(window, changed);
		output.SetLowLatency(true); // A disconnected request must be ignored.
		MSG message{};
		const auto deadline = GetTickCount64() + 5000;
		while (!PeekMessageW(&message, window, changed, changed, PM_REMOVE))
		{
			if (GetTickCount64() >= deadline)
				return 2;
			MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_POSTMESSAGE);
		}
		const auto info = output.Info();
		std::printf("Available %d, %u Hz, %u channels, current/min/default %.3f/%.3f/%.3f ms, can lower %d\n",
			info.available, info.sampleRate, info.channels, info.periodMs, info.minPeriodMs, info.defaultPeriodMs, info.canLower);
		if (info.lowLatency || (info.available && (!info.sampleRate || !info.channels)) ||
			(info.canLower && info.minPeriodMs >= info.periodMs))
			return 3;

		output.SetConnected(true);
		if (!info.canLower)
			output.SetLowLatency(true);
		output.Refresh();
		output.SetConnected(false);
		output.Stop();
		if (output.Info().available || output.Info().lowLatency)
			return 4;
	}
	DestroyWindow(window);
}

#pragma once

#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wil/resource.h>
#include <winrt/base.h>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

// These are properties of the PC's shared render engine, not the Bluetooth link.
struct AudioOutputInfo
{
	std::wstring name;
	uint32_t sampleRate = 0, channels = 0;
	double periodMs = 0, minPeriodMs = 0, defaultPeriodMs = 0;
	bool available = false, canLower = false, lowLatency = false, failed = false;

	bool operator==(const AudioOutputInfo&) const = default;
};

namespace audio_output
{
	// Pick the legal period closest to 5 ms. Zero means that no reduction is possible.
	constexpr uint32_t ShorterPeriod(uint32_t rate, uint32_t current, uint32_t fundamental,
		uint32_t minimum, uint32_t maximum)
	{
		if (!rate || !fundamental || !minimum || minimum >= current)
			return 0;
		const auto first = (minimum - 1) / fundamental + 1;
		const auto last = (std::min)(maximum, current - 1) / fundamental;
		const auto nearest = static_cast<uint32_t>((rate + 100ULL * fundamental) / (200ULL * fundamental));
		return first <= last ? std::clamp(nearest, first, last) * fundamental : 0;
	}

	struct Watcher : winrt::implements<Watcher, IMMNotificationClient>
	{
		winrt::handle changed{ CreateEventW(nullptr, FALSE, FALSE, nullptr) };

		HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) noexcept override
		{
			if (flow == eRender && role == eMultimedia)
				SetEvent(changed.get());
			return S_OK;
		}

		HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) noexcept override { return S_OK; }
		HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) noexcept override { return S_OK; }
		HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) noexcept override { return S_OK; }
		HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) noexcept override { return S_OK; }
	};

	struct Endpoint
	{
		AudioOutputInfo info;
		wil::unique_cotaskmem_string id;
		wil::unique_cotaskmem_ptr<WAVEFORMATEX> format;
		winrt::handle ready;
		winrt::com_ptr<IAudioClient3> client;
		winrt::com_ptr<IAudioRenderClient> render;
		UINT32 current = 0, target = 0, buffer = 0;

		~Endpoint()
		{
			if (render)
				client->Stop();
		}

		void Probe(IMMDeviceEnumerator* devices)
		{
			winrt::com_ptr<IMMDevice> device;
			if (FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, device.put())))
				return;

			winrt::com_ptr<IPropertyStore> properties;
			wil::unique_prop_variant name;
			if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, properties.put())) &&
				SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR)
				info.name = name.pwszVal;

			if (FAILED(device->GetId(wil::out_param(id))) ||
				FAILED(device->Activate(__uuidof(IAudioClient3), CLSCTX_ALL, nullptr, client.put_void())))
				return;
			if (FAILED(client->GetCurrentSharedModeEnginePeriod(wil::out_param(format), &current)))
			{
				current = 0;
				if (FAILED(client->GetMixFormat(wil::out_param(format))))
					return;
			}
			if (!format || !format->nSamplesPerSec || !format->nChannels)
				return;
			info.available = true;
			info.sampleRate = format->nSamplesPerSec;
			info.channels = format->nChannels;
			info.periodMs = 1000.0 * current / info.sampleRate;

			UINT32 standard, fundamental, minimum, maximum;
			if (SUCCEEDED(client->GetSharedModeEnginePeriod(format.get(), &standard, &fundamental, &minimum, &maximum)))
			{
				info.minPeriodMs = 1000.0 * minimum / info.sampleRate;
				info.defaultPeriodMs = 1000.0 * standard / info.sampleRate;
				target = ShorterPeriod(info.sampleRate, current, fundamental, minimum, maximum);
				info.canLower = target != 0;
			}
		}

		bool Fill()
		{
			UINT32 padding;
			if (FAILED(client->GetCurrentPadding(&padding)) || padding > buffer)
				return false;
			const auto count = buffer - padding;
			BYTE* data;
			return !count || (SUCCEEDED(render->GetBuffer(count, &data)) &&
				SUCCEEDED(render->ReleaseBuffer(count, AUDCLNT_BUFFERFLAGS_SILENT)));
		}

		bool Begin()
		{
			if (!target)
				return false;
			ready.attach(CreateEventW(nullptr, FALSE, FALSE, nullptr));
			return ready && SUCCEEDED(client->InitializeSharedAudioStream(
				AUDCLNT_STREAMFLAGS_EVENTCALLBACK, target, format.get(), nullptr)) &&
				SUCCEEDED(client->SetEventHandle(ready.get())) && SUCCEEDED(client->GetBufferSize(&buffer)) &&
				SUCCEEDED(client->GetService(__uuidof(IAudioRenderClient), render.put_void())) &&
				Fill() && SUCCEEDED(client->Start());
		}

		bool Verify()
		{
			wil::unique_cotaskmem_ptr<WAVEFORMATEX> actual;
			UINT32 frames;
			if (FAILED(client->GetCurrentSharedModeEnginePeriod(wil::out_param(actual), &frames)) ||
				!actual || actual->nSamplesPerSec != info.sampleRate || actual->nChannels != info.channels ||
				!frames || frames >= current)
				return false;
			info.periodMs = 1000.0 * frames / info.sampleRate;
			info.lowLatency = true;
			return true;
		}
	};
}

class AudioOutput
{
	std::mutex mutex;
	std::thread worker;
	winrt::handle command;
	bool stopping = false, connected = false, requested = false;
	std::wstring endpointId;
	AudioOutputInfo info;

	void Publish(HWND window, UINT message, AudioOutputInfo next, const wchar_t* id)
	{
		std::lock_guard lock(mutex);
		if (stopping || (next.lowLatency && !requested))
			return;
		if (next.failed || !next.canLower)
			requested = false;
		endpointId = id ? id : L"";
		if (info != next)
		{
			info = std::move(next);
			PostMessageW(window, message, 0, 0);
		}
	}

	void Run(HWND window, UINT message) noexcept
	{
		try
		{
			auto apartment = wil::CoInitializeEx(COINIT_MULTITHREADED);
			winrt::com_ptr<IMMDeviceEnumerator> devices;
			THROW_IF_FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
				__uuidof(IMMDeviceEnumerator), devices.put_void()));
			auto watcher = winrt::make_self<audio_output::Watcher>();
			THROW_LAST_ERROR_IF(!watcher->changed);
			THROW_IF_FAILED(devices->RegisterEndpointNotificationCallback(watcher.get()));
			auto unregister = wil::scope_exit([&] { devices->UnregisterEndpointNotificationCallback(watcher.get()); });

			std::unique_ptr<audio_output::Endpoint> output;
			for (;;)
			{
				HANDLE events[] = { command.get(), watcher->changed.get(), output ? output->ready.get() : nullptr };
				// No timer in quality mode. An active render stream must keep signalling.
				const auto wake = WaitForMultipleObjects(output ? 3 : 2, events, FALSE, output ? 2000 : INFINITE);
				THROW_LAST_ERROR_IF(wake == WAIT_FAILED);
				if (wake == WAIT_OBJECT_0 + 2 && output->Fill())
					continue;
				bool failed = wake == WAIT_TIMEOUT || wake == WAIT_OBJECT_0 + 2;
				bool enable;
				std::wstring expected;
				{
					std::lock_guard lock(mutex);
					if (stopping)
						break;
					if (wake == WAIT_OBJECT_0 + 1 || failed)
						requested = false;
					enable = requested;
					expected = endpointId;
				}

				if (!enable)
					output.reset();
				if (!output)
				{
					output = std::make_unique<audio_output::Endpoint>();
					output->Probe(devices.get());
					if (enable)
					{
						// A disconnect or cancellation may have arrived during the probe.
						std::lock_guard lock(mutex);
						enable = requested && !stopping;
					}
					if (enable && (!output->id || expected != output->id.get() || !output->Begin()))
						failed = true;
				}
				if (enable && !failed && !output->Verify())
					failed = true;
				if (enable && failed)
				{
					output.reset();
					output = std::make_unique<audio_output::Endpoint>();
					output->Probe(devices.get());
				}
				output->info.failed = failed || !output->info.available;
				Publish(window, message, output->info, output->id.get());
				if (!output->info.lowLatency)
					output.reset();
			}
		}
		catch (...)
		{
			Publish(window, message, { .failed = true }, nullptr);
		}
	}

public:
	~AudioOutput() { Stop(); }

	void Start(HWND window, UINT message)
	{
		Stop();
		stopping = false;
		command.attach(CreateEventW(nullptr, FALSE, TRUE, nullptr));
		THROW_LAST_ERROR_IF(!command);
		worker = std::thread(&AudioOutput::Run, this, window, message);
	}

	void Stop()
	{
		if (worker.joinable())
		{
			{
				std::lock_guard lock(mutex);
				stopping = true;
			}
			SetEvent(command.get());
			worker.join();
		}
		command.close();
		connected = requested = false;
		endpointId.clear();
		info = {};
	}

	void SetConnected(bool value)
	{
		std::lock_guard lock(mutex);
		if (connected == value)
			return;
		connected = value;
		requested = false;
		Refresh();
	}

	void SetLowLatency(bool value)
	{
		std::lock_guard lock(mutex);
		requested = value && connected && info.canLower;
		Refresh();
	}

	void Refresh()
	{
		if (command)
			SetEvent(command.get());
	}

	AudioOutputInfo Info()
	{
		std::lock_guard lock(mutex);
		return info;
	}
};

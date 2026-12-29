#pragma once

#include <algorithm>
#include <functional>
#include <mutex>
#include <winrt/Windows.Devices.Radios.h>

enum class LinkState { Idle, Connecting, Connected, Retrying, Failed, Disconnected };

struct DeviceRow
{
	std::wstring id, name;
	LinkState state = LinkState::Idle;
	uint32_t retry = 0;
	std::wstring error;
	bool present = false;
};

class Connections
{
	friend struct ConnectionTests;
	using Radio = winrt::Windows::Devices::Radios::Radio;
	using Update = std::function<bool(Connections&)>;
	static constexpr UINT delays[] = { 1000, 2000, 4000, 8000, 15000 };

	// WinRT callbacks may outlive Stop(). Only the window thread touches devices,
	// timers and XAML. No heap pointers are passed across the window boundary.
	struct Inbox
	{
		std::mutex lock;
		HWND window = nullptr;
		UINT message = 0;
		std::vector<Update> updates;

		void Post(Update update)
		{
			std::lock_guard guard(lock);
			if (window && (!updates.empty() || PostMessageW(window, message, 0, 0)))
				updates.push_back(std::move(update));
		}
	};

	struct Device : DeviceRow
	{
		DeviceInformation info{ nullptr };
		AudioPlaybackConnection link{ nullptr };
		winrt::event_token changed{};
		IAsyncInfo pending{ nullptr };
		uint64_t attempt = 0;
		UINT_PTR timer = 0;
		const wchar_t* failure = nullptr;
	};

	std::shared_ptr<Inbox> inbox;
	std::unordered_map<std::wstring, Device> devices;
	std::vector<std::wstring> desired; // Most recent selection first.
	DeviceWatcher watcher{ nullptr };
	winrt::event_token added{}, updated{}, removed{}, stopped{}, enumerated{};
	std::vector<std::pair<Radio, winrt::event_token>> radios;
	uint64_t radioScan = 0, generation = 0;
	UINT_PTR lastTimer = 0x4300, watchTimer = 0;
	size_t watchRetries = 0;
	bool multi = true, suspended = false, radioOff = false;

	bool Wanted(std::wstring const& id) const
	{
		return std::find(desired.begin(), desired.end(), id) != desired.end();
	}

	void CancelTimer(UINT_PTR& timer)
	{
		if (timer)
			KillTimer(inbox->window, std::exchange(timer, 0));
	}

	void Close(Device& d)
	{
		d.attempt = 0;
		CancelTimer(d.timer);
		if (d.link)
			d.link.StateChanged(d.changed);
		if (auto op = std::exchange(d.pending, nullptr))
		{
			try { op.Cancel(); }
			CATCH_LOG();
		}
		if (auto link = std::exchange(d.link, nullptr))
		{
			try { link.Close(); }
			CATCH_LOG();
		}
	}

	void Reset(Device& d)
	{
		Close(d);
		d.state = LinkState::Disconnected;
		d.failure = nullptr;
		d.retry = 0;
	}

	void Fail(Device& d, HRESULT hr)
	{
		Close(d);
		d.state = LinkState::Failed;
		if (hr == E_ACCESSDENIED)
		{
			d.failure = L"The operation was denied by the system";
			std::erase(desired, d.id);
			return;
		}
		d.failure = hr == HRESULT_FROM_WIN32(ERROR_TIMEOUT) ? L"The request timed out" : L"Unknown error";
		if (d.retry < std::size(delays))
		{
			d.timer = SetTimer(inbox->window, ++lastTimer, delays[d.retry], nullptr);
			if (d.timer)
			{
				++d.retry;
				d.state = LinkState::Retrying;
			}
		}
	}

	Device* Current(std::wstring const& id, uint64_t attempt)
	{
		auto it = devices.find(id);
		return it != devices.end() && it->second.attempt == attempt && attempt ? &it->second : nullptr;
	}

	// Both StartAsync and OpenAsync must finish for the same live attempt.
	template<typename Operation, typename Continuation>
	void Await(Device& d, Operation const& op, Continuation next)
	{
		d.pending = op.template as<IAsyncInfo>();
		op.Completed([box = inbox, id = d.id, attempt = d.attempt, next](auto const& finished, auto) {
			box->Post([=](Connections& self) {
				auto device = self.Current(id, attempt);
				if (!device)
					return false;
				auto before = device->state;
				device->pending = nullptr;
				try { next(self, *device, finished); }
				catch (winrt::hresult_error const& ex) { self.Fail(*device, ex.code()); }
				return device->state != before;
			});
		});
	}

	void Open(Device& d)
	{
		using Status = AudioPlaybackConnectionOpenResultStatus;
		Await(d, d.link.OpenAsync(), [](Connections& self, Device& device, auto const& op) {
			auto result = op.GetResults();
			switch (result.Status())
			{
			case Status::Success:
				if (device.link.State() == AudioPlaybackConnectionState::Opened)
				{
					device.state = LinkState::Connected;
					device.retry = 0;
					return;
				}
				return self.Fail(device, E_FAIL);
			case Status::DeniedBySystem:
				return self.Fail(device, E_ACCESSDENIED);
			case Status::RequestTimedOut:
				return self.Fail(device, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
			default:
				return self.Fail(device, result.ExtendedError());
			}
		});
	}

	void Begin(Device& d)
	{
		if (!d.present || suspended || radioOff)
			return;
		d.state = LinkState::Connecting;
		d.failure = nullptr;
		d.attempt = ++generation;
		try
		{
			d.link = AudioPlaybackConnection::TryCreateFromId(d.id);
			if (!d.link)
				return Fail(d, E_FAIL);
			d.changed = d.link.StateChanged([box = inbox, id = d.id, attempt = d.attempt](auto const&, auto const&) {
				box->Post([=](Connections& self) {
					auto device = self.Current(id, attempt);
					if (!device || device->state != LinkState::Connected)
						return false;
					try
					{
						if (device->link.State() == AudioPlaybackConnectionState::Opened)
							return false;
					}
					CATCH_LOG();
					self.Fail(*device, E_FAIL);
					return true;
				});
			});
			Await(d, d.link.StartAsync(), [](Connections& self, Device& device, auto const& op) {
				op.GetResults();
				self.Open(device);
			});
		}
		catch (winrt::hresult_error const& ex) { Fail(d, ex.code()); }
	}

	void Forget(std::wstring id)
	{
		auto it = devices.find(id);
		if (it != devices.end())
		{
			Reset(it->second);
			if (!it->second.present)
				devices.erase(it);
		}
		std::erase(desired, id);
	}

	void Select(std::wstring const& id, bool force)
	{
		// The row may have disappeared between rendering and the click.
		auto it = devices.find(id);
		if (it == devices.end() || !it->second.present)
			return;
		if (!multi && !desired.empty() && desired.front() != id)
			Forget(desired.front());
		auto& d = it->second;
		const bool selected = !desired.empty() && desired.front() == id;
		if (!selected)
		{
			std::erase(desired, id);
			desired.insert(desired.begin(), id);
		}
		if (force || (d.state != LinkState::Connecting && d.state != LinkState::Connected))
		{
			Reset(d);
			Begin(d);
		}
		else if (selected)
			return;
		OnConnectionsChanged();
	}

	bool Add(DeviceInformation const& info)
	{
		auto id = std::wstring(info.Id());
		auto& d = devices[id];
		bool arrived = !d.present;
		d.id = id;
		d.info = info;
		auto name = std::wstring(info.Name());
		bool renamed = d.name != name;
		d.name = std::move(name);
		d.present = true;
		if (arrived && Wanted(id))
		{
			Reset(d);
			Begin(d);
		}
		return arrived || renamed;
	}

	bool Remove(std::wstring const& id)
	{
		auto it = devices.find(id);
		if (it == devices.end() || !it->second.present)
			return false;
		auto& d = it->second;
		Reset(d);
		d.present = false;
		d.info = nullptr;
		if (!Wanted(id))
			devices.erase(it);
		return true;
	}

	void Unwatch()
	{
		CancelTimer(watchTimer);
		if (auto previous = std::exchange(watcher, nullptr))
		{
			previous.Added(added);
			previous.Updated(updated);
			previous.Removed(removed);
			previous.Stopped(stopped);
			previous.EnumerationCompleted(enumerated);
			try
			{
				auto status = previous.Status();
				if (status == DeviceWatcherStatus::Started || status == DeviceWatcherStatus::EnumerationCompleted)
					previous.Stop();
			}
			CATCH_LOG();
		}
	}

	void WatchFailed()
	{
		Unwatch();
		// A replacement watcher doesn't deliver Removed events for devices
		// lost during the gap. Reconcile its initial snapshot below.
		for (auto& [id, d] : devices)
			d.info = nullptr;
		if (watchRetries < std::size(delays))
			watchTimer = SetTimer(inbox->window, ++lastTimer, delays[watchRetries++], nullptr);
	}

	void Watch()
	{
		try
		{
			watcher = DeviceInformation::CreateWatcher(AudioPlaybackConnection::GetDeviceSelector());
			added = watcher.Added([box = inbox](auto const& source, auto const& info) {
				box->Post([=](Connections& self) { return self.watcher == source && self.Add(info); });
			});
			updated = watcher.Updated([box = inbox](auto const& source, auto const& update) {
				box->Post([=](Connections& self) {
					if (self.watcher != source)
						return false;
					auto it = self.devices.find(std::wstring(update.Id()));
					if (it == self.devices.end() || !it->second.info)
						return false;
					it->second.info.Update(update);
					return self.Add(it->second.info);
				});
			});
			removed = watcher.Removed([box = inbox](auto const& source, auto const& update) {
				box->Post([=](Connections& self) {
					return self.watcher == source && self.Remove(std::wstring(update.Id()));
				});
			});
			enumerated = watcher.EnumerationCompleted([box = inbox](auto const& source, auto const&) {
				box->Post([=](Connections& self) {
					if (self.watcher != source)
						return false;
					self.watchRetries = 0;
					bool changed = false;
					for (auto it = self.devices.begin(); it != self.devices.end();)
					{
						auto& device = (it++)->second;
						if (device.present && !device.info)
							changed |= self.Remove(device.id);
					}
					return changed;
				});
			});
			stopped = watcher.Stopped([box = inbox](auto const& source, auto const&) {
				box->Post([=](Connections& self) {
					if (self.watcher != source)
						return false;
					self.WatchFailed();
					return true;
				});
			});
			watcher.Start();
		}
		catch (winrt::hresult_error const&) { WatchFailed(); }
	}

	void Pause()
	{
		Unwatch();
		for (auto& [id, d] : devices)
		{
			Reset(d);
			d.present = false;
			d.info = nullptr;
		}
		std::erase_if(devices, [this](auto const& entry) { return !Wanted(entry.first); });
		watchRetries = 0;
	}

	bool RadioChanged()
	{
		using winrt::Windows::Devices::Radios::RadioState;
		bool off = !radios.empty() && std::all_of(radios.begin(), radios.end(), [](auto const& entry) {
			auto state = entry.first.State();
			return state == RadioState::Off || state == RadioState::Disabled;
		});
		if (off == radioOff)
			return false;
		radioOff = off;
		if (off)
			Pause();
		else
			Watch();
		return true;
	}

	void StopRadios()
	{
		++radioScan;
		for (auto& [radio, token] : radios)
			radio.StateChanged(token);
		radios.clear();
		radioOff = false;
	}

	void StartRadios()
	{
		// Observing radios needs no access request. DeviceWatcher also works on
		// systems where radio enumeration is unavailable (e.g. x86 on x64).
		try
		{
			Radio::GetRadiosAsync().Completed([box = inbox, scan = radioScan](auto const& op, auto) {
				box->Post([=](Connections& self) {
					if (self.radioScan != scan)
						return false;
					for (auto const& radio : op.GetResults())
					{
						if (radio.Kind() != winrt::Windows::Devices::Radios::RadioKind::Bluetooth)
							continue;
						auto token = radio.StateChanged([box, scan](auto const&, auto const&) {
							box->Post([scan](Connections& owner) {
								return owner.radioScan == scan && owner.RadioChanged();
							});
						});
						self.radios.emplace_back(radio, token);
					}
					return self.RadioChanged();
				});
			});
		}
		CATCH_LOG();
	}

public:
	void Start(HWND window, UINT message, bool allowMulti)
	{
		inbox = std::make_shared<Inbox>();
		inbox->window = window;
		inbox->message = message;
		multi = allowMulti;
		suspended = false;
		StartRadios();
		Watch();
	}

	void Stop()
	{
		if (!inbox)
			return;
		StopRadios();
		Pause();
		desired.clear();
		devices.clear();
		auto box = std::move(inbox);
		std::lock_guard guard(box->lock);
		box->window = nullptr;
		box->updates.clear();
	}

	void Dispatch(WPARAM, LPARAM)
	{
		if (!inbox)
			return;
		std::vector<Update> updates;
		{
			std::lock_guard guard(inbox->lock);
			updates.swap(inbox->updates);
		}
		bool changed = false;
		for (auto& update : updates)
		{
			try { changed |= update(*this); }
			CATCH_LOG();
		}
		if (changed)
			OnConnectionsChanged();
	}

	bool OnTimer(UINT_PTR timerId)
	{
		if (!timerId || !inbox)
			return false;
		if (timerId == watchTimer)
		{
			CancelTimer(watchTimer);
			Watch();
			if (watcher)
				OnConnectionsChanged();
			return true;
		}
		for (auto& [id, d] : devices)
		{
			if (d.timer == timerId)
			{
				CancelTimer(d.timer);
				Begin(d);
				OnConnectionsChanged();
				return true;
			}
		}
		return false;
	}

	void SetMulti(bool allowMulti)
	{
		multi = allowMulti;
		if (!multi && desired.size() > 1)
		{
			while (desired.size() > 1)
				Forget(desired.back());
			OnConnectionsChanged();
		}
	}

	void Restore(std::vector<std::wstring> const& ids)
	{
		if (!inbox || !desired.empty())
			return;
		for (auto const& id : ids)
		{
			if (id.empty() || Wanted(id))
				continue;
			desired.push_back(id);
			auto& d = devices[id];
			d.id = id;
			Reset(d);
			Begin(d);
			if (!multi)
				break;
		}
		if (!desired.empty())
			OnConnectionsChanged();
	}

	void Connect(std::wstring id) { Select(id, false); }
	void Reconnect(std::wstring id) { Select(id, true); }

	void Disconnect(std::wstring id)
	{
		if (devices.contains(id))
		{
			Forget(id);
			OnConnectionsChanged();
		}
	}

	void Suspend()
	{
		if (inbox && !suspended)
		{
			suspended = true;
			StopRadios();
			Pause();
			OnConnectionsChanged();
		}
	}

	void Resume()
	{
		if (inbox && suspended)
		{
			suspended = false;
			StartRadios();
			Watch();
			OnConnectionsChanged();
		}
	}

	std::vector<DeviceRow> Rows() const
	{
		std::vector<DeviceRow> rows;
		rows.reserve(devices.size());
		for (auto const& [id, d] : devices)
		{
			auto& row = rows.emplace_back(d);
			if (row.name.empty())
				row.name = _(L"Bluetooth device");
			if (d.failure)
				row.error = _(d.failure);
		}
		std::sort(rows.begin(), rows.end(), [](auto const& a, auto const& b) {
			return a.name == b.name ? a.id < b.id : a.name < b.name;
		});
		return rows;
	}

	std::vector<std::wstring> DesiredIds() const { return desired; }
	bool Watching() const { return watcher != nullptr; }
};

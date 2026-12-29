# Audio_phone_to_pc 1.4

**English** · [简体中文](README.md)

Use a Windows PC as a Bluetooth speaker for an Android phone, iPhone or tablet with Bluetooth media playback. No phone app is required. The receiver needs Windows 10 version 2004 or later, a Bluetooth adapter and an audio output device.

## Getting started

When upgrading, exit the old tray app first. Keep `AudioPlaybackConnector.json` beside the new executable to reuse your settings. If the path or file name changes, re-enable startup in the new app if desired.

1. Extract the portable ZIP into a writable folder and run `Audio_phone_to_pc.exe`. Look for the speaker icon in the system tray, including hidden icons.
2. Pair the phone in Windows Bluetooth Settings. Left-click the tray icon and choose **Connect** next to the phone.
3. After **Audio ready** appears, play music or video on the phone. Select your PC as the phone's media output if needed.
4. For interruptions or increasing audio lag, use **Reconnect** on that phone. This briefly interrupts that connection and keeps the others active. **Disconnect** or **Cancel** stops automatic retries for the selected phone.

## Playback modes

| Mode | Best for | Behavior |
| --- | --- | --- |
| Sound quality (default) | Music and extended listening | Uses the normal Windows playback path with no extra encoding. The panel flags mono output and rates below 44.1 kHz. |
| Low latency | Video and games | When a phone is connected and the driver allows it, requests a shorter shared engine period close to 5 ms through WASAPI. The panel confirms activation only after reading back a shorter period. |

The panel shows the default PC multimedia output's mix rate, channels and shared engine period. A reading of 48 kHz, stereo and 10 ms describes that Windows output. It cannot establish the Bluetooth codec, source fidelity or end-to-end delay. [Windows AudioPlaybackConnection](https://learn.microsoft.com/windows/apps/develop/media-playback/enable-remote-audio-playback) manages Bluetooth reception. This app cannot force LDAC, aptX or AAC or guarantee lossless playback.

Low latency is disabled for a fixed-period driver. If you switch to a compatible output, enable it manually. It uses an event-driven silent shared render stream and can increase power use or affect other applications sharing the audio engine. Switching back to sound quality, disconnecting the last phone, changing the default output or exiting releases the stream. Failed requests fall back to default playback. The app leaves the default output and system-wide audio format unchanged.

## Connections and settings

- Right-click the tray icon or use the gear in the panel for startup, restore on next launch, multiple devices, language and shortcuts to Windows Bluetooth, device, sound and app volume settings.
- Single-device mode keeps the most recently selected phone. With multiple devices enabled, each phone can be connected, reconnected or disconnected separately. Actual simultaneous playback depends on Windows and the hardware.
- Temporary failures trigger up to five retries after 1, 2, 4, 8 and 15 seconds. System denial stops retries. The app checks for selected devices after they reappear, Bluetooth comes back or the PC wakes. Manually disconnected phones stay disconnected.
- Settings are stored in `AudioPlaybackConnector.json` beside the executable. Existing language, restore and device preferences carry over. The legacy `preferBestLink` key is used only for multi-device compatibility. Low latency is a manual choice for the current session.

## Build and test

Install Visual Studio 2022 with Desktop development with C++, MSVC v143 and the Windows SDK. Run the following from the repository root in Developer PowerShell for VS 2022.

```powershell
MSBuild.exe AudioPlaybackConnector.sln /t:Restore /p:RestorePackagesConfig=true /p:Configuration=Release /p:Platform=x64
MSBuild.exe AudioPlaybackConnector.sln /m /p:Configuration=Release /p:Platform=x64
.\tests\Run.ps1 -Watch
```

The executable is written to `x64\Release\AudioPlaybackConnector64.exe`. English and Simplified Chinese strings are built in. Generated translation resources are optional. The `-Watch` test enumerates devices and simulates suspend and resume without connecting to a phone. See the [test report in Chinese](TEST_REPORT.md).

## License

Based on [AudioPlaybackConnector by Richard Yu](https://github.com/ysc3839/AudioPlaybackConnector) under the [MIT License](LICENSE). Retain the original copyright and license notices when redistributing the software.

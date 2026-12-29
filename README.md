# Audio_phone_to_pc 1.4

**简体中文** · [English](README_EN.md)

把 Windows 电脑用作手机的蓝牙音箱。支持通过蓝牙媒体音频输出的 Android 手机、iPhone 和平板，手机无需安装应用。需要 Windows 10 2004 或更新版本、可用的蓝牙适配器和音频输出设备。

## 快速开始

升级时请先退出旧版托盘程序。要沿用设置，请保留同目录的 `AudioPlaybackConnector.json`。如果程序位置或文件名变了，请在新版菜单中重新启用开机启动。

1. 将便携包解压到有写入权限的目录，运行 `Audio_phone_to_pc.exe`。应用在系统托盘中运行，图标可能位于隐藏图标区。
2. 在 Windows 蓝牙设置中配对手机。左键单击托盘图标，在手机名称旁选择「连接」。
3. 看到「音频已连接」后，在手机上播放音乐或视频。需要时在手机的媒体输出列表中选择这台电脑。
4. 遇到断音或声音逐渐落后时，可对该手机点「重新连接」。这会短暂中断它的声音，其他已连接手机保持原状。点「断开」或「取消」可停止该手机的自动重连。

## 两种播放模式

| 模式 | 适合场景 | 行为 |
| --- | --- | --- |
| 音质优先（默认） | 音乐、长时间收听 | 使用 Windows 默认播放路径，不额外转码。若输出是单声道或采样率低于 44.1 kHz，面板会提示检查声音设置。 |
| 低延迟优先 | 视频、游戏 | 有手机连接且驱动支持时，通过 WASAPI 请求接近 5 ms 并短于当前周期的合法共享周期。只有读回结果确实缩短才显示生效。 |

面板的采样率、声道和周期来自电脑默认多媒体输出。例如「48 kHz · 双声道」和「10 ms」描述 Windows 共享音频引擎。不能据此判断蓝牙编码、手机原始音质或端到端延迟。蓝牙接收由 [Windows AudioPlaybackConnection](https://learn.microsoft.com/windows/apps/develop/media-playback/enable-remote-audio-playback) 管理，应用无法强制选择 LDAC、aptX、AAC 或保证无损播放。

驱动仅支持固定周期时，低延迟按钮会禁用。更换到支持短周期的输出设备后可以手动开启。低延迟使用一个事件驱动的静音共享流，可能增加功耗并影响同一音频引擎上的其他程序。切回音质优先、最后一台手机断开、更换默认输出或退出时会释放该流。请求失败时自动回到默认模式。应用不更改系统默认设备或全局音频格式。

## 连接与设置

- 右键单击托盘图标，或打开面板右上角的设置。可切换开机启动、下次启动恢复连接、多设备连接、简体中文与英文，以及打开系统蓝牙、设备、声音和应用音量设置。
- 单设备模式保留最后选中的手机。开启多设备模式后可分别连接、重连或断开，实际并发播放能力取决于 Windows 和硬件。
- 临时连接失败后依次等待 1、2、4、8、15 秒，最多重试五次。系统拒绝时停止。已选设备重新出现、蓝牙恢复或电脑唤醒时会重新检查连接。手动断开的设备不会自行连接。
- 配置保存在程序旁的 `AudioPlaybackConnector.json`，保留原有语言、启动恢复及多设备设置。旧的 `preferBestLink` 仅用于兼容多设备设置。低延迟为当前会话的手动选择。

## 从源码构建

在 Visual Studio 2022 中安装「使用 C++ 的桌面开发」、MSVC v143 和 Windows SDK。使用 VS 2022 开发者 PowerShell，在仓库根目录执行以下命令。

```powershell
MSBuild.exe AudioPlaybackConnector.sln /t:Restore /p:RestorePackagesConfig=true /p:Configuration=Release /p:Platform=x64
MSBuild.exe AudioPlaybackConnector.sln /m /p:Configuration=Release /p:Platform=x64
.\tests\Run.ps1 -Watch
```

程序输出到 `x64\Release\AudioPlaybackConnector64.exe`。中英文文案已内置，生成的翻译资源是可选项。测试参数 `-Watch` 会枚举蓝牙设备并模拟挂起和恢复，不主动连接手机。详见[测试报告](TEST_REPORT.md)。

## 许可

本项目基于 Richard Yu 的 [AudioPlaybackConnector](https://github.com/ysc3839/AudioPlaybackConnector)，沿用 [MIT 许可证](LICENSE)。分发时请保留原作者的版权和许可声明。

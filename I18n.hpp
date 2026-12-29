#pragma once
#include "FnvHash.hpp"

std::unordered_map<uint32_t, const wchar_t*> hashToStrMap;

#pragma pack(push, 1)
struct YMOData
{
	uint16_t len;
	struct
	{
		uint32_t hash;
		uint16_t offset;
	} table[1];
};
#pragma pack(pop)

inline bool ShouldUseSimplifiedChinese()
{
	switch (g_languageMode)
	{
	case LanguageMode::English:
		return false;
	case LanguageMode::ChineseSimplified:
		return true;
	case LanguageMode::System:
	default:
		return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
	}
}

inline const wchar_t* TranslateManual(const wchar_t* str)
{
	static const std::unordered_map<std::wstring_view, const wchar_t*> zhHansMap = {
		{ L"Phone audio", L"手机音频接收" },
		{ L"Connected", L"已连接" },
		{ L"Connecting", L"正在连接" },
		{ L"Not connected", L"未连接" },
		{ L"Connection failed", L"连接失败" },
		{ L"Settings", L"设置" },
		{ L"Bluetooth device", L"蓝牙设备" },
		{ L"Reconnect", L"重新连接" },
		{ L"Disconnect", L"断开" },
		{ L"Retrying", L"正在重试" },
		{ L"Cancel", L"取消" },
		{ L"Retry", L"重试" },
		{ L"Dismiss", L"关闭" },
		{ L"Connect", L"连接" },
		{ L"Waiting for device", L"等待设备重新出现" },
		{ L"Bluetooth devices", L"蓝牙设备" },
		{ L"Pair your phone in Bluetooth Settings to see it here.", L"在蓝牙设置中配对手机，配对后即可在这里连接。" },
		{ L"Bluetooth unavailable. Check that Bluetooth is on.", L"蓝牙不可用，请检查电脑是否已开启蓝牙。" },
		{ L"Playback mode", L"播放模式" },
		{ L"Sound quality", L"音质优先" },
		{ L"Low latency", L"低延迟优先" },
		{ L"No default output device is available.", L"无法读取默认输出设备。" },
		{ L"Could not reduce the output period. Using the system default.", L"无法缩短输出周期，已恢复系统默认模式。" },
		{ L"Shorter PC output period active. Bluetooth delay still applies.", L"已缩短电脑输出周期，蓝牙传输仍有延迟。" },
		{ L"This output cannot use a shorter period.", L"当前输出设备无法使用更短的音频周期。" },
		{ L"Connect a phone to enable low latency.", L"连接手机后可开启低延迟模式。" },
		{ L"Windows negotiates audio quality. Low latency may increase power use.", L"蓝牙音质由系统协商。开启低延迟可能增加功耗。" },
		{ L"PC output", L"电脑音频输出" },
		{ L"Unavailable", L"不可用" },
		{ L"Stereo", L"双声道" },
		{ L"Mono", L"单声道" },
		{ L"Output period", L"共享输出周期" },
		{ L"For music, check for a stereo output at 44.1 kHz or higher in Sound Settings.", L"听音乐时，建议在声音设置中选择 44.1 kHz 或更高采样率的双声道输出。" },
		{ L"Windows negotiates Bluetooth audio quality. Low latency can only reduce the PC output period and may increase power use. If sound starts to lag, reconnect just that phone.", L"蓝牙音质由系统协商。低延迟模式只尝试缩短电脑输出周期，可能增加功耗。音画不同步或断音时，可单独重新连接这台手机。" },
		{ L"Unsupported Operating System", L"\u4E0D\u652F\u6301\u7684\u64CD\u4F5C\u7CFB\u7EDF" },
		{ L"AudioPlaybackConnector is not supported on this operating system version.", L"\u5F53\u524D\u64CD\u4F5C\u7CFB\u7EDF\u7248\u672C\u4E0D\u652F\u6301 AudioPlaybackConnector\u3002" },
		{ L"Audio_phone_to_pc is not supported on this operating system version.", L"\u5F53\u524D\u64CD\u4F5C\u7CFB\u7EDF\u7248\u672C\u4E0D\u652F\u6301 Audio_phone_to_pc\u3002" },
		{ L"AudioPlaybackConnector", L"AudioPlaybackConnector" },
		{ L"Audio_phone_to_pc", L"Audio_phone_to_pc" },
		{ L"All connections will be closed.\nExit anyway?", L"\u6240\u6709\u8FDE\u63A5\u90FD\u4F1A\u5173\u95ED\u3002\n\u4ECD\u7136\u9000\u51FA\u5417\uFF1F" },
		{ L"Reconnect on next start", L"\u4E0B\u6B21\u542F\u52A8\u65F6\u81EA\u52A8\u6062\u590D\u8FDE\u63A5" },
		{ L"Exit", L"\u9000\u51FA" },
		{ L"Run at startup", L"\u5F00\u673A\u542F\u52A8" },
		{ L"Allow multiple connected devices", L"\u5141\u8BB8\u540C\u65F6\u8FDE\u63A5\u591A\u4E2A\u8BBE\u5907" },
		{ L"Bluetooth Settings", L"\u84DD\u7259\u8BBE\u7F6E" },
		{ L"Device Settings", L"\u8BBE\u5907\u8BBE\u7F6E" },
		{ L"Sound Settings", L"\u58F0\u97F3\u8BBE\u7F6E" },
		{ L"App Volume Settings", L"\u5E94\u7528\u97F3\u91CF\u8BBE\u7F6E" },
		{ L"Connection Tips", L"\u8FDE\u63A5\u63D0\u793A" },
		{ L"Language", L"\u8BED\u8A00" },
		{ L"Follow system language", L"\u8DDF\u968F\u7CFB\u7EDF\u8BED\u8A00" },
		{ L"English", L"English" },
		{ L"Simplified Chinese", L"\u7B80\u4F53\u4E2D\u6587" },
		{ L"Switching devices will disconnect the previous audio device to keep playback stable.\n\nIf a phone or tablet wakes up slowly, the app will retry automatically a few times for you.", L"\u5207\u6362\u8BBE\u5907\u65F6\uFF0C\u7A0B\u5E8F\u4F1A\u65AD\u5F00\u4E4B\u524D\u7684\u97F3\u9891\u8BBE\u5907\uFF0C\u4EE5\u4FDD\u8BC1\u64AD\u653E\u66F4\u7A33\u5B9A\u3002\n\n\u5982\u679C\u624B\u673A\u6216\u5E73\u677F\u521A\u5524\u9192\u3001\u54CD\u5E94\u8F83\u6162\uFF0C\u7A0B\u5E8F\u4F1A\u81EA\u52A8\u518D\u91CD\u8BD5\u51E0\u6B21\uFF0C\u51CF\u5C11\u9700\u8981\u624B\u52A8\u91CD\u8FDE\u7684\u60C5\u51B5\u3002" },
		{ L"Connecting audio...", L"\u6B63\u5728\u8FDE\u63A5\u97F3\u9891..." },
		{ L"Audio ready", L"\u97F3\u9891\u5DF2\u8FDE\u63A5" },
		{ L"Reconnecting audio...", L"\u6B63\u5728\u91CD\u65B0\u8FDE\u63A5\u97F3\u9891..." },
		{ L"Switched to another device", L"\u5DF2\u5207\u6362\u5230\u5176\u4ED6\u8BBE\u5907" },
		{ L"Connection lost. Retrying automatically...", L"\u8FDE\u63A5\u5DF2\u65AD\u5F00\uFF0C\u6B63\u5728\u81EA\u52A8\u91CD\u8BD5..." },
		{ L"Still trying to reconnect...", L"\u4ECD\u5728\u5C1D\u8BD5\u91CD\u65B0\u8FDE\u63A5..." },
		{ L"Automatic retry stopped. Click to try again.", L"\u81EA\u52A8\u91CD\u8BD5\u5DF2\u505C\u6B62\uFF0C\u70B9\u51FB\u53EF\u518D\u6B21\u5C1D\u8BD5\u3002" },
		{ L"The request timed out", L"\u8BF7\u6C42\u8D85\u65F6" },
		{ L"The operation was denied by the system", L"\u7CFB\u7EDF\u62D2\u7EDD\u4E86\u6B64\u6B21\u64CD\u4F5C" },
		{ L"Unknown error", L"\u672A\u77E5\u9519\u8BEF" }
	};

	auto it = zhHansMap.find(str);
	if (it != zhHansMap.end())
	{
		return it->second;
	}
	return str;
}

void LoadTranslateData()
{
	hashToStrMap.clear();

	auto hRes = FindResourceExW(g_hInst, L"YMO", MAKEINTRESOURCEW(1), MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED));
	if (!hRes)
	{
		return;
	}

	auto resSize = SizeofResource(g_hInst, hRes);
	if (resSize < sizeof(uint16_t))
	{
		return;
	}

	auto hResData = LoadResource(g_hInst, hRes);
	if (!hResData)
	{
		return;
	}

	auto resourceData = reinterpret_cast<const uint8_t*>(LockResource(hResData));
	auto ymo = reinterpret_cast<const YMOData*>(resourceData);
	if (!ymo)
	{
		return;
	}

	hashToStrMap.reserve(ymo->len);
	for (int i = 0; i < ymo->len; ++i)
	{
		auto entryEnd = sizeof(uint16_t) + (i + 1) * (sizeof(uint32_t) + sizeof(uint16_t));
		if (entryEnd > resSize)
		{
			break;
		}

		auto hash = ymo->table[i].hash;
		auto offset = ymo->table[i].offset;
		if (offset >= resSize)
		{
			continue;
		}

		auto translated = reinterpret_cast<const wchar_t*>(resourceData + offset);
		hashToStrMap.emplace(hash, translated);
	}
}

const wchar_t* Translate(const wchar_t* str)
{
	if (!ShouldUseSimplifiedChinese())
	{
		return str;
	}

	auto translated = TranslateManual(str);
	if (translated != str)
	{
		return translated;
	}

	auto hash = fnv1a_32(str, wcslen(str) * sizeof(wchar_t));
	auto it = hashToStrMap.find(hash);
	if (it != hashToStrMap.end())
	{
		return it->second;
	}

	return str;
}

const wchar_t* TranslateContext(const wchar_t* str, const wchar_t* ctxtStr)
{
	auto translation = Translate(ctxtStr);
	if (translation == ctxtStr)
		return Translate(str);
	return translation;
}

#define _(str) Translate(str)
#define C_(ctxt, str) TranslateContext(str, ctxt L"\004" str)

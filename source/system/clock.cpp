#include "clock.h"
#include "system_internal.h"
#include <chrono>
#include <ctime>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>                // GetSystemPowerStatus
#endif

// ------------------------------------------------------------------------------------------------
// カウンタ及び時刻取得系関数
// ( 本家は timeGetTime / QueryPerformanceCounter / GetLocalTime を使うが、ここでは標準ライブラリで
//   作る。MSVC の steady_clock は QueryPerformanceCounter で実装されているので、精度は同じ )
// ------------------------------------------------------------------------------------------------

// ミリ秒単位の精度を持つカウンタの現在値を得る
int GetNowCount(int /*UseRDTSCFlag*/)
{
	const long long milliSeconds = std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();

	// 本家と同じく、符号なしにならないよう 31 ビットに収める
	return (int)(milliSeconds & 0x7fffffff);
}

// GetNowCount の高精度バージョン（マイクロ秒）
long long GetNowHiPerformanceCount(int /*UseRDTSCFlag*/)
{
	return std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 現在時刻を取得する
int GetDateTime(DATEDATA* DateBuf)
{
	if (DateBuf == nullptr) return -1;

	const std::time_t now = std::time(nullptr);
	std::tm localTime = {};
#ifdef _WIN32
	if (localtime_s(&localTime, &now) != 0) return -1;
#else
	if (localtime_r(&now, &localTime) == nullptr) return -1;
#endif

	DateBuf->Year = localTime.tm_year + 1900;
	DateBuf->Mon = localTime.tm_mon + 1;
	DateBuf->Day = localTime.tm_mday;
	DateBuf->Hour = localTime.tm_hour;
	DateBuf->Min = localTime.tm_min;
	DateBuf->Sec = localTime.tm_sec;

	return 0;
}

// ------------------------------------------------------------------------------------------------
// 高精度カウンタ（本家の NS_GetNowSysPerformanceCount など）
// ------------------------------------------------------------------------------------------------
static const unsigned long long COUNT_FREQUENCY = 1000000000ULL;    // 単位はナノ秒

// Value * Mul / Div（端数は切り捨て）。途中で 64 ビットを超えないように、商と余りに分けて計算する
// （本家は 128 ビットで計算する。余り * Mul が 64 ビットに収まる値だけで使う）
static unsigned long long ScaleCount(unsigned long long Value, unsigned long long Mul, unsigned long long Div)
{
	return Value / Div * Mul + Value % Div * Mul / Div;
}

unsigned long long GetNowSysPerformanceCount(void)
{
	return (unsigned long long)std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

unsigned long long GetSysPerformanceFrequency(void)
{
	return COUNT_FREQUENCY;
}

unsigned long long ConvSysPerformanceCountToSeconds(unsigned long long Count)
{
	return Count / COUNT_FREQUENCY;
}

unsigned long long ConvSysPerformanceCountToMilliSeconds(unsigned long long Count)
{
	return ScaleCount(Count, 1000ULL, COUNT_FREQUENCY);
}

unsigned long long ConvSysPerformanceCountToMicroSeconds(unsigned long long Count)
{
	return ScaleCount(Count, 1000000ULL, COUNT_FREQUENCY);
}

unsigned long long ConvSysPerformanceCountToNanoSeconds(unsigned long long Count)
{
	return ScaleCount(Count, 1000000000ULL, COUNT_FREQUENCY);
}

unsigned long long ConvSecondsToSysPerformanceCount(unsigned long long Seconds)
{
	return Seconds * COUNT_FREQUENCY;
}

unsigned long long ConvMilliSecondsToSysPerformanceCount(unsigned long long MilliSeconds)
{
	return ScaleCount(MilliSeconds, COUNT_FREQUENCY, 1000ULL);
}

unsigned long long ConvMicroSecondsToSysPerformanceCount(unsigned long long MicroSeconds)
{
	return ScaleCount(MicroSeconds, COUNT_FREQUENCY, 1000000ULL);
}

unsigned long long ConvNanoSecondsToSysPerformanceCount(unsigned long long NanoSeconds)
{
	return ScaleCount(NanoSeconds, COUNT_FREQUENCY, 1000000000ULL);
}

// 電池の残量（本家の NS_GetBatteryLifePercent）
int GetBatteryLifePercent(void)
{
#ifdef _WIN32
	SYSTEM_POWER_STATUS status;
	if (GetSystemPowerStatus(&status) == 0) return -1;
	if (status.ACLineStatus == 1) return 100;               // AC 電源につないでいる
	if (status.BatteryLifePercent == 255) return -1;        // 残量が分からない
	return status.BatteryLifePercent;
#else
	return -1;
#endif
}


// ------------------------------------------------------------------------------------------------
// フレームレート
// ------------------------------------------------------------------------------------------------

// ScreenFlip が呼ばれた時間( マイクロ秒。[0] が前回、[1] が前々回 )
static long long g_ScreenFlipTime[2] = { 0, 0 };

void Clock_RecordScreenFlipTime(void)
{
	g_ScreenFlipTime[1] = g_ScreenFlipTime[0];
	g_ScreenFlipTime[0] = GetNowHiPerformanceCount();
}

float GetFPS(void)
{
	const long long interval = g_ScreenFlipTime[0] - g_ScreenFlipTime[1];
	if (interval <= 0) return 0.0f;
	return (float)(1000000.0 / (double)interval);
}

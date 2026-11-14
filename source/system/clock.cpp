#include "clock.h"
#include <chrono>
#include <ctime>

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

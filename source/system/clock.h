#pragma once

// 日付・時刻データ（本家 DxLib の DATEDATA と同じ）
typedef struct tagDATEDATA
{
	// 年
	int Year;
	// 月
	int Mon;
	// 日
	int Day;
	// 時間
	int Hour;
	// 分
	int Min;
	// 秒
	int Sec;
} DATEDATA;

// ミリ秒単位の精度を持つカウンタの現在値を得る（値は 0 〜 0x7fffffff の範囲で一周する）
// UseRDTSCFlag は使わない（本家も使っていない）
int GetNowCount(int UseRDTSCFlag = 0);

// GetNowCount の高精度バージョン（単位はマイクロ秒）
long long GetNowHiPerformanceCount(int UseRDTSCFlag = 0);

// 現在時刻（ローカル時刻）を取得する。DateBuf が NULL のときは -1 を返す
int GetDateTime(DATEDATA* DateBuf);

// フレームレート( 前々回と前回の ScreenFlip の間隔から計算する。本家と同じく、平均ではない )
// DX12Lib_Init の前は 0
float GetFPS(void);

// ------------------------------------------------------------------------------------------------
// 高精度カウンタ（単位はナノ秒。本家は Windows のカウンタを使うので、周波数と値は本家と違うことがある）
// ------------------------------------------------------------------------------------------------
// 現在のカウント値と、1 秒あたりのカウント数
unsigned long long GetNowSysPerformanceCount(void);
unsigned long long GetSysPerformanceFrequency(void);
// カウント値を時間に変換する（端数は切り捨て）
unsigned long long ConvSysPerformanceCountToSeconds(unsigned long long Count);
unsigned long long ConvSysPerformanceCountToMilliSeconds(unsigned long long Count);
unsigned long long ConvSysPerformanceCountToMicroSeconds(unsigned long long Count);
unsigned long long ConvSysPerformanceCountToNanoSeconds(unsigned long long Count);
// 時間をカウント値に変換する（端数は切り捨て）
unsigned long long ConvSecondsToSysPerformanceCount(unsigned long long Seconds);
unsigned long long ConvMilliSecondsToSysPerformanceCount(unsigned long long MilliSeconds);
unsigned long long ConvMicroSecondsToSysPerformanceCount(unsigned long long MicroSeconds);
unsigned long long ConvNanoSecondsToSysPerformanceCount(unsigned long long NanoSeconds);

// 電池の残量（0 〜 100 %）。AC 電源につないでいれば 100。分からないときと Windows 以外は -1
int GetBatteryLifePercent(void);



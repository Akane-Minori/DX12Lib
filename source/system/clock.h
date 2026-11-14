#pragma once

// 日付・時刻データ（本家 DxLib の DATEDATA と同じ）
typedef struct tagDATEDATA
{
	int Year;	// 年
	int Mon;	// 月
	int Day;	// 日
	int Hour;	// 時間
	int Min;	// 分
	int Sec;	// 秒
} DATEDATA;

// ミリ秒単位の精度を持つカウンタの現在値を得る（値は 0 〜 0x7fffffff の範囲で一周する）
// UseRDTSCFlag は使わない（本家も使っていない）
int GetNowCount(int UseRDTSCFlag = 0);

// GetNowCount の高精度バージョン（単位はマイクロ秒）
long long GetNowHiPerformanceCount(int UseRDTSCFlag = 0);

// 現在時刻（ローカル時刻）を取得する。DateBuf が NULL のときは -1 を返す
int GetDateTime(DATEDATA* DateBuf);

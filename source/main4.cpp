// ================================================================================================
// DX12Lib の確認用プログラム( サウンド：音量・パン・周波数・再生位置・ループ・自動削除・音ファイル・読みこみの確認 )
//   起動して 3 フレーム目に、確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
//   使う音は、確認の中で作る短い WAV( 16bit、ステレオ、44100Hz、1 秒 )。行末の「(expected ...)」と合わない行には「<-- NG」が付く。
//   M キーで、MIDI を鳴らし続ける( もう一度押すと止める )。耳で確かめる用。
//   確認するのは数値だけ( 実際に鳴るかどうかは、耳で確かめる )。
// ================================================================================================
#include "dx12lib.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>


static const char* TEST_WAV = "main4_test.wav";
static const int TEST_RATE = 44100;     // 周波数( Hz )
static const int TEST_FRAMES = 44100;   // 長さ( サンプル。1 秒 )
static const int TEST_BLOCK = 4;        // 1 サンプルのバイト数( ステレオ、16bit )
static int g_NgCount = 0;
extern int g_MidiSoundMode;     // 実際に使われている MIDI の演奏形態( sound_music.cpp )。DirectMusic が作れず MCI に戻ったかの判定に使う


// 確認の 1 行を出す
static void Check(const char* kind, const char* name, long long actual, long long expected)
{
	const bool ok = actual == expected;
	if (!ok) g_NgCount++;
	printf("%s: %-46s = %lld (expected %lld)%s\n", kind, name, actual, expected, ok ? "" : " <-- NG");
}


// 16bit、ステレオ、44100Hz、1 秒の WAV を書き出す
static void WriteU32(FILE* fp, unsigned int v)
{
	unsigned char b[4] = { (unsigned char)(v & 0xFF), (unsigned char)((v >> 8) & 0xFF), (unsigned char)((v >> 16) & 0xFF), (unsigned char)((v >> 24) & 0xFF) };
	fwrite(b, 1, 4, fp);
}

static void WriteU16(FILE* fp, unsigned int v)
{
	unsigned char b[2] = { (unsigned char)(v & 0xFF), (unsigned char)((v >> 8) & 0xFF) };
	fwrite(b, 1, 2, fp);
}

static bool WriteTestWav()
{
	FILE* fp = fopen(TEST_WAV, "wb");
	if (fp == nullptr) return false;
	const unsigned int dataSize = (unsigned int)(TEST_FRAMES * TEST_BLOCK);
	fwrite("RIFF", 1, 4, fp);
	WriteU32(fp, 36 + dataSize);
	fwrite("WAVEfmt ", 1, 8, fp);
	WriteU32(fp, 16);
	WriteU16(fp, 1);                    // PCM
	WriteU16(fp, 2);                    // チャンネル数
	WriteU32(fp, TEST_RATE);
	WriteU32(fp, TEST_RATE * TEST_BLOCK);
	WriteU16(fp, TEST_BLOCK);
	WriteU16(fp, 16);
	fwrite("data", 1, 4, fp);
	WriteU32(fp, dataSize);
	for (int i = 0; i < TEST_FRAMES; i++)
	{
		const int s = (int)(8000.0 * std::sin(6.283185307179586 * 440.0 * i / TEST_RATE));
		WriteU16(fp, (unsigned int)(s & 0xFFFF));
		WriteU16(fp, (unsigned int)(s & 0xFFFF));
	}
	fclose(fp);
	return true;
}


// 音を読みこむ( 失敗したら -1 )
static int NewSound()
{
	return LoadSoundMem(TEST_WAV, 3);
}

// 1. 音量とパン
//   ・SetVolumeSoundMem は 10000 を引いて、下限( -10000 )で丸める。上限( 0 )では丸めない
//   ・SetPanSoundMem は ±10000 で丸める
//   ・ChangeVolumeSoundMem は 0 〜 255
static void CheckVolumePan()
{
	const int h = NewSound();
	Check("sound load", "LoadSoundMem( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h == -1) return;

	Check("sound volume", "GetVolumeSoundMem( default )", GetVolumeSoundMem(h), 10000);
	Check("sound pan", "GetPanSoundMem( default )", GetPanSoundMem(h), 0);

	Check("sound volume", "SetVolumeSoundMem( 8000 ) return", SetVolumeSoundMem(8000, h), 0);
	Check("sound volume", "GetVolumeSoundMem after Set 8000", GetVolumeSoundMem(h), 8000);
	Check("sound volume", "GetVolumeSoundMem2 after Set 8000", GetVolumeSoundMem2(h), 101);
	SetVolumeSoundMem(-5000, h);
	Check("sound volume", "GetVolumeSoundMem after Set -5000 ( clamp )", GetVolumeSoundMem(h), 0);
	SetVolumeSoundMem(12000, h);
	Check("sound volume", "GetVolumeSoundMem after Set 12000 ( no upper )", GetVolumeSoundMem(h), 12000);
	SetVolumeSoundMem(10000, h);
	Check("sound volume", "GetVolumeSoundMem2 after Set 10000", GetVolumeSoundMem2(h), 255);
	SetVolumeSoundMem(0, h);
	Check("sound volume", "GetVolumeSoundMem2 after Set 0", GetVolumeSoundMem2(h), 2);

	ChangeVolumeSoundMem(255, h);
	Check("sound volume", "GetVolumeSoundMem after Change 255", GetVolumeSoundMem(h), 10000);
	ChangeVolumeSoundMem(0, h);
	Check("sound volume", "GetVolumeSoundMem after Change 0", GetVolumeSoundMem(h), 0);

	Check("sound pan", "SetPanSoundMem( 3000 ) return", SetPanSoundMem(3000, h), 0);
	Check("sound pan", "GetPanSoundMem after Set 3000", GetPanSoundMem(h), 3000);
	SetPanSoundMem(20000, h);
	Check("sound pan", "GetPanSoundMem after Set 20000 ( clamp )", GetPanSoundMem(h), 10000);
	SetPanSoundMem(-20000, h);
	Check("sound pan", "GetPanSoundMem after Set -20000 ( clamp )", GetPanSoundMem(h), -10000);

	Check("sound volume", "SetVolumeSoundMem( invalid handle )", SetVolumeSoundMem(8000, -1), -1);
	Check("sound pan", "GetPanSoundMem( invalid handle )", GetPanSoundMem(-1), -1);
	DeleteSoundMem(h);
}


// 1b. 音量の計算式（SetUseOldVolumeCalcFlag：新式は係数 50、旧式は係数 10）
static void CheckOldVolumeCalc()
{
	const int h = NewSound();
	if (h == -1) { Check("sound load", "LoadSoundMem( valid handle = 1 )", 0, 1); return; }

	ChangeVolumeSoundMem(128, h);
	Check("sound oldvol", "new formula: Change 128 -> Get", GetVolumeSoundMem(h), 8504);
	ChangePanSoundMem(128, h);
	Check("sound oldvol", "new formula: ChangePan 128 -> Get", GetPanSoundMem(h), 1513);

	Check("sound oldvol", "SetUseOldVolumeCalcFlag( TRUE ) return", SetUseOldVolumeCalcFlag(TRUE), 0);
	ChangeVolumeSoundMem(128, h);
	Check("sound oldvol", "old formula: Change 128 -> Get", GetVolumeSoundMem(h), 9701);
	Check("sound oldvol", "old formula: Change 128 -> Get2", GetVolumeSoundMem2(h), 128);
	ChangePanSoundMem(128, h);
	Check("sound oldvol", "old formula: ChangePan 128 -> Get", GetPanSoundMem(h), 302);
	ChangePanSoundMem(-128, h);
	Check("sound oldvol", "old formula: ChangePan -128 -> Get", GetPanSoundMem(h), -302);

	Check("sound oldvol", "SetUseOldVolumeCalcFlag( FALSE ) return", SetUseOldVolumeCalcFlag(FALSE), 0);
	ChangeVolumeSoundMem(128, h);
	Check("sound oldvol", "back to new formula: Change 128 -> Get", GetVolumeSoundMem(h), 8504);
	Check("sound oldvol", "back to new formula: Change 128 -> Get2", GetVolumeSoundMem2(h), 128);
	DeleteSoundMem(h);
}


// 2. チャンネルごとの音量( 音への反映はチャンネル 0 だけ。値は、チャンネルごとに覚える )
static void CheckChannelVolume()
{
	const int h = NewSound();
	if (h == -1) { Check("sound load", "LoadSoundMem( valid handle = 1 )", 0, 1); return; }

	Check("sound channel", "SetChannelVolumeSoundMem( 1, 7000 ) return", SetChannelVolumeSoundMem(1, 7000, h), 0);
	Check("sound channel", "GetChannelVolumeSoundMem( 1 )", GetChannelVolumeSoundMem(1, h), 7000);
	Check("sound channel", "GetChannelVolumeSoundMem( 0 ) unchanged", GetChannelVolumeSoundMem(0, h), 10000);
	SetChannelVolumeSoundMem(1, -100, h);
	Check("sound channel", "GetChannelVolumeSoundMem( 1 ) after Set -100", GetChannelVolumeSoundMem(1, h), 0);
	Check("sound channel", "SetChannelVolumeSoundMem( 8, ... ) out of range", SetChannelVolumeSoundMem(8, 5000, h), -1);
	Check("sound channel", "SetChannelVolumeSoundMem( -1, ... ) out of range", SetChannelVolumeSoundMem(-1, 5000, h), -1);
	Check("sound channel", "GetChannelVolumeSoundMem( 8 ) out of range", GetChannelVolumeSoundMem(8, h), -1);

	Check("sound channel", "ChangeChannelVolumeSoundMem( 2, 255 ) return", ChangeChannelVolumeSoundMem(2, 255, h), 0);
	Check("sound channel", "GetChannelVolumeSoundMem( 2 ) after Change 255", GetChannelVolumeSoundMem(2, h), 10000);
	ChangeChannelVolumeSoundMem(2, 0, h);
	Check("sound channel", "GetChannelVolumeSoundMem( 2 ) after Change 0", GetChannelVolumeSoundMem(2, h), 0);
	Check("sound channel", "GetChannelVolumeSoundMem2( 2 ) after Change 0", GetChannelVolumeSoundMem2(2, h), 2);
	Check("sound channel", "SetNextPlayChannelVolumeSoundMem( 8 ) range", SetNextPlayChannelVolumeSoundMem(8, 5000, h), -1);
	Check("sound channel", "ChangeNextPlayChannelVolumeSoundMem( 8 ) range", ChangeNextPlayChannelVolumeSoundMem(8, 100, h), -1);
	DeleteSoundMem(h);
}


// 3. 次の再生にだけ使う設定( 再生で使われて、無効になる )
static void CheckNextPlay()
{
	const int h = NewSound();
	if (h == -1) { Check("sound load", "LoadSoundMem( valid handle = 1 )", 0, 1); return; }

	SetVolumeSoundMem(8000, h);
	SetNextPlayVolumeSoundMem(3000, h);
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound nextplay", "volume 3000: Get after play", GetVolumeSoundMem(h), 3000);
	Check("sound nextplay", "volume 3000: channel 1 after play", GetChannelVolumeSoundMem(1, h), 3000);
	StopSoundMem(h);
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound nextplay", "volume: next play returns to base", GetVolumeSoundMem(h), 8000);
	StopSoundMem(h);

	SetNextPlayChannelVolumeSoundMem(1, 2000, h);
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound nextplay", "channel 1 = 2000: channel 1 after play", GetChannelVolumeSoundMem(1, h), 2000);
	Check("sound nextplay", "channel 1 = 2000: channel 0 stays base", GetChannelVolumeSoundMem(0, h), 8000);
	StopSoundMem(h);

	ChangeNextPlayVolumeSoundMem(1000, h);     // 255 で丸めてから変換する
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound nextplay", "ChangeNextPlayVolume 1000 ( clamp 255 )", GetVolumeSoundMem(h), 10000);
	StopSoundMem(h);

	SetPanSoundMem(4000, h);
	SetNextPlayPanSoundMem(2500, h);
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound nextplay", "pan 2500: Get after play", GetPanSoundMem(h), 2500);
	StopSoundMem(h);
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound nextplay", "pan: next play returns to base", GetPanSoundMem(h), 4000);
	StopSoundMem(h);
	DeleteSoundMem(h);
}


// 4. 周波数
static void CheckFrequency()
{
	const int h = NewSound();
	if (h == -1) { Check("sound load", "LoadSoundMem( valid handle = 1 )", 0, 1); return; }

	Check("sound freq", "GetFrequencySoundMem( default )", GetFrequencySoundMem(h), TEST_RATE);
	Check("sound freq", "SetFrequencySoundMem( 22050 ) return", SetFrequencySoundMem(22050, h), 0);
	Check("sound freq", "GetFrequencySoundMem after Set 22050", GetFrequencySoundMem(h), 22050);
	SetFrequencySoundMem(-1, h);
	Check("sound freq", "GetFrequencySoundMem after Set -1 ( original )", GetFrequencySoundMem(h), TEST_RATE);
	SetFrequencySoundMem(48000, h);
	Check("sound freq", "GetFrequencySoundMem after Set 48000", GetFrequencySoundMem(h), 48000);
	Check("sound freq", "ResetFrequencySoundMem return", ResetFrequencySoundMem(h), 0);
	Check("sound freq", "GetFrequencySoundMem after Reset", GetFrequencySoundMem(h), TEST_RATE);

	SetNextPlayFrequencySoundMem(11025, h);
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound freq", "next play 11025: Get after play", GetFrequencySoundMem(h), 11025);
	StopSoundMem(h);
	PlaySoundMem(h, DX_PLAYTYPE_BACK);
	Check("sound freq", "next play returns to base", GetFrequencySoundMem(h), TEST_RATE);
	StopSoundMem(h);
	Check("sound freq", "GetFrequencySoundMem( invalid handle )", GetFrequencySoundMem(-1), -1);
	DeleteSoundMem(h);
}


// 5. 再生位置と長さ( バイト単位は、16bit のステレオで、1 サンプルが 4 バイト )
static void CheckPosition()
{
	const int h = NewSound();
	if (h == -1) { Check("sound load", "LoadSoundMem( valid handle = 1 )", 0, 1); return; }

	Check("sound pos", "GetSoundTotalSample", GetSoundTotalSample(h), TEST_FRAMES);
	Check("sound pos", "GetSoundTotalTime ( ms )", GetSoundTotalTime(h), 1000);
	Check("sound pos", "GetCurrentPositionSoundMem( default )", GetCurrentPositionSoundMem(h), 0);

	Check("sound pos", "SetSoundCurrentPosition( 4000 ) return", SetSoundCurrentPosition(4000, h), 0);
	Check("sound pos", "GetSoundCurrentPosition ( byte )", GetSoundCurrentPosition(h), 4000);
	Check("sound pos", "GetCurrentPositionSoundMem ( sample )", GetCurrentPositionSoundMem(h), 1000);

	Check("sound pos", "SetSoundCurrentTime( 500 ) return", SetSoundCurrentTime(500, h), 0);
	Check("sound pos", "GetSoundCurrentTime ( ms )", GetSoundCurrentTime(h), 500);
	Check("sound pos", "GetCurrentPositionSoundMem after 500ms", GetCurrentPositionSoundMem(h), 22050);

	SetSoundCurrentTime(1, h);
	Check("sound pos", "1 ms = 44 samples ( round down )", GetCurrentPositionSoundMem(h), 44);
	Check("sound pos", "44 samples = 0 ms ( round down )", GetSoundCurrentTime(h), 0);

	Check("sound pos", "SetSoundCurrentPosition( end ) out of range", SetSoundCurrentPosition((long long)TEST_FRAMES * TEST_BLOCK, h), -1);
	Check("sound pos", "SetSoundCurrentPosition( end - 4 )", SetSoundCurrentPosition((long long)TEST_FRAMES * TEST_BLOCK - TEST_BLOCK, h), 0);
	Check("sound pos", "GetSoundTotalSample( invalid handle )", GetSoundTotalSample(-1), -1);
	Check("sound pos", "GetSoundCurrentPosition( invalid handle )", GetSoundCurrentPosition(-1), -1);
	DeleteSoundMem(h);
}


// ループ範囲を読む( 戻る位置と、戻り始める位置 )
static void CheckLoopArea(const char* name, int h, long long expectStart, long long expectEnd)
{
	long long start = -12345;
	long long end = -12345;
	const int ret = GetLoopAreaSamplePosSoundMem(&start, &end, h);
	char label[96];
	snprintf(label, sizeof(label), "%s: return", name);
	Check("sound loop", label, ret, 0);
	snprintf(label, sizeof(label), "%s: start", name);
	Check("sound loop", label, start, expectStart);
	snprintf(label, sizeof(label), "%s: end", name);
	Check("sound loop", label, end, expectEnd);
}

// 6. ループ位置( 本家は、戻る位置を LoopSamplePosition、戻り始める位置を LoopStartSamplePosition に持つ )
static void CheckLoop()
{
	const int h = NewSound();
	if (h == -1) { Check("sound load", "LoadSoundMem( valid handle = 1 )", 0, 1); return; }

	CheckLoopArea("default", h, 0, 0);
	Check("sound loop", "SetLoopSamplePosSoundMem( 1000 ) return", SetLoopSamplePosSoundMem(1000, h), 0);
	CheckLoopArea("after SetLoopSamplePos 1000", h, 1000, -1);
	Check("sound loop", "SetLoopStartSamplePosSoundMem( 30000 ) return", SetLoopStartSamplePosSoundMem(30000, h), 0);
	CheckLoopArea("after SetLoopStartSamplePos 30000", h, 1000, 30000);
	Check("sound loop", "SetLoopSamplePosSoundMem( total ) out of range", SetLoopSamplePosSoundMem(TEST_FRAMES, h), -1);
	Check("sound loop", "SetLoopStartSamplePosSoundMem( total ) range", SetLoopStartSamplePosSoundMem(TEST_FRAMES, h), -1);
	CheckLoopArea("unchanged after errors", h, 1000, 30000);
	SetLoopSamplePosSoundMem(-1, h);
	CheckLoopArea("after SetLoopSamplePos -1", h, 0, 30000);
	SetLoopStartSamplePosSoundMem(-1, h);
	CheckLoopArea("after SetLoopStartSamplePos -1", h, 0, -1);

	Check("sound loop", "SetLoopAreaSamplePos( 2000, 1000 ) reversed", SetLoopAreaSamplePosSoundMem(2000, 1000, h), -1);
	Check("sound loop", "SetLoopAreaSamplePos( 2000, 2000 ) same", SetLoopAreaSamplePosSoundMem(2000, 2000, h), -1);
	Check("sound loop", "SetLoopAreaSamplePos( 2000, 20000 ) return", SetLoopAreaSamplePosSoundMem(2000, 20000, h), 0);
	CheckLoopArea("after SetLoopAreaSamplePos", h, 2000, 20000);

	Check("sound loop", "SetLoopAreaTimePos( 100, 500 ) return", SetLoopAreaTimePosSoundMem(100, 500, h), 0);
	CheckLoopArea("after SetLoopAreaTimePos ( sample )", h, 4410, 22050);
	long long startTime = -1;
	long long endTime = -1;
	Check("sound loop", "GetLoopAreaTimePosSoundMem return", GetLoopAreaTimePosSoundMem(&startTime, &endTime, h), 0);
	Check("sound loop", "GetLoopAreaTimePosSoundMem start ( ms )", startTime, 100);
	Check("sound loop", "GetLoopAreaTimePosSoundMem end ( ms )", endTime, 500);
	Check("sound loop", "GetLoopAreaTimePosSoundMem( NULL, NULL )", GetLoopAreaTimePosSoundMem(nullptr, nullptr, h), 0);

	Check("sound loop", "SetLoopPosSoundMem( 250 ) return", SetLoopPosSoundMem(250, h), 0);
	CheckLoopArea("after SetLoopPosSoundMem 250", h, 11025, 22050);
	Check("sound loop", "SetLoopStartTimePosSoundMem( 800 ) return", SetLoopStartTimePosSoundMem(800, h), 0);
	CheckLoopArea("after SetLoopStartTimePos 800", h, 11025, 35280);
	Check("sound loop", "SetLoopTimePosSoundMem( -1 ) return", SetLoopTimePosSoundMem(-1, h), 0);
	CheckLoopArea("after SetLoopTimePos -1", h, 0, 35280);
	Check("sound loop", "SetLoopSamplePosSoundMem( invalid handle )", SetLoopSamplePosSoundMem(0, -1), -1);
	DeleteSoundMem(h);
}


// 7. 再生が終わったら自動で削除( ProcessMessage の中で削除される )
static void CheckPlayFinishDelete()
{
	// 再生していない音：フラグを立てると、ProcessMessage で削除される
	int h = NewSound();
	if (h == -1) { Check("sound load", "LoadSoundMem( valid handle = 1 )", 0, 1); return; }
	Check("sound delete", "SetPlayFinishDeleteSoundMem( 1 ) return", SetPlayFinishDeleteSoundMem(1, h), 0);
	Check("sound delete", "SetPlayFinishDeleteSoundMem( 1 ) again", SetPlayFinishDeleteSoundMem(1, h), 0);
	ProcessMessage();
	Check("sound delete", "stopped sound: handle after ProcessMessage", CheckSoundMem(h), -1);

	// 再生中の音：再生中は削除されず、止めると削除される
	h = NewSound();
	SetPlayFinishDeleteSoundMem(1, h);
	PlaySoundMem(h, DX_PLAYTYPE_LOOP);
	ProcessMessage();
	Check("sound delete", "playing sound: handle after ProcessMessage", CheckSoundMem(h), 1);
	StopSoundMem(h);
	ProcessMessage();
	Check("sound delete", "after stop: handle after ProcessMessage", CheckSoundMem(h), -1);

	// フラグを戻すと、削除されない
	h = NewSound();
	SetPlayFinishDeleteSoundMem(1, h);
	Check("sound delete", "SetPlayFinishDeleteSoundMem( 0 ) return", SetPlayFinishDeleteSoundMem(0, h), 0);
	ProcessMessage();
	Check("sound delete", "flag cleared: handle stays", CheckSoundMem(h), 0);
	DeleteSoundMem(h);
	Check("sound delete", "SetPlayFinishDeleteSoundMem( invalid handle )", SetPlayFinishDeleteSoundMem(1, -1), -1);
}


// 8. 音ファイルの再生( 旧名称も含む )
//   ・音量は、再生用のハンドルが読めないので、戻り値だけを見る
//   ・前の実行で作ったハンドルが残っていても、結果が変わらないように書く
static void CheckSoundFileApi()
{
	Check("sound file", "SetVolumeSound( 255 ) return", SetVolumeSound(255), 0);
	Check("sound file", "SetVolumeSoundFile( 255 ) return", SetVolumeSoundFile(255), 0);

	Check("sound file", "PlaySound( loop ) return", PlaySound(TEST_WAV, DX_PLAYTYPE_LOOP), 0);
	Check("sound file", "CheckSound after PlaySound", CheckSound(), 1);
	Check("sound file", "SetVolumeSound( 128 ) return", SetVolumeSound(128), 0);
	Check("sound file", "SetVolumeSoundFile( 64 ) return", SetVolumeSoundFile(64), 0);
	Check("sound file", "StopSound return", StopSound(), 0);
	Check("sound file", "CheckSound after StopSound", CheckSound(), 0);

	Check("sound file", "PlaySoundDX( loop ) return", PlaySoundDX(TEST_WAV, DX_PLAYTYPE_LOOP), 0);
	Check("sound file", "CheckSound after PlaySoundDX", CheckSound(), 1);
	Check("sound file", "CheckSoundFile after PlaySoundDX", CheckSoundFile(), 1);
	Check("sound file", "StopSoundFile return", StopSoundFile(), 0);
	Check("sound file", "CheckSoundFile after StopSoundFile", CheckSoundFile(), 0);

	Check("sound file", "PlaySound( not found ) return", PlaySound("main4_not_found.wav", DX_PLAYTYPE_LOOP), -1);
}


// 9. 読みこみ( LoadSoundMemBase、LoadSoundMemToBufNumSitei、LoadBGM )
//   ・ハンドルが作れて、音の長さが合うことを見る( 同時再生数は、外から読めないので見ない )
static void CheckLoadApi()
{
	int h = LoadSoundMemBase(TEST_WAV, 2);
	Check("sound loadapi", "LoadSoundMemBase( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1)
	{
		Check("sound loadapi", "LoadSoundMemBase: total sample", GetSoundTotalSample(h), TEST_FRAMES);
		DeleteSoundMem(h);
	}

	h = LoadSoundMemToBufNumSitei(TEST_WAV, 5);
	Check("sound loadapi", "LoadSoundMemToBufNumSitei( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1)
	{
		Check("sound loadapi", "LoadSoundMemToBufNumSitei: total sample", GetSoundTotalSample(h), TEST_FRAMES);
		DeleteSoundMem(h);
	}

	h = LoadBGM(TEST_WAV);
	Check("sound loadapi", "LoadBGM( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1)
	{
		Check("sound loadapi", "LoadBGM: total sample", GetSoundTotalSample(h), TEST_FRAMES);
		DeleteSoundMem(h);
	}

	Check("sound loadapi", "LoadSoundMemBase( not found )", LoadSoundMemBase("main4_not_found.wav", 1), -1);
	Check("sound loadapi", "LoadSoundMemToBufNumSitei( not found )", LoadSoundMemToBufNumSitei("main4_not_found.wav", 1), -1);
	Check("sound loadapi", "LoadBGM( not found )", LoadBGM("main4_not_found.wav"), -1);
}


// ストリーム再生の確認（ファイルを順に読んで再生する）
static void CheckStreamApi()
{
	// AddSoundData と AddStreamSoundMemToFile
	int h = AddSoundData();
	Check("sound stream", "AddSoundData( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	Check("sound stream", "AddStreamSoundMemToFile( 1st ) return", AddStreamSoundMemToFile(TEST_WAV, 0, h, 0), 0);
	Check("sound stream", "GetSoundTotalSample after 1 file", GetSoundTotalSample(h), TEST_FRAMES);
	Check("sound stream", "AddStreamSoundMemToFile( 2nd ) return", AddStreamSoundMemToFile(TEST_WAV, -1, h, 0), 0);
	Check("sound stream", "GetSoundTotalSample after 2 files", GetSoundTotalSample(h), TEST_FRAMES * 2);
	Check("sound stream", "AddStreamSoundMemToFile( not found )", AddStreamSoundMemToFile("main4_not_found.wav", 0, h, 0), -1);
	Check("sound stream", "AddStreamSoundMemToFile( invalid handle )", AddStreamSoundMemToFile(TEST_WAV, 0, -1, 0), -1);
	Check("sound stream", "SetupStreamSoundMem return", SetupStreamSoundMem(h), 0);

	// 普通に読みこんだハンドルには足せない
	const int normal = LoadSoundMem(TEST_WAV, 1);
	Check("sound stream", "AddStreamSoundMemToFile( normal handle )", AddStreamSoundMemToFile(TEST_WAV, 0, normal, 0), -1);
	DeleteSoundMem(normal);

	// 再生・確認・停止
	Check("sound stream", "CheckStreamSoundMem( default )", CheckStreamSoundMem(h), 0);
	Check("sound stream", "GetStreamSoundCurrentPosition( default )", GetStreamSoundCurrentPosition(h), 0);
	Check("sound stream", "PlayStreamSoundMem( loop ) return", PlayStreamSoundMem(h, DX_PLAYTYPE_LOOP), 0);
	Check("sound stream", "CheckStreamSoundMem after Play", CheckStreamSoundMem(h), 1);
	Check("sound stream", "CheckSoundMem after Play ( same )", CheckSoundMem(h), 1);
	Check("sound stream", "PlayStreamSoundMem( playing, no top ) return", PlayStreamSoundMem(h, DX_PLAYTYPE_LOOP, FALSE), -1);
	Check("sound stream", "StopStreamSoundMem( next loop end ) return", StopStreamSoundMem(h, TRUE), 0);
	Check("sound stream", "CheckStreamSoundMem after next loop end", CheckStreamSoundMem(h), 1);
	Check("sound stream", "StopStreamSoundMem return", StopStreamSoundMem(h, FALSE), 0);
	Check("sound stream", "CheckStreamSoundMem after Stop", CheckStreamSoundMem(h), 0);
	Check("sound stream", "PlaySoundMem( stream handle ) return", PlaySoundMem(h, DX_PLAYTYPE_BACK), 0);
	Check("sound stream", "CheckSoundMem after PlaySoundMem", CheckSoundMem(h), 1);
	Check("sound stream", "StopSoundMem( stream handle ) return", StopSoundMem(h, FALSE), 0);
	Check("sound stream", "CheckSoundMem after StopSoundMem", CheckSoundMem(h), 0);
	Check("sound stream", "ProcessStreamSoundMem return", ProcessStreamSoundMem(h), 0);
	Check("sound stream", "ProcessStreamSoundMemAll return", ProcessStreamSoundMemAll(), 0);
	Check("sound stream", "DuplicateSoundMem( stream handle )", DuplicateSoundMem(h, 1), -1);
	DeleteSoundMem(h);

	// 位置（ファイルが 1 つのハンドル）
	h = AddSoundData();
	AddStreamSoundMemToFile(TEST_WAV, 0, h, 0);
	Check("sound stream", "SetStreamSoundCurrentPosition( 4000 ) return", SetStreamSoundCurrentPosition(4000, h), 0);
	Check("sound stream", "GetStreamSoundCurrentPosition ( byte )", GetStreamSoundCurrentPosition(h), 4000);
	Check("sound stream", "GetSoundCurrentPosition ( same )", GetSoundCurrentPosition(h), 4000);
	Check("sound stream", "SetStreamSoundCurrentTime( 500 ) return", SetStreamSoundCurrentTime(500, h), 0);
	Check("sound stream", "GetStreamSoundCurrentTime ( ms )", GetStreamSoundCurrentTime(h), 500);
	Check("sound stream", "GetSoundCurrentTime ( same )", GetSoundCurrentTime(h), 500);
	Check("sound stream", "SetStreamSoundCurrentPosition( over total ) return", SetStreamSoundCurrentPosition((long long)(TEST_FRAMES + 1) * TEST_BLOCK, h), -1);
	Check("sound stream", "SetStreamSoundCurrentPosition( invalid handle )", SetStreamSoundCurrentPosition(0, -1), -1);
	DeleteSoundMem(h);

	// ファイルが 2 つのハンドルは、位置を設定できない（本家と同じ）
	h = AddSoundData();
	AddStreamSoundMemToFile(TEST_WAV, 0, h, 0);
	AddStreamSoundMemToFile(TEST_WAV, -1, h, 0);
	Check("sound stream", "SetStreamSoundCurrentPosition( 2 files ) return", SetStreamSoundCurrentPosition(4000, h), -1);
	DeleteSoundMem(h);

	// LoadSoundMem2
	h = LoadSoundMem2(TEST_WAV, TEST_WAV);
	Check("sound stream", "LoadSoundMem2( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1)
	{
		Check("sound stream", "LoadSoundMem2: total sample", GetSoundTotalSample(h), TEST_FRAMES * 2);
		Check("sound stream", "LoadSoundMem2: PlayStreamSoundMem return", PlayStreamSoundMem(h, DX_PLAYTYPE_BACK), 0);
		Check("sound stream", "LoadSoundMem2: CheckStreamSoundMem", CheckStreamSoundMem(h), 1);
		StopStreamSoundMem(h, FALSE);
		DeleteSoundMem(h);
	}
	Check("sound stream", "LoadSoundMem2( 1st not found )", LoadSoundMem2("main4_not_found.wav", TEST_WAV), -1);
	Check("sound stream", "LoadSoundMem2( 2nd not found )", LoadSoundMem2(TEST_WAV, "main4_not_found.wav"), -1);

	// 無効なハンドル
	Check("sound stream", "CheckStreamSoundMem( invalid handle )", CheckStreamSoundMem(-1), -1);
	Check("sound stream", "PlayStreamSoundMem( invalid handle )", PlayStreamSoundMem(-1), -1);
	Check("sound stream", "StopStreamSoundMem( invalid handle )", StopStreamSoundMem(-1), -1);
	Check("sound stream", "GetStreamSoundCurrentPosition( invalid handle )", GetStreamSoundCurrentPosition(-1), -1);
	Check("sound stream", "GetStreamSoundCurrentTime( invalid handle )", GetStreamSoundCurrentTime(-1), -1);
}


// 10. 文字列の長さを渡す版（WithStrLen）
//   ・長さ分だけが使われること（後ろに文字が続いていても、長さで切る）、長さが足りなければ失敗、NULL は -1
static void CheckStrLenApi()
{
	const size_t len = std::strlen(TEST_WAV);
	const std::string longer = std::string(TEST_WAV) + "XXXX";     // 後ろに余分な文字が続く

	int h = LoadSoundMemBaseWithStrLen(longer.c_str(), len, 2);
	Check("sound strlen", "LoadSoundMemBaseWithStrLen( cut by length )", h != -1 ? 1 : 0, 1);
	if (h != -1)
	{
		Check("sound strlen", "LoadSoundMemBaseWithStrLen: total sample", GetSoundTotalSample(h), TEST_FRAMES);
		DeleteSoundMem(h);
	}
	Check("sound strlen", "LoadSoundMemBaseWithStrLen( too short )", LoadSoundMemBaseWithStrLen(TEST_WAV, len - 1, 2), -1);
	Check("sound strlen", "LoadSoundMemBaseWithStrLen( NULL )", LoadSoundMemBaseWithStrLen(nullptr, 0, 2), -1);

	h = LoadSoundMemWithStrLen(longer.c_str(), len);
	Check("sound strlen", "LoadSoundMemWithStrLen( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1) DeleteSoundMem(h);
	Check("sound strlen", "LoadSoundMemWithStrLen( NULL )", LoadSoundMemWithStrLen(nullptr, 0), -1);

	h = LoadSoundMemToBufNumSiteiWithStrLen(longer.c_str(), len, 4);
	Check("sound strlen", "LoadSoundMemToBufNumSiteiWithStrLen( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1) DeleteSoundMem(h);
	Check("sound strlen", "LoadSoundMemToBufNumSiteiWithStrLen( NULL )", LoadSoundMemToBufNumSiteiWithStrLen(nullptr, 0, 4), -1);

	h = LoadBGMWithStrLen(longer.c_str(), len);
	Check("sound strlen", "LoadBGMWithStrLen( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1) DeleteSoundMem(h);
	Check("sound strlen", "LoadBGMWithStrLen( NULL )", LoadBGMWithStrLen(nullptr, 0), -1);

	h = LoadSoundMem2WithStrLen(longer.c_str(), len, longer.c_str(), len);
	Check("sound strlen", "LoadSoundMem2WithStrLen( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	if (h != -1)
	{
		Check("sound strlen", "LoadSoundMem2WithStrLen: total sample", GetSoundTotalSample(h), TEST_FRAMES * 2);
		DeleteSoundMem(h);
	}
	Check("sound strlen", "LoadSoundMem2WithStrLen( 1st NULL )", LoadSoundMem2WithStrLen(nullptr, 0, TEST_WAV, len), -1);
	Check("sound strlen", "LoadSoundMem2WithStrLen( 2nd NULL )", LoadSoundMem2WithStrLen(TEST_WAV, len, nullptr, 0), -1);

	h = AddSoundData();
	Check("sound strlen", "AddStreamSoundMemToFileWithStrLen return", AddStreamSoundMemToFileWithStrLen(longer.c_str(), len, 0, h, 0), 0);
	Check("sound strlen", "AddStreamSoundMemToFileWithStrLen: total sample", GetSoundTotalSample(h), TEST_FRAMES);
	Check("sound strlen", "AddStreamSoundMemToFileWithStrLen( NULL )", AddStreamSoundMemToFileWithStrLen(nullptr, 0, 0, h, 0), -1);
	DeleteSoundMem(h);

	Check("sound strlen", "PlaySoundFileWithStrLen return", PlaySoundFileWithStrLen(longer.c_str(), len, DX_PLAYTYPE_LOOP), 0);
	Check("sound strlen", "CheckSoundFile after PlaySoundFileWithStrLen", CheckSoundFile(), 1);
	StopSoundFile();
	Check("sound strlen", "PlaySoundWithStrLen return", PlaySoundWithStrLen(longer.c_str(), len, DX_PLAYTYPE_LOOP), 0);
	StopSoundFile();
	Check("sound strlen", "PlaySoundDXWithStrLen return", PlaySoundDXWithStrLen(longer.c_str(), len, DX_PLAYTYPE_LOOP), 0);
	StopSoundFile();
	Check("sound strlen", "PlaySoundFileWithStrLen( too short )", PlaySoundFileWithStrLen(TEST_WAV, len - 1, DX_PLAYTYPE_LOOP), -1);
	Check("sound strlen", "PlaySoundFileWithStrLen( NULL )", PlaySoundFileWithStrLen(nullptr, 0, DX_PLAYTYPE_LOOP), -1);
	Check("sound strlen", "PlaySoundWithStrLen( NULL )", PlaySoundWithStrLen(nullptr, 0, DX_PLAYTYPE_LOOP), -1);
	Check("sound strlen", "PlaySoundDXWithStrLen( NULL )", PlaySoundDXWithStrLen(nullptr, 0, DX_PLAYTYPE_LOOP), -1);
}


// 11. Ogg のコメント情報（Ogg Vorbis のみ）
//   ・失敗する場合を、数値で確認する（確認用の Ogg は作れないので、main4_test.ogg があるときだけ、中身を表示する）
//   ・WAV は、開けるが Ogg ではない（GetOggComment は 0 でバッファが空、GetOggCommentNum は -1）
static void CheckOggCommentApi()
{
	const size_t len = std::strlen(TEST_WAV);
	const std::string longer = std::string(TEST_WAV) + "XXXX";
	char name[64];
	char value[64];

	Check("sound ogg", "GetOggCommentNum( not found )", GetOggCommentNum("main4_not_found.ogg"), -1);
	Check("sound ogg", "GetOggCommentNum( NULL )", GetOggCommentNum(nullptr), -1);
	Check("sound ogg", "GetOggCommentNum( not ogg )", GetOggCommentNum(TEST_WAV), -1);

	std::strcpy(name, "x");
	std::strcpy(value, "x");
	Check("sound ogg", "GetOggComment( not found )", GetOggComment("main4_not_found.ogg", 0, name, sizeof(name), value, sizeof(value)), -1);
	Check("sound ogg", "GetOggComment( not ogg ) return", GetOggComment(TEST_WAV, 0, name, sizeof(name), value, sizeof(value)), 0);
	Check("sound ogg", "GetOggComment( not ogg ) name empty", name[0] == '\0' ? 1 : 0, 1);
	Check("sound ogg", "GetOggComment( not ogg ) value empty", value[0] == '\0' ? 1 : 0, 1);
	Check("sound ogg", "GetOggComment( NULL buffers ) return", GetOggComment(TEST_WAV, 0, nullptr, 0, nullptr, 0), 0);

	Check("sound ogg", "GetOggCommentNumWithStrLen( NULL )", GetOggCommentNumWithStrLen(nullptr, 0), -1);
	Check("sound ogg", "GetOggCommentNumWithStrLen( not ogg )", GetOggCommentNumWithStrLen(longer.c_str(), len), -1);
	Check("sound ogg", "GetOggCommentWithStrLen( cut by length )", GetOggCommentWithStrLen(longer.c_str(), len, 0, name, sizeof(name), value, sizeof(value)), 0);
	Check("sound ogg", "GetOggCommentWithStrLen( too short )", GetOggCommentWithStrLen(TEST_WAV, len - 1, 0, name, sizeof(name), value, sizeof(value)), -1);
	Check("sound ogg", "GetOggCommentWithStrLen( NULL )", GetOggCommentWithStrLen(nullptr, 0, 0, name, sizeof(name), value, sizeof(value)), -1);

	// main4_test.ogg があるときだけ、中身を表示する（数値は確認しない。目で見る）
	const int num = GetOggCommentNum("main4_test.ogg");
	if (num >= 0)
	{
		printf("sound ogg: main4_test.ogg comment num = %d\n", num);
		for (int i = 0; i < num; i++)
		{
			if (GetOggComment("main4_test.ogg", i, name, sizeof(name), value, sizeof(value)) == 0)
			{
				printf("sound ogg: [%d] %s = %s\n", i, name, value);
			}
		}
		Check("sound ogg", "GetOggComment( index out of range ) value empty", GetOggComment("main4_test.ogg", num, name, sizeof(name), value, sizeof(value)) == 0 && value[0] == '\0' ? 1 : 0, 1);
	}
}


// 12. ビープ音（SetBeepFrequency / PlayBeep / StopBeep）
//   ・戻り値だけを確認する（実際に鳴るかは、耳で確かめる）
static void CheckBeepApi()
{
	Check("sound beep", "StopBeep( not playing )", StopBeep(), 0);
	Check("sound beep", "SetBeepFrequency( 0 )", SetBeepFrequency(0), -1);
	Check("sound beep", "SetBeepFrequency( -1 )", SetBeepFrequency(-1), -1);
	Check("sound beep", "SetBeepFrequency( 22051 )", SetBeepFrequency(22051), -1);
	Check("sound beep", "SetBeepFrequency( 22050 )", SetBeepFrequency(22050), 0);
	Check("sound beep", "SetBeepFrequency( 1500 )", SetBeepFrequency(1500), 0);
	Check("sound beep", "SetBeepFrequency( 1500 again )", SetBeepFrequency(1500), 0);
	Check("sound beep", "PlayBeep", PlayBeep(), 0);
	Check("sound beep", "PlayBeep( already playing )", PlayBeep(), 0);
	Check("sound beep", "SetBeepFrequency( 880, while playing )", SetBeepFrequency(880), 0);
	Check("sound beep", "StopBeep", StopBeep(), 0);
	Check("sound beep", "StopBeep( already stopped )", StopBeep(), 0);
	Check("sound beep", "PlayBeep( again after stop )", PlayBeep(), 0);
	Check("sound beep", "StopBeep( after replay )", StopBeep(), 0);
}

// 13. MIDI・音楽再生（LoadMusicMem / PlayMusicMem / PlayMusic など）
//   ・確認用の MIDI（ドミソ、1.5 秒）を、確認の中で作る
//   ・戻り値だけを確認する（実際に鳴るかは、耳で確かめる。Windows 以外は soundfont.sf2 が要る）
//   ・DX_PLAYTYPE_NORMAL は、終わるまで戻らないので、確認しない
static const char* TEST_MID = "main4_test.mid";

static bool WriteTestMid()
{
	unsigned char track[64];
	int n = 0;
	const unsigned char head[] = { 0x00, 0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20, 0x00, 0xC0, 0x00 };    // テンポ 120、音色 0
	for (unsigned char b : head) track[n++] = b;
	const unsigned char keys[3] = { 60, 64, 67 };
	for (unsigned char k : keys)
	{
		track[n++] = 0x00; track[n++] = 0x90; track[n++] = k; track[n++] = 0x64;    // ノートオン
		track[n++] = 0x83; track[n++] = 0x60; track[n++] = 0x80; track[n++] = k; track[n++] = 0x40;    // 480 ティック後にノートオフ
	}
	track[n++] = 0x00; track[n++] = 0xFF; track[n++] = 0x2F; track[n++] = 0x00;     // 終わり

	FILE* fp = fopen(TEST_MID, "wb");
	if (fp == nullptr) return false;
	const unsigned char header[] = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0 };
	fwrite(header, 1, sizeof(header), fp);
	fwrite("MTrk", 1, 4, fp);
	unsigned char len[4] = { 0, 0, 0, (unsigned char)n };
	fwrite(len, 1, 4, fp);
	fwrite(track, 1, (size_t)n, fp);
	fclose(fp);
	return true;
}

static void CheckMusicApi()
{
	if (!WriteTestMid())
	{
		Check("sound music", "write test mid", 0, 1);
		return;
	}

	// ハンドルを作る
	int h = LoadMusicMem(TEST_MID);
	Check("sound music", "LoadMusicMem( valid handle = 1 )", h != -1 ? 1 : 0, 1);
	Check("sound music", "LoadMusicMem( not found )", LoadMusicMem("main4_not_found.mid"), -1);
	Check("sound music", "LoadMusicMem( NULL )", LoadMusicMem(nullptr), -1);
	const std::string longer = std::string(TEST_MID) + "xxx";
	const size_t len = std::strlen(TEST_MID);
	const int h2 = LoadMusicMemWithStrLen(longer.c_str(), len);
	Check("sound music", "LoadMusicMemWithStrLen( cut by length )", h2 != -1 ? 1 : 0, 1);
	Check("sound music", "LoadMusicMemWithStrLen( too short )", LoadMusicMemWithStrLen(TEST_MID, len - 1), -1);
	Check("sound music", "LoadMusicMemWithStrLen( NULL )", LoadMusicMemWithStrLen(nullptr, 0), -1);
	Check("sound music", "DeleteMusicMem( 2nd )", DeleteMusicMem(h2), 0);

	// 演奏
	Check("sound music", "CheckMusicMem( before play )", CheckMusicMem(h), 0);
	Check("sound music", "PlayMusicMem( back ) return", PlayMusicMem(h, DX_PLAYTYPE_BACK), 0);
	Check("sound music", "CheckMusicMem after play", CheckMusicMem(h), 1);
	// 本家（MCI）は GetMusicPosition を呼ぶため、既定のハンドル以外（PlayMusicMem）では -1 になる
	Check("sound music", "GetMusicMemPosition( PlayMusicMem, not default )", GetMusicMemPosition(h), -1);
	Check("sound music", "SetVolumeMusicMem( 128 ) return", SetVolumeMusicMem(128, h), 0);
	Check("sound music", "ProcessMusicMem return", ProcessMusicMem(), 0);
	Check("sound music", "StopMusicMem return", StopMusicMem(h), 0);
	Check("sound music", "CheckMusicMem after stop", CheckMusicMem(h), 0);
	Check("sound music", "PlayMusicMem( loop ) return", PlayMusicMem(h, DX_PLAYTYPE_LOOP), 0);
	Check("sound music", "CheckMusicMem after loop play", CheckMusicMem(h), 1);
	Check("sound music", "StopMusicMem( after loop ) return", StopMusicMem(h), 0);
	Check("sound music", "SetVolumeMusicMem( 255 ) return", SetVolumeMusicMem(255, h), 0);

	// 無効なハンドル
	Check("sound music", "PlayMusicMem( invalid handle )", PlayMusicMem(-1, DX_PLAYTYPE_BACK), -1);
	Check("sound music", "StopMusicMem( invalid handle )", StopMusicMem(-1), -1);
	Check("sound music", "CheckMusicMem( invalid handle )", CheckMusicMem(-1), -1);
	Check("sound music", "SetVolumeMusicMem( invalid handle )", SetVolumeMusicMem(128, -1), -1);
	Check("sound music", "GetMusicMemPosition( invalid handle )", GetMusicMemPosition(-1), -1);
	Check("sound music", "DeleteMusicMem( invalid handle )", DeleteMusicMem(-1), -1);

	// ファイル名で演奏（既定のハンドル）
	Check("sound music", "CheckMusic( before play )", CheckMusic(), 0);
	Check("sound music", "StopMusic( not playing )", StopMusic(), 0);
	Check("sound music", "GetMusicPosition( not playing )", GetMusicPosition(), -1);
	Check("sound music", "PlayMusic( back ) return", PlayMusic(TEST_MID, DX_PLAYTYPE_BACK), 0);
	Check("sound music", "CheckMusic after PlayMusic", CheckMusic(), 1);
	Check("sound music", "GetMusicPosition( >= 0 )", GetMusicPosition() >= 0 ? 1 : 0, 1);
	Check("sound music", "SetVolumeMusic( 100 ) return", SetVolumeMusic(100), 0);
	Check("sound music", "StopMusic return", StopMusic(), 0);
	Check("sound music", "CheckMusic after StopMusic", CheckMusic(), 0);
	Check("sound music", "PlayMusicWithStrLen( cut by length )", PlayMusicWithStrLen(longer.c_str(), len, DX_PLAYTYPE_BACK), 0);
	Check("sound music", "StopMusic( after WithStrLen )", StopMusic(), 0);
	Check("sound music", "PlayMusicWithStrLen( NULL )", PlayMusicWithStrLen(nullptr, 0, DX_PLAYTYPE_BACK), -1);
	Check("sound music", "PlayMusic( not found )", PlayMusic("main4_not_found.mid", DX_PLAYTYPE_BACK), -1);
	Check("sound music", "PlayMusic( NULL )", PlayMusic(nullptr, DX_PLAYTYPE_BACK), -1);

	// MIDI ではないファイル（WAV）は、音声として再生される
	Check("sound music", "PlayMusic( wav, not midi ) return", PlayMusic(TEST_WAV, DX_PLAYTYPE_BACK), 0);
	Check("sound music", "CheckMusic after PlayMusic( wav )", CheckMusic(), 1);
	Check("sound music", "StopMusic( wav ) return", StopMusic(), 0);
	Check("sound music", "CheckMusic after StopMusic( wav )", CheckMusic(), 0);

	// 削除
	Check("sound music", "DeleteMusicMem return", DeleteMusicMem(h), 0);
	Check("sound music", "CheckMusicMem after delete", CheckMusicMem(h), -1);
	const int h3 = LoadMusicMem(TEST_MID);
	Check("sound music", "InitMusicMem return", InitMusicMem(), 0);
	Check("sound music", "CheckMusicMem after InitMusicMem", CheckMusicMem(h3), -1);

	// 演奏形態（SelectMidiMode）。形態が変わると、サウンド全体が作り直され、ハンドルはすべて消える
	Check("sound midimode", "SelectMidiMode( -1 )", SelectMidiMode(-1), -1);
	Check("sound midimode", "SelectMidiMode( NUM )", SelectMidiMode(DX_MIDIMODE_NUM), -1);
	Check("sound midimode", "SelectMidiMode( same = MCI )", SelectMidiMode(DX_MIDIMODE_MCI), 0);
	const int hm = LoadMusicMem(TEST_MID);
	Check("sound midimode", "LoadMusicMem( before change )", hm != -1 ? 1 : 0, 1);
	Check("sound midimode", "SelectMidiMode( DIRECT_MUSIC_NORMAL )", SelectMidiMode(DX_MIDIMODE_DIRECT_MUSIC_NORMAL), 0);
	// DirectMusic が作れない環境( Windows 10 以降など )では、本家と同じく MCI に戻る。その場合、次の「同じ形態」の確認はできない
	const bool dmActive = g_MidiSoundMode == DX_MIDIMODE_DIRECT_MUSIC_NORMAL;
	Check("sound midimode", "CheckMusicMem( handle deleted by change )", CheckMusicMem(hm), -1);
	const int hd = LoadMusicMem(TEST_MID);
	Check("sound midimode", "LoadMusicMem( after change )", hd != -1 ? 1 : 0, 1);
	Check("sound midimode", "PlayMusicMem( after change ) return", PlayMusicMem(hd, DX_PLAYTYPE_BACK), 0);
	Check("sound midimode", "CheckMusicMem after play", CheckMusicMem(hd), 1);
	Check("sound midimode", "SetVolumeMusicMem( 128 ) return", SetVolumeMusicMem(128, hd), 0);
	Check("sound midimode", "StopMusicMem return", StopMusicMem(hd), 0);
	Check("sound midimode", "CheckMusicMem after stop", CheckMusicMem(hd), 0);
	Check("sound midimode", "SelectMidiMode( same = DIRECT_MUSIC_NORMAL )", SelectMidiMode(DX_MIDIMODE_DIRECT_MUSIC_NORMAL), 0);
	if (dmActive) Check("sound midimode", "CheckMusicMem( same mode: handle stays )", CheckMusicMem(hd), 0);
	else printf("sound midimode: CheckMusicMem( same mode: handle stays ) skipped ( DirectMusic unavailable, fell back to MCI )\n");
	Check("sound midimode", "SelectMidiMode( back to MCI )", SelectMidiMode(DX_MIDIMODE_MCI), 0);
	Check("sound midimode", "CheckMusicMem( handle deleted by change back )", CheckMusicMem(hd), -1);
	const int hb = LoadMusicMem(TEST_MID);
	Check("sound midimode", "LoadMusicMem( after change back )", hb != -1 ? 1 : 0, 1);
	std::remove(TEST_MID);
}

int main()
{
	SetGraphMode(1280, 720, 32);
	ChangeWindowMode(TRUE);  // 確認用はウインドウで実行する
	SetAlwaysRunFlag(TRUE);  // コンソールを選んでも止まらないようにする
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	char prevKeys[256];
	char nowKeys[256];
	std::memset(prevKeys, 0, sizeof(prevKeys));
	int frame = 0;
	bool listening = false;     // M キーで MIDI を鳴らしている間は true( 耳で確かめる用 )
	while (ProcessMessage() == 0)
	{
		GetHitKeyStateAll(nowKeys);
		if (nowKeys[KEY_INPUT_ESCAPE]) break;
		const bool run = frame == 2 || (nowKeys[KEY_INPUT_W] && !prevKeys[KEY_INPUT_W]);
		if (nowKeys[KEY_INPUT_M] && !prevKeys[KEY_INPUT_M])
		{
			// M キー：MIDI を鳴らし続ける / 止める( 耳で確かめる。数値の確認とは別 )
			if (!listening)
			{
				const bool written = WriteTestMid();
				const int r = written ? PlayMusic(TEST_MID, DX_PLAYTYPE_LOOP) : -1;
				printf("listen: PlayMusic( loop ) = %d ( 0 なら鳴らしている。もう一度 M で止める )\n", r);
				listening = r == 0;
			}
			else
			{
				printf("listen: StopMusic = %d\n", StopMusic());
				std::remove(TEST_MID);
				listening = false;
			}
		}
		std::memcpy(prevKeys, nowKeys, sizeof(prevKeys));

		ClearDrawScreen();
		if (run)
		{
			if (listening)
			{
				StopMusic();
				std::remove(TEST_MID);
				listening = false;
			}
			g_NgCount = 0;
			if (!WriteTestWav())
			{
				Check("sound load", "write test wav", 0, 1);
			}
			else
			{
				CheckVolumePan();
				CheckOldVolumeCalc();
				CheckChannelVolume();
				CheckNextPlay();
				CheckFrequency();
				CheckPosition();
				CheckLoop();
				CheckPlayFinishDelete();
				CheckSoundFileApi();
				CheckLoadApi();
				CheckStreamApi();
				CheckStrLenApi();
				CheckOggCommentApi();
				CheckBeepApi();
				CheckMusicApi();
				std::remove(TEST_WAV);
			}
			printf("sound summary: NG count = %d (expected 0)\n", g_NgCount);
			printf("===== COMPLETE (main4) =====\n");
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}



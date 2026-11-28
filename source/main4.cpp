// ================================================================================================
// DX12Lib の確認用プログラム( サウンド：音量・パン・周波数・再生位置・ループ・自動削除・音ファイル・読みこみの確認 )
//   起動して 3 フレーム目に、確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
//   使う音は、確認の中で作る短い WAV( 16bit、ステレオ、44100Hz、1 秒 )。行末の「(expected ...)」と合わない行には「<-- NG」が付く。
//   確認するのは数値だけ( 実際に鳴るかどうかは、耳で確かめる )。
// ================================================================================================
#include "dx12lib.h"
#include <cmath>
#include <cstdio>
#include <cstring>


static const char* TEST_WAV = "main4_test.wav";
static const int TEST_RATE = 44100;     // 周波数( Hz )
static const int TEST_FRAMES = 44100;   // 長さ( サンプル。1 秒 )
static const int TEST_BLOCK = 4;        // 1 サンプルのバイト数( ステレオ、16bit )
static int g_NgCount = 0;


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


int main()
{
	SetGraphMode(1280, 720, 32);
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	char prevKeys[256];
	char nowKeys[256];
	std::memset(prevKeys, 0, sizeof(prevKeys));
	int frame = 0;
	while (ProcessMessage() == 0)
	{
		GetHitKeyStateAll(nowKeys);
		if (nowKeys[KEY_INPUT_ESCAPE]) break;
		const bool run = frame == 2 || (nowKeys[KEY_INPUT_W] && !prevKeys[KEY_INPUT_W]);
		std::memcpy(prevKeys, nowKeys, sizeof(prevKeys));

		ClearDrawScreen();
		if (run)
		{
			g_NgCount = 0;
			if (!WriteTestWav())
			{
				Check("sound load", "write test wav", 0, 1);
			}
			else
			{
				CheckVolumePan();
				CheckChannelVolume();
				CheckNextPlay();
				CheckFrequency();
				CheckPosition();
				CheckLoop();
				CheckPlayFinishDelete();
				CheckSoundFileApi();
				CheckLoadApi();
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

#ifdef _WIN32

#include "sound.h"
#include "sound_internal.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <cstring>

// ------------------------------------------------------------------------------------------------
// ＭＩＤＩ演奏の環境依存処理（Windows）
//   MCI の部分（DX_MIDIMODE_MCI）は、Mci_... の名前の関数。ファイルの最後の MusicPF_... が、演奏形態
//   （g_MidiSoundMode）を見て、MCI と DirectMusic（sound_midi_dm.cpp）を呼び分ける（本家の switch( SoundMode )）。
//   MCI の部分は、本家の既定の再生形式を写している。
//   MIDI を一時ファイルに書き出し、MCI の "sequencer" で開いて、MIDI マッパー（MSGS）で鳴らす。
//   本家は、演奏が終わったときに MCI から届くメッセージ（MM_MCINOTIFY）で、ループの再開や後始末をする。
//   ここでは、ウィンドウにメッセージを受けさせる代わりに、演奏状態を問い合わせて（ポーリング）、同じ処理をする。
//   問い合わせは、ProcessMessage の中（ProcessMusicMem）と、CheckMusicMem のときに行う。
// ------------------------------------------------------------------------------------------------

static MCIDEVICEID g_MciDeviceID = 0;           // 本家の MidiSystemData.PF.MidiDeviceID
static int g_MciOpened = 0;                     // MCI を開いているか
static wchar_t g_MciFileName[MAX_PATH + 1];     // 一時ファイル（本家の MidiSystemData.FileName）
static DWORD g_MciStartTick = 0;                // 演奏（またはループ）を始めた時刻
static const DWORD MCI_POLL_DELAY_MS = 100;     // 始めてから、この時間は、終わったかの確認をしない（始まる前に停止と誤認しないため）

// 一時ファイルを消す
static void Mci_DeleteTempFile()
{
    if (g_MciFileName[0] != L'\0') DeleteFileW(g_MciFileName);
}

// 一時ファイルを作ってデータを書く。成功で 0
static int Mci_CreateTempFile(const void* Data, size_t Size)
{
    wchar_t dir[MAX_PATH + 1];
    const DWORD len = GetTempPathW(MAX_PATH, dir);
    if (len == 0 || len > MAX_PATH) return -1;
    if (GetTempFileNameW(dir, L"DXM", 0, g_MciFileName) == 0)
    {
        g_MciFileName[0] = L'\0';
        return -1;
    }

    HANDLE file = CreateFileW(g_MciFileName, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        Mci_DeleteTempFile();
        g_MciFileName[0] = L'\0';
        return -1;
    }
    DWORD written = 0;
    const BOOL ok = Size == 0 ? TRUE : WriteFile(file, Data, (DWORD)Size, &written, nullptr);
    CloseHandle(file);
    if (ok == FALSE)
    {
        Mci_DeleteTempFile();
        g_MciFileName[0] = L'\0';
        return -1;
    }
    return 0;
}

// 演奏終了時の処理（本家の MidiCallBackProcess）
static void Mci_Finished()
{
    if (g_Midi.LoopFlag == TRUE)
    {
        // ループ指定がある場合再び演奏を開始する
        MCI_PLAY_PARMS play;
        std::memset(&play, 0, sizeof(play));
        play.dwFrom = 0;
        mciSendCommandW(g_MciDeviceID, MCI_PLAY, MCI_FROM, (DWORD_PTR)&play);
        g_MciStartTick = GetTickCount();

        g_Midi.PlayFlag = TRUE;
    }
    else
    {
        // 演奏中だった場合は止める
        if (g_Midi.PlayFlag == TRUE)
        {
            if (g_MciOpened != 0) mciSendCommandW(g_MciDeviceID, MCI_CLOSE, 0, 0);
            g_MciOpened = 0;
            g_Midi.PlayFlag = FALSE;
        }
    }
}

// 演奏が終わっていないか問い合わせて、終わっていたら終了時の処理をする
static void Mci_Poll()
{
    if (g_MciOpened == 0 || g_Midi.PlayFlag != TRUE) return;
    if (GetTickCount() - g_MciStartTick < MCI_POLL_DELAY_MS) return;

    MCI_STATUS_PARMS status;
    std::memset(&status, 0, sizeof(status));
    status.dwItem = MCI_STATUS_MODE;
    if (mciSendCommandW(g_MciDeviceID, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&status) != 0) return;

    if (status.dwReturn != MCI_MODE_PLAY && status.dwReturn != MCI_MODE_SEEK) Mci_Finished();
}

static int Mci_Init()
{
    g_MciDeviceID = 0;
    g_MciOpened = 0;
    g_MciFileName[0] = L'\0';
    return 0;
}

static int Mci_End()
{
    if (g_MciOpened != 0)
    {
        mciSendCommandW(g_MciDeviceID, MCI_CLOSE, 0, 0);
        g_MciOpened = 0;
    }
    Mci_DeleteTempFile();
    g_MciFileName[0] = L'\0';
    return 0;
}

// MCI の場合は、読み込みの時点では何もしない（本家と同じ。MIDI として開けるかは、演奏のときにわかる）
static int Mci_Load(MusicHandleData* Data)
{
    (void)Data;
    return 0;
}

static int Mci_Terminate(MusicHandleData* Data)
{
    (void)Data;
    return 0;
}

// 読み込んだＭＩＤＩデータの演奏を開始する
//   本家は、MIDI として開けなかったときに、メモリ上のデータを音声ファイルとして再生する（メモリイメージ系は廃止のため、こちらは -1）。
//   PlayMusic（ファイル名で演奏）は、-1 のあとで音声ファイルとして再生するので、本家と同じ結果になる
static int Mci_Play(MusicHandleData* Data, int PlayType)
{
    (void)PlayType;

    // 開いたままのものがあれば閉じる
    if (g_MciOpened != 0)
    {
        mciSendCommandW(g_MciDeviceID, MCI_CLOSE, 0, 0);
        g_MciOpened = 0;
    }

    // 以前のテンポラリファイルが残っているかもしれないので、一応削除
    Mci_DeleteTempFile();

    // テンポラリファイルにデータを書き込む
    if (Mci_CreateTempFile(Data->DataImage, Data->DataSize) != 0) return -1;

    // ＭＣＩのオープン
    MCI_OPEN_PARMSW open;
    std::memset(&open, 0, sizeof(open));
    open.lpstrElementName = g_MciFileName;
    open.lpstrDeviceType = L"sequencer";
    if (mciSendCommandW(0, MCI_OPEN, MCI_OPEN_TYPE | MCI_OPEN_ELEMENT, (DWORD_PTR)&open) != 0)
    {
        // MIDI として開けなかった
        Mci_DeleteTempFile();
        return -1;
    }
    g_MciDeviceID = open.wDeviceID;
    g_MciOpened = 1;

    // ＭＩＤＩマッパーか判定
    MCI_STATUS_PARMS status;
    std::memset(&status, 0, sizeof(status));
    status.dwItem = MCI_SEQ_STATUS_PORT;
    if (mciSendCommandW(g_MciDeviceID, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&status) != 0 ||
        LOWORD(status.dwReturn) != LOWORD(MIDI_MAPPER))
    {
        mciSendCommandW(g_MciDeviceID, MCI_CLOSE, 0, 0);
        g_MciOpened = 0;
        Mci_DeleteTempFile();
        return -1;
    }

    // 演奏開始（終わったことは、Mci_Poll で調べる）
    MCI_PLAY_PARMS play;
    std::memset(&play, 0, sizeof(play));
    if (mciSendCommandW(g_MciDeviceID, MCI_PLAY, 0, (DWORD_PTR)&play) != 0)
    {
        mciSendCommandW(g_MciDeviceID, MCI_CLOSE, 0, 0);
        g_MciOpened = 0;
        Mci_DeleteTempFile();
        return -1;
    }
    g_MciStartTick = GetTickCount();

    // テンポラリファイルから再生していることを示すフラグを立てる
    g_Midi.MemImagePlayFlag = TRUE;
    (void)Data;
    return 0;
}

// ＭＩＤＩデータの演奏を停止する
static int Mci_Stop(MusicHandleData* Data)
{
    (void)Data;

    // 演奏終了関数を呼ぶ（このときループフラグは倒れているので、演奏中なら閉じる）
    Mci_Finished();

    // テンポラリファイルから再生されていた場合は削除する
    if (g_Midi.MemImagePlayFlag == TRUE)
    {
        Mci_DeleteTempFile();
        g_Midi.MemImagePlayFlag = FALSE;
    }
    return 0;
}

// ＭＩＤＩデータが演奏中かどうかを取得する( TRUE:演奏中  FALSE:停止中 )
static int Mci_Check(MusicHandleData* Data)
{
    (void)Data;
    Mci_Poll();
    return g_Midi.PlayFlag;
}

// ＭＩＤＩデータの周期的処理
static int Mci_Process(MusicHandleData* Data)
{
    (void)Data;
    Mci_Poll();
    return 0;
}

// ＭＩＤＩの現在の再生位置を取得する（MCI の場合は、GetMusicPosition と同じ）
static int Mci_GetMemPosition(MusicHandleData* Data)
{
    (void)Data;
    return GetMusicPosition();
}

// ＭＩＤＩの再生音量をセットする（MCI の場合は、音量の変更は出来ない。本家と同じ）
static int Mci_SetVolume(int Volume)
{
    (void)Volume;
    return 0;
}

// ＭＩＤＩの現在の再生位置を取得する（ミリ秒）
static int Mci_GetPosition()
{
    if (g_MciOpened == 0) return -1;

    // 取得する時間の単位をミリ秒単位にする
    MCI_SET_PARMS set;
    std::memset(&set, 0, sizeof(set));
    set.dwTimeFormat = MCI_FORMAT_MILLISECONDS;
    if (mciSendCommandW(g_MciDeviceID, MCI_SET, MCI_SET_TIME_FORMAT, (DWORD_PTR)&set) != 0) return -1;

    // 時間を取得する
    MCI_STATUS_PARMS status;
    std::memset(&status, 0, sizeof(status));
    status.dwItem = MCI_STATUS_POSITION;
    if (mciSendCommandW(g_MciDeviceID, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&status) != 0) return -1;

    return (int)status.dwReturn;
}

// ------------------------------------------------------------------------------------------------
// 演奏形態による呼び分け（本家の switch( SoundSysData.SoundMode )）
// ------------------------------------------------------------------------------------------------
static int IsDirectMusicMode()
{
    return (g_MidiSoundMode == DX_MIDIMODE_DIRECT_MUSIC_REVERB || g_MidiSoundMode == DX_MIDIMODE_DIRECT_MUSIC_NORMAL) ? 1 : 0;
}

int MusicPF_Init()
{
    if (IsDirectMusicMode() != 0)
    {
        const int result = MusicDM_Init();

        // ローダーかパフォーマンスを作れなかったときは、MCI に切り替えて続ける（本家と同じ）
        if (result == -1) g_MidiSoundMode = DX_MIDIMODE_MCI;

        // それ以外の失敗は、サウンドシステム全体の初期化失敗（本家と同じ。Sound_Init が後始末をする）
        else if (result < 0) return -1;
    }

    return Mci_Init();
}

int MusicPF_End()
{
    Mci_End();
    MusicDM_End();
    return 0;
}

int MusicPF_Load(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Load(Data);
    return Mci_Load(Data);
}

int MusicPF_Terminate(MusicHandleData* Data)
{
    // DirectMusic のセグメントは、どの形式でも解放する（本家の TerminateMidiHandle_PF）
    MusicDM_Terminate(Data);
    return Mci_Terminate(Data);
}

int MusicPF_Play(MusicHandleData* Data, int PlayType)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Play(Data, PlayType);
    return Mci_Play(Data, PlayType);
}

int MusicPF_Stop(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Stop(Data);
    return Mci_Stop(Data);
}

int MusicPF_Check(MusicHandleData* Data)
{
    // DirectMusic は、ハンドルごとの演奏中フラグ（本家の MusicData->PlayFlag）
    if (IsDirectMusicMode() != 0) return Data->PlayFlag;
    return Mci_Check(Data);
}

int MusicPF_Process(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Process(Data);
    return Mci_Process(Data);
}

int MusicPF_GetMemPosition(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_GetMemPosition(Data);
    return Mci_GetMemPosition(Data);
}

int MusicPF_SetVolume(int Volume)
{
    if (IsDirectMusicMode() != 0) return MusicDM_SetVolume(Volume);
    return Mci_SetVolume(Volume);
}

int MusicPF_GetPosition()
{
    if (IsDirectMusicMode() != 0) return MusicDM_GetPosition();
    return Mci_GetPosition();
}

#endif // _WIN32

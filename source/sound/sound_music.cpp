#include "sound.h"
#include "sound_internal.h"
#include "../system/system.h"
#include "../system/handle/handle_internal.h"
#include "../system/handle/async_loader_internal.h"
#include "../window/window.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

// ------------------------------------------------------------------------------------------------
// ＭＩＤＩ・音楽再生（共通部分）
//   本家の「ＭＩＤＩ制御関数」を写している。環境ごとの処理（本家の ..._PF）は、
//   Windows が sound_midi_win.cpp（MCI。MSGS で鳴る）と sound_midi_dm.cpp（DirectMusic）、それ以外が sound_midi_tsf.cpp（TinySoundFont）。
//   ・同時に演奏できる MIDI は 1 つ（PlayMusicMem は、演奏中のものを止めてから始める）
//   ・PlayMusic / CheckMusic / StopMusic / GetMusicPosition は、「既定のハンドル」（g_Midi.DefaultHandle）を使う
//   ・PlayMusic は、MIDI として演奏できなければ、普通の音声ファイルとして再生する（本家と同じ）
// ------------------------------------------------------------------------------------------------

MidiSystemData g_Midi;      // 本家の MidiSystemData
int g_MidiSoundMode = DX_MIDIMODE_MCI;     // 本家の SoundSysData.SoundMode（Sound_End / Sound_Init をまたいで残る）

static HandleTable* Music_GetTable()
{
    return HandleManager_GetTable(DX_HANDLETYPE_MUSIC);
}

// 有効なミュージックハンドルなら、そのデータを返す。無効なら NULL（本家の MIDI_MASKHCHK / MIDI_MASKHCHK_ASYNC）
//   ASyncThread : 非同期のワーカーから呼ぶ場合は 0 以外（完了を待たない）
static MusicHandleData* Music_Find(int MusicHandle, int ASyncThread)
{
    if (Sound_IsInitialized() == 0) return nullptr;
    if (HandleValue_GetType(MusicHandle) != DX_HANDLETYPE_MUSIC) return nullptr;
    if (ASyncThread != FALSE) return (MusicHandleData*)HandleTable_Find(Music_GetTable(), MusicHandle);
    return (MusicHandleData*)HandleTable_Check(Music_GetTable(), MusicHandle);
}

// ------------------------------------------------------------------------------------------------
// ハンドルの初期化と後始末
// ------------------------------------------------------------------------------------------------
static int MusicHandle_Initialize(HandleInfo* Info)
{
    MusicHandleData* data = (MusicHandleData*)Info;
    data->Volume = 255;
    return 0;
}

static int MusicHandle_Terminate(HandleInfo* Info)
{
    MusicHandleData* data = (MusicHandleData*)Info;

    // 音の再生を止める（本家は CheckMusicMem / StopMusicMem を呼ぶ。削除の途中なので、ハンドルの有効判定を通さず、直接止める）
    if (data->PlayFlag == TRUE)
    {
        g_Midi.LoopFlag = FALSE;
        MusicPF_Stop(data);
        data->PlayFlag = FALSE;
    }

    // 環境依存処理
    if (MusicPF_Terminate(data) < 0) return -1;

    // MIDI データの解放
    if (data->DataImage != nullptr)
    {
        std::memset(data->DataImage, 0, data->DataSize);
        std::free(data->DataImage);
        data->DataImage = nullptr;
    }
    return 0;
}

int Music_Init()
{
    std::memset(&g_Midi, 0, sizeof(g_Midi));
    if (HandleTable_Initialize(Music_GetTable(), DX_HANDLETYPE_MUSIC, sizeof(MusicHandleData), MAX_MUSIC_NUM,
        MusicHandle_Initialize, MusicHandle_Terminate, nullptr, "Music") != 0)
    {
        return -1;
    }
    return MusicPF_Init();
}

int Music_End()
{
    StopMusic();
    HandleTable_Terminate(Music_GetTable());
    MusicPF_End();
    std::memset(&g_Midi, 0, sizeof(g_Midi));
    return 0;
}

int Music_Process()
{
    return ProcessMusicMem();
}

// ------------------------------------------------------------------------------------------------
// 読み込み
// ------------------------------------------------------------------------------------------------

// ファイルを丸ごと読む（パスは UTF-8。Windows ではワイド文字に直して開く）
static int Music_ReadWholeFile(const char* Path, std::vector<unsigned char>* Out)
{
    if (Path == nullptr) return -1;

    FILE* fp = nullptr;
#ifdef _WIN32
    const int count = MultiByteToWideChar(CP_UTF8, 0, Path, -1, nullptr, 0);
    if (count <= 0) return -1;
    std::wstring wide((size_t)count, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, Path, -1, &wide[0], count);
    fp = _wfopen(wide.c_str(), L"rb");
#else
    fp = std::fopen(Path, "rb");
#endif
    if (fp == nullptr) return -1;

    std::fseek(fp, 0, SEEK_END);
    const long size = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    if (size < 0)
    {
        std::fclose(fp);
        return -1;
    }

    Out->resize((size_t)size);
    if (size > 0 && std::fread(&(*Out)[0], 1, (size_t)size, fp) != (size_t)size)
    {
        std::fclose(fp);
        return -1;
    }
    std::fclose(fp);
    return 0;
}

// ファイルの中身（メモリ上）から、ハンドルのデータを作る（本家の LoadMusicMemByMemImage_Static）
static int LoadMusicMemByMemImage_Static(int MusicHandle, const void* FileImage, size_t FileImageSize, int ASyncThread)
{
    MusicHandleData* data = Music_Find(MusicHandle, ASyncThread);
    if (data == nullptr) return -1;

    // イメージのコピーを作成
    data->DataImage = std::malloc(FileImageSize > 0 ? FileImageSize : 1);
    if (data->DataImage == nullptr) return -1;
    if (FileImageSize > 0) std::memcpy(data->DataImage, FileImage, FileImageSize);
    data->DataSize = FileImageSize;

    // 環境依存処理
    if (MusicPF_Load(data) < 0) return -1;

    // 再生中フラグを倒す
    data->PlayFlag = FALSE;
    return 0;
}

// LoadMusicMem の実処理関数
static int LoadMusicMem_Static(int MusicHandle, const char* FileName, int ASyncThread)
{
    if (Music_Find(MusicHandle, ASyncThread) == nullptr) return -1;

    std::vector<unsigned char> buffer;
    if (Music_ReadWholeFile(FileName, &buffer) != 0) return -1;

    return LoadMusicMemByMemImage_Static(MusicHandle, buffer.empty() ? (const void*)"" : (const void*)&buffer[0], buffer.size(), ASyncThread);
}

// LoadMusicMem の、設定の値を使わないバージョン（本家の LoadMusicMem_UseGParam）。成功でハンドル、失敗で -1
static int LoadMusicMem_UseGParam(const char* FileName, int ASyncLoadFlag)
{
    if (Sound_IsInitialized() == 0 || FileName == nullptr) return -1;

    HandleTable* table = Music_GetTable();
    const int musicHandle = HandleTable_Add(table, FALSE, -1);
    if (musicHandle == -1) return -1;

    if (ASyncLoadFlag != FALSE)
    {
        // 非同期：ジョブを登録して、すぐに戻る（sound.cpp と同じ手順）
        const std::string path = FileName;
        IncASyncLoadCount(musicHandle, -1);

        const int jobId = AsyncLoader_AddJob([musicHandle, path]()
        {
            const int result = LoadMusicMem_Static(musicHandle, path.c_str(), TRUE);

            HandleInfo* info = HandleTable_Find(Music_GetTable(), musicHandle);
            if (info != nullptr) info->ASyncLoadResult = result;

            DecASyncLoadCount(musicHandle);

            // 失敗したら削除する（ワーカーからなので、削除リクエストに積むだけ）
            if (result < 0) HandleTable_Sub(Music_GetTable(), musicHandle, FALSE, TRUE);
        });

        if (jobId < 0)
        {
            DecASyncLoadCount(musicHandle);
            HandleTable_Sub(table, musicHandle, ASyncLoadFlag, FALSE);
            return -1;
        }
        SetASyncDataNumber(musicHandle, jobId);
        return musicHandle;
    }

    // 同期：その場で読みこむ
    if (LoadMusicMem_Static(musicHandle, FileName, FALSE) < 0)
    {
        HandleTable_Sub(table, musicHandle, ASyncLoadFlag, FALSE);
        return -1;
    }
    return musicHandle;
}

// ＭＩＤＩファイルを読み込む
int LoadMusicMem(const char* FileName)
{
    return LoadMusicMem_UseGParam(FileName, GetASyncLoadFlag());
}

// ＭＩＤＩファイルを読み込みＭＩＤＩハンドルを作成する（長さを渡す版）
int LoadMusicMemWithStrLen(const char* FileName, size_t FileNameLength)
{
    if (FileName == nullptr) return -1;
    const std::string name(FileName, FileNameLength);
    return LoadMusicMem(name.c_str());
}

// ＭＩＤＩハンドルを削除する
int DeleteMusicMem(int MusicHandle)
{
    if (Sound_IsInitialized() == 0) return -1;
    if (HandleValue_GetType(MusicHandle) != DX_HANDLETYPE_MUSIC) return -1;
    return HandleTable_Sub(Music_GetTable(), MusicHandle, FALSE, FALSE);
}

// ＭＩＤＩデータハンドルをすべて削除する
int InitMusicMem(void)
{
    if (Sound_IsInitialized() == 0) return -1;
    return HandleTable_SubAll(Music_GetTable(), nullptr);
}

// ------------------------------------------------------------------------------------------------
// 演奏
// ------------------------------------------------------------------------------------------------

// 読み込んだＭＩＤＩデータの演奏を開始する
int PlayMusicMem(int MusicHandle, int PlayType)
{
    if (Sound_IsInitialized() == 0) return -1;

    // デフォルトハンドルかどうかをチェック
    const int isDefaultHandle = (MusicHandle != 0 && MusicHandle == g_Midi.DefaultHandle) ? TRUE : FALSE;

    // エラー判定
    MusicHandleData* data = Music_Find(MusicHandle, FALSE);
    if (data == nullptr) return -1;

    // 演奏を停止する
    StopMusicMem(g_Midi.PlayHandle);

    // 環境依存処理
    if (MusicPF_Play(data, PlayType) < 0) return -1;

    g_Midi.PlayFlag = TRUE;                                     // 演奏フラグを立てる
    g_Midi.PlayHandle = MusicHandle;                            // 演奏しているハンドルの更新
    g_Midi.LoopFlag = PlayType == DX_PLAYTYPE_LOOP;             // ループフラグをセットする

    data = Music_Find(MusicHandle, FALSE);
    if (data != nullptr)
    {
        data->PlayFlag = TRUE;                                  // 状態を再生中にする
        data->PlayStartFlag = FALSE;                            // 演奏が開始されたかフラグを倒す
    }

    // 演奏終了まで待つ指定の場合はここで待つ
    if (PlayType == DX_PLAYTYPE_NORMAL)
    {
        // 再生終了まで待つ
        while (ProcessMessage() == 0)
        {
            if (isDefaultHandle != FALSE)
            {
                if (CheckMusic() == FALSE) break;
            }
            else
            {
                if (CheckMusicMem(MusicHandle) == FALSE) break;
            }
        }

        // 停止処理を行う
        if (isDefaultHandle != FALSE) StopMusic();
        else StopMusicMem(MusicHandle);
    }
    return 0;
}

// ＭＩＤＩデータの演奏を停止する
int StopMusicMem(int MusicHandle)
{
    if (Sound_IsInitialized() == 0) return -1;

    // エラー判定
    MusicHandleData* data = Music_Find(MusicHandle, FALSE);
    if (data == nullptr) return -1;

    // サウンドハンドルの再生の場合はサウンドを止める（本家は、どのハンドルが渡されても、既定のハンドルを止める）
    if (g_Midi.DefaultHandle != 0 && g_Midi.DefaultHandleToSoundHandleFlag == TRUE)
    {
        StopSoundMem(g_Midi.DefaultHandle, FALSE);
        DeleteSoundMem(g_Midi.DefaultHandle);

        g_Midi.DefaultHandle = 0;
        return 0;
    }

    // ループフラグを倒す
    g_Midi.LoopFlag = FALSE;

    // 環境依存処理
    if (MusicPF_Stop(data) < 0) return -1;

    // 状態を停止中にする
    data->PlayFlag = FALSE;

    // 演奏が開始されたかフラグを倒す
    data->PlayStartFlag = FALSE;
    return 0;
}

// ＭＩＤＩデータが演奏中かどうかを取得する( TRUE:演奏中  FALSE:停止中 )
int CheckMusicMem(int MusicHandle)
{
    if (Sound_IsInitialized() == 0) return -1;

    // エラー判定
    MusicHandleData* data = Music_Find(MusicHandle, FALSE);
    if (data == nullptr) return -1;

    // サウンドハンドルの再生の場合はサウンドの再生状態を返す
    if (g_Midi.DefaultHandle != 0 && g_Midi.DefaultHandleToSoundHandleFlag == TRUE)
    {
        return CheckSoundMem(g_Midi.DefaultHandle);
    }

    // 環境依存処理
    return MusicPF_Check(data);
}

// ＭＩＤＩデータの再生音量をセットする
int SetVolumeMusicMem(int Volume, int MusicHandle)
{
    if (Sound_IsInitialized() == 0) return -1;

    // エラー判定
    MusicHandleData* data = Music_Find(MusicHandle, FALSE);
    if (data == nullptr) return -1;

    // 音量をセット
    data->Volume = Volume;

    // サウンドハンドルの再生の場合はサウンドの音量を変更する
    if (g_Midi.DefaultHandle != 0 && g_Midi.DefaultHandleToSoundHandleFlag == TRUE)
    {
        return ChangeVolumeSoundMem(Volume, g_Midi.DefaultHandle);
    }

    return SetVolumeMusic(Volume);
}

// ＭＩＤＩデータの周期的処理
int ProcessMusicMem(void)
{
    if (Sound_IsInitialized() == 0) return -1;

    HandleTable* table = Music_GetTable();
    if (table->InitializeFlag == 0) return -1;

    for (int i = table->AreaMin; i <= table->AreaMax; i++)
    {
        MusicHandleData* data = (MusicHandleData*)table->Handle[i];
        if (data == nullptr) continue;

        if (data->PlayFlag == FALSE) continue;

        if (MusicPF_Process(data) < 0) return -1;
    }
    return 0;
}

// ＭＩＤＩデータの現在の再生位置を取得する
int GetMusicMemPosition(int MusicHandle)
{
    if (Sound_IsInitialized() == 0) return -1;

    // エラー判定
    MusicHandleData* data = Music_Find(MusicHandle, FALSE);
    if (data == nullptr) return -1;

    // 環境依存処理
    return MusicPF_GetMemPosition(data);
}

// ------------------------------------------------------------------------------------------------
// ファイル名で演奏する（既定のハンドルを使う）
// ------------------------------------------------------------------------------------------------

// ＭＩＤＩファイルを再生する
int PlayMusic(const char* FileName, int PlayType)
{
    // もし演奏中だったら止める
    if (g_Midi.DefaultHandle != 0)
    {
        if (g_Midi.DefaultHandleToSoundHandleFlag == TRUE) DeleteSoundMem(g_Midi.DefaultHandle);
        else DeleteMusicMem(g_Midi.DefaultHandle);
        g_Midi.DefaultHandle = 0;
    }

    // 読み込み
    g_Midi.DefaultHandle = LoadMusicMem_UseGParam(FileName, FALSE);
    if (g_Midi.DefaultHandle == -1)
    {
        g_Midi.DefaultHandle = 0;
        return -1;
    }
    g_Midi.DefaultHandleToSoundHandleFlag = FALSE;

    // 演奏
    if (PlayMusicMem(g_Midi.DefaultHandle, PlayType) == -1)
    {
        // 演奏に失敗したら普通のサウンドファイルの可能性がある
        DeleteMusicMem(g_Midi.DefaultHandle);

        g_Midi.DefaultHandle = LoadSoundMemBase_UseGParam(FileName, 1, -1, FALSE, FALSE);
        if (g_Midi.DefaultHandle == -1)
        {
            // それでも失敗したらファイルがないということ
            g_Midi.DefaultHandle = 0;
            return -1;
        }

        // 再生開始
        PlaySoundMem(g_Midi.DefaultHandle, PlayType, TRUE);
        g_Midi.DefaultHandleToSoundHandleFlag = TRUE;
    }
    return 0;
}

// ＭＩＤＩファイルを演奏する（長さを渡す版）
int PlayMusicWithStrLen(const char* FileName, size_t FileNameLength, int PlayType)
{
    if (FileName == nullptr) return -1;
    const std::string name(FileName, FileNameLength);
    return PlayMusic(name.c_str(), PlayType);
}

// ＭＩＤＩファイルの演奏停止
int StopMusic(void)
{
    if (g_Midi.DefaultHandle == 0) return 0;

    if (g_Midi.DefaultHandleToSoundHandleFlag == TRUE)
    {
        StopSoundMem(g_Midi.DefaultHandle, FALSE);
        DeleteSoundMem(g_Midi.DefaultHandle);
    }
    else
    {
        StopMusicMem(g_Midi.DefaultHandle);
        DeleteMusicMem(g_Midi.DefaultHandle);
    }

    g_Midi.DefaultHandle = 0;
    return 0;
}

// ＭＩＤＩファイルが演奏中か否か情報を取得する
int CheckMusic(void)
{
    if (g_Midi.DefaultHandle == 0) return 0;

    if (g_Midi.DefaultHandleToSoundHandleFlag == TRUE) return CheckSoundMem(g_Midi.DefaultHandle);
    return CheckMusicMem(g_Midi.DefaultHandle);
}

// ＭＩＤＩの再生音量をセットする
int SetVolumeMusic(int Volume)
{
    if (Sound_IsInitialized() == 0) return -1;

    if (g_Midi.DefaultHandleToSoundHandleFlag == FALSE)
    {
        // 環境依存処理
        MusicPF_SetVolume(Volume);
    }
    else
    {
        ChangeVolumeSoundMem(Volume, g_Midi.DefaultHandle);
    }
    return 0;
}

// ＭＩＤＩの現在の再生位置を取得する
int GetMusicPosition(void)
{
    if (Sound_IsInitialized() == 0) return -1;

    // 再生中ではなかったら何もしない
    if (CheckMusic() == FALSE) return -1;

    // 環境依存処理
    return MusicPF_GetPosition();
}

// ＭＩＤＩの再生形式をセットする
//   本家と同じく、形式が変わったときは、サウンドシステム全体を後始末して作り直す。
//   そのため、読み込んだ音と MIDI のハンドルは、すべて削除される。
int SelectMidiMode(int Mode)
{
    // 値の有効性チェック
    if (Mode < 0 || Mode >= DX_MIDIMODE_NUM) return -1;

    // もしモードが今までと同じ場合はなにもせず終了
    if (Mode == g_MidiSoundMode) return 0;

    // 再生モードをセット
    g_MidiSoundMode = Mode;

    if (Sound_IsInitialized() == 0) return 0;

    // サウンドシステムの後始末
    Sound_End();

    // サウンドシステム初期化
    return Sound_Init();
}

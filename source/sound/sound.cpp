#include "sound.h"

// miniaudio の実装は、このファイルだけに持たせる
// sound_internal.h が miniaudio.h を読むので、それより前に定義しておく
#define MINIAUDIO_IMPLEMENTATION
#include "sound_internal.h"
#include "../system/system.h"
#include "../system/handle/handle_internal.h"
#include "../system/handle/async_loader_internal.h"
#include "../window/window.h"
#include <string>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <mutex>
#include <vector>

// オーディオエンジン
// miniaudio は、初期化後に別スレッドからこの変数を読み書きし続けるため、
// 関数内のローカル変数にしてはいけない（関数を抜けた時点で領域が解放されてしまう）
ma_engine g_SoundEngine;
// リソースマネージャ（エンジンに渡すので、エンジンと同じく関数の外に置く）
// 既定のままだと、音がエンジンのサンプルレート（48000 など）に変換されて読み込まれる。
// 本家は元ファイルのレートのまま持つので、レートを変えない設定（decodedSampleRate = 0）にする
static ma_resource_manager g_SoundResourceManager;
int g_EngineInitialized = 0;
// 再生が終わったら削除するハンドルのリスト（本家の PlayFinishDeleteSoundListFirst）
static std::vector<int> g_PlayFinishDeleteList;
static std::mutex g_PlayFinishDeleteListMutex;
static int g_PlayWavSoundHandle = -1;   // PlaySoundFile 専用のサウンドハンドル（本家の PlayWavSoundHandle）


// ------------------------------------------------------------------------------------------------
// サウンドハンドル
//   1つのハンドルが BufferNum 個の ma_sound を持つ（同じファイルを重ねて鳴らすため）。
//   同じファイルのデータは miniaudio のリソースマネージャが共有するので、メモリは増えない。
// ------------------------------------------------------------------------------------------------
HandleTable* Sound_GetTable()
{
    return HandleManager_GetTable(DX_HANDLETYPE_SOUND);
}

static int SoundHandle_Initialize(HandleInfo* Info)
{
    // calloc で 0 になっているので、0 でないものだけ設定する（本家の InitializeSoundHandle と同じ）
    SoundHandleData* data = (SoundHandleData*)Info;
    data->Base3DRadius = 14.0f;
    for (int i = 0; i < MAX_BUFFER_NUM; i++)
    {
        data->Calc3DVolume[i] = 1.0f;
    }
    return 0;
}

static int SoundHandle_Terminate(HandleInfo* Info)
{
    SoundHandleData* data = (SoundHandleData*)Info;
    Sound3D_Unregister(Info->Handle);
    if (data->PlayFinishDeleteFlag != 0)
    {
        std::lock_guard<std::mutex> lock(g_PlayFinishDeleteListMutex);
        for (size_t i = 0; i < g_PlayFinishDeleteList.size(); i++)
        {
            if (g_PlayFinishDeleteList[i] == Info->Handle)
            {
                g_PlayFinishDeleteList.erase(g_PlayFinishDeleteList.begin() + (long)i);
                break;
            }
        }
    }
    if (data->Sounds != nullptr)
    {
        for (int i = 0; i < data->InitializedNum; i++)
        {
            ma_sound_uninit(&data->Sounds[i]);
        }
        std::free(data->Sounds);
        data->Sounds = nullptr;
    }
    if (data->Stream != nullptr)
    {
        Stream_Destroy(data->Stream);
        data->Stream = nullptr;
    }
    return 0;
}

// 有効なサウンドハンドルなら、そのデータを返す。無効なら NULL
SoundHandleData* Sound_Check(int SoundHandle)
{
    if (g_EngineInitialized == 0) return nullptr;
    if (HandleValue_GetType(SoundHandle) != DX_HANDLETYPE_SOUND) return nullptr;
    return (SoundHandleData*)HandleTable_Check(Sound_GetTable(), SoundHandle);
}

int Sound_IsInitialized()
{
    return g_EngineInitialized;
}

int Sound_IsBufferPlaying(SoundHandleData* data, int Index)
{
    return ma_sound_is_playing(&data->Sounds[Index]) ? 1 : 0;
}

// 100分の1デシベルを、振幅の倍率にする
static float Sound_DecibelToRatio(int Hundredth)
{
    return std::pow(10.0f, (float)Hundredth / 100.0f / 20.0f);
}

// 振幅の倍率を、100分の1デシベルにする（0 以下は、下限（-10000）にする）
static int Sound_RatioToHundredthDecibel(float Ratio)
{
    if (Ratio <= 0.0f) return DX_DSBVOLUME_MIN;
    float decibel = 20.0f * std::log10(Ratio) * 100.0f;
    if (decibel < (float)DX_DSBVOLUME_MIN) decibel = (float)DX_DSBVOLUME_MIN;    // int に収まらない値を作らないため
    if (decibel > 0.0f) decibel = 0.0f;
    return (int)decibel;
}

// 音量とパンを、バッファに反映する
//   本家の DirectSound 方式（既定）の合成を写している。
//   ・音量は -10000〜0 に収める（100分の1デシベル）
//   ・3D サウンドは、3D のパン（-1〜1）で左右を分け、3D の音量を掛けてから、音量にする
//     ( 本家は、このあとの左右の合成で、左の音量（TempVolume[0]）を右にも使う。そのまま写している )
//   ・結果は「大きい方の音量」と「小さい方を下げる量（パン）」になる。miniaudio も、全体の音量と左右のバランスで持つ
void Sound_RefreshBufferVolume(SoundHandleData* Data, int Index)
{
    const int volume = Data->BufferVolume[Index][0];    // 本家の既定の方式は、チャンネル 0 だけを使う
    const int pan = Data->BufferPan[Index];

    int tempVolume = volume;
    if (Data->Is3DSound != FALSE)
    {
        float left = Sound_DecibelToRatio(volume);
        const float pan3D = Data->Calc3DPan[Index];
        if (pan3D < 0.0f) left *= 1.0f + pan3D;
        // 右（right *= 1.0f - pan3D）は、本家でも、このあと使われない
        tempVolume = Sound_RatioToHundredthDecibel(left * Data->Calc3DVolume[Index]);
    }
    if (tempVolume > 0) tempVolume = 0;
    else if (tempVolume < DX_DSBVOLUME_MIN) tempVolume = DX_DSBVOLUME_MIN;

    // 左右の割合（10000 が 100%）。パンが負なら右を、正なら左を下げる
    int calc0;
    int calc1;
    if (pan < 0) { calc0 = 10000; calc1 = 10000 + pan; }
    else         { calc0 = 10000 - pan; calc1 = 10000; }
    calc0 = calc0 * (tempVolume + 10000) / 10000;
    calc1 = calc1 * (tempVolume + 10000) / 10000;

    int finalVolume;
    int finalPan;
    if (calc0 > calc1)
    {
        finalVolume = calc0 - 10000;
        finalPan = (int)((float)calc1 * (10000.0f / (float)calc0)) - 10000;
    }
    else if (calc0 < calc1)
    {
        finalVolume = calc1 - 10000;
        finalPan = -((int)((float)calc0 * (10000.0f / (float)calc1)) - 10000);
    }
    else
    {
        finalVolume = calc0 - 10000;
        finalPan = 0;
    }

    // 音量は全体の倍率、パンは小さい方を下げる量（負なら右、正なら左）
    ma_sound_set_volume(&Data->Sounds[Index], Sound_DecibelToRatio(finalVolume));
    float balance = 0.0f;
    if (finalPan < 0) balance = Sound_DecibelToRatio(finalPan) - 1.0f;
    else if (finalPan > 0) balance = 1.0f - Sound_DecibelToRatio(-finalPan);
    ma_sound_set_pan(&Data->Sounds[Index], balance);
}

void Sound_SetBufferVolumePan(SoundHandleData* Data, int Index, int Volume, int Pan)
{
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) Data->BufferVolume[Index][ch] = Volume;    // 本家の SoundBuffer_SetVolumeAll
    Data->BufferPan[Index] = Pan;
    Sound_RefreshBufferVolume(Data, Index);
}

// 1 チャンネルだけ音量を変える（本家の SoundBuffer_SetVolume）
void Sound_SetBufferChannelVolume(SoundHandleData* Data, int Index, int Channel, int Volume)
{
    Data->BufferVolume[Index][Channel] = Volume;
    Sound_RefreshBufferVolume(Data, Index);
}

// パンだけ変える（本家の SoundBuffer_SetPan）
void Sound_SetBufferPan(SoundHandleData* Data, int Index, int Pan)
{
    if (Pan < -10000) Pan = -10000;
    if (Pan > 10000) Pan = 10000;
    Data->BufferPan[Index] = Pan;
    Sound_RefreshBufferVolume(Data, Index);
}

// 周波数を、バッファに反映する（0 は元の周波数。本家は、元の周波数との比で設定する）
void Sound_SetBufferFrequency(SoundHandleData* data, int Index, int Frequency)
{
    float ratio = 1.0f;
    if (Frequency > 0)
    {
        ma_uint32 sampleRate = 0;
        ma_sound_get_data_format(&data->Sounds[Index], NULL, NULL, &sampleRate, NULL, 0);
        if (sampleRate != 0) ratio = (float)Frequency / (float)sampleRate;
    }
    ma_sound_set_pitch(&data->Sounds[Index], ratio);
    data->BufferFrequency[Index] = Frequency;
}

// 元の周波数（サンプリングレート）を調べる。調べられなければ 0
int Sound_GetOriginalFrequency(SoundHandleData* data)
{
    ma_uint32 sampleRate = 0;
    ma_sound_get_data_format(&data->Sounds[0], NULL, NULL, &sampleRate, NULL, 0);
    return (int)sampleRate;
}

// ------------------------------------------------------------------------------------------------
// 初期化と終了
// ------------------------------------------------------------------------------------------------
int Sound_Init()
{
    // 既に初期化済みなら何もしない
    if (g_EngineInitialized != 0)
    {
        return 0;
    }

    // リソースマネージャの初期化（デコード後のレートは、元ファイルのまま）
    ma_resource_manager_config resourceConfig = ma_resource_manager_config_init();
    resourceConfig.decodedFormat = ma_format_f32;
    resourceConfig.decodedChannels = 0;
    resourceConfig.decodedSampleRate = 0;
    if (ma_resource_manager_init(&resourceConfig, &g_SoundResourceManager) != MA_SUCCESS) {
        return -1;
    }

    // オーディオエンジンの初期化
    ma_engine_config engineConfig = ma_engine_config_init();
    engineConfig.pResourceManager = &g_SoundResourceManager;
    ma_result result = ma_engine_init(&engineConfig, &g_SoundEngine);
    if (result != MA_SUCCESS) {
        ma_resource_manager_uninit(&g_SoundResourceManager);
        return -1;
    }

    // サウンドハンドルの管理テーブル
    if (HandleTable_Initialize(Sound_GetTable(), DX_HANDLETYPE_SOUND, sizeof(SoundHandleData), MAX_SOUND_NUM,
        SoundHandle_Initialize, SoundHandle_Terminate, nullptr, "Sound") != 0)
    {
        ma_engine_uninit(&g_SoundEngine);
        ma_resource_manager_uninit(&g_SoundResourceManager);
        return -1;
    }

    Sound3D_Init();
    g_PlayWavSoundHandle = -1;
    g_EngineInitialized = 1;

    // MIDI の初期化に失敗したら、サウンドシステム全体の初期化失敗（本家と同じ。後始末をして -1）
    if (Music_Init() < 0)
    {
        Sound_End();
        return -1;
    }
    return 0;
}

int Sound_End()
{
    {
        std::lock_guard<std::mutex> lock(g_PlayFinishDeleteListMutex);
        g_PlayFinishDeleteList.clear();
    }
    // 初期化されていなければ何もしない
    if (g_EngineInitialized == 0)
    {
        return 0;
    }

    // MIDI は、音のハンドルを使うことがあるので、先に止めて消す
    Music_End();

    // 音のデータは、エンジンより先に消す
    HandleTable_Terminate(Sound_GetTable());
    Sound3D_End();
    Beep_End();         // ビープ音（エンジンより先に消す）

    ma_engine_uninit(&g_SoundEngine);
    ma_resource_manager_uninit(&g_SoundResourceManager);   // エンジンのあとに解放する
    g_PlayWavSoundHandle = -1;
    g_EngineInitialized = 0;
    return 0;
}

// miniaudio のエンジンを返す（未初期化なら nullptr）
void* GetMASoundEngine(void)
{
    if (g_EngineInitialized == 0) return nullptr;
    return &g_SoundEngine;
}

// ------------------------------------------------------------------------------------------------
// 音ファイルをメモリに読みこむ
//   本家の LoadSoundMemBase_Static / LoadSoundMemBase_UseGParam に当たる。
//   ( LOADSOUND_GPARAM に当たる、作成時の設定( 3D・ピッチ等 )は、対応する関数を作るときに足す )
// ------------------------------------------------------------------------------------------------

// ハンドルの中身を読みこむ（同期でも、非同期のワーカーからでも呼ぶ）。成功で 0、失敗で -1
static int LoadSoundMem_Static(int SoundHandle, const char* FileName, int BufferNum)
{
    if (g_EngineInitialized == 0) return -1;

    if (BufferNum < 1) BufferNum = 1;
    if (BufferNum > MAX_BUFFER_NUM) BufferNum = MAX_BUFFER_NUM;

    // 非同期の完了を待たずに、ハンドルを引く（作っている最中のため）
    SoundHandleData* data = (SoundHandleData*)HandleTable_Find(Sound_GetTable(), SoundHandle);
    if (data == nullptr) return -1;

    data->BufferNum = BufferNum;
    data->Sounds = (ma_sound*)std::calloc((size_t)BufferNum, sizeof(ma_sound));
    if (data->Sounds == nullptr) return -1;

    // MA_SOUND_FLAG_DECODE : 先に全部デコードしてメモリに置く（ストリームではない）
    for (int i = 0; i < BufferNum; i++)
    {
        if (ma_sound_init_from_file(&g_SoundEngine, FileName, MA_SOUND_FLAG_DECODE, NULL, NULL, &data->Sounds[i]) != MA_SUCCESS)
        {
            return -1;  // 作りかけの分は、ハンドルを削除するときに SoundHandle_Terminate が片付ける
        }
        data->InitializedNum = i + 1;
    }
    return 0;
}

// 音を読みこむ（本家の LoadSoundMemBase_UseGParam）。成功でハンドル、失敗で -1
//   ASyncLoadFlag : 非同期で読みこむか
//   ASyncThread   : 非同期のワーカーから呼んでいるか（内部用。公開関数からは FALSE）
int LoadSoundMemBase_UseGParam(const char* FileName, int BufferNum, int UnionHandle, int ASyncLoadFlag, int ASyncThread)
{
    (void)UnionHandle; // 未対応
    if (g_EngineInitialized == 0 || FileName == nullptr) return -1;

    HandleTable* table = Sound_GetTable();
    const int soundHandle = HandleTable_Add(table, ASyncThread, -1);
    if (soundHandle == -1) return -1;

    // 3D サウンドにするかは、呼んだ時点の設定で決める（非同期でも、ここで決める。本家と同じ）
    Sound3D_InitHandle((SoundHandleData*)HandleTable_Find(table, soundHandle), Sound3D_GetCreateFlag());

    if (ASyncLoadFlag != FALSE && ASyncThread == FALSE)
    {
        // 非同期：ジョブを登録して、すぐに戻る
        //   ワーカーに渡すので、文字列は複製する。
        //   カウントは、ジョブを登録する「前」に増やす（ジョブが先に終わって減らされても、カウントが狂わないように）
        const std::string path = FileName;
        IncASyncLoadCount(soundHandle, -1);

        const int jobId = AsyncLoader_AddJob([soundHandle, path, BufferNum]()
        {
            const int result = LoadSoundMem_Static(soundHandle, path.c_str(), BufferNum);

            // 読みこみの結果を、ハンドルに残す（待っている間に消えていたら、何もしない）
            HandleInfo* info = HandleTable_Find(Sound_GetTable(), soundHandle);
            if (info != nullptr) info->ASyncLoadResult = result;

            DecASyncLoadCount(soundHandle);

            // 失敗したら削除する（ワーカーからなので、削除リクエストに積むだけ）
            if (result < 0) HandleTable_Sub(Sound_GetTable(), soundHandle, FALSE, TRUE);
        });

        if (jobId < 0)
        {
            DecASyncLoadCount(soundHandle);
            HandleTable_Sub(table, soundHandle, ASyncLoadFlag, ASyncThread);
            return -1;
        }
        SetASyncDataNumber(soundHandle, jobId);
        return soundHandle;
    }

    // 同期：その場で読みこむ
    if (LoadSoundMem_Static(soundHandle, FileName, BufferNum) < 0)
    {
        if (ASyncThread != FALSE) DecASyncLoadCount(soundHandle);
        HandleTable_Sub(table, soundHandle, ASyncLoadFlag, ASyncThread);
        return -1;
    }
    if (ASyncThread != FALSE) DecASyncLoadCount(soundHandle);
    return soundHandle;
}

// 本家は、LoadSoundMemBase が本体で、LoadSoundMem はその別名
int LoadSoundMemBase(const char* FileName, int BufferNum, int UnionHandle)
{
    return LoadSoundMemBase_UseGParam(FileName, BufferNum, UnionHandle, GetASyncLoadFlag(), FALSE);
}

int LoadSoundMem(const char* FileName, int BufferNum, int UnionHandle)
{
    return LoadSoundMemBase(FileName, BufferNum, UnionHandle);
}

// 同時再生数指定型（本家は、LoadSoundMemBase( 名前, BufferNum, -1 ) を呼ぶだけ）
int LoadSoundMemToBufNumSitei(const char* FileName, int BufferNum)
{
    return LoadSoundMemBase(FileName, BufferNum, -1);
}

// 主にＢＧＭ用（本家は、拡張子で作成するデータの種類を変えて LoadSoundMem( 名前, 1 ) を呼ぶ。
// こちらは、種類の設定がなく、常に全部デコードして持つので、LoadSoundMem( 名前, 1 ) と同じになる）
int LoadBGM(const char* FileName)
{
    return LoadSoundMem(FileName, 1, -1);
}

// ------------------------------------------------------------------------------------------------
// 音データを共有するハンドルを作る
//   本家は、元の音データを共有して、新しい再生用バッファを作る。こちらは、元の ma_sound を複製する。
// ------------------------------------------------------------------------------------------------
int DuplicateSoundMem(int SrcSoundHandle, int BufferNum)
{
    SoundHandleData* src = Sound_Check(SrcSoundHandle);
    if (src == nullptr) return -1;
    if (src->IsStream != 0) return -1;      // ストリーム再生用のハンドルは複製できない（本家と同じ）

    if (BufferNum > MAX_BUFFER_NUM) BufferNum = MAX_BUFFER_NUM;
    if (BufferNum < 1) return -1;

    HandleTable* table = Sound_GetTable();
    const int handle = HandleTable_Add(table, FALSE, -1);
    if (handle == -1) return -1;

    SoundHandleData* data = (SoundHandleData*)HandleTable_Find(table, handle);
    if (data == nullptr) return -1;

    // 3D サウンドかは、元と同じ。3D サウンドのバッファ数は 1（本家と同じ）
    Sound3D_InitHandle(data, src->Is3DSound);
    if (data->Is3DSound != FALSE) BufferNum = 1;

    data->BufferNum = BufferNum;
    data->Sounds = (ma_sound*)std::calloc((size_t)BufferNum, sizeof(ma_sound));
    if (data->Sounds == nullptr)
    {
        HandleTable_Sub(table, handle, FALSE, FALSE);
        return -1;
    }

    // 音量・パンなどの設定は、引き継がない（本家も、新しいハンドルとして既定値から始める）
    for (int i = 0; i < BufferNum; i++)
    {
        if (ma_sound_init_copy(&g_SoundEngine, &src->Sounds[0], 0, NULL, &data->Sounds[i]) != MA_SUCCESS)
        {
            HandleTable_Sub(table, handle, FALSE, FALSE);
            return -1;
        }
        data->InitializedNum = i + 1;
    }
    return handle;
}

// ------------------------------------------------------------------------------------------------
// 音ファイルを直接再生する（本家と同じく、専用のサウンドハンドルを1つだけ持つ）
// ------------------------------------------------------------------------------------------------
int PlaySoundFile(const char* FileName, int PlayType)
{
    if (g_EngineInitialized == 0) return -1;

    // 前に再生していたものは削除する
    if (g_PlayWavSoundHandle != -1)
    {
        DeleteSoundMem(g_PlayWavSoundHandle);
    }

    // 同期で読みこむ（本家と同じ）
    g_PlayWavSoundHandle = LoadSoundMemBase_UseGParam(FileName, 1, -1, FALSE, FALSE);
    if (g_PlayWavSoundHandle == -1) return -1;

    // 再生の結果は見ない（本家と同じ）
    PlaySoundMem(g_PlayWavSoundHandle, PlayType, TRUE);
    return 0;
}

int CheckSoundFile(void)
{
    if (g_EngineInitialized == 0) return -1;
    if (g_PlayWavSoundHandle == -1) return 0;
    return CheckSoundMem(g_PlayWavSoundHandle);
}

int StopSoundFile(void)
{
    if (g_EngineInitialized == 0) return -1;
    if (g_PlayWavSoundHandle == -1) return 0;
    return StopSoundMem(g_PlayWavSoundHandle, FALSE);
}

// 音ファイルの音量を設定する（再生用のハンドルが無ければ、何もせず 0）
int SetVolumeSoundFile(int VolumePal)
{
    if (g_EngineInitialized == 0) return -1;
    if (g_PlayWavSoundHandle == -1) return 0;
    return SetVolumeSoundMem(VolumePal, g_PlayWavSoundHandle);
}

// 旧名称（本家は、どれも別の関数を呼ぶだけ）
int PlaySoundDX(const char* FileName, int PlayType)
{
    return PlaySoundFile(FileName, PlayType);
}

int PlaySound(const char* FileName, int PlayType)
{
    return PlaySoundDX(FileName, PlayType);
}

int CheckSound(void)
{
    return CheckSoundFile();
}

int StopSound(void)
{
    return StopSoundFile();
}

int SetVolumeSound(int VolumePal)
{
    return SetVolumeSoundFile(VolumePal);
}

// ------------------------------------------------------------------------------------------------
// 再生
// ------------------------------------------------------------------------------------------------
int PlaySoundMem(int SoundHandle, int PlayType, int TopPositionFlag)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return PlayStreamSoundMem(SoundHandle, PlayType, TopPositionFlag);

    // ---- 再生準備（本家の _PlaySetupSoundMem）----
    // 前回再生したバッファの再生位置を覚えておく（TopPositionFlag が FALSE のとき、次のバッファに引き継ぐ）
    ma_uint64 position = 0;
    ma_sound_get_cursor_in_pcm_frames(&data->Sounds[data->BackPlayBufferNo], &position);

    // 今回使うバッファは、前回の次（最後まで来たら先頭に戻る）
    int use = data->BackPlayBufferNo + 1;
    if (use >= data->BufferNum) use = 0;
    data->BackPlayBufferNo = use;

    // そのバッファが再生中の場合
    if (Sound_IsBufferPlaying(data, use) != 0)
    {
        // 先頭からの再生指定ではないなら、何もせず正常終了
        if (TopPositionFlag == FALSE) return 0;

        // 再生停止
        ma_sound_stop(&data->Sounds[use]);
    }

    // 再生位置を、先頭または前回の位置にする
    ma_sound_seek_to_pcm_frame(&data->Sounds[use], TopPositionFlag == TRUE ? 0 : position);

    // 音量・パン・周波数をセットする（NextPlay の指定があればそれを使って、使ったら無効にする。本家と同じ）
    {
        for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++)
        {
            int volume = data->BaseVolume[ch];
            if (data->ValidNextPlayVolume[ch]) { volume = data->NextPlayVolume[ch]; data->ValidNextPlayVolume[ch] = 0; }
            Sound_SetBufferChannelVolume(data, use, ch, volume);
        }
        int pan = data->BasePan;
        if (data->ValidNextPlayPan) { pan = data->NextPlayPan; data->ValidNextPlayPan = 0; }
        Sound_SetBufferPan(data, use, pan);
        int frequency = data->BaseFrequency;
        if (data->ValidNextPlayFrequency) { frequency = data->NextPlayFrequency; data->ValidNextPlayFrequency = 0; }
        Sound_SetBufferFrequency(data, use, frequency);
    }

    // 3D サウンドは、位置・半径・速度を反映して、3D の音量とパンを計算する
    if (data->Is3DSound != FALSE) Sound3D_SetupPlay(data, use);

    // ---- 再生（ループは DX_PLAYTYPE_LOOP のときだけ。PlayType の値は検査しない。本家と同じ）----
    ma_sound_set_looping(&data->Sounds[use], PlayType == DX_PLAYTYPE_LOOP ? MA_TRUE : MA_FALSE);
    if (ma_sound_start(&data->Sounds[use]) != MA_SUCCESS) return -1;

    // ノーマル再生は、鳴り終わるまで戻らない（待っている間もメッセージ処理を行う）
    if (PlayType == DX_PLAYTYPE_NORMAL)
    {
        while (ProcessMessage() == 0 && CheckSoundMem(SoundHandle) == 1)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 再生中か調べる
// ------------------------------------------------------------------------------------------------
int CheckSoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return CheckStreamSoundMem(SoundHandle);

    for (int i = 0; i < data->BufferNum; i++)
    {
        if (Sound_IsBufferPlaying(data, i) != 0) return 1;
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 再生を止める
// ------------------------------------------------------------------------------------------------
int StopSoundMem(int SoundHandle, int IsNextLoopEnd)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return StopStreamSoundMem(SoundHandle, IsNextLoopEnd);

    for (int i = 0; i < data->BufferNum; i++)
    {
        if (Sound_IsBufferPlaying(data, i) == 0) continue;

        if (IsNextLoopEnd != FALSE)
        {
            // 今のループが終わったら止める（今すぐは止めない）
            ma_sound_set_looping(&data->Sounds[i], MA_FALSE);
        }
        else
        {
            ma_sound_stop(&data->Sounds[i]);
        }
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 削除
// ------------------------------------------------------------------------------------------------
int DeleteSoundMem(int SoundHandle)
{
    if (g_EngineInitialized == 0) return -1;
    if (HandleValue_GetType(SoundHandle) != DX_HANDLETYPE_SOUND) return -1;
    return HandleTable_Sub(Sound_GetTable(), SoundHandle, FALSE, FALSE);
}

int InitSoundMem(void)
{
    if (g_EngineInitialized == 0) return -1;
    return HandleTable_SubAll(Sound_GetTable(), nullptr);
}

// ------------------------------------------------------------------------------------------------
// 再生が終わったらハンドルを自動で削除する
// ------------------------------------------------------------------------------------------------
int SetPlayFinishDeleteSoundMem(int DeleteFlag, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (data->PlayFinishDeleteFlag == DeleteFlag) return 0;     // 今までと同じなら何もしない（本家と同じ）
    data->PlayFinishDeleteFlag = DeleteFlag;

    std::lock_guard<std::mutex> lock(g_PlayFinishDeleteListMutex);
    if (DeleteFlag != 0)
    {
        g_PlayFinishDeleteList.push_back(SoundHandle);
    }
    else
    {
        for (size_t i = 0; i < g_PlayFinishDeleteList.size(); i++)
        {
            if (g_PlayFinishDeleteList[i] == SoundHandle)
            {
                g_PlayFinishDeleteList.erase(g_PlayFinishDeleteList.begin() + (long)i);
                break;
            }
        }
    }
    return 0;
}

// 再生中ではないハンドルを削除する（本家の ProcessPlayFinishDeleteSoundMemAll）
int Sound_ProcessPlayFinishDelete()
{
    if (g_EngineInitialized == 0) return -1;

    std::vector<int> list;
    {
        std::lock_guard<std::mutex> lock(g_PlayFinishDeleteListMutex);
        list = g_PlayFinishDeleteList;
    }
    for (size_t i = 0; i < list.size(); i++)
    {
        if (CheckSoundMem(list[i]) == 0) DeleteSoundMem(list[i]);   // 削除すると、リストからも外れる
    }
    Music_Process();    // MIDI の周期的処理（本家の ProcessMusicMem）
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 文字列の長さを渡す版（WithStrLen）
//   本家と同じく、長さ分だけを切り出して、終わりに 0 を付けた複製を作り、本体を呼ぶ。文字列が NULL なら -1
// ------------------------------------------------------------------------------------------------
static int Sound_CopyWithStrLen(const char* Str, size_t Length, std::string* Out)
{
    if (Str == nullptr) return -1;
    Out->assign(Str, Length);
    return 0;
}

int LoadSoundMemBaseWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum, int UnionHandle)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadSoundMemBase(name.c_str(), BufferNum, UnionHandle);
}

int LoadSoundMemWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum, int UnionHandle)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadSoundMem(name.c_str(), BufferNum, UnionHandle);
}

int LoadSoundMemToBufNumSiteiWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadSoundMemToBufNumSitei(name.c_str(), BufferNum);
}

int LoadBGMWithStrLen(const char* FileName, size_t FileNameLength)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadBGM(name.c_str());
}

int LoadSoundMem2WithStrLen(const char* FileName1, size_t FileName1Length, const char* FileName2, size_t FileName2Length)
{
    std::string name1;
    std::string name2;
    if (Sound_CopyWithStrLen(FileName1, FileName1Length, &name1) != 0) return -1;
    if (Sound_CopyWithStrLen(FileName2, FileName2Length, &name2) != 0) return -1;
    return LoadSoundMem2(name1.c_str(), name2.c_str());
}

int AddStreamSoundMemToFileWithStrLen(const char* WaveFile, size_t WaveFileLength, int LoopNum, int SoundHandle, int StreamDataType, int UnionHandle)
{
    std::string name;
    if (Sound_CopyWithStrLen(WaveFile, WaveFileLength, &name) != 0) return -1;
    return AddStreamSoundMemToFile(name.c_str(), LoopNum, SoundHandle, StreamDataType, UnionHandle);
}

int PlaySoundFileWithStrLen(const char* FileName, size_t FileNameLength, int PlayType)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return PlaySoundFile(name.c_str(), PlayType);
}

int PlaySoundWithStrLen(const char* FileName, size_t FileNameLength, int PlayType)
{
    return PlaySoundDXWithStrLen(FileName, FileNameLength, PlayType);
}

int PlaySoundDXWithStrLen(const char* FileName, size_t FileNameLength, int PlayType)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return PlaySoundDX(name.c_str(), PlayType);
}

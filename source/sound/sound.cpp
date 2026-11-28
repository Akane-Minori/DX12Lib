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
static int g_EngineInitialized = 0;
// 再生が終わったら削除するハンドルのリスト（本家の PlayFinishDeleteSoundListFirst）
static std::vector<int> g_PlayFinishDeleteList;
static std::mutex g_PlayFinishDeleteListMutex;
static int g_PlayWavSoundHandle = -1;   // PlaySoundFile 専用のサウンドハンドル（本家の PlayWavSoundHandle）


// ------------------------------------------------------------------------------------------------
// ストリーム再生（本家の DX_SOUNDTYPE_STREAMSTYLE）
//   「データの並び」（ファイルのパスと LoopNum）を順に読む ma_data_source を作り、ma_sound を 1 つだけ作る（同時再生数 1）。
//   本家のリングバッファへの先読み（ProcessStreamSoundMem）は、miniaudio が引き取る。
// ------------------------------------------------------------------------------------------------
struct SoundStreamFile
{
    std::string Path;
    int LoopNum;                    // 0 は 1 回だけ、-1 は無限ループ（本家の STREAMFILEDATA::LoopNum）
    long long TotalSample;
};

struct SoundStream
{
    ma_data_source_base Base;       // 必ず先頭
    int BaseInitialized;
    std::mutex Mutex;               // 音のスレッドと、呼んだスレッドの両方から触るので守る

    std::vector<SoundStreamFile> Files;
    ma_uint32 Channels;             // 1 つ目のファイルのフォーマット（2 つ目以降が違えば足せない）
    ma_uint32 SampleRate;
    long long TotalSample;          // 全ファイルのサンプル数の合計（本家の Stream.TotalSample）

    ma_decoder Decoder;             // 今読んでいるファイル
    int DecoderOpen;
    int DecoderFile;                // Decoder が開いているファイル番号

    int FileActive;                 // 今のファイル番号（本家の FileActive）
    int FileLoopCount;              // 今のファイルを何回読み終えたか（本家の FileLoopCount）
    int PlayType;                   // 最後の再生の PlayType（本家の Sound->PlayType）
    int IsNextLoopEndStop;          // 今のループの終わりで止める（本家の IsNextLoopEndStop）
    int AllPlayFlag;                // 並びを最後まで読んだか（本家の AllPlayFlag）
    ma_uint64 PlayedFrame;          // 再生済みサンプル数（本家の CompPlayWaveLength をサンプルで持つ。ループで数え直す）
};

// 今のファイルを開く（開いているものがあれば閉じる）。成功で 0
static int Stream_OpenDecoder(SoundStream* s, int Index)
{
    if (s->DecoderOpen != 0)
    {
        ma_decoder_uninit(&s->Decoder);
        s->DecoderOpen = 0;
        s->DecoderFile = -1;
    }
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);     // チャンネル数・レートは元のまま
    if (ma_decoder_init_file(s->Files[(size_t)Index].Path.c_str(), &config, &s->Decoder) != MA_SUCCESS) return -1;
    s->DecoderOpen = 1;
    s->DecoderFile = Index;
    return 0;
}

// 先頭に戻す（読む位置、回数、再生済み数）。Mutex を取っている間に呼ぶ
static void Stream_Rewind(SoundStream* s)
{
    s->FileActive = 0;
    s->FileLoopCount = 0;
    s->AllPlayFlag = 0;
    s->PlayedFrame = 0;
    s->DecoderFile = -1;            // 次に読むとき、ファイルを開き直す
}

static ma_result Stream_OnRead(ma_data_source* pDataSource, void* pFramesOut, ma_uint64 FrameCount, ma_uint64* pFramesRead)
{
    SoundStream* s = (SoundStream*)pDataSource;
    std::lock_guard<std::mutex> lock(s->Mutex);

    const size_t frameSize = (size_t)s->Channels * sizeof(float);
    ma_uint64 total = 0;
    int emptyPass = 0;

    while (total < FrameCount)
    {
        if (s->FileActive >= (int)s->Files.size()) break;       // 並びの最後まで読んだ

        if (s->DecoderOpen == 0 || s->DecoderFile != s->FileActive)
        {
            if (Stream_OpenDecoder(s, s->FileActive) != 0)
            {
                *pFramesRead = total;
                return total > 0 ? MA_SUCCESS : MA_ERROR;
            }
        }

        ma_uint64 read = 0;
        const ma_result result = ma_decoder_read_pcm_frames(&s->Decoder, (char*)pFramesOut + (size_t)total * frameSize, FrameCount - total, &read);
        total += read;
        s->PlayedFrame += read;
        if (result != MA_SUCCESS && result != MA_AT_END)
        {
            *pFramesRead = total;
            return total > 0 ? MA_SUCCESS : result;
        }
        if (total >= FrameCount) break;

        // ファイルの終わり（本家の StreamSoundNextData）
        emptyPass = (read == 0) ? emptyPass + 1 : 0;
        if (emptyPass >= 2) break;                              // 空のファイルでループし続けないように

        s->FileLoopCount++;
        const int loopNum = s->Files[(size_t)s->FileActive].LoopNum;
        if (s->IsNextLoopEndStop == 0 && loopNum == -1)
        {
            // 無限ループ：同じファイルの先頭に戻る（再生済みも先頭から数え直す）
            ma_decoder_seek_to_pcm_frame(&s->Decoder, 0);
            s->PlayedFrame = 0;
        }
        else if (s->IsNextLoopEndStop != 0 || s->FileLoopCount > loopNum)
        {
            // 規定の回数を読み終えた：次のファイルへ
            s->FileLoopCount = 0;
            s->FileActive++;
            if (s->FileActive == (int)s->Files.size())
            {
                s->AllPlayFlag = 1;
                if (s->PlayType == DX_PLAYTYPE_LOOP)
                {
                    s->FileActive = 0;                          // 並び全体のループ
                    s->PlayedFrame = 0;
                }
                else
                {
                    break;                                      // 終わり
                }
            }
        }
        else
        {
            ma_decoder_seek_to_pcm_frame(&s->Decoder, 0);       // 同じファイルをもう一度
        }
    }

    *pFramesRead = total;
    if (total < FrameCount && total == 0 && s->FileActive >= (int)s->Files.size()) return MA_AT_END;
    if (total < FrameCount && s->FileActive >= (int)s->Files.size())
    {
        // 残りは無音にして、次の読みで終わりを返す
        memset((char*)pFramesOut + (size_t)total * frameSize, 0, (size_t)(FrameCount - total) * frameSize);
    }
    return MA_SUCCESS;
}

// 位置の設定（ファイルが 1 つのときだけ。本家と同じ。0 は、並びの先頭に戻す）
static ma_result Stream_OnSeek(ma_data_source* pDataSource, ma_uint64 FrameIndex)
{
    SoundStream* s = (SoundStream*)pDataSource;
    std::lock_guard<std::mutex> lock(s->Mutex);

    if (s->Files.size() > 1 && FrameIndex != 0) return MA_INVALID_OPERATION;

    Stream_Rewind(s);
    if (FrameIndex != 0)
    {
        if (Stream_OpenDecoder(s, 0) != 0) return MA_ERROR;
        if (ma_decoder_seek_to_pcm_frame(&s->Decoder, FrameIndex) != MA_SUCCESS) return MA_ERROR;
        s->PlayedFrame = FrameIndex;
    }
    return MA_SUCCESS;
}

static ma_result Stream_OnGetDataFormat(ma_data_source* pDataSource, ma_format* pFormat, ma_uint32* pChannels, ma_uint32* pSampleRate, ma_channel* pChannelMap, size_t ChannelMapCap)
{
    SoundStream* s = (SoundStream*)pDataSource;
    *pFormat = ma_format_f32;
    *pChannels = s->Channels;
    *pSampleRate = s->SampleRate;
    if (pChannelMap != NULL) ma_channel_map_init_standard(ma_standard_channel_map_default, pChannelMap, ChannelMapCap, s->Channels);
    return MA_SUCCESS;
}

static ma_result Stream_OnGetCursor(ma_data_source* pDataSource, ma_uint64* pCursor)
{
    SoundStream* s = (SoundStream*)pDataSource;
    *pCursor = s->PlayedFrame;
    return MA_SUCCESS;
}

static ma_result Stream_OnGetLength(ma_data_source* pDataSource, ma_uint64* pLength)
{
    SoundStream* s = (SoundStream*)pDataSource;
    *pLength = (ma_uint64)s->TotalSample;
    return MA_SUCCESS;
}

static ma_data_source_vtable g_StreamVTable =
{
    Stream_OnRead,
    Stream_OnSeek,
    Stream_OnGetDataFormat,
    Stream_OnGetCursor,
    Stream_OnGetLength,
    NULL,                           // onSetLooping（ループは自分で処理する）
    0
};

static void Stream_Destroy(SoundStream* s)
{
    if (s == nullptr) return;
    if (s->DecoderOpen != 0) ma_decoder_uninit(&s->Decoder);
    if (s->BaseInitialized != 0) ma_data_source_uninit(&s->Base);
    delete s;
}

// ファイルのフォーマットと長さを調べる。成功で 0
static int Stream_Probe(const char* Path, ma_uint32* pChannels, ma_uint32* pSampleRate, ma_uint64* pLength)
{
    ma_decoder decoder;
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_file(Path, &config, &decoder) != MA_SUCCESS) return -1;
    ma_decoder_get_data_format(&decoder, NULL, pChannels, pSampleRate, NULL, 0);
    *pLength = 0;
    ma_decoder_get_length_in_pcm_frames(&decoder, pLength);
    ma_decoder_uninit(&decoder);
    return 0;
}

// 並びにファイルを足す（本家の AddStreamSoundMem_UseGParam の中身）。成功で 0、失敗で -1
//   ・1 つ目：ストリームを作り、ma_sound を 1 つ作る
//   ・2 つ目以降：フォーマット（レート・チャンネル数）が 1 つ目と違えば -1
//   ・再生中のハンドルへの追加は -1
static int Stream_AddFile(SoundHandleData* Data, const char* Path, int LoopNum)
{
    if (Data == nullptr || Path == nullptr) return -1;

    ma_uint32 channels = 0, rate = 0;
    ma_uint64 length = 0;
    if (Stream_Probe(Path, &channels, &rate, &length) != 0) return -1;

    if (Data->Stream != nullptr)
    {
        SoundStream* s = Data->Stream;
        if (Data->Sounds != nullptr && ma_sound_is_playing(&Data->Sounds[0])) return -1;
        if (s->Channels != channels || s->SampleRate != rate) return -1;

        std::lock_guard<std::mutex> lock(s->Mutex);
        SoundStreamFile file = { Path, LoopNum, (long long)length };
        s->Files.push_back(file);
        s->TotalSample += (long long)length;
        return 0;
    }

    // 普通に読みこんだハンドルには足せない
    if (Data->Sounds != nullptr) return -1;

    SoundStream* s = new SoundStream();
    s->Channels = channels;
    s->SampleRate = rate;
    s->DecoderFile = -1;
    SoundStreamFile file = { Path, LoopNum, (long long)length };
    s->Files.push_back(file);
    s->TotalSample = (long long)length;

    ma_data_source_config sourceConfig = ma_data_source_config_init();
    sourceConfig.vtable = &g_StreamVTable;
    if (ma_data_source_init(&sourceConfig, &s->Base) != MA_SUCCESS)
    {
        Stream_Destroy(s);
        return -1;
    }
    s->BaseInitialized = 1;

    Data->Sounds = (ma_sound*)std::calloc(1, sizeof(ma_sound));
    if (Data->Sounds == nullptr)
    {
        Stream_Destroy(s);
        return -1;
    }
    if (ma_sound_init_from_data_source(&g_SoundEngine, &s->Base, 0, NULL, &Data->Sounds[0]) != MA_SUCCESS)
    {
        std::free(Data->Sounds);
        Data->Sounds = nullptr;
        Stream_Destroy(s);
        return -1;
    }
    Data->BufferNum = 1;
    Data->InitializedNum = 1;
    Data->Stream = s;
    Data->IsStream = 1;
    return 0;
}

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
static void Sound_SetBufferChannelVolume(SoundHandleData* Data, int Index, int Channel, int Volume)
{
    Data->BufferVolume[Index][Channel] = Volume;
    Sound_RefreshBufferVolume(Data, Index);
}

// パンだけ変える（本家の SoundBuffer_SetPan）
static void Sound_SetBufferPan(SoundHandleData* Data, int Index, int Pan)
{
    if (Pan < -10000) Pan = -10000;
    if (Pan > 10000) Pan = 10000;
    Data->BufferPan[Index] = Pan;
    Sound_RefreshBufferVolume(Data, Index);
}

// 周波数を、バッファに反映する（0 は元の周波数。本家は、元の周波数との比で設定する）
static void Sound_SetBufferFrequency(SoundHandleData* data, int Index, int Frequency)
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
static int Sound_GetOriginalFrequency(SoundHandleData* data)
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

    // 音のデータは、エンジンより先に消す
    HandleTable_Terminate(Sound_GetTable());
    Sound3D_End();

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
static int LoadSoundMemBase_UseGParam(const char* FileName, int BufferNum, int UnionHandle, int ASyncLoadFlag, int ASyncThread)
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
// 音量・パン（0〜255 を、100分の1デシベルにする計算は、本家と同じ）
// ------------------------------------------------------------------------------------------------
static int Sound_VolumeToHundredthDB(int VolumePal)
{
    if (VolumePal < 0) VolumePal = 0;
    if (VolumePal == 0) return DX_DSBVOLUME_MIN;
    int vol = (int)(std::log10(VolumePal / 255.0) * 50.0 * 100.0);
    if (vol < DX_DSBVOLUME_MIN) vol = DX_DSBVOLUME_MIN;
    return vol;
}

static int Sound_PanToHundredthDB(int PanPal)
{
    if (PanPal > 255) PanPal = 255;
    if (PanPal < -255) PanPal = -255;
    if (PanPal == 0) return 0;

    int pan;
    if (PanPal > 0)
    {
        if (PanPal == 255) return 10000;
        pan = -(int)(std::log10((255 - PanPal) / 255.0) * 50.0 * 100.0);
        if (pan > 10000) pan = 10000;
    }
    else
    {
        if (PanPal == -255) return -10000;
        pan = (int)(std::log10((255 + PanPal) / 255.0) * 50.0 * 100.0);
        if (pan < -10000) pan = -10000;
    }
    return pan;
}

// 再生中のものも含めて、全バッファに音量・パンを反映する
static void Sound_ApplyVolumePanAll(SoundHandleData* data)
{
    for (int i = 0; i < data->BufferNum; i++)
    {
        for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) data->BufferVolume[i][ch] = data->BaseVolume[ch];
        Sound_SetBufferPan(data, i, data->BasePan);
    }
}

int ChangeVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int volume = Sound_VolumeToHundredthDB(VolumePal);
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) data->BaseVolume[ch] = volume;
    Sound_ApplyVolumePanAll(data);
    return 0;
}

int ChangePanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    // 本家どおり、パンだけを全バッファに反映する（音量には触らない）
    const int pan = Sound_PanToHundredthDB(PanPal);
    for (int i = 0; i < data->BufferNum; i++) Sound_SetBufferPan(data, i, pan);
    data->BasePan = pan;
    return 0;
}

// 次の再生にだけ使う設定（反映は、次の PlaySoundMem のとき）
int ChangeNextPlayVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (VolumePal > 255) VolumePal = 255;   // 本家は、0 ～ 255 に丸めてから変換する
    else if (VolumePal < 0) VolumePal = 0;
    const int volume = Sound_VolumeToHundredthDB(VolumePal);
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++)
    {
        data->NextPlayVolume[ch] = volume;
        data->ValidNextPlayVolume[ch] = 1;
    }
    return 0;
}

int ChangeNextPlayPanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    data->NextPlayPan = Sound_PanToHundredthDB(PanPal);
    data->ValidNextPlayPan = 1;
    return 0;
}

// 本家の SetPanSoundMem / SetVolumeSoundMem（100分の1デシベル単位）
//   パンだけ、音量だけを、全バッファに反映する。覚えている値は、そのまま返すために、丸めたものを持つ
int SetPanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (PanPal > 10000) PanPal = 10000;
    if (PanPal < -10000) PanPal = -10000;
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferPan(data, i, PanPal);
    }
    data->BasePan = PanPal;
    return 0;
}

int SetVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    VolumePal -= 10000;     // 本家は、上限（0）では丸めない
    if (VolumePal < -10000) VolumePal = -10000;
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferVolumePan(data, i, VolumePal, data->BufferPan[i]);
    }
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) data->BaseVolume[ch] = VolumePal;
    return 0;
}

// 最後に再生したバッファの値を返す（本家と同じ）
int GetPanSoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return data->BufferPan[data->BackPlayBufferNo];
}

int GetVolumeSoundMem(int SoundHandle)
{
    return GetChannelVolumeSoundMem(0, SoundHandle);
}

int GetVolumeSoundMem2(int SoundHandle)
{
    return GetChannelVolumeSoundMem2(0, SoundHandle);
}

int SetNextPlayPanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (PanPal > 10000) PanPal = 10000;
    if (PanPal < -10000) PanPal = -10000;
    data->NextPlayPan = PanPal;
    data->ValidNextPlayPan = 1;
    return 0;
}

int SetNextPlayVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    VolumePal -= 10000;
    if (VolumePal > 0) VolumePal = 0;
    if (VolumePal < -10000) VolumePal = -10000;
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++)
    {
        data->NextPlayVolume[ch] = VolumePal;
        data->ValidNextPlayVolume[ch] = 1;
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// チャンネルごとの音量（音への反映は、チャンネル 0 だけ。本家の既定の方式と同じ）
// ------------------------------------------------------------------------------------------------
int SetChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    VolumePal -= 10000;     // 本家は、上限（0）では丸めない
    if (VolumePal < -10000) VolumePal = -10000;
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferChannelVolume(data, i, Channel, VolumePal);
    }
    data->BaseVolume[Channel] = VolumePal;
    return 0;
}

int ChangeChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    const int volume = Sound_VolumeToHundredthDB(VolumePal);
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferChannelVolume(data, i, Channel, volume);
    }
    data->BaseVolume[Channel] = volume;
    return 0;
}

int GetChannelVolumeSoundMem(int Channel, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    return data->BufferVolume[data->BackPlayBufferNo][Channel] + 10000;
}

int GetChannelVolumeSoundMem2(int Channel, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    const int result = data->BufferVolume[data->BackPlayBufferNo][Channel];
    const double Min = 0.0000000001;
    const double Max = 1.0;
    return (int)((std::pow(10.0f, result / 50.0f / 100.0f) / (Max - Min)) * 255);
}

// 本家は、チャンネル番号を検査せず、範囲外に書き込む。ここでは -1 を返す
int SetNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    VolumePal -= 10000;
    if (VolumePal > 0) VolumePal = 0;
    if (VolumePal < -10000) VolumePal = -10000;
    data->NextPlayVolume[Channel] = VolumePal;
    data->ValidNextPlayVolume[Channel] = 1;
    return 0;
}

int ChangeNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    if (VolumePal > 255) VolumePal = 255;
    else if (VolumePal < 0) VolumePal = 0;
    data->NextPlayVolume[Channel] = Sound_VolumeToHundredthDB(VolumePal);
    data->ValidNextPlayVolume[Channel] = 1;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 周波数
// ------------------------------------------------------------------------------------------------
int SetFrequencySoundMem(int FrequencyPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (FrequencyPal == -1) FrequencyPal = 0; // 本家と同じ（-1 は元の周波数）
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferFrequency(data, i, FrequencyPal);
    }
    data->BaseFrequency = FrequencyPal;
    return 0;
}

// 最後に再生したバッファの周波数を返す（元の周波数のときは、元の周波数。本家の XAudio 方式と同じ）
int GetFrequencySoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int frequency = data->BufferFrequency[data->BackPlayBufferNo];
    if (frequency <= 0) return Sound_GetOriginalFrequency(data);
    return frequency;
}

// 元の周波数を設定し直す
int ResetFrequencySoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return SetFrequencySoundMem(Sound_GetOriginalFrequency(data), SoundHandle);
}

int SetNextPlayFrequencySoundMem(int FrequencyPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (FrequencyPal == -1) FrequencyPal = 0;
    data->NextPlayFrequency = FrequencyPal;
    data->ValidNextPlayFrequency = 1;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 再生位置とループ位置
// ------------------------------------------------------------------------------------------------
int SetCurrentPositionSoundMem(long long SamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    // 本家と同じく、最後に再生したバッファの位置を変える
    if (ma_sound_seek_to_pcm_frame(&data->Sounds[data->BackPlayBufferNo], (ma_uint64)SamplePosition) != MA_SUCCESS) return -1;
    return 0;
}

// ミリ秒とサンプルの変換（本家の MilliSecPositionToSamplePosition / SamplePositionToMilliSecPosition。切り捨て）
//   a * b / c を、掛け算であふれないように計算する（本家は 128bit で計算する）
static long long Sound_MulDiv(long long a, long long b, long long c)
{
    return (a / c) * b + ((a % c) * b) / c;
}

static long long Sound_MilliSecToSample(int SamplesPerSec, long long MilliSec)
{
    return Sound_MulDiv(MilliSec, SamplesPerSec, 1000);
}

static long long Sound_SampleToMilliSec(int SamplesPerSec, long long Sample)
{
    return Sound_MulDiv(Sample, 1000, SamplesPerSec);
}

// 全長（サンプル）
static long long Sound_GetTotalSample(SoundHandleData* data)
{
    ma_uint64 total = 0;
    ma_sound_get_length_in_pcm_frames(&data->Sounds[0], &total);
    return (long long)total;
}

// 1 サンプル（全チャンネル）のバイト数（本家の BufferFormat.nBlockAlign）。本家は 16bit PCM にして持つので、チャンネル数 × 2
static int Sound_GetBlockAlign(SoundHandleData* data)
{
    ma_uint32 channels = 0;
    ma_sound_get_data_format(&data->Sounds[0], NULL, &channels, NULL, NULL, 0);
    return (int)channels * 2;
}

// 元の周波数（サンプリングレート）。取得できなければ 0
static int Sound_GetSamplesPerSec(SoundHandleData* data)
{
    return Sound_GetOriginalFrequency(data);
}

// 最後に再生したバッファの再生位置（サンプル）
static long long Sound_GetCurrentSample(SoundHandleData* data)
{
    ma_uint64 cursor = 0;
    ma_sound_get_cursor_in_pcm_frames(&data->Sounds[data->BackPlayBufferNo], &cursor);
    return (long long)cursor;
}

// ------------------------------------------------------------------------------------------------
// 再生位置と長さ（バイト単位は、16bit PCM として数える）
// ------------------------------------------------------------------------------------------------
long long GetSoundTotalSample(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return Sound_GetTotalSample(data);
}

long long GetSoundTotalTime(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    return Sound_SampleToMilliSec(rate, Sound_GetTotalSample(data));
}

long long GetSoundCurrentPosition(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return Sound_GetCurrentSample(data) * Sound_GetBlockAlign(data);
}

long long GetCurrentPositionSoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return Sound_GetCurrentSample(data);
}

long long GetSoundCurrentTime(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    return Sound_SampleToMilliSec(rate, Sound_GetCurrentSample(data));
}

// バイト位置を変える。範囲の外ならエラー（本家の SoundBuffer_SetCurrentPosition と同じ。位置は DWORD に切り詰める）
static int Sound_SetCurrentByte(SoundHandleData* data, long long Byte)
{
    const int blockAlign = Sound_GetBlockAlign(data);
    if (blockAlign <= 0) return -1;

    const unsigned int newPos = (unsigned int)Byte;
    const long long sample = (long long)(newPos / (unsigned int)blockAlign);
    if (sample >= Sound_GetTotalSample(data)) return -1;

    if (ma_sound_seek_to_pcm_frame(&data->Sounds[data->BackPlayBufferNo], (ma_uint64)sample) != MA_SUCCESS) return -1;
    return 0;
}

int SetSoundCurrentPosition(long long Byte, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return Sound_SetCurrentByte(data, Byte);
}

int SetSoundCurrentTime(long long Time, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    return Sound_SetCurrentByte(data, Sound_MilliSecToSample(rate, Time) * Sound_GetBlockAlign(data));
}

// ------------------------------------------------------------------------------------------------
// ループ位置
//   本家は、ループ位置を設定するとストリーム再生に変える。こちらは変えずに、miniaudio のループ点で再現する
// ------------------------------------------------------------------------------------------------
// 覚えているループ位置を、全バッファに反映する（戻る位置〜戻り始める位置）
static void Sound_ApplyLoopPoint(SoundHandleData* data)
{
    const long long total = Sound_GetTotalSample(data);
    const long long begin = data->LoopSamplePosition;
    const long long end = data->LoopStartSamplePosition > 0 ? data->LoopStartSamplePosition : total;
    if (begin >= end) return;

    for (int i = 0; i < data->BufferNum; i++)
    {
        ma_data_source_set_loop_point_in_pcm_frames(ma_sound_get_data_source(&data->Sounds[i]), (ma_uint64)begin, (ma_uint64)end);
    }
}

// 初めて設定するときに、ストリーム再生に変える代わりの準備（本家は、変えるときに終端を -1 にする）
static void Sound_SetupLoop(SoundHandleData* data)
{
    if (data->LoopConverted != 0) return;
    data->LoopConverted = 1;
    data->LoopStartSamplePosition = -1;
}

// ループ位置（戻る位置）をサンプル単位で設定する。-1 で解除
int SetLoopSamplePosSoundMem(long long LoopSamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    // 音の長さ以上の位置は設定できない（本家と同じ）
    if (Sound_GetTotalSample(data) <= LoopSamplePosition) return -1;

    if (LoopSamplePosition == -1)
    {
        data->LoopSamplePosition = 0;
    }
    else
    {
        Sound_SetupLoop(data);
        data->LoopSamplePosition = LoopSamplePosition;
    }
    Sound_ApplyLoopPoint(data);
    return 0;
}

// ループ位置（戻り始める位置）をサンプル単位で設定する。-1 で解除
int SetLoopStartSamplePosSoundMem(long long LoopStartSamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (Sound_GetTotalSample(data) <= LoopStartSamplePosition) return -1;

    if (LoopStartSamplePosition == -1)
    {
        data->LoopStartSamplePosition = -1;
    }
    else
    {
        Sound_SetupLoop(data);
        data->LoopStartSamplePosition = LoopStartSamplePosition;
    }
    Sound_ApplyLoopPoint(data);
    return 0;
}

// ループ位置をミリ秒で設定する。-1 で解除
int SetLoopTimePosSoundMem(long long LoopTime, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    return SetLoopSamplePosSoundMem(LoopTime == -1 ? -1 : Sound_MilliSecToSample(rate, LoopTime), SoundHandle);
}

int SetLoopPosSoundMem(long long LoopTime, int SoundHandle)
{
    return SetLoopTimePosSoundMem(LoopTime, SoundHandle);   // 本家も同じ
}

int SetLoopStartTimePosSoundMem(long long LoopStartTime, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    return SetLoopStartSamplePosSoundMem(LoopStartTime == -1 ? -1 : Sound_MilliSecToSample(rate, LoopStartTime), SoundHandle);
}

int SetLoopAreaSamplePosSoundMem(long long LoopStartSamplePosition, long long LoopEndSamplePosition, int SoundHandle)
{
    if (LoopStartSamplePosition >= LoopEndSamplePosition) return -1;
    if (SetLoopSamplePosSoundMem(LoopStartSamplePosition, SoundHandle) < 0) return -1;
    if (SetLoopStartSamplePosSoundMem(LoopEndSamplePosition, SoundHandle) < 0) return -1;
    return 0;
}

int SetLoopAreaTimePosSoundMem(long long LoopStartTime, long long LoopEndTime, int SoundHandle)
{
    if (LoopStartTime >= LoopEndTime) return -1;
    if (SetLoopTimePosSoundMem(LoopStartTime, SoundHandle) < 0) return -1;
    if (SetLoopStartTimePosSoundMem(LoopEndTime, SoundHandle) < 0) return -1;
    return 0;
}

int GetLoopAreaSamplePosSoundMem(long long* LoopStartSamplePosition, long long* LoopEndSamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (LoopStartSamplePosition != nullptr) *LoopStartSamplePosition = data->LoopSamplePosition;
    if (LoopEndSamplePosition != nullptr) *LoopEndSamplePosition = data->LoopStartSamplePosition;
    return 0;
}

int GetLoopAreaTimePosSoundMem(long long* LoopStartTime, long long* LoopEndTime, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    long long start = 0;
    long long end = 0;
    if (GetLoopAreaSamplePosSoundMem(&start, &end, SoundHandle) < 0) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    if (LoopStartTime != nullptr) *LoopStartTime = Sound_SampleToMilliSec(rate, start);
    if (LoopEndTime != nullptr) *LoopEndTime = Sound_SampleToMilliSec(rate, end);
    return 0;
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
    return 0;
}


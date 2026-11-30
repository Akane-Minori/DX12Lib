#include "sound.h"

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

void Stream_Destroy(SoundStream* s)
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
// ストリーム再生の関数（本家の …StreamSoundMem 系）
//   ストリーム用ハンドルは、ma_sound を 1 つだけ持つ（Sounds[0]）。
//   本家の先読み（ProcessStreamSoundMem）は、miniaudio が音を読むときに自動で行われるので不要。
// ------------------------------------------------------------------------------------------------

// 再生が最後まで終わっていたら、位置の情報を先頭に戻す（本家は ProcessStreamSoundMem が、終了を見つけたときに行う）
static void Stream_RefreshEnd(SoundHandleData* Data)
{
    SoundStream* s = Data->Stream;
    if (ma_sound_is_playing(&Data->Sounds[0])) return;

    std::lock_guard<std::mutex> lock(s->Mutex);
    if (s->AllPlayFlag != 0 && s->PlayType != DX_PLAYTYPE_LOOP)
    {
        s->FileActive = 0;
        s->FileLoopCount = 0;
        s->PlayedFrame = 0;
        s->DecoderFile = -1;
    }
}

// 再生位置（サンプル）。miniaudio は、位置の設定を再生が始まるまで保留するので、保留中ならその位置を返す
static ma_uint64 Stream_GetCursor(SoundHandleData* Data)
{
    ma_uint64 cursor = 0;
    ma_sound_get_cursor_in_pcm_frames(&Data->Sounds[0], &cursor);
    return cursor;
}

// サウンドハンドルを作る（本家は、AddHandle をするだけ）
int AddSoundData(int Handle)
{
    if (g_EngineInitialized == 0) return -1;

    HandleTable* table = Sound_GetTable();
    const int soundHandle = HandleTable_Add(table, FALSE, Handle);
    if (soundHandle == -1) return -1;

    Sound3D_InitHandle((SoundHandleData*)HandleTable_Find(table, soundHandle), FALSE);
    return soundHandle;
}

// ストリーム再生タイプのサウンドハンドルに、再生するファイルを足す
//   StreamDataType と UnionHandle は使わない（常にファイルから読む。UnionHandle は未対応）
int AddStreamSoundMemToFile(const char* WaveFile, int LoopNum, int SoundHandle, int StreamDataType, int UnionHandle)
{
    (void)StreamDataType;
    (void)UnionHandle;
    if (g_EngineInitialized == 0) return -1;

    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    return Stream_AddFile(data, WaveFile, LoopNum);
}

// 再生準備（本家は先頭のデータを書きこむ。こちらは、再生のときに読むので何もしない。本家は、ハンドルが無効でも 0）
int SetupStreamSoundMem(int SoundHandle)
{
    (void)SoundHandle;
    if (g_EngineInitialized == 0) return -1;
    return 0;
}

// ストリーム再生を始める（本家の NS_PlayStreamSoundMem と _PlaySetupStreamSoundMem）
int PlayStreamSoundMem(int SoundHandle, int PlayType, int TopPositionFlag)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr || data->IsStream == 0) return -1;

    SoundStream* s = data->Stream;
    ma_sound* sound = &data->Sounds[0];
    Stream_RefreshEnd(data);

    // 再生中で、頭出しでもない場合は、本家は -1 を返す（準備の関数が 1 を返し、呼んだ側が 0 以外を失敗にする）
    if (ma_sound_is_playing(sound) != 0)
    {
        if (TopPositionFlag == FALSE) return -1;
        ma_sound_stop(sound);
    }

    // 位置の情報を整える
    bool rewind = false;
    const ma_uint64 cursor = Stream_GetCursor(data);
    {
        std::lock_guard<std::mutex> lock(s->Mutex);

        // 再生タイプが変わって、ループかどうかが違い、並びを最後まで読んでいたら、頭出しにする
        if (s->PlayType != PlayType && (s->PlayType & DX_PLAYTYPE_LOOPBIT) != (PlayType & DX_PLAYTYPE_LOOPBIT) && s->AllPlayFlag != 0)
        {
            rewind = true;
        }
        // 頭からの再生
        if (TopPositionFlag == TRUE && (cursor != 0 || s->AllPlayFlag != 0)) rewind = true;

        s->PlayType = PlayType;             // 再生タイプを保存
        s->IsNextLoopEndStop = 0;           // ループ終了時に止めるフラグを倒す
    }
    if (ma_sound_at_end(sound) != 0) rewind = true;
    if (rewind) ma_sound_seek_to_pcm_frame(sound, 0);

    // 音量・パン・周波数（NextPlay の指定があればそれを使って、使ったら無効にする。PlaySoundMem と同じ）
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++)
    {
        int volume = data->BaseVolume[ch];
        if (data->ValidNextPlayVolume[ch]) { volume = data->NextPlayVolume[ch]; data->ValidNextPlayVolume[ch] = 0; }
        Sound_SetBufferChannelVolume(data, 0, ch, volume);
    }
    {
        int pan = data->BasePan;
        if (data->ValidNextPlayPan) { pan = data->NextPlayPan; data->ValidNextPlayPan = 0; }
        Sound_SetBufferPan(data, 0, pan);
        int frequency = data->BaseFrequency;
        if (data->ValidNextPlayFrequency) { frequency = data->NextPlayFrequency; data->ValidNextPlayFrequency = 0; }
        Sound_SetBufferFrequency(data, 0, frequency);
    }
    if (data->Is3DSound != FALSE) Sound3D_SetupPlay(data, 0);

    // ループは、並びを読む側（自作の data source）が行うので、miniaudio のループは使わない
    ma_sound_set_looping(sound, MA_FALSE);
    if (ma_sound_start(sound) != MA_SUCCESS) return -1;

    // ノーマル再生は、鳴り終わるまで戻らない
    if (PlayType == DX_PLAYTYPE_NORMAL)
    {
        while (ProcessMessage() == 0 && CheckSoundMem(SoundHandle) == 1)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    return 0;
}

// 再生中か調べる
int CheckStreamSoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream == 0) return CheckSoundMem(SoundHandle);

    Stream_RefreshEnd(data);
    return ma_sound_is_playing(&data->Sounds[0]) ? 1 : 0;
}

// 再生を止める。IsNextLoopEnd が TRUE なら、今のループが終わったら止める
int StopStreamSoundMem(int SoundHandle, int IsNextLoopEnd)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream == 0) return StopSoundMem(SoundHandle, IsNextLoopEnd);

    Stream_RefreshEnd(data);

    if (IsNextLoopEnd == TRUE)
    {
        // 再生中でなくても、フラグを立てる（本家と同じ）。PlayType が LOOP なら BACK にする
        std::lock_guard<std::mutex> lock(data->Stream->Mutex);
        data->Stream->IsNextLoopEndStop = 1;
        if (data->Stream->PlayType == DX_PLAYTYPE_LOOP) data->Stream->PlayType = DX_PLAYTYPE_BACK;
        return 0;
    }

    if (ma_sound_is_playing(&data->Sounds[0]) != 0) ma_sound_stop(&data->Sounds[0]);
    return 0;
}

// 再生位置をバイト単位で設定する（本家は、止めてから設定して、再生中だったら同じ再生タイプで再生し直す）
int SetStreamSoundCurrentPosition(long long Byte, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr || data->IsStream == 0) return -1;

    const int isPlay = CheckStreamSoundMem(SoundHandle);
    StopStreamSoundMem(SoundHandle, FALSE);

    int playType;
    {
        std::lock_guard<std::mutex> lock(data->Stream->Mutex);
        playType = data->Stream->PlayType;
    }

    int result = -1;
    const int blockAlign = Sound_GetBlockAlign(data);
    if (blockAlign > 0 &&
        Byte / blockAlign <= Sound_GetTotalSample(data) &&     // 範囲外はエラー（本家は、総サンプル数と同じ位置までは許す）
        data->Stream->Files.size() <= 1)                        // ファイルが 2 つ以上の場合は未対応（本家と同じ）
    {
        if (ma_sound_seek_to_pcm_frame(&data->Sounds[0], (ma_uint64)(Byte / blockAlign)) == MA_SUCCESS) result = 0;
    }

    // 再生中だった場合は再生し直す
    if (isPlay == 1) PlayStreamSoundMem(SoundHandle, playType, FALSE);
    return result;
}

// 再生位置をバイト単位で取得する
long long GetStreamSoundCurrentPosition(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr || data->IsStream == 0) return -1;

    Stream_RefreshEnd(data);
    return (long long)Stream_GetCursor(data) * Sound_GetBlockAlign(data);
}

// 再生位置をミリ秒単位で設定する
int SetStreamSoundCurrentTime(long long Time, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr || data->IsStream == 0) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    return SetStreamSoundCurrentPosition(Sound_MilliSecToSample(rate, Time) * Sound_GetBlockAlign(data), SoundHandle);
}

// 再生位置をミリ秒単位で取得する（総時間より長くなったら、総時間にする。本家と同じ）
long long GetStreamSoundCurrentTime(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr || data->IsStream == 0) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;

    Stream_RefreshEnd(data);
    const long long played = (long long)Stream_GetCursor(data);
    long long time = Sound_SampleToMilliSec(rate, played);
    const long long totalTime = Sound_SampleToMilliSec(rate, Sound_GetTotalSample(data));
    if (time > totalTime) time = totalTime;
    return time;
}

// 周期的な処理（本家は、先読みの転送。miniaudio が行うので、何もしない）
int ProcessStreamSoundMem(int SoundHandle)
{
    if (Sound_Check(SoundHandle) == nullptr) return -1;
    return 0;
}

int ProcessStreamSoundMemAll(void)
{
    if (g_EngineInitialized == 0) return -1;
    return 0;
}

// 前奏部とループ部に分かれたサウンドファイルを読みこむ（本家は、1 つ目を LoopNum 0、2 つ目を -1 で足す）
static int LoadSoundMem2_Static(int SoundHandle, const char* FileName1, const char* FileName2)
{
    if (g_EngineInitialized == 0) return -1;

    // 非同期の完了を待たずに、ハンドルを引く（作っている最中のため）
    SoundHandleData* data = (SoundHandleData*)HandleTable_Find(Sound_GetTable(), SoundHandle);
    if (data == nullptr) return -1;

    if (Stream_AddFile(data, FileName1, 0) != 0) return -1;
    if (Stream_AddFile(data, FileName2, -1) != 0) return -1;
    return 0;
}

int LoadSoundMem2(const char* FileName1, const char* FileName2)
{
    if (g_EngineInitialized == 0 || FileName1 == nullptr || FileName2 == nullptr) return -1;

    HandleTable* table = Sound_GetTable();
    const int soundHandle = HandleTable_Add(table, FALSE, -1);
    if (soundHandle == -1) return -1;

    Sound3D_InitHandle((SoundHandleData*)HandleTable_Find(table, soundHandle), Sound3D_GetCreateFlag());

    if (GetASyncLoadFlag() != FALSE)
    {
        // 非同期：ジョブを登録して、すぐに戻る（LoadSoundMemBase と同じ手順）
        const std::string path1 = FileName1;
        const std::string path2 = FileName2;
        IncASyncLoadCount(soundHandle, -1);

        const int jobId = AsyncLoader_AddJob([soundHandle, path1, path2]()
        {
            const int result = LoadSoundMem2_Static(soundHandle, path1.c_str(), path2.c_str());

            HandleInfo* info = HandleTable_Find(Sound_GetTable(), soundHandle);
            if (info != nullptr) info->ASyncLoadResult = result;

            DecASyncLoadCount(soundHandle);

            if (result < 0) HandleTable_Sub(Sound_GetTable(), soundHandle, FALSE, TRUE);
        });

        if (jobId < 0)
        {
            DecASyncLoadCount(soundHandle);
            HandleTable_Sub(table, soundHandle, TRUE, FALSE);
            return -1;
        }
        SetASyncDataNumber(soundHandle, jobId);
        return soundHandle;
    }

    // 同期：その場で読みこむ
    if (LoadSoundMem2_Static(soundHandle, FileName1, FileName2) < 0)
    {
        HandleTable_Sub(table, soundHandle, FALSE, FALSE);
        return -1;
    }
    return soundHandle;
}

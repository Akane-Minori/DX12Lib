#ifndef _WIN32

#include "../sound.h"
#include "../sound_internal.h"

// TinySoundFont（tsf.h）と TinyMidiLoader（tml.h）は、このファイルだけに実装を持たせる
#define TSF_IMPLEMENTATION
#include "tsf.h"
#define TML_IMPLEMENTATION
#include "tml.h"

#include <cmath>
#include <cstring>

// ------------------------------------------------------------------------------------------------
// ＭＩＤＩ演奏の環境依存処理（Windows 以外）
//   本家は、Windows 以外では MIDI を何もしない。ここでは TinySoundFont で鳴らす（この実装独自の動き）。
//   ・音色データ（SoundFont）は、カレントフォルダの soundfont.sf2。無ければ、演奏は -1
//   ・MIDI ファイルは tml で読み、時刻どおりにシンセへ渡す。出力は miniaudio のエンジンに繋ぐ
//   ・MCI と同じく、読み込みでは何もしない。MIDI として読めるかは、演奏のときにわかる
//     （読めなければ -1 で、PlayMusic は音声ファイルとして再生する）
// ------------------------------------------------------------------------------------------------

static const char* SOUNDFONT_FILE_NAME = "soundfont.sf2";
static const int TSF_OUTPUT_RATE = 44100;
static const int TSF_OUTPUT_CHANNELS = 2;
static const int TSF_RENDER_BLOCK = 64;     // 一度にシンセへ渡す、メッセージの区切り（サンプル数）

// miniaudio の音源（データソース）。miniaudio が別スレッドから読み続けるので、関数の外に置く
struct MidiSource
{
    ma_data_source_base base;       // 必ず先頭
    tml_message* first;
    tml_message* next;              // 次に処理するメッセージ
    double msec;                    // ここまで進んだ時間（ミリ秒）
    unsigned int length;            // 曲の長さ（ミリ秒）
    int loop;
    int finished;
};

static tsf* g_Synth = nullptr;
static tml_message* g_Tml = nullptr;
static MidiSource g_Source;
static ma_sound g_Sound;
static int g_Active = 0;            // 鳴らしているか（g_Source と g_Sound を作ってあるか）
static float g_VolumeRatio = 1.0f;  // 音量（0〜255 を倍率にしたもの）

// メッセージをシンセに渡す
static void Midi_Handle(const tml_message* m)
{
    switch (m->type)
    {
    case TML_PROGRAM_CHANGE:
        tsf_channel_set_presetnumber(g_Synth, m->channel, m->program, m->channel == 9);
        break;
    case TML_NOTE_ON:
        tsf_channel_note_on(g_Synth, m->channel, m->key, m->velocity / 127.0f);
        break;
    case TML_NOTE_OFF:
        tsf_channel_note_off(g_Synth, m->channel, m->key);
        break;
    case TML_PITCH_BEND:
        tsf_channel_set_pitchwheel(g_Synth, m->channel, m->pitch_bend);
        break;
    case TML_CONTROL_CHANGE:
        tsf_channel_midi_control(g_Synth, m->channel, m->control, m->control_value);
        break;
    }
}

// 先頭に戻る
static void Midi_Rewind(MidiSource* s)
{
    tsf_reset(g_Synth);
    tsf_channel_set_presetnumber(g_Synth, 9, 0, 1);     // チャンネル 10 はドラム
    s->next = s->first;
    s->msec = 0.0;
}

static ma_result Midi_OnRead(ma_data_source* pDataSource, void* pFramesOut, ma_uint64 frameCount, ma_uint64* pFramesRead)
{
    MidiSource* s = (MidiSource*)pDataSource;
    float* out = (float*)pFramesOut;
    ma_uint64 done = 0;

    while (done < frameCount && s->finished == 0)
    {
        int block = (int)(frameCount - done);
        if (block > TSF_RENDER_BLOCK) block = TSF_RENDER_BLOCK;

        // このブロックの終わりまでに来ているメッセージを渡す
        s->msec += block * (1000.0 / TSF_OUTPUT_RATE);
        while (s->next != nullptr && s->msec >= s->next->time)
        {
            Midi_Handle(s->next);
            s->next = s->next->next;
        }
        tsf_render_float(g_Synth, out + done * TSF_OUTPUT_CHANNELS, block, 0);
        done += (ma_uint64)block;

        // 最後まで来たら、ループなら先頭へ、そうでなければ終わる
        if (s->next == nullptr && s->msec >= s->length)
        {
            if (s->loop != 0) Midi_Rewind(s);
            else s->finished = 1;
        }
    }

    if (pFramesRead != nullptr) *pFramesRead = done;
    return s->finished != 0 ? MA_AT_END : MA_SUCCESS;
}

static ma_result Midi_OnGetDataFormat(ma_data_source* pDataSource, ma_format* pFormat, ma_uint32* pChannels, ma_uint32* pSampleRate, ma_channel* pChannelMap, size_t channelMapCap)
{
    (void)pDataSource;
    *pFormat = ma_format_f32;
    *pChannels = TSF_OUTPUT_CHANNELS;
    *pSampleRate = TSF_OUTPUT_RATE;
    if (pChannelMap != nullptr) ma_channel_map_init_standard(ma_standard_channel_map_default, pChannelMap, channelMapCap, TSF_OUTPUT_CHANNELS);
    return MA_SUCCESS;
}

static ma_result Midi_OnGetCursor(ma_data_source* pDataSource, ma_uint64* pCursor)
{
    MidiSource* s = (MidiSource*)pDataSource;
    *pCursor = (ma_uint64)(s->msec * TSF_OUTPUT_RATE / 1000.0);
    return MA_SUCCESS;
}

static ma_data_source_vtable g_MidiVtable =
{
    Midi_OnRead,
    nullptr,                // onSeek
    Midi_OnGetDataFormat,
    Midi_OnGetCursor,
    nullptr,                // onGetLength
    nullptr,                // onSetLooping
    0
};

// 鳴らしているものを止めて、後始末する
static void Midi_StopPlayer()
{
    if (g_Active != 0)
    {
        ma_sound_uninit(&g_Sound);
        ma_data_source_uninit(&g_Source.base);
        g_Active = 0;
    }
    if (g_Tml != nullptr)
    {
        tml_free(g_Tml);
        g_Tml = nullptr;
    }
}

// SoundFont を読む（読めていれば何もしない。読めなかったときは、次の演奏のときに、また探す）
static int Midi_EnsureSoundFont()
{
    if (g_Synth != nullptr) return 0;

    g_Synth = tsf_load_filename(SOUNDFONT_FILE_NAME);
    if (g_Synth == nullptr) return -1;

    tsf_set_output(g_Synth, TSF_STEREO_INTERLEAVED, TSF_OUTPUT_RATE, 0.0f);
    return 0;
}

// 音量（0〜255）を、倍率にする（本家の DirectMusic の式。100分の1デシベル。255 は最大）
static float Midi_VolumeToRatio(int Volume)
{
    if (Volume == 255) return 1.0f;
    const double hundredthDecibel = 10000.0 / 256.0 * Volume - 10000.0;
    return (float)std::pow(10.0, hundredthDecibel / 100.0 / 20.0);
}

int MusicPF_Init()
{
    return 0;
}

int MusicPF_End()
{
    Midi_StopPlayer();
    if (g_Synth != nullptr)
    {
        tsf_close(g_Synth);
        g_Synth = nullptr;
    }
    return 0;
}

int MusicPF_Load(MusicHandleData* Data)
{
    (void)Data;
    return 0;
}

int MusicPF_Terminate(MusicHandleData* Data)
{
    (void)Data;
    return 0;
}

int MusicPF_Play(MusicHandleData* Data, int PlayType)
{
    Midi_StopPlayer();

    if (Midi_EnsureSoundFont() < 0) return -1;

    // MIDI として読む（読めなければ -1。PlayMusic は、そのあと音声ファイルとして再生する）
    if (Data->DataSize == 0 || Data->DataSize > 0x7fffffffu) return -1;
    g_Tml = tml_load_memory(Data->DataImage, (int)Data->DataSize);
    if (g_Tml == nullptr) return -1;

    std::memset(&g_Source, 0, sizeof(g_Source));
    g_Source.first = g_Tml;
    g_Source.loop = PlayType == DX_PLAYTYPE_LOOP ? 1 : 0;
    tml_get_info(g_Tml, nullptr, nullptr, nullptr, nullptr, &g_Source.length);
    Midi_Rewind(&g_Source);

    ma_data_source_config config = ma_data_source_config_init();
    config.vtable = &g_MidiVtable;
    if (ma_data_source_init(&config, &g_Source.base) != MA_SUCCESS)
    {
        tml_free(g_Tml);
        g_Tml = nullptr;
        return -1;
    }
    if (ma_sound_init_from_data_source(&g_SoundEngine, &g_Source, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &g_Sound) != MA_SUCCESS)
    {
        ma_data_source_uninit(&g_Source.base);
        tml_free(g_Tml);
        g_Tml = nullptr;
        return -1;
    }
    ma_sound_set_volume(&g_Sound, g_VolumeRatio);
    if (ma_sound_start(&g_Sound) != MA_SUCCESS)
    {
        ma_sound_uninit(&g_Sound);
        ma_data_source_uninit(&g_Source.base);
        tml_free(g_Tml);
        g_Tml = nullptr;
        return -1;
    }
    g_Active = 1;
    Data->StartTime = 0;
    return 0;
}

int MusicPF_Stop(MusicHandleData* Data)
{
    (void)Data;
    Midi_StopPlayer();
    return 0;
}

// 鳴り終わっていたら、停止中にする
static void Midi_CheckEnd(MusicHandleData* Data)
{
    if (Data->PlayFlag == TRUE && g_Active != 0 && ma_sound_at_end(&g_Sound))
    {
        Data->PlayFlag = FALSE;
    }
}

int MusicPF_Check(MusicHandleData* Data)
{
    Midi_CheckEnd(Data);
    return Data->PlayFlag;
}

int MusicPF_Process(MusicHandleData* Data)
{
    Midi_CheckEnd(Data);
    return 0;
}

// 現在の再生位置（ミリ秒。曲の中での位置。ループすると 0 に戻る）
int MusicPF_GetMemPosition(MusicHandleData* Data)
{
    (void)Data;
    return MusicPF_GetPosition();
}

int MusicPF_SetVolume(int Volume)
{
    g_VolumeRatio = Midi_VolumeToRatio(Volume);
    if (g_Active != 0) ma_sound_set_volume(&g_Sound, g_VolumeRatio);
    return 0;
}

int MusicPF_GetPosition()
{
    if (g_Active == 0) return -1;
    return (int)g_Source.msec;
}

#endif // !_WIN32

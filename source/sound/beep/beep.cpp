#include "../sound.h"
#include "../sound_internal.h"
#include <mutex>

// ------------------------------------------------------------------------------------------------
// ビープ音（SetBeepFrequency / PlayBeep / StopBeep）
//   本家は、1 周期ぶんの正弦波をサウンドバッファに繰り返し書き込んで鳴らす。
//   ここでは miniaudio の波形ジェネレータ（ma_waveform）を、1 つの ma_sound に繋いで鳴らす。
//   数値は本家と同じ。サンプルレート 44100・モノラル・振幅 32765/32768。
//   開始と停止のプチッというノイズを避ける 16ms の待ちは、短いフェードで代用する。
// ------------------------------------------------------------------------------------------------

static const int BEEP_SAMPLES_PER_SEC = 44100;                          // 本家の SOUND_BEEP_SAMPLEPERSEC
static const int BEEP_MAX_FREQUENCY = BEEP_SAMPLES_PER_SEC / 2;         // これを超える周波数は -1
static const int BEEP_DEFAULT_FREQUENCY = 1500;                         // 本家の SOUND_DEFAULT_BEEP_FREQUENCY
static const int BEEP_FADE_MILLISEC = 16;                               // 本家の SOUND_BEEP_PLAY_VOLUME_DELAY / SOUND_BEEP_STOP_DELAY
static const double BEEP_AMPLITUDE = 32765.0 / 32768.0;                 // 本家は 32765（16bit）

// miniaudio は、初期化後に別スレッドからこれらを読み続けるため、関数の外に置く
static ma_waveform g_BeepWaveform;
static ma_sound g_BeepSound;
static int g_BeepInitialized = 0;       // 波形と音を作ったか（最初に鳴らす・周波数を決めるときに作る）
static int g_BeepFrequency = 0;         // 0 は未設定（本家の SoundSysData.BeepFrequency）
static int g_BeepPlay = 0;              // 再生中か（本家の SoundSysData.BeepPlay）
static std::mutex g_BeepMutex;

// 波形と音を作る（作ってあれば何もしない）
static int Beep_Create(int Frequency)
{
    if (g_BeepInitialized != 0) return 0;

    ma_waveform_config config = ma_waveform_config_init(ma_format_f32, 1, BEEP_SAMPLES_PER_SEC, ma_waveform_type_sine, BEEP_AMPLITUDE, (double)Frequency);
    if (ma_waveform_init(&config, &g_BeepWaveform) != MA_SUCCESS) return -1;

    // 3D の聞こえ方（距離・向き）は、ビープ音には掛けない
    if (ma_sound_init_from_data_source(&g_SoundEngine, &g_BeepWaveform, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &g_BeepSound) != MA_SUCCESS)
    {
        ma_waveform_uninit(&g_BeepWaveform);
        return -1;
    }
    g_BeepInitialized = 1;
    return 0;
}

// 後始末（Sound_End から、エンジンを消す前に呼ぶ）
void Beep_End()
{
    std::lock_guard<std::mutex> lock(g_BeepMutex);
    if (g_BeepInitialized != 0)
    {
        ma_sound_uninit(&g_BeepSound);          // 音を先に、波形をあとに消す
        ma_waveform_uninit(&g_BeepWaveform);
    }
    g_BeepInitialized = 0;
    g_BeepFrequency = 0;
    g_BeepPlay = 0;
}

// 周波数を設定する（g_BeepMutex を取ってから呼ぶ）
static int Beep_SetFrequency(int Freq)
{
    // 不正な周波数の場合は何もせず終了（本家は 0 と上限だけ調べる。負の値は本家だと壊れるので、ここで弾く）
    if (Freq <= 0 || Freq > BEEP_MAX_FREQUENCY) return -1;
    if (Sound_IsInitialized() == 0) return -1;

    // 周波数が全く同じ場合は何もせずに終了
    if (g_BeepFrequency == Freq) return 0;

    if (g_BeepInitialized == 0)
    {
        if (Beep_Create(Freq) < 0) return -1;
    }
    else
    {
        ma_waveform_set_frequency(&g_BeepWaveform, (double)Freq);   // 鳴らしている間でも、位相がつながったまま変わる
    }
    g_BeepFrequency = Freq;
    return 0;
}

// ビープ音周波数設定関数
int SetBeepFrequency(int Freq)
{
    std::lock_guard<std::mutex> lock(g_BeepMutex);
    return Beep_SetFrequency(Freq);
}

// ビープ音を再生する
int PlayBeep(void)
{
    if (Sound_IsInitialized() == 0) return -1;

    std::lock_guard<std::mutex> lock(g_BeepMutex);

    // 再生中だった場合はなにもしないで終了
    if (g_BeepPlay != 0) return 0;

    // 周波数が設定されていなかったらデフォルトの周波数を設定
    if (g_BeepFrequency == 0)
    {
        if (Beep_SetFrequency(BEEP_DEFAULT_FREQUENCY) < 0) return -1;
    }

    // 止める途中（フェードアウト中）だったときのために、停止の予約を取り消してから鳴らす
    ma_sound_set_stop_time_in_pcm_frames(&g_BeepSound, ~(ma_uint64)0);
    ma_sound_set_fade_in_milliseconds(&g_BeepSound, 0.0f, 1.0f, BEEP_FADE_MILLISEC);    // 無音から上げる
    if (ma_sound_start(&g_BeepSound) != MA_SUCCESS) return -1;

    g_BeepPlay = 1;
    return 0;
}

// ビープ音を止める
int StopBeep(void)
{
    if (Sound_IsInitialized() == 0) return -1;

    std::lock_guard<std::mutex> lock(g_BeepMutex);

    // 再生中ではなかったら何もせずに終了
    if (g_BeepPlay == 0) return 0;

    // すぐ止めず、音量を下げながら止める
    ma_sound_stop_with_fade_in_milliseconds(&g_BeepSound, BEEP_FADE_MILLISEC);

    g_BeepPlay = 0;
    return 0;
}

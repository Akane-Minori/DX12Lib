#include "sound.h"

// miniaudio の実装は、このファイルだけに持たせる
// sound_internal.h が miniaudio.h を読むので、それより前に定義しておく
#define MINIAUDIO_IMPLEMENTATION
#include "sound_internal.h"
#include "../system/system.h"
#include "../system/log/log.h"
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

// メモリ上の音声ファイルのデータを、名前を付けてリソースマネージャーに登録する( 同じ名前の２回目以降は何もせず成功 )。data は、プログラム終了まで有効であること
bool Sound_RegisterEncodedData(const char* Name, const void* Data, size_t Size)
{
    const ma_result result = ma_resource_manager_register_encoded_data(&g_SoundResourceManager, Name, Data, Size);
    return result == MA_SUCCESS || result == MA_ALREADY_EXISTS;
}
int g_EngineInitialized = 0;


// ------------------------------------------------------------------------------------------------
// 再生デバイスの情報をログに書く( 本家の Log.txt と同じ形式。miniaudio が取れない項目は書かない )
// ------------------------------------------------------------------------------------------------
static void LogSoundDevice()
{
    ma_device* pDevice = ma_engine_get_device(&g_SoundEngine);
    if (pDevice == nullptr || pDevice->pContext == nullptr) return;

    const char* BackendName = ma_get_backend_name(pDevice->pContext->backend);
    LogFileFmtAdd("%s の初期化を行います", BackendName);
    LogFileTabAdd();
    LogFileFmtAdd("デバイス名 : %s", pDevice->playback.name);
    if (pDevice->playback.internalSampleRate != 0)
    {
        const double LatencyMs = (double)pDevice->playback.internalPeriodSizeInFrames * (double)pDevice->playback.internalPeriods * 1000.0
            / (double)pDevice->playback.internalSampleRate;
        LogFileFmtAdd("遅延時間           : %.3f ms", LatencyMs);
    }
    LogFileFmtAdd("チャンネル数  　   : %d ch", (int)pDevice->playback.internalChannels);
    LogFileFmtAdd("量子化ビット深度   : %d bit", (int)ma_get_bytes_per_sample(pDevice->playback.internalFormat) * 8);
    LogFileFmtAdd("サンプリングレート : %d Hz", (int)pDevice->playback.internalSampleRate);
    LogFileFmtAdd(pDevice->playback.internalFormat == ma_format_f32 ? "データ形式         : 浮動小数点型" : "データ形式         : 整数型");
    LogFileFmtAdd(pDevice->playback.shareMode == ma_share_mode_exclusive ? "動作モード         : 排他モード" : "動作モード         : 共有モード");
    LogFileTabSub();
    LogFileFmtAdd("%s の初期化は正常に終了しました", BackendName);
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
    // Ogg Vorbis を読めるようにする
    resourceConfig.ppCustomDecodingBackendVTables = Sound_GetCustomDecodingBackends(&resourceConfig.customDecodingBackendCount);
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
    LogSoundDevice();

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
    // ビープ音（エンジンより先に消す）
    Beep_End();

    ma_engine_uninit(&g_SoundEngine);
    // エンジンのあとに解放する
    ma_resource_manager_uninit(&g_SoundResourceManager);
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





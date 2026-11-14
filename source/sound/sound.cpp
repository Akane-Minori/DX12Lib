#include "sound.h"

// miniaudio の実装は、このファイルだけに持たせる
// sound_internal.h が miniaudio.h を読むので、それより前に定義しておく
#define MINIAUDIO_IMPLEMENTATION
#include "sound_internal.h"



// オーディオエンジン
// miniaudio は、初期化後に別スレッドからこの変数を読み書きし続けるため、
// 関数内のローカル変数にしてはいけない（関数を抜けた時点で領域が解放されてしまう）
ma_engine g_SoundEngine;
static int g_EngineInitialized = 0;

int Sound_Init()
{
    // 既に初期化済みなら何もしない
    if (g_EngineInitialized != 0)
    {
        return 0;
    }

    // オーディオエンジンの初期化
    ma_result result = ma_engine_init(NULL, &g_SoundEngine);
    if (result != MA_SUCCESS) {
        return -1;
    }

    g_EngineInitialized = 1;
    return 0;
}

int Sound_End()
{
    // 初期化されていなければ何もしない
    if (g_EngineInitialized == 0)
    {
        return 0;
    }

    ma_engine_uninit(&g_SoundEngine);
    g_EngineInitialized = 0;
    return 0;
}

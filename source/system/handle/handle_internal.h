#pragma once
#include <chrono>
#include <mutex>
#include <stddef.h>
#include <thread>

// ------------------------------------------------------------------------------------------------
// ハンドル値の構造（32bit の int）
//   bit31      : エラー用（正常なハンドルは常に 0）
//   bit26〜30  : ハンドルの種類（最大 32 種）
//   bit18〜25  : 照合ID（8bit）。使い回された添字の古いハンドルを弾くために使う
//   bit0〜17   : 配列の添字（最大 262144 個）
// ------------------------------------------------------------------------------------------------
enum
{
    HANDLEVALUE_INDEX_MASK = 0x0003ffff,
    HANDLEVALUE_INDEX_MAX = 0x00040000,
    HANDLEVALUE_CHECK_MASK = 0x03fc0000,
    HANDLEVALUE_CHECK_ADDRESS = 18,
    HANDLEVALUE_CHECK_MAX = 256,
    HANDLEVALUE_TYPE_MASK = 0x7c000000,
    HANDLEVALUE_TYPE_ADDRESS = 26,
    HANDLEVALUE_TYPE_MAX = 32,
};

const unsigned int HANDLEVALUE_ERROR_MASK = 0x80000000u;

// ハンドル値から種類を取り出す
inline int HandleValue_GetType(int Handle)
{
    return (int)(((unsigned int)Handle & HANDLEVALUE_TYPE_MASK) >> HANDLEVALUE_TYPE_ADDRESS);
}

// ハンドル値から配列の添字を取り出す
inline int HandleValue_GetIndex(int Handle)
{
    return Handle & HANDLEVALUE_INDEX_MASK;
}

// ハンドル値から照合IDを取り出す
inline int HandleValue_GetCheckID(int Handle)
{
    return (Handle & HANDLEVALUE_CHECK_MASK) >> HANDLEVALUE_CHECK_ADDRESS;
}

// エラービットが立っていれば 1
inline int HandleValue_HasError(int Handle)
{
    return ((unsigned int)Handle & HANDLEVALUE_ERROR_MASK) != 0 ? 1 : 0;
}

// 種類・添字・照合IDからハンドル値を作る
inline int HandleValue_Make(int Type, int Index, int CheckID)
{
    return Index | (Type << HANDLEVALUE_TYPE_ADDRESS) | (CheckID << HANDLEVALUE_CHECK_ADDRESS);
}

// ------------------------------------------------------------------------------------------------
// 各ハンドルの共通ヘッダ
// 種類ごとのデータ構造体は、先頭のメンバとして必ずこれを置く（ゼロクリアして確保されるため、
// この構造体には、コンストラクタを持つ型を入れない）
// ------------------------------------------------------------------------------------------------
struct HandleInfo
{
    int Handle;                                     // 自分のハンドル値
    int ID;                                         // 照合ID
    size_t AllocSize;                               // 確保しているメモリのサイズ
    int* DeleteFlag;                                // 削除時に -1 を書き込む先（未設定なら NULL）

    // 非同期読み込み（ステップ5で使う）
    int ASyncLoadCount;                             // 非同期読み込み処理の対象になっている数
    int ASyncLoadResult;                            // 非同期読み込みの結果
    int ASyncDataNumber;                            // 非同期読み込みのジョブ番号（-1 は未割り当て）
    int ASyncLoadFinishDeleteRequestFlag;           // 非同期読み込みが完了したら削除するか
    void (*ASyncLoadFinishCallback)(int Handle, void* Data);    // 完了時に呼ぶ関数
    void* ASyncLoadFinishCallbackData;              // その引数

    // 削除リクエストリスト（種類ごとの HandleTable が先頭と末尾を持つ）
    int DeleteRequestFlag;                          // 削除リクエストに登録されているか
    HandleInfo* DeleteRequestNewer;                 // より新しく登録されたもの
    HandleInfo* DeleteRequestOlder;                 // より古く登録されたもの
};

// ハンドルの種類ごとの関数（本家と同じ形）
typedef int (*HandleInitializeFunction)(HandleInfo* Info);      // 作成直後に呼ぶ
typedef int (*HandleTerminateFunction)(HandleInfo* Info);       // 削除直前に呼ぶ。1 を返すと削除をキャンセルする
typedef int (*HandleDumpFunction)(HandleInfo* Info);            // ダンプ用
typedef int (*HandleDeleteCancelCheckFunction)(HandleInfo* Info);   // 全削除のとき、残したければ 0 以外を返す

// ------------------------------------------------------------------------------------------------
// ハンドルの種類ごとの管理テーブル（本家の HANDLEMANAGE）
// メンバは直接触らず、下の関数を通して使う
//
// ・ロックは再帰ロック（本家の CRITICAL_SECTION と同じ）
// ・全ハンドルのリストは持たない（本家でも Network でしか使っていない）
// ・ハンドルのデータは std::calloc で確保する（確保に失敗したら -1 を返す）
// ------------------------------------------------------------------------------------------------
struct HandleTable
{
    int InitializeFlag = 0;                         // 初期化済みか
    HandleInfo** Handle = nullptr;                  // ハンドルのデータの配列（長さ MaxNum、空きは NULL）
    int HandleTypeMask = 0;                         // 種類のマスク（種類 << 26）
    size_t OneSize = 0;                             // 1ハンドルあたりのサイズ
    int MaxNum = 0;                                 // 最大数
    int Num = 0;                                    // 現在数
    int AreaMin = 0;                                // 使用中の添字の最小
    int AreaMax = 0;                                // 使用中の添字の最大
    int NextID = 0;                                 // 次に割り当てる照合ID（破棄後も保持する）
    std::recursive_mutex CriticalSection;           // この種類のロック
    HandleInitializeFunction InitializeFunction = nullptr;
    HandleTerminateFunction TerminateFunction = nullptr;
    HandleDumpFunction DumpInfoFunction = nullptr;
    char Name[64] = {};                             // 種類の名前（ログ用）
    int DeleteRequestHandleNum = 0;                 // 削除リクエスト中の数
    HandleInfo* DeleteRequestNewest = nullptr;      // 削除リクエストのうち、最も新しいもの
    HandleInfo* DeleteRequestOldest = nullptr;      // 削除リクエストのうち、最も古いもの
};

// 初期化する。成功で 0。初期化済み、引数が不正、メモリ確保に失敗した場合は -1
//   HandleType : ハンドルの種類（0〜31）
//   OneSize    : 1ハンドルあたりのサイズ（sizeof(HandleInfo) 以上）
//   MaxNum     : 最大数（1〜262144）
int HandleTable_Initialize(HandleTable* Table, int HandleType, size_t OneSize, int MaxNum,
    HandleInitializeFunction InitializeFunction, HandleTerminateFunction TerminateFunction,
    HandleDumpFunction DumpInfoFunction, const char* Name);

// 後始末する（全ハンドルを削除する）。成功で 0、未初期化なら -1
int HandleTable_Terminate(HandleTable* Table);

// ハンドルを作る。成功でハンドル値、失敗で -1
//   ASyncThread : 非同期スレッドから呼ぶ場合は 0 以外（非同期カウントが 1 で始まる）
//   Handle      : 作りたいハンドル値の指定（使わなければ -1）
int HandleTable_Add(HandleTable* Table, int ASyncThread, int Handle);

// ハンドルを削除する。成功で 0、失敗で -1
//   ASyncLoadFlag / ASyncThread のどちらかが 0 以外なら、削除リクエストに登録するだけ
int HandleTable_Sub(HandleTable* Table, int Handle, int ASyncLoadFlag, int ASyncThread);

// ハンドルの情報を取得する。未初期化・無効なハンドルなら NULL
//   （本家の GetHandleInfo / HANDLECHK_ASYNC と同じ。非同期読み込みの完了は待たない）
HandleInfo* HandleTable_Find(HandleTable* Table, int Handle);

// ハンドルのデータのサイズを変更する。成功で 0、失敗で -1
//   増えた部分は初期化されない。非同期読み込み中でないことが前提
int HandleTable_Realloc(HandleTable* Table, int Handle, size_t NewSize);

// 全ハンドルを削除する。成功で 0、未初期化なら -1
//   DeleteCancelCheckFunction が 0 以外を返したハンドルは残す
//   削除リクエストに登録済みのハンドルも削除する（本家は終わらなくなる）
//   注意：TerminateFunction が 1 を返し続けるハンドルがあると、終わらない（本家と同じ）
int HandleTable_SubAll(HandleTable* Table, HandleDeleteCancelCheckFunction DeleteCancelCheckFunction);

// 削除リクエストに登録されたハンドルを、古いものから削除する（本家の DeleteRequestHandleDelete の1種類分）
//   StartTime : 処理の開始時刻（全種類で共通の値を渡す）。ここから 2ms 以上経つと、その種類の処理を打ち切る
//   非同期読み込み中（ASyncLoadCount != 0）のハンドルは飛ばす
//   戻り値    : この種類に残っている削除リクエストの数（未初期化なら 0）
//   TerminateFunction が 1 を返したハンドルは、削除されずにリストから外れる
const int HANDLE_DELETE_REQUEST_TIME_LIMIT_MS = 2;
int HandleTable_ProcessDeleteRequests(HandleTable* Table, std::chrono::steady_clock::time_point StartTime);

// ハンドルが削除されたときに -1 が書き込まれる変数を登録する。成功で 0、無効なら -1
int HandleTable_SetDeleteFlag(HandleTable* Table, int Handle, int* DeleteFlag);

// ハンドルの数／最大数を返す（初期化の確認はしない）
int HandleTable_GetNum(HandleTable* Table);
int HandleTable_GetMaxNum(HandleTable* Table);

// 全ハンドルについて DumpInfoFunction を呼ぶ。成功で 0、未初期化なら -1
int HandleTable_Dump(HandleTable* Table);

// ------------------------------------------------------------------------------------------------
// 全種類のハンドル管理（本家の HandleManageArray と、それを回す処理）
// ------------------------------------------------------------------------------------------------

// 種類（0〜31）に対応する HandleTable を返す。範囲外なら NULL
// 種類ごとの HandleTable_Initialize は、各機能（画像・音など）の側で呼ぶ
HandleTable* HandleManager_GetTable(int HandleType);

// 今のスレッドをメインスレッドとして記録する（DX12Lib_Init から呼ぶ想定）
void HandleManager_SetMainThread();

// 今のスレッドがメインスレッドなら 1。記録前、または別のスレッドなら 0
int HandleManager_IsMainThread();

// 削除リクエストが来ているハンドルを、全種類について削除する（本家の DeleteRequestHandleDelete）
//   メインスレッド専用。そうでなければ -1。成功で 0
//   AllDelete : 0 以外なら、全て削除できるまで繰り返す（非同期読み込み中のハンドルがあれば、終わるまで待つ）
//   2ms の打ち切り時刻は、この関数に入った時刻を全種類で共通に使う（再試行でも更新しない。本家と同じ）
int DeleteRequestHandleDelete(int AllDelete);

// ------------------------------------------------------------------------------------------------
// 有効判定（待つ版）と、非同期読み込みのカウント
// ------------------------------------------------------------------------------------------------

// ハンドルの有効判定（本家の HANDLECHK）。有効なら HandleInfo*、無効なら NULL
//   HandleTable_Find の判定（1〜6）に加えて、非同期読み込み中のハンドルを待つ／今すぐ処理する
//     ASyncLoadCount が 2 以上、またはジョブ番号が無い（< 0） → 完了まで待つ（メインスレッド専用）
//     それ以外                                              → ジョブをメインスレッドで今すぐ処理する
//   待ち／処理が失敗しても、その後に非同期読み込みが完了していれば有効とする（本家は無効にしてしまう）
//   待っている間に消えたハンドルや、同じ枠が別のハンドルに使われた場合は無効（種類・ID・添字を照合し直す）
//   各種類の公開関数（描画など）の先頭で使う。非同期の完了を待たなくてよい内部処理は HandleTable_Find を使う
HandleInfo* HandleTable_Check(HandleTable* Table, int Handle);

// 非同期読み込みの対象の数を 1 増やし、ジョブ番号を保存する。成功で 0、無効なら -1
//   ローダーは、ジョブを登録する「前」にこれを呼ぶ（DataNumber には -1 を渡す）。
//   ジョブを登録して番号が分かったら SetASyncDataNumber で入れる。
//   登録の後に呼ぶと、ジョブが先に終わって Dec された場合に、カウントが狂う（本家の問題 D2）
int IncASyncLoadCount(int Handle, int DataNumber);

// ジョブ番号だけを設定する。成功で 0、無効なら -1
int SetASyncDataNumber(int Handle, int DataNumber);

// 非同期読み込みの対象の数を 1 減らす。成功で 0、無効なら -1（0 を下回るかのチェックはしない。本家と同じ）
//   0 になったら、完了コールバックがあれば呼び、完了後削除の指定があれば削除リクエストに積む
//   コールバックと削除リクエストへの登録は、ロックを持ったまま行う（本家と同じ）
int DecASyncLoadCount(int Handle);

// 完了後に削除する指定が立っていれば 1、立っていなければ 0。無効なら -1
int GetASyncLoadFinishDeleteFlag(int Handle);

// 非同期読み込みが完了するまで待つ。メインスレッド専用（そうでなければ -1）。無効なら -1。成功で 0
//   待つ間はロックを手放し、ワーカーからの依頼を処理する。待っている間にハンドルが無効になったら -1
int WaitASyncLoad(int Handle);

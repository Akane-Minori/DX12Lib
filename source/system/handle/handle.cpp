#include "handle_internal.h"
#include "handle.h"
#include "async_loader_internal.h"
#include <chrono>
#include <thread>
#include <stdlib.h>
#include <string.h>

// ------------------------------------------------------------------------------------------------
// 内部関数
// ------------------------------------------------------------------------------------------------

// 初期化前の状態に戻す（NextID と、ロック本体は残す）
static void HandleTable_Reset(HandleTable* Table)
{
    Table->InitializeFlag = 0;
    Table->Handle = nullptr;
    Table->HandleTypeMask = 0;
    Table->OneSize = 0;
    Table->MaxNum = 0;
    Table->Num = 0;
    Table->AreaMin = 0;
    Table->AreaMax = 0;
    Table->InitializeFunction = nullptr;
    Table->TerminateFunction = nullptr;
    Table->DumpInfoFunction = nullptr;
    memset(Table->Name, 0, sizeof(Table->Name));
    Table->DeleteRequestHandleNum = 0;
    Table->DeleteRequestNewest = nullptr;
    Table->DeleteRequestOldest = nullptr;
}

// ハンドルの有効判定（本家の HANDLECHK_ASYNC）。ロックを取得済みであること
// 次のどれか1つでも当てはまると無効（NULL を返す）
//   1. 未初期化  2. エラービットが立っている  3. 種類が違う  4. 添字が最大数以上
//   5. その枠が空  6. 照合IDが一致しない
static HandleInfo* HandleTable_FindLocked(HandleTable* Table, int Handle)
{
    if (Table->InitializeFlag == 0)
    {
        return nullptr;
    }
    if (HandleValue_HasError(Handle))
    {
        return nullptr;
    }
    if ((Handle & HANDLEVALUE_TYPE_MASK) != Table->HandleTypeMask)
    {
        return nullptr;
    }
    const int index = HandleValue_GetIndex(Handle);
    if (index >= Table->MaxNum)
    {
        return nullptr;
    }
    HandleInfo* info = Table->Handle[index];
    if (info == nullptr)
    {
        return nullptr;
    }
    if (info->ID != HandleValue_GetCheckID(Handle))
    {
        return nullptr;
    }
    return info;
}

// ハンドル値の種類から、その種類のテーブルを返す（範囲外は NULL）
static HandleTable* HandleTable_FromHandle(int Handle)
{
    return HandleManager_GetTable(HandleValue_GetType(Handle));
}

// 非同期読み込みが完了するまで待つ。ロックを持たずに呼ぶこと
//   待つ間は、ロックを手放し、ワーカーからのメインスレッドへの依頼を処理する
//   SleepMs が 0 のときは、眠らずに他のスレッドへ処理を譲る
//   戻り値：完了した 0 ／ 待っている間にハンドルが無効になった -1
static int HandleTable_WaitLoadFinish(HandleTable* Table, int Handle, int SleepMs)
{
    for (;;)
    {
        {
            std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);
            HandleInfo* info = HandleTable_FindLocked(Table, Handle);
            if (info == nullptr)
            {
                return -1;
            }
            if (info->ASyncLoadCount == 0)
            {
                return 0;
            }
        }

        AsyncLoader_ProcessMainThreadRequests();

        if (SleepMs > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(SleepMs));
        }
        else
        {
            std::this_thread::yield();
        }
    }
}

// 削除リクエストリストの先頭（最新）に追加する
static void DeleteRequestList_Add(HandleTable* Table, HandleInfo* Info)
{
    Info->DeleteRequestNewer = nullptr;
    Info->DeleteRequestOlder = Table->DeleteRequestNewest;
    if (Table->DeleteRequestNewest != nullptr)
    {
        Table->DeleteRequestNewest->DeleteRequestNewer = Info;
    }
    Table->DeleteRequestNewest = Info;
    if (Table->DeleteRequestOldest == nullptr)
    {
        Table->DeleteRequestOldest = Info;
    }
    Info->DeleteRequestFlag = 1;
    Table->DeleteRequestHandleNum++;
}

// 削除リクエストリストから外す
static void DeleteRequestList_Remove(HandleTable* Table, HandleInfo* Info)
{
    if (Info->DeleteRequestNewer != nullptr)
    {
        Info->DeleteRequestNewer->DeleteRequestOlder = Info->DeleteRequestOlder;
    }
    else
    {
        Table->DeleteRequestNewest = Info->DeleteRequestOlder;
    }
    if (Info->DeleteRequestOlder != nullptr)
    {
        Info->DeleteRequestOlder->DeleteRequestNewer = Info->DeleteRequestNewer;
    }
    else
    {
        Table->DeleteRequestOldest = Info->DeleteRequestNewer;
    }
    Info->DeleteRequestNewer = nullptr;
    Info->DeleteRequestOlder = nullptr;
    Info->DeleteRequestFlag = 0;
    Table->DeleteRequestHandleNum--;
}

// 実際の削除処理（本家の SubHandleBase）
static int HandleTable_SubBase(HandleTable* Table, int Handle)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }

    std::unique_lock<std::recursive_mutex> lock(Table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(Table, Handle);
    if (info == nullptr)
    {
        return -1;
    }
    const int index = HandleValue_GetIndex(Handle);

    // 非同期読み込み中の場合は、ジョブを取り消すか、完了を待つ
    if (info->ASyncLoadCount != 0)
    {
        // ジョブ番号が無い、またはジョブが実行中で取り消せない（-2）場合は、完了を待つ
        // 取り消せた（0）、または既に無い（-1）場合は、そのまま削除に進む
        if (info->ASyncDataNumber < 0 || AsyncLoader_DeleteJob(info->ASyncDataNumber, 1) < -1)
        {
            // ロックを手放して待つ（ワーカーの DecASyncLoadCount が、同じロックを必要とするため）
            lock.unlock();
            const int waitResult = HandleTable_WaitLoadFinish(Table, Handle, 0);
            lock.lock();
            if (waitResult < 0)
            {
                return -1;
            }

            // 待っている間に変わっていないか、照合し直す
            info = HandleTable_FindLocked(Table, Handle);
            if (info == nullptr)
            {
                return -1;
            }
        }
    }

    // ハンドルの種類ごとの後始末。戻り値が 1 の場合は削除をキャンセルする
    if (Table->TerminateFunction != nullptr)
    {
        if (Table->TerminateFunction(info) == 1)
        {
            // 削除リクエストされていたら取り消す
            if (info->DeleteRequestFlag)
            {
                DeleteRequestList_Remove(Table, info);
            }
            return 0;
        }
    }

    // 削除フラグに -1 を代入する
    if (info->DeleteFlag != nullptr)
    {
        *info->DeleteFlag = -1;
    }

    // 削除リクエストされていたらリストから外す
    if (info->DeleteRequestFlag)
    {
        DeleteRequestList_Remove(Table, info);
    }

    // データを解放して、枠を空にする
    free(info);
    Table->Handle[index] = nullptr;
    Table->Num--;

    // 使用中の範囲を更新する
    if (Table->Num == 0)
    {
        Table->AreaMax = 0;
        Table->AreaMin = 0;
    }
    else if (index == Table->AreaMax)
    {
        while (Table->Handle[Table->AreaMax] == nullptr)
        {
            Table->AreaMax--;
        }
    }
    else if (index == Table->AreaMin)
    {
        while (Table->Handle[Table->AreaMin] == nullptr)
        {
            Table->AreaMin++;
        }
    }

    return 0;
}

// ------------------------------------------------------------------------------------------------
// 初期化・後始末
// ------------------------------------------------------------------------------------------------
int HandleTable_Initialize(HandleTable* Table, int HandleType, size_t OneSize, int MaxNum,
    HandleInitializeFunction InitializeFunction, HandleTerminateFunction TerminateFunction,
    HandleDumpFunction DumpInfoFunction, const char* Name)
{
    if (Table->InitializeFlag)
    {
        return -1;
    }
    // 本家にはない引数の検査（範囲外の値でメモリを壊さないため）
    if (HandleType < 0 || HandleType >= HANDLEVALUE_TYPE_MAX ||
        OneSize < sizeof(HandleInfo) ||
        MaxNum < 1 || MaxNum > HANDLEVALUE_INDEX_MAX)
    {
        return -1;
    }

    HandleInfo** array = (HandleInfo**)calloc((size_t)MaxNum, sizeof(HandleInfo*));
    if (array == nullptr)
    {
        return -1;
    }

    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);

    HandleTable_Reset(Table);
    Table->Handle = array;
    Table->HandleTypeMask = HandleType << HANDLEVALUE_TYPE_ADDRESS;
    Table->OneSize = OneSize;
    Table->MaxNum = MaxNum;
    Table->InitializeFunction = InitializeFunction;
    Table->TerminateFunction = TerminateFunction;
    Table->DumpInfoFunction = DumpInfoFunction;
    if (Name != nullptr)
    {
        // 名前をコピーする（長すぎる場合は切り詰める。Reset でゼロクリア済みなので終端は保証される）
        for (size_t i = 0; i < sizeof(Table->Name) - 1 && Name[i] != '\0'; i++)
        {
            Table->Name[i] = Name[i];
        }
    }
    Table->InitializeFlag = 1;
    return 0;
}

int HandleTable_Terminate(HandleTable* Table)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }

    // すべてのハンドルを削除する
    HandleTable_SubAll(Table, nullptr);

    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);
    free(Table->Handle);
    HandleTable_Reset(Table);
    return 0;
}

// ------------------------------------------------------------------------------------------------
// ハンドルの作成
// ------------------------------------------------------------------------------------------------
int HandleTable_Add(HandleTable* Table, int ASyncThread, int Handle)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }

    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);

    // 追加できない場合は終了
    if (Table->Num == Table->MaxNum)
    {
        return -1;
    }

    // 空き配列番号の検索
    //   1. 指定されたハンドル値の添字が空いていれば、それを使う
    //   2. 1個もなければ 0
    //   3. 使用範囲の1つ後ろ  4. 使用範囲の1つ前（添字 0 は対象外）  5. 先頭から線形探索
    int nextIndex;
    const int specifiedIndex = HandleValue_GetIndex(Handle);
    if (Handle != -1 && specifiedIndex < Table->MaxNum && Table->Handle[specifiedIndex] == nullptr)
    {
        nextIndex = specifiedIndex;
    }
    else if (Table->Num == 0)
    {
        nextIndex = 0;
    }
    else if (Table->AreaMax + 1 < Table->MaxNum)
    {
        nextIndex = Table->AreaMax + 1;
    }
    else if (Table->AreaMin - 1 > 0)
    {
        nextIndex = Table->AreaMin - 1;
    }
    else
    {
        for (nextIndex = 0; Table->Handle[nextIndex] != nullptr; nextIndex++)
        {
        }
    }

    // データ領域をゼロクリアして確保する
    HandleInfo* info = (HandleInfo*)calloc(1, Table->OneSize);
    if (info == nullptr)
    {
        return -1;
    }

    // 照合IDの設定（ハンドル値の指定があればそれを引き継ぎ、なければ次の番号を使う）
    if (Handle != -1)
    {
        info->ID = HandleValue_GetCheckID(Handle);
    }
    else
    {
        Table->NextID++;
        if (Table->NextID >= HANDLEVALUE_CHECK_MAX - 1)
        {
            Table->NextID = 0;
        }
        info->ID = Table->NextID;
    }

    info->AllocSize = Table->OneSize;

    // 非同期スレッドから呼ばれた場合は、非同期読み込みカウントを 1 にする
    if (ASyncThread)
    {
        info->ASyncLoadCount = 1;
        info->ASyncDataNumber = -1;
    }

    const int newHandle = nextIndex | Table->HandleTypeMask | (info->ID << HANDLEVALUE_CHECK_ADDRESS);
    info->Handle = newHandle;

    Table->Handle[nextIndex] = info;
    Table->Num++;

    // 使用中の範囲を更新する
    if (Table->Num == 1)
    {
        Table->AreaMax = nextIndex;
        Table->AreaMin = nextIndex;
    }
    else
    {
        if (Table->AreaMax < nextIndex)
        {
            Table->AreaMax = nextIndex;
        }
        if (Table->AreaMin > nextIndex)
        {
            Table->AreaMin = nextIndex;
        }
    }

    // ハンドルの種類ごとの初期化
    if (Table->InitializeFunction != nullptr)
    {
        Table->InitializeFunction(info);
    }

    return newHandle;
}

// ------------------------------------------------------------------------------------------------
// ハンドルの削除
// ------------------------------------------------------------------------------------------------
int HandleTable_Sub(HandleTable* Table, int Handle, int ASyncLoadFlag, int ASyncThread)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }

    {
        std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);

        HandleInfo* info = HandleTable_FindLocked(Table, Handle);
        if (info == nullptr)
        {
            return -1;
        }

        // 既に削除リクエストされている場合はエラー
        if (info->DeleteRequestFlag)
        {
            return -1;
        }

        // 非同期実行希望や別スレッドからの呼び出しの場合は、削除リクエストに登録するだけ
        if (ASyncThread || ASyncLoadFlag)
        {
            DeleteRequestList_Add(Table, info);
            return 0;
        }
    }

    // それ以外は、ロックを解放してから即座に削除する
    if (HandleTable_SubBase(Table, Handle) < 0)
    {
        return -1;
    }
    return 0;
}

int HandleTable_SubAll(HandleTable* Table, HandleDeleteCancelCheckFunction DeleteCancelCheckFunction)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }

    std::unique_lock<std::recursive_mutex> lock(Table->CriticalSection);

    // 削除できるハンドルがなくなるまで、先頭から探し直しながら削除を繰り返す
    bool loop;
    do
    {
        loop = false;

        const int areaMin = Table->AreaMin;
        const int areaMax = Table->AreaMax;
        for (int i = areaMin; i <= areaMax; i++)
        {
            HandleInfo* info = Table->Handle[i];
            if (info == nullptr)
            {
                continue;
            }

            // 残す指定のハンドルは飛ばす
            if (DeleteCancelCheckFunction != nullptr && DeleteCancelCheckFunction(info) != 0)
            {
                continue;
            }

            // ロックを解放して削除し、最初から探し直す
            // （本家は SubHandle を呼ぶが、削除リクエスト登録済みのハンドルが -1 で削除されず、
            //   無限ループになってしまう。ここでは登録済みでも削除する実処理を直接呼ぶ）
            const int handle = info->Handle;
            lock.unlock();
            HandleTable_SubBase(Table, handle);
            lock.lock();
            loop = true;
            break;
        }
    } while (loop);

    return 0;
}

// ------------------------------------------------------------------------------------------------
// 削除リクエストの処理
// ------------------------------------------------------------------------------------------------
int HandleTable_ProcessDeleteRequests(HandleTable* Table, std::chrono::steady_clock::time_point StartTime)
{
    if (Table->InitializeFlag == 0)
    {
        return 0;
    }

    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);

    while (Table->DeleteRequestHandleNum > 0)
    {
        // 最も古く登録されたものから新しい方へたどり、非同期読み込み中ではない最初のハンドルを探す
        HandleInfo* target = nullptr;
        for (HandleInfo* info = Table->DeleteRequestOldest; info != nullptr; info = info->DeleteRequestNewer)
        {
            if (info->ASyncLoadCount == 0)
            {
                target = info;
                break;
            }
        }
        if (target == nullptr)
        {
            break;
        }

        // 削除する（ロックは再帰ロックなので、持ったまま呼べる。本家と同じ）
        HandleTable_SubBase(Table, target->Handle);

        // 開始から一定時間が経っていたら、この種類の処理は打ち切る
        if (std::chrono::steady_clock::now() - StartTime >= std::chrono::milliseconds(HANDLE_DELETE_REQUEST_TIME_LIMIT_MS))
        {
            break;
        }
    }

    return Table->DeleteRequestHandleNum;
}

// ------------------------------------------------------------------------------------------------
// ハンドルの情報の取得・変更
// ------------------------------------------------------------------------------------------------
HandleInfo* HandleTable_Find(HandleTable* Table, int Handle)
{
    if (Table->InitializeFlag == 0)
    {
        return nullptr;
    }
    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);
    return HandleTable_FindLocked(Table, Handle);
}

// ロックなし版（本家の HANDLECHK_ASYNC と同じ。ロックを取らない）
HandleInfo* HandleTable_FindNoLock(HandleTable* Table, int Handle)
{
    return HandleTable_FindLocked(Table, Handle);
}

HandleInfo* HandleTable_Check(HandleTable* Table, int Handle)
{
    if (Table->InitializeFlag == 0)
    {
        return nullptr;
    }

    int wait = 0;
    int dataNumber = -1;
    {
        std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);
        HandleInfo* info = HandleTable_FindLocked(Table, Handle);
        if (info == nullptr)
        {
            return nullptr;
        }
        if (info->ASyncLoadCount == 0)
        {
            return info;
        }
        wait = (info->ASyncLoadCount > 1 || info->ASyncDataNumber < 0) ? 1 : 0;
        dataNumber = info->ASyncDataNumber;
    }

    // ロックを手放してから、完了を待つか、ジョブを今すぐ処理する
    const int result = (wait != 0) ? WaitASyncLoad(Handle) : AsyncLoader_MainThreadProcessJob(dataNumber);

    // 待ち／処理の後で、もう一度ハンドルを照合し直す
    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);
    HandleInfo* info = HandleTable_FindLocked(Table, Handle);
    if (info == nullptr)
    {
        return nullptr;
    }
    // 失敗していても、その間に非同期読み込みが完了していれば有効
    if (result < 0 && info->ASyncLoadCount != 0)
    {
        return nullptr;
    }
    return info;
}

int HandleTable_Realloc(HandleTable* Table, int Handle, size_t NewSize)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }

    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(Table, Handle);
    if (info == nullptr)
    {
        return -1;
    }

    // 確保メモリのサイズが変化しない場合は何もせず終了
    if (info->AllocSize == NewSize)
    {
        return 0;
    }

    // 共通ヘッダが切れてしまうサイズは認めない（本家にはない検査）
    if (NewSize < sizeof(HandleInfo))
    {
        return -1;
    }

    HandleInfo* newInfo = (HandleInfo*)realloc(info, NewSize);
    if (newInfo == nullptr)
    {
        return -1;
    }
    // 本家は更新していない
    newInfo->AllocSize = NewSize;

    // 確保メモリのアドレスが変化した場合は、参照しているものをつなぎ直す
    if (newInfo != info)
    {
        Table->Handle[HandleValue_GetIndex(Handle)] = newInfo;

        if (newInfo->DeleteRequestFlag)
        {
            if (newInfo->DeleteRequestNewer != nullptr)
            {
                newInfo->DeleteRequestNewer->DeleteRequestOlder = newInfo;
            }
            else
            {
                Table->DeleteRequestNewest = newInfo;
            }
            if (newInfo->DeleteRequestOlder != nullptr)
            {
                newInfo->DeleteRequestOlder->DeleteRequestNewer = newInfo;
            }
            else
            {
                Table->DeleteRequestOldest = newInfo;
            }
        }
    }
    return 0;
}

int HandleTable_SetDeleteFlag(HandleTable* Table, int Handle, int* DeleteFlag)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(Table, Handle);
    if (info == nullptr)
    {
        return -1;
    }
    info->DeleteFlag = DeleteFlag;
    return 0;
}

int HandleTable_GetNum(HandleTable* Table)
{
    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);
    return Table->Num;
}

int HandleTable_GetMaxNum(HandleTable* Table)
{
    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);
    return Table->MaxNum;
}

int HandleTable_Dump(HandleTable* Table)
{
    if (Table->InitializeFlag == 0)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(Table->CriticalSection);

    for (int i = Table->AreaMin; i <= Table->AreaMax; i++)
    {
        HandleInfo* info = Table->Handle[i];
        if (info == nullptr)
        {
            continue;
        }
        if (Table->DumpInfoFunction != nullptr)
        {
            Table->DumpInfoFunction(info);
        }
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 全種類のハンドル管理
// ------------------------------------------------------------------------------------------------
static HandleTable g_HandleTables[HANDLEVALUE_TYPE_MAX];
// 記録前は std::thread::id()（どのスレッドとも一致しない）
static std::thread::id g_MainThreadId;

HandleTable* HandleManager_GetTable(int HandleType)
{
    if (HandleType < 0 || HandleType >= HANDLEVALUE_TYPE_MAX)
    {
        return nullptr;
    }
    return &g_HandleTables[HandleType];
}

void HandleManager_SetMainThread()
{
    g_MainThreadId = std::this_thread::get_id();
}

int HandleManager_IsMainThread()
{
    return std::this_thread::get_id() == g_MainThreadId ? 1 : 0;
}

int DeleteRequestHandleDelete(int AllDelete)
{
    if (HandleManager_IsMainThread() == 0)
    {
        return -1;
    }

    const std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();

    for (;;)
    {
        // 全種類について、削除リクエストを処理し、残りの数を合計する
        int deleteRequestTotal = 0;
        for (int i = 0; i < HANDLEVALUE_TYPE_MAX; i++)
        {
            deleteRequestTotal += HandleTable_ProcessDeleteRequests(&g_HandleTables[i], startTime);
        }

        if (AllDelete == 0 || deleteRequestTotal == 0)
        {
            break;
        }

        // 全部削除の指定で、まだ残りがある場合はやり直す
        // その前に、ワーカーからメインスレッドへの依頼を処理する（待っているジョブが、依頼の完了を待っていることがあるため）
        AsyncLoader_ProcessMainThreadRequests();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    return 0;
}

// ------------------------------------------------------------------------------------------------
// 公開API（handle.h）
// ------------------------------------------------------------------------------------------------
int SetDeleteHandleFlag(int Handle, int* DeleteFlag)
{
    HandleTable* table = HandleManager_GetTable(HandleValue_GetType(Handle));
    if (table == nullptr)
    {
        return -1;
    }
    return HandleTable_SetDeleteFlag(table, Handle, DeleteFlag);
}

int GetHandleNum(int HandleType)
{
    HandleTable* table = HandleManager_GetTable(HandleType);
    if (table == nullptr)
    {
        return -1;
    }
    return HandleTable_GetNum(table);
}

int GetMaxHandleNum(int HandleType)
{
    HandleTable* table = HandleManager_GetTable(HandleType);
    if (table == nullptr)
    {
        return -1;
    }
    return HandleTable_GetMaxNum(table);
}

int DumpHandleInfo(int HandleType)
{
    // 本家は範囲チェックの前に配列を参照している。ここでは先にチェックする
    HandleTable* table = HandleManager_GetTable(HandleType);
    if (table == nullptr)
    {
        return -1;
    }
    return HandleTable_Dump(table);
}

// ------------------------------------------------------------------------------------------------
// 非同期読み込みのカウント
// ------------------------------------------------------------------------------------------------

// ハンドル値の種類のテーブルを返す。範囲外、または未初期化なら NULL
static HandleTable* HandleTable_FromHandleInitialized(int Handle)
{
    HandleTable* table = HandleTable_FromHandle(Handle);
    if (table == nullptr || table->InitializeFlag == 0)
    {
        return nullptr;
    }
    return table;
}

int IncASyncLoadCount(int Handle, int DataNumber)
{
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }
    info->ASyncLoadCount++;
    info->ASyncDataNumber = DataNumber;
    return 0;
}

int SetASyncDataNumber(int Handle, int DataNumber)
{
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }
    info->ASyncDataNumber = DataNumber;
    return 0;
}

int DecASyncLoadCount(int Handle)
{
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }

    info->ASyncLoadCount--;

    // 0 になったら、完了時の処理を行う
    if (info->ASyncLoadCount == 0)
    {
        // 完了コールバックが設定されていたら呼ぶ
        if (info->ASyncLoadFinishCallback != nullptr)
        {
            info->ASyncLoadFinishCallback(Handle, info->ASyncLoadFinishCallbackData);
        }

        // 完了後に削除する指定が立っていたら、削除リクエストに積む
        if (info->ASyncLoadFinishDeleteRequestFlag)
        {
            HandleTable_Sub(table, Handle, 0, 1);
        }
    }
    return 0;
}

int GetASyncLoadFinishDeleteFlag(int Handle)
{
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }
    return info->ASyncLoadFinishDeleteRequestFlag ? 1 : 0;
}

int WaitASyncLoad(int Handle)
{
    // メインスレッドでなければエラー
    if (HandleManager_IsMainThread() == 0)
    {
        return -1;
    }
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }

    {
        std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);
        HandleInfo* info = HandleTable_FindLocked(table, Handle);
        if (info == nullptr)
        {
            return -1;
        }
        if (info->ASyncLoadCount == 0)
        {
            return 0;
        }
    }

    // ロックを手放して、完了まで待つ
    return HandleTable_WaitLoadFinish(table, Handle, 1);
}

// ------------------------------------------------------------------------------------------------
// 公開API：非同期読み込み
// ------------------------------------------------------------------------------------------------
int CheckHandleASyncLoad(int Handle)
{
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }
    return info->ASyncLoadCount != 0 ? 1 : 0;
}

int GetHandleASyncLoadResult(int Handle)
{
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }
    return info->ASyncLoadResult;
}

int SetASyncLoadFinishDeleteFlag(int Handle)
{
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }

    if (info->ASyncLoadCount == 0)
    {
        // 既に非同期読み込みが完了していたら、この場でハンドルを削除する（本家と同じく、ロックを持ったまま）
        HandleTable_Sub(table, Handle, 0, 0);
    }
    else
    {
        info->ASyncLoadFinishDeleteRequestFlag = 1;
    }
    return 0;
}

int SetASyncLoadFinishCallback(int Handle, void (*Callback)(int Handle, void* Data), void* Data)
{
    if (Callback == nullptr)
    {
        return -1;
    }
    HandleTable* table = HandleTable_FromHandleInitialized(Handle);
    if (table == nullptr)
    {
        return -1;
    }
    std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);

    HandleInfo* info = HandleTable_FindLocked(table, Handle);
    if (info == nullptr)
    {
        return -1;
    }

    if (info->ASyncLoadCount == 0)
    {
        // 既に非同期読み込みが完了していたら、この場でコールバックを呼ぶ（本家と同じく、ロックを持ったまま）
        Callback(Handle, Data);
    }
    else
    {
        info->ASyncLoadFinishCallback = Callback;
        info->ASyncLoadFinishCallbackData = Data;
    }
    return 0;
}

int WaitHandleASyncLoad(int Handle)
{
    return WaitASyncLoad(Handle);
}

int WaitHandleASyncLoadAll(void)
{
    while (GetASyncLoadNum() > 0)
    {
        // 本家と同じく、メッセージ処理関数が負を返したら（ウィンドウが閉じられたなど）、待つのをやめる
        // 関数が登録されていなければ 0 が返り、待ちを続ける
        if (AsyncLoader_ProcessMessage() < 0)
        {
            break;
        }

        // メッセージ処理関数が無い場合でも止まらないよう、削除リクエストと依頼の処理もここで行う
        DeleteRequestHandleDelete(0);
        AsyncLoader_ProcessMainThreadRequests();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return 0;
}



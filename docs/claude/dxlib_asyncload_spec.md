# DXライブラリ 非同期読み込み 挙動仕様

対象：本家 `DxASyncLoad.cpp / DxASyncLoad.h`（DxLibMake3_25a）と、その呼び出し側（`DxWindow.cpp`、`DxSystemWin.cpp`、各ローダー）
関連：`dxlib_handle_spec.md`（ハンドル管理）。ハンドル側の非同期カウントと組み合わせて動く。

---

## 1. 全体像

- ローダー（LoadGraph など）は、読み込みの「仕事（ジョブ）」を**キュー**に登録する。
- **ワーカースレッド**がキューから古い順に仕事を取り出して実行する。
- ワーカーは仕事が終わると、ハンドルの `ASyncLoadCount` を減らす（`DecASyncLoadCount`）。
- ワーカーがメインスレッドでしかできない処理（描画APIなど）を必要とする場合は、**メインスレッドへ処理を依頼**して、終わるまで眠る。
- メインスレッドは `ProcessMessage` のたびに、依頼の処理と削除リクエストの処理を行う。
- 同時に動かすワーカー数は `ThreadMaxResumeNum` で制限する。

### スレッドの構成（計 33 本）

| 番号 | 役割 |
|---|---|
| 0〜31 | 通常のワーカー（優先度 BELOW_NORMAL） |
| 32（= `ThreadNum`） | **メインスレッド依頼専用ワーカー**（優先度 NORMAL）。`MainThreadProcessASyncLoadData` で使う |

---

## 2. 定数と構造体

### 2.1 定数
| 名前 | 値 | 意味 |
|---|---|---|
| ASYNCLOADDATA_MAXNUM | 32768 | キューに積めるジョブの最大数 |
| ASYNCLOADTHREAD_MAXNUM | 32 | ワーカー数の上限（実際の `ThreadNum` も 32。Androidデバッグのみ 2） |

### 2.2 ASYNCLOADDATA_COMMON（1つのジョブ）
| フィールド | 意味 |
|---|---|
| Index | キュー配列内の添字 |
| Run | 実行を開始しているか |
| DeleteOneSetAddr | 削除時に 1 を書き込む先（`volatile int*`、通常NULL） |
| StartTime | 登録時刻（ミリ秒、`int`） |
| ProcessFunction | 実行する関数（引数はジョブ自身） |
| Data[] | 可変長のパラメータ領域 |

### 2.3 ASYNCLOAD_MAINTHREAD_REQUESTINFO（メインスレッドへの依頼）
| フィールド | 意味 |
|---|---|
| Function | 依頼内容を実行する関数 |
| ThreadNo | 依頼したワーカーの番号 |
| Result | 実行結果 |
| Data[16] | 関数が使う引数 |

### 2.4 ASYNCLOADTHREADINFO（ワーカー1本の状態）
| フィールド | 意味 |
|---|---|
| ThreadInfo | スレッド本体 |
| ExitFlag | 終了時に立てる |
| JobFlag | 仕事中か |
| MainThreadRequest | メインスレッドへの依頼を出していて、**未完了**か |
| MainThreadRequestSuspend | 依頼のために眠っているか |
| SuspendFlag | 眠っているか |
| SuspendStartTime | 眠った時刻 |
| Data | 担当中のジョブ |

### 2.5 ASYNCLOADDATA（グローバルデータ `GASyncLoadData`）
| フィールド | 意味 |
|---|---|
| InitializeFlag | 初期化済みか |
| MainThreadID | メインスレッドのID |
| ThreadEndRequestFlag | 終了要求 |
| ThreadNum | ワーカー数（Setup で 32） |
| ThreadMaxResumeNum | 同時に動かすワーカー数の上限 |
| Thread[33] | ワーカーの状態 |
| ThreadResumeNum | **起きているワーカー数** |
| CriticalSection | 全体用の再帰ロック（1つだけ） |
| MainThreadRequestInfo[33] / ...Num | 依頼のキューとその数 |
| MainThreadRequestSuspendThreadNum | 依頼待ちで眠っているワーカー数 |
| Data[32768] / DataNum / DataArea | ジョブ配列、ジョブ数、使用中の範囲（添字の上限+1） |
| MainThread_RunDataIndex / ..._Enable | 専用ワーカーに処理させるジョブの番号／有効フラグ |

### 2.6 スレッドの部品（Thread 層の約束）
非同期読み込みが使うスレッドAPIは次のとおり。

| 関数 | 約束 |
|---|---|
| Thread_Create | スレッドを作る。**作られたスレッドは、まず自分で `Thread_Suspend` してから**本体関数を実行する（Windows・Android 共通）。 |
| Thread_Suspend | **自分自身**を休止する（他スレッドを止める使い方はない）。 |
| Thread_Resume | 休止中なら再開して 1、休止していなければ 0 を返す。**休止し終わる前に呼ぶと 0**（取りこぼし防止に `SuspendFlag` と組み合わせて使う）。 |
| Thread_Delete / IsValid / GetId / GetCurrentId / SetPriority / Sleep | 名前どおり |
| CriticalSection_* | **再帰ロック** |

---

## 3. 呼び出しの流れ（本家のライフサイクル）

| タイミング | 呼ばれるもの |
|---|---|
| 初期化（ウィンドウ初期化の早い段階） | `InitializeASyncLoad(MainThreadID)` |
| 初期化（後半） | `SetupASyncLoadThread(ProcessorNum)`（`ProcessorNum` は論理プロセッサ数） |
| 毎フレーム（`ProcessMessage`。終了要求が出ていないとき） | `DeleteRequestHandleDelete(FALSE)` → `ProcessASyncLoadRequestMainThread()` |
| 終了（`DxLib_End`） | ① `SetUseASyncLoadFlag(FALSE)` ② `GetASyncLoadNum() > 0` の間 `DeleteRequestHandleDelete(FALSE)`・`ProcessASyncLoadRequestMainThread()`・`Sleep(1)` を繰り返す ③ `DeleteRequestHandleDelete(TRUE)` |
| 終了の後半 | `CloseASyncLoadThread()` → `TerminateASyncLoad()` |

---

## 4. 初期化と終了

### InitializeASyncLoad(MainThreadID)
1. 初期化済みなら -1。
2. MainThreadID を保存し、クリティカルセクションを初期化し、InitializeFlag を立てて 0。

### SetupASyncLoadThread(ProcessorNum)
1. `ThreadNum = 32`（`DX_ANDROID_DEBUG` のときだけ 2）。
2. `ThreadMaxResumeNum` を決める。
   - 事前に設定されていた（0以外）なら `NS_SetASyncLoadThreadNum` を通す（1〜`ThreadNum` に丸められる）。
   - なければ `ProcessorNum - 1`。0以下なら 1。
3. `Thread[]` をゼロクリアする。
4. 0〜`ThreadNum`（**33本**）について順に、スレッドを作る（失敗したら -1）。
   - 優先度：最後の1本（専用）は NORMAL、それ以外は BELOW_NORMAL。
   - `SuspendFlag = TRUE`、`SuspendStartTime = 現在時刻`。
5. 16ms 眠る（全スレッドが休止するのを待つ）。0 を返す。

### CloseASyncLoadThread()
1. `ThreadEndRequestFlag = TRUE`。
2. 0〜`ThreadNum` の各スレッドについて、有効なら次を行う。
   - `ExitFlag == 0` の間、`ProcessASyncLoadRequestMainThread()` を呼ぶ。
   - `ThreadResumeNum == 0` なら `ResumeASyncLoadThread()` を呼ぶ。
   - `Sleep(1)`。
   - 終了したら `Thread_Delete`。
3. `ThreadEndRequestFlag = FALSE`。0 を返す。

### TerminateASyncLoad()
- 未初期化なら -1。クリティカルセクションを削除し、InitializeFlag を倒して 0。（ジョブ配列は片付けない）

### NS_SetASyncLoadThreadNum(n) ／ NS_GetASyncLoadNum()
- **Set**：未初期化なら `n` をそのまま保存するだけ。初期化後は `n` を 1〜`ThreadNum` に丸めて、ロック中に保存する。0 を返す。
- **Get**：ロックして `DataNum` を返す。

---

## 5. ジョブ（キュー）の操作

### AddASyncLoadData(ジョブ)
1. ロックを取得する。
2. 空き添字を決める。
   - `DataArea != MAXNUM` なら `DataArea`。
   - そうでなければ、先頭から線形探索して最初のNULL。
3. `Index`、`Run = FALSE`、`DeleteOneSetAddr = NULL`、`StartTime = 現在時刻(ms)` を設定する。
4. `DataArea == 添字` なら `DataArea++`。
5. `Data[添字] = ジョブ`、`DataNum++`。
6. `ResumeASyncLoadThread()` で、眠っているワーカーを起こす。
7. ロックを解放して 0。

### DeleteASyncLoadData(添字, メインスレッドからか = FALSE)
1. ロックを取得する。
2. `Data[添字]` が NULL なら -1。
3. `メインスレッドから` かつ `Run` なら **-2**（実行中なので取り消せない）。
4. `DeleteOneSetAddr` があれば、その先に 1 を書く。
5. `DataNum--`。
6. `添字 == DataArea - 1` なら範囲を縮める。
   - `DataNum == 0` なら `DataArea = 0`。
   - そうでなければ、`Data[DataArea - 1]` がNULLでなくなるまで `DataArea` を下げる。
7. メモリを解放し、`Data[添字] = NULL`。0 を返す。

戻り値の意味（ハンドル側の `SubHandleBase` が使う）
| 戻り値 | 意味 | ハンドル削除側の動作 |
|---|---|---|
| 0 | 取り消せた（未実行だった） | そのまま削除を続ける |
| -1 | 既に存在しない（実行完了済み） | そのまま削除を続ける |
| -2 | 実行中 | 完了を待つ |

### MainThreadProcessASyncLoadData(添字)
**メインスレッド専用**（そうでなければ -1）。ハンドルの有効判定（`HANDLECHK`）から呼ばれ、「このジョブを今すぐ終わらせる」ために使う。
1. ロックを取得し、`Data[添字]` がNULLなら -1。
2. **既に実行中**の場合
   - `DeleteOneSetAddr` に自分のローカル変数を設定し、ロックを解放する。
   - その変数が 0 の間、`ProcessASyncLoadRequestMainThread()` と `Sleep(0)` を繰り返す。
3. **まだ実行していない**場合
   - `Run = TRUE`、`MainThread_RunDataIndex = 添字`、`MainThread_RunDataIndex_Enable = TRUE`。
   - 専用ワーカーの `SuspendFlag = FALSE`、`ThreadResumeNum++`。ロックを解放する。
   - 専用ワーカーが再開するまで `Thread_Resume` を繰り返し呼ぶ（戻り値が 0 の間）。
   - `Enable` が TRUE かつ `ProcessMessage() == 0` の間、`ProcessASyncLoadRequestMainThread()` と `Sleep(1)` を繰り返す。
   - 専用ワーカーの `SuspendFlag` が FALSE かつ `ProcessMessage() == 0` の間、同じことを繰り返す（専用ワーカーが寝るまで待つ）。
4. 0 を返す。

---

## 6. ワーカースレッドの動作（ASyncLoadThreadFunction）

1. 自分の番号を、`Thread[]` から `&ThreadInfo` が一致するものを探して決める。番号が `ThreadNum` なら**専用ワーカー**。
2. 次を繰り返す。
   1. `ThreadEndRequestFlag` が立っていれば終了処理へ。
   2. 眠る条件
      - 通常ワーカー：`DataArea == 0`
      - 専用ワーカー：`MainThread_RunDataIndex_Enable == FALSE`
      - 条件に当てはまれば**眠る**（下の「眠る手順」）。
   3. ロックを取得する。
   4. ジョブを選ぶ。
      - 専用ワーカー：`Data[MainThread_RunDataIndex]`。
      - 通常ワーカー：`0〜DataArea-1` のうち、NULLでなく `Run == FALSE` のものから、**`StartTime` が最も古いもの**。同じ `StartTime` の場合は添字が大きい方が選ばれる。
      - 見つからなければ、ロックを解放し、`ResumeASyncLoadThread(1)` を呼んでから眠る。
   5. `Run = TRUE`、`JobFlag = TRUE`、`AInfo->Data = ジョブ`。ロックを解放する。
   6. `ジョブ->ProcessFunction(ジョブ)` を実行する（**ロックの外**）。
   7. ロックを取得し、`DeleteASyncLoadData(添字)`、`JobFlag = FALSE`、`AInfo->Data = NULL`。
      専用ワーカーなら `MainThread_RunDataIndex_Enable = FALSE`。ロックを解放する。
3. 終了処理：ロックを取得し、`ExitFlag = TRUE`、`ThreadResumeNum--`。ロックを解放して関数を抜ける。

### 眠る手順
1. ロックを取得する。
2. `SuspendFlag = TRUE`、`SuspendStartTime = 現在時刻`、`ThreadResumeNum--`。
3. ロックを解放する。
4. `Thread_Suspend(自分)`。
5. 起こされたら、ループの先頭に戻る。

> `SuspendFlag` を立てるのは**眠る側**、倒すのは**起こす側**（`ThreadResumeNum++` もここ）。

---

## 7. スレッドを起こす（ResumeASyncLoadThread(追加数 = 0)）

1. ロックを取得する。
2. **A：依頼が済んだワーカーを再開する**
   - 0〜`ThreadNum` について、次の条件をすべて満たす最初のスレッドを探す。
     `ExitFlag` が偽、`SuspendFlag` が真、`JobFlag` が真、`MainThreadRequestSuspend` が真、`MainThreadRequest` が偽。
   - `Thread_Resume` が 0 ならそのスレッドは飛ばして次へ。
   - 1 なら `MainThreadRequestSuspend = FALSE`、`MainThreadRequestSuspendThreadNum--`、`SuspendFlag = FALSE`、`ThreadResumeNum++` して、このループを抜ける。
3. `ThreadResumeNum >= ThreadMaxResumeNum + 追加数` なら、ロックを解放して 0 を返す。
   （A で1本起こした後でも、この判定は行われ、**1回の呼び出しで最大2本**起こすことがある）
4. **B：新しく起こすワーカーを選ぶ**（次を繰り返す）
   1. 0〜`ThreadNum - 1`（専用ワーカー以外）から、
      `ExitFlag` が偽、`SuspendFlag` が真、`JobFlag` が真、`MainThreadRequest` が偽 のものを探し、
      担当ジョブの **`StartTime` が最も古い**ものを選ぶ。
   2. なければ、`ExitFlag` が偽、`SuspendFlag` が真、`MainThreadRequest` が偽 のうち、
      **`SuspendStartTime` が最も古い（最も長く眠っている）**ものを選ぶ。
   3. それもなければ
      - `ThreadEndRequestFlag` が偽なら、起こすのを諦めてループを抜ける。
      - 真（終了処理中）なら、専用ワーカーを選ぶ。
   4. `Thread_Resume` が 0（既に起きている等）なら、やり直す。
      **同じスレッドで3回連続して**0だったら諦めてループを抜ける。
   5. 成功したら `SuspendFlag = FALSE`、`ThreadResumeNum++` してループを抜ける。
5. ロックを解放して 0 を返す。

---

## 8. メインスレッドへの処理依頼

### AddASyncLoadRequestMainThreadInfo(依頼)（ワーカーから呼ぶ）
1. ロックを取得する。
2. 依頼の数が `ASYNCLOADDATA_MAXNUM` に達していたらエラー（ロック解放、-1）。
3. 依頼を配列の末尾に置き、`Result = 0`。
4. 自分のスレッド番号を `Thread_GetId` の一致で探す。見つからなければエラー（-1）。
5. `ThreadNo = 番号`、`MainThreadRequest = TRUE`、依頼の数を +1。
6. `ResumeASyncLoadThread(1)`（自分が眠る代わりに、別のワーカーを1本起こす）。
7. 眠る準備：`SuspendFlag = TRUE`、`SuspendStartTime = 現在時刻`、`ThreadResumeNum--`、
   `MainThreadRequestSuspend = TRUE`、`MainThreadRequestSuspendThreadNum++`。
8. ロックを解放して、`Thread_Suspend(自分)`。
9. 起こされたら `依頼->Result` を返す。

### ProcessASyncLoadRequestMainThread()（メインスレッドが呼ぶ）
未初期化、またはメインスレッド以外なら -1。
1. ロックを取得する。
2. 依頼があれば処理する。
   - 開始時刻を記録し、依頼を先頭から順に処理する。**開始から 2ms を超えた**（`> 2`）ら打ち切る。
   - 各依頼について、`Result = Function(依頼)`、依頼元ワーカーの `MainThreadRequest = FALSE`、`ResumeASyncLoadThread()`。
   - 残った依頼は配列の先頭に詰め直し、数を更新する。残らなければ数を0にする。
3. 動いているワーカーが少なければ起こす。
   - `RunNum = ThreadMaxResumeNum - 1`（0なら1）。
   - `RunNum > DataNum` なら `RunNum = DataNum`。
   - `DataNum != 0` かつ `RunNum > ThreadResumeNum` なら、`ThreadResumeNum` から `RunNum` に達するまで `ResumeASyncLoadThread()` を呼ぶ。
4. ロックを解放して 0。

### CheckMainThread()
`Thread_GetCurrentId() == MainThreadID` を TRUE/FALSE で返す。

---

## 9. パラメータの詰め込み（Add/GetASyncLoadParam*）

ジョブの `Data[]` に、引数を**順番に**詰めて、同じ順番で取り出す。

- 2段階で使う：まず `Data = NULL` で呼んで必要なサイズを数え、`AllocASyncLoadDataMemory(サイズ)` で確保し、次に実際に書き込む。
- 整数・浮動小数・ポインタなどは、そのままのバイト列で書く。
- 構造体と文字列は、**先頭に16bitの長さ**（長さ自身を含む）を付ける。
  - 文字列は `wchar_t` で終端を含む。NULL文字列は長さ0で書き、取り出すときにNULLを返す。
- アライメント調整はしない。

> 書き直しでは、ラムダや `std::function` で置き換えられる部分。

---

## 10. ローダーの典型的な使い方（契約）

### 呼ぶ側（例：`Mask_LoadMask_UseGParam`）
1. `AddHandle(種類, FALSE, -1)` でハンドルを作る。失敗したら -1。
2. 非同期指定なら
   1. パラメータのサイズを数え、`AllocASyncLoadDataMemory` で確保する。
   2. `ProcessFunction` を設定し、パラメータを詰める。
   3. `AddASyncLoadData` を呼ぶ。負なら解放してエラーへ。
   4. `IncASyncLoadCount(ハンドル, ジョブのIndex)` を呼ぶ。
3. 同期指定なら、その場で読み込む。
4. エラー時は `SubHandle(ハンドル, 非同期指定か, FALSE)`、-1 を返す。

### ワーカーで呼ばれる関数
1. パラメータを取り出す。
2. 実際の読み込みを行う。
3. ハンドルがまだ有効なら（`HANDLECHK_ASYNC`）、`ASyncLoadResult` に結果を書く。
4. `DecASyncLoadCount(ハンドル)` を呼ぶ。
5. 結果が負なら `SubHandle(ハンドル, FALSE, FALSE)` で**ワーカー上で即削除**する。

---

## 11. 本家の癖・問題点（再現するか直すか決める）

1. **`AddASyncLoadData` が満杯のとき `return` しない**
   ロックを解放した後、そのまま続行して範囲外アクセス＋二重アンロックになる。書き直しでは -1 を返すべき。
2. **`IncASyncLoadCount` が `AddASyncLoadData` の後**
   ワーカーが先に `DecASyncLoadCount` してしまうと、カウントが 0 → -1 → 0 と狂う可能性がある（理論上の競合）。書き直しでは先に Inc する方が安全。
3. 依頼キュー（要素数33）の上限判定に、ジョブの上限（32768）を使っている。実際は各ワーカーが依頼中は眠るため、33を超えることはない。
4. `ProcessASyncLoad(ThreadNumber)` は、ワーカーループでは使われていない（本家内にも他の呼び出しなし）。移植は不要。
5. 古い順の判定は `int` ミリ秒の単純比較。約24.8日でオーバーフローする。
6. 打ち切り時間の比較が揃っていない：`DeleteRequestHandleDelete` は `>= 2`、`ProcessASyncLoadRequestMainThread` は `> 2`。
7. `ThreadNum` を決めるのが `SetupASyncLoadThread` なので、`Initialize` から `Setup` の間に `NS_SetASyncLoadThreadNum` を呼ぶと、上限が 0 に丸められる。
8. スレッド本体の関数を33個、マクロで作っているが、番号は `ThreadInfo` のアドレス照合で決めているので、実際には不要。
9. ワーカーが 33 本固定で、実行時に増減しない（同時に動く数だけを制御する）。

---

## 12. 書き直しで特に注意する点

- **ジョブの選び方**（最も古い `StartTime`、同時刻なら添字の大きい方）と、**起こすスレッドの選び方**（A→B の順、最大2本、3回連続失敗で諦める）。
- `ThreadResumeNum` は「起きているワーカー数」。**眠る側が -1、起こす側が +1**（終了時は -1）。
- `Thread_Resume` の戻り値（休止中なら 1、そうでなければ 0）と `SuspendFlag` の組み合わせ。
  新しいスレッドは**最初に必ず自分で休止する**。
- `DeleteASyncLoadData` の戻り値 0／-1／-2 と、ハンドル削除側の分岐。
- メインスレッドからの「今すぐ処理」（`MainThreadProcessASyncLoadData`）が、専用ワーカーと `ProcessMessage` の再入を使うこと。
- メインスレッド処理の**2ms打ち切り**と、残りを先頭に詰める挙動。
- ロックは1つの**再帰ロック**で、ジョブ関数はロックの**外**で実行する。

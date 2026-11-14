# ハンドル管理＋非同期読み込み　設計メモ（C++14・クラスなし・例外なし）

前提：挙動は `dxlib_handle_spec.md` と `dxlib_asyncload_spec.md` に合わせる。
目的：外から見える挙動は本家と同じにして、中身を読みやすく書き直す。
このメモは設計のみで、コードは含まない。

---

## 1. 方針

1. **公開API（DxLib互換の `int` ハンドルと関数群）は変えない。** 中身だけ作り直す。
2. **C++14 に固定する。** C++17 以降の機能は使わない（9章）。
   - `CMakeLists.txt` に `CMAKE_CXX_STANDARD 14`、`CMAKE_CXX_STANDARD_REQUIRED ON`、`CMAKE_CXX_EXTENSIONS OFF` を足す。
   - 既存コードに C++17 以降の機能は使われていないので、そのまま通る見込み。
3. **独自のクラスは作らない。** データは `struct`（データのみ）、処理は自由関数で書く。
   - メンバ関数、継承、仮想関数、`enum class`、`class` キーワードは使わない。
   - 関数名は `型名_動作`（例：`SuspendableThread_Resume`）。本家の `Thread_Create` と同じ付け方。
   - 標準ライブラリの型（`std::thread`、`std::mutex`、`std::function`、`std::map` など）は、`struct` のメンバとして使ってよい。
4. **例外処理は使わない。** `try` / `catch` / `throw` は書かない。
   - エラーは戻り値（本家と同じ `-1` など）で返す。
   - メモリ確保を検査したい箇所は `std::calloc` / `new (std::nothrow)` を使い、失敗を戻り値で扱う。
   - 標準ライブラリの内部で起きる例外（`std::thread` の作成失敗、コンテナのメモリ不足）は**捕まえない**。起きた場合は異常終了する。
5. 仕様mdの各項目を、そのまま**単体テスト**にする（テストが本家挙動の保証になる）。
6. グローバル状態は、各 `.cpp` の中の `static` 変数か、1つの構造体にまとめて持つ。ヘッダには出さない。

---

## 2. 本家の仕組み → 置き換え先

| 本家 | 新設計 | 理由 |
|---|---|---|
| ハンドル値のビット演算（マクロ） | 小さな自由関数（`HandleValue_Make`、`HandleValue_GetIndex` など）に整理 | 意味のある名前で読める |
| `HANDLEINFO` を先頭に持つ構造体＋`OneSize`確保 | **本家と同じ**。各ハンドルの構造体は、先頭メンバに `HandleInfo` 構造体を置く。確保は `std::calloc`、解放は `std::free`（ゼロクリア済みで返る） | 継承を使わずに「共通ヘッダ付きの可変サイズデータ」を作る標準的な方法 |
| `InitializeFunction` / `TerminateFunction` / `DumpInfoFunction` | **関数ポインタのまま**。`using` で型名を付ける | 仮想関数を使わない |
| `HANDLEMANAGE` | `HandleTable` 構造体＋自由関数（`HandleTable_Add` など）。`std::recursive_mutex` をメンバに持つ | 状態と操作の対応が名前でわかる |
| `HandleManageArray[32]` | `.cpp` 内の `static HandleTable` 配列 | |
| `HANDLECHK` / `HANDLECHK_ASYNC`（マクロ） | 自由関数 `HandleTable_Find(table, handle, 待ち方)`。無効なら `nullptr` | 待ち方は「待たない／非同期完了を待つ」の2つ（`enum`） |
| 全ハンドルリスト | **作らない。** 本家でも Network でしか使っていない。必要になったら配列を走査する関数を足す | 不要な部品を省く |
| 削除リクエストリスト | 本家と同じ双方向リスト。`HandleInfo` に前後のポインタを持ち、番兵は `HandleTable` に置く。追加・取り外しは小さな自由関数にまとめる | `std::calloc` で確保するデータに、標準コンテナの `iterator` は入れられない |
| `DX_CRITICAL_SECTION`（再帰ロック） | ハンドル側：`std::recursive_mutex`。非同期側：`std::mutex`＋「ロック済み前提」の内部関数 | 4章 |
| `ASYNCLOADDATA_COMMON`＋パラメータ詰め込み | `AsyncJob` 構造体（ジョブID・実行状態・`std::function<void()>`）。確保は `new (std::nothrow)` | 詰め込みが不要になる |
| `ProcessFunction` ＋ 引数の取り出し | ラムダのキャプチャ（`std::function` に入れるので、**コピーできるものだけ**キャプチャ。move専用のものは `std::shared_ptr` で包む） | 型安全 |
| ジョブ配列 `Data[32768]` ＋ `DataArea` | `std::map<ジョブID, AsyncJob*>`（IDの小さい順＝古い順） | 5章 |
| `ASYNCLOAD_MAINTHREAD_REQUESTINFO` | `std::function<int()>` を持つ構造体 | |
| 33個のスレッド関数マクロ | 廃止（ループ変数をキャプチャしてスレッドを作る） | 番号は渡せる |
| `Thread_Create/Suspend/Resume` | `SuspendableThread` 構造体＋自由関数（**ステップ1で作成済み**） | |
| `GetNowCount`（`int` ミリ秒） | `std::chrono::steady_clock` | オーバーフローしない |
| `volatile` の共有フラグ | `std::atomic`、またはロックで保護 | 正しいメモリ順序 |
| グローバル変数 | 各 `.cpp` 内の `static`（`DX12Lib_Init` で初期化、`DX12Lib_End` で後始末） | 公開しない |

---

## 3. SuspendableThread（ステップ1で作成済み）

本家の `Thread_Suspend` / `Thread_Resume` を、`std::thread`＋条件変数で再現した部品。

| 関数 | 挙動 |
|---|---|
| `SuspendableThread_Start` | スレッドを作り、**新しいスレッドが最初の休止に入ってから戻る**。成功で 0、作成済みや関数が空なら -1 |
| `SuspendableThread_Suspend` | **自分自身だけ**が呼べる。再開されるまで待つ |
| `SuspendableThread_Resume` | 休止中なら再開して 1。休止していなければ 0 |
| `SuspendableThread_Join` | 終了を待つ。**破棄する前に必ず呼ぶ** |
| `SuspendableThread_IsValid` / `IsSuspended` / `GetId` | 状態の取得 |
| `SuspendableThread_SetPriority` | Windows だけ `native_handle` で設定。それ以外は何もしない |

- 本家との違いは1点だけ：`Start` が休止に入るまで待つ（本家は呼び出し側が16ms眠って待っていた）。
- `std::thread` の作成に失敗した場合は、例外を捕まえないので異常終了する。

---

## 4. ロックの設計

| 対象 | 方針 | 理由 |
|---|---|---|
| ハンドル（種類ごと） | `std::recursive_mutex`。本家と同じ位置で解放する（仕様md 9章） | 完了時コールバックやユーザー関数が、ロック中にハンドルAPIを呼び返す可能性がある |
| 非同期（全体で1つ） | `std::mutex`。`〜_Locked` という名前の「ロック済み前提」の内部関数を作り、公開関数がロックしてから呼ぶ | ジョブ関数はロックの外で動くので再帰不要 |

- 本家の「ロックを解放してから次の関数へ」の場所（`SubHandle`→`SubHandleBase`、`WaitASyncLoad` の待ちなど）は、設計上も同じ順序を守る。
- `std::mutex` などを含む構造体は、コピー・`memset` によるゼロクリアをしない（初期値はメンバの初期化子で与える）。

---

## 5. 非同期ジョブの管理

- 本家は、ジョブの配列の添字を `ASyncDataNumber` としてハンドルに保存し、取り消しや「今すぐ処理」に使っている。
- 新設計では、添字ではなく**登録順に増える番号（ジョブID）**を `ASyncDataNumber` に入れる。
  - 「最も古いジョブ」は、IDが最小のもの。
  - 本家の「同時刻なら添字が大きい方」というタイブレークは再現しない（意図的な差分）。
- ジョブ表は `std::map<int, AsyncJob*>`。未実行のジョブを古い順に取り出す操作は、先頭から走査して `Run` が偽のものを探す。
- 上限 32768 件は本家と同じに保つ（満杯なら `-1`。6章参照）。

---

## 6. 本家から意図的に変える点（要承認）

| # | 内容 | 推奨 |
|---|---|---|
| D1 | `AddASyncLoadData` が満杯のとき、本家は `return` しない（バグ） | **-1 を返す** |
| D2 | `IncASyncLoadCount` が `AddASyncLoadData` の後で、競合の可能性がある | **ジョブ登録の前に Inc する** |
| D3 | 古い順の判定が `int` ミリ秒（約24.8日で壊れる）で、同時刻は添字順 | **登録順の番号で判定**（5章） |
| D4 | 依頼キューの上限判定に、ジョブの上限値を流用している | **依頼キューの本来のサイズ（33）で判定** |
| D5 | `Initialize`〜`Setup` の間に `SetASyncLoadThreadNum` すると上限が 0 に丸まる | 1 以上に丸める |
| D6 | ワーカー33本の固定 | **そのまま維持**（挙動の再現を優先） |
| D7 | `ProcessASyncLoad(ThreadNumber)` は未使用 | **移植しない** |
| D8 | `Thread_Create` 後に呼び出し側が16ms眠って待っていた | **`Start` が休止に入るまで待つ（実装済み）** |

D1〜D5、D8 は、仕様どおりの正常系の挙動には影響しない。

---

## 7. ファイル構成案

| ファイル | 役割 |
|---|---|
| `system/thread/suspendable_thread.h/.cpp` | `SuspendableThread`（**作成済み**） |
| `system/handle/handle_info.h` | `HandleInfo`、ハンドル値の関数、種類の定義 |
| `system/handle/handle_table.h/.cpp` | `HandleTable`（作成・削除・有効判定・削除リクエスト） |
| `system/handle/handle_manager.cpp` | 32種の `HandleTable`、非同期カウント系、`handle.h` の公開API |
| `system/async/async_job.h` | `AsyncJob`、メインスレッド依頼の構造体 |
| `system/async/async_loader.h/.cpp` | キュー、ワーカー、起こす処理、メインスレッド依頼 |
| `system/handle.h`（既存） | 公開APIの宣言。実装は上記へ委譲 |

取り込み済みの `DxHandle.*`、`DxASyncLoad.*`、`DxThread*` は、移行が終わった時点で外す。

---

## 8. 実装の順序

1. **SuspendableThread** と、その単体テスト（**完了**）。
2. **ハンドル管理（非同期なし）**：`HandleInfo` / `HandleTable`。作成・削除・有効判定。
   - テスト：枠の選び方、ID の巡回（0〜254）、`DeleteFlag`、終了関数による削除キャンセル。
3. **削除リクエスト** と `AllHandleSub`（2ms打ち切り、古い順）。
4. **非同期ローダー**：キュー、ワーカーのループ、起こす処理の選択ロジック。
   - テスト：古い順の実行、同時稼働数の上限、取り消し（0／-1／-2）。
5. **結合**：ハンドル側の `Inc/Dec/Wait` と非同期ローダー、メインスレッド依頼。
6. `DX12Lib_Init/End` と、毎フレーム処理（`ProcessMessage` 内）への配線。
7. 画像、続いて音を、新しいハンドル管理へ移行する。

各段階で、仕様mdの該当項目をテストにして、通ってから次へ進む。

---

## 9. C++14 で使うもの／使わないもの

### 使ってよいもの（C++11/14）
| 用途 | 使うもの |
|---|---|
| スレッド・同期 | `std::thread`、`std::mutex`、`std::recursive_mutex`、`std::condition_variable`、`std::lock_guard`、`std::unique_lock`、`std::atomic` |
| 時間 | `std::chrono::steady_clock`、`std::this_thread::sleep_for` / `yield` |
| メモリ | `std::calloc` / `std::free`、`new (std::nothrow)` / `delete`、`std::shared_ptr` |
| 関数 | `std::function`、ラムダ（初期化キャプチャは C++14 で可） |
| コンテナ | `std::map`、`std::vector`、`std::array` |
| 型 | `struct`、通常の `enum`、`using` エイリアス |

### 使わないもの
| 使わない | 代わり |
|---|---|
| 独自の `class`、メンバ関数、継承、仮想関数、`enum class` | `struct`＋自由関数、関数ポインタ、通常の `enum` |
| `try` / `catch` / `throw` | 戻り値でのエラー通知 |
| `std::make_unique` / `std::unique_ptr` | `std::calloc` / `new (std::nothrow)` と明示的な解放（確保失敗を戻り値で扱うため） |
| `std::scoped_lock` | `std::lock_guard` / `std::unique_lock` |
| `std::optional` / `std::variant` / `std::any` | ポインタ（無効は `nullptr`）、または戻り値＋出力引数 |
| `std::string_view` / `std::filesystem` | `const char*` / `const std::string&`、使わない |
| `inline` 変数、`std::shared_mutex`、`std::jthread`、`std::move_only_function` | 使わない（`std::thread`＋自前の終了フラグ、`std::function`） |
| 構造化束縛、`if constexpr`、`[[nodiscard]]`、入れ子の名前空間定義 | 使わない |

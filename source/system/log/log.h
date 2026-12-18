#pragma once

#include <stddef.h>

// ------------------------------------------------------------------------------------------------
// ログ出力（ログファイルへの出力）
// ------------------------------------------------------------------------------------------------
// 文字列はすべて UTF-8。ログファイルは UTF-8（BOM 付き）で、書くたびに開いて閉じる

// ログファイル( Log.txt ) に文字列を出力する（NULL のときは -1）
int LogFileAdd(const char* String);

// ログファイル( Log.txt ) に文字列を出力する( 長さ指定版 )
int LogFileAddWithStrLen(const char* String, size_t StringLength);

// 書式付きで ログファイル( Log.txt ) に文字列を出力する( 書式は printf と同じ。末尾に改行が付く )
int LogFileFmtAdd(const char* FormatString, ...);

// ログファイルに出力する文字列の前に付けるタブの数を一つ増やす／減らす
int LogFileTabAdd(void);
int LogFileTabSub(void);

// 書式付きログ文字列を書き出す( 本家と同じく、改行は付かず、戻り値は -1 )
int AppLogAdd(const char* String, ...);

// ログファイルに出力する文字列の前に、起動してからの時間を付けるかどうかを設定する( TRUE:付ける( デフォルト ) FALSE:付けない )
int SetUseTimeStampFlag(int UseFlag);

// ログファイル名に日付をつけるかどうかをセットする( TRUE:付ける FALSE:付けない( デフォルト ) )
int SetUseDateNameLogFile(int Flag);

// ログ出力を行うか否かのセット( TRUE:行う( デフォルト ) FALSE:行わない )
int SetOutApplicationLogValidFlag(int Flag);

// ＤＸライブラリ内部のログ出力を行うかどうか設定する( TRUE:行う( デフォルト ) FALSE:行わない )
int SetOutApplicationSystemLogValidFlag(int Flag);

// ログファイルを保存するディレクトリパスを設定する（NULL のときは -1。未設定ならカレントディレクトリ）
int SetApplicationLogSaveDirectory(const char* DirectoryPath);

// ログファイルの名前を設定する( Log.txt 以外にしたい場合に使用。最初の書き込みの前に呼ぶ )
int SetApplicationLogFileName(const char* FileName);
int SetApplicationLogFileNameWithStrLen(const char* FileName, size_t FileNameLength);

// ------------------------------------------------------------------------------------------------
// 内部用（ライブラリの中から使う）
// ------------------------------------------------------------------------------------------------

// ログファイルに文字列を出力する。IsSystem が TRUE のとき（ライブラリ内部のログ）は、
// SetOutApplicationSystemLogValidFlag( FALSE ) で出力されなくなる
int LogFileAdd_Internal(int IsSystem, const char* String);

// ログファイルの後始末をする（次に書くときは、ファイルを作り直す。設定は変わらない）
int LogFileTerminate(void);


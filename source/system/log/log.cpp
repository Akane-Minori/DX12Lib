#include "log.h"
#include "system/clock.h"
#include "system/charcode/charcode.h"
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
#include <stdarg.h>
#include <stdio.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

// ------------------------------------------------------------------------------------------------
// ログの状態（すべて g_Mutex で守る）
// ------------------------------------------------------------------------------------------------
static std::mutex g_Mutex;

static bool g_Initialized = false;		// ログファイルを作ったかどうか
static bool g_NotLogOut = false;		// ログ出力をしない
static bool g_NotSystemLogOut = false;	// ライブラリ内部のログ出力をしない
static bool g_NonUseTimeStamp = false;	// タイムスタンプを付けない
static bool g_UseLogDateName = false;	// ファイル名に日付を付ける
static bool g_TabStop = false;			// 前の出力が改行で終わっていないので、行頭の処理をしない
static int g_TabNum = 0;				// 行頭に付けるタブの数
static int g_StartTime = 0;				// ログを始めた時間
static std::string g_OutDirectory;		// 保存先（空ならカレントディレクトリ）
static std::string g_UserFileName;		// ユーザー指定のファイル名（空なら自動）
static std::string g_FileName;			// 実際に使っているファイル名

// ------------------------------------------------------------------------------------------------
// 補助関数
// ------------------------------------------------------------------------------------------------

// UTF-8 のパスでファイルを開く（Windows は UTF-16 にして開く）
static void OpenFile(std::ofstream* File, const std::string& Path, std::ios::openmode Mode)
{
#ifdef _WIN32
	const int bytes = ConvString(Path.c_str(), -1, DX_CHARCODEFORMAT_UTF8, nullptr, BUFFERBYTES_CANCEL, DX_CHARCODEFORMAT_UTF16LE);
	if (bytes < 2)
	{
		return;
	}
	std::vector<wchar_t> wide(bytes / 2);
	ConvString(Path.c_str(), -1, DX_CHARCODEFORMAT_UTF8, (char*)wide.data(), (size_t)bytes, DX_CHARCODEFORMAT_UTF16LE);
	File->open(wide.data(), Mode);
#else
	File->open(Path.c_str(), Mode);
#endif
}

// ログファイルのパスを作る
static std::string CreateLogFilePath()
{
	if (g_OutDirectory.empty())
	{
		return g_FileName;
	}

	std::string path = g_OutDirectory;
	if (path.back() != '/' && path.back() != '\\')
	{
		path += '/';
	}
	return path + g_FileName;
}

// ログファイルを初期化する（g_Mutex を取った状態で呼ぶ）
static int LogFileInitialize()
{
	if (g_Initialized)
	{
		return 0;
	}

	// ファイル名を決める
	if (!g_UserFileName.empty())
	{
		g_FileName = g_UserFileName;
	}
	else if (g_UseLogDateName)
	{
		DATEDATA date;
		GetDateTime(&date);
		g_FileName = "Log" + std::to_string(date.Year) + "_" + std::to_string(date.Mon) + "_" + std::to_string(date.Day) +
			"_" + std::to_string(date.Hour) + "_" + std::to_string(date.Min) + "_" + std::to_string(date.Sec) + ".txt";
	}
	else
	{
		g_FileName = "Log.txt";
	}

	// ファイルを作り直して、BOM を書く
	std::ofstream file;
	OpenFile(&file, CreateLogFilePath(), std::ios::binary | std::ios::trunc);
	if (!file.is_open())
	{
		return -1;
	}
	static const char bom[3] = { (char)0xef, (char)0xbb, (char)0xbf };
	file.write(bom, 3);
	file.close();

	g_TabNum = 0;
	g_TabStop = false;
	g_StartTime = GetNowCount();
	g_Initialized = true;
	return 0;
}

// 書式を展開する
static bool FormatString(std::string* Out, const char* Format, va_list Args)
{
	va_list copy;
	va_copy(copy, Args);
	const int length = vsnprintf(nullptr, 0, Format, copy);
	va_end(copy);
	if (length < 0)
	{
		return false;
	}

	std::vector<char> buffer((size_t)length + 1);
	vsnprintf(buffer.data(), buffer.size(), Format, Args);
	Out->assign(buffer.data(), (size_t)length);
	return true;
}

// 長さ指定の文字列から、ヌル文字より後ろを除いた文字列を作る
static std::string MakeString(const char* String, size_t Length)
{
	size_t n = 0;
	while (n < Length && String[n] != '\0')
	{
		n++;
	}
	return std::string(String, n);
}

// ------------------------------------------------------------------------------------------------
// ログファイルに文字列を出力する
// ------------------------------------------------------------------------------------------------
int LogFileAdd_Internal(int IsSystem, const char* String)
{
	if (String == nullptr)
	{
		return -1;
	}

	std::lock_guard<std::mutex> lock(g_Mutex);

	// ログ出力をしない設定のときは、何もしない
	if (g_NotLogOut || (IsSystem != 0 && g_NotSystemLogOut))
	{
		return 0;
	}

	if (LogFileInitialize() < 0)
	{
		return -1;
	}

	// 行頭の、タイムスタンプとタブ
	std::string line;
	if (!g_TabStop)
	{
		if (!g_NonUseTimeStamp)
		{
			line += std::to_string(GetNowCount() - g_StartTime) + ":";
		}
		line.append((size_t)g_TabNum, '\t');
	}

	// \n を \r\n に変えながら、文字列をコピー
	for (const char* p = String; *p != '\0'; p++)
	{
		if (*p == '\n' && (p == String || p[-1] != '\r'))
		{
			line += '\r';
		}
		line += *p;
	}

	// 最後の文字が改行以外だったら、次の出力では行頭の処理をしない
	if (!line.empty())
	{
		g_TabStop = line.back() != '\n';
	}

	// ファイルの末尾に書く
	std::ofstream file;
	OpenFile(&file, CreateLogFilePath(), std::ios::binary | std::ios::app);
	if (file.is_open())
	{
		file.write(line.data(), (std::streamsize)line.size());
	}

#ifdef _WIN32
	// デバッガの出力にも書く
	const int bytes = ConvString(line.c_str(), -1, DX_CHARCODEFORMAT_UTF8, nullptr, BUFFERBYTES_CANCEL, DX_CHARCODEFORMAT_UTF16LE);
	if (bytes >= 2)
	{
		std::vector<wchar_t> wide(bytes / 2);
		ConvString(line.c_str(), -1, DX_CHARCODEFORMAT_UTF8, (char*)wide.data(), (size_t)bytes, DX_CHARCODEFORMAT_UTF16LE);
		OutputDebugStringW(wide.data());
	}
#endif

	return 0;
}

int LogFileAdd(const char* String)
{
	return LogFileAdd_Internal(0, String);
}

int LogFileAddWithStrLen(const char* String, size_t StringLength)
{
	if (String == nullptr)
	{
		return -1;
	}
	return LogFileAdd_Internal(0, MakeString(String, StringLength).c_str());
}

int LogFileFmtAdd(const char* FormatStr, ...)
{
	if (FormatStr == nullptr)
	{
		return -1;
	}

	std::string text;
	va_list args;
	va_start(args, FormatStr);
	const bool ok = FormatString(&text, FormatStr, args);
	va_end(args);
	if (!ok)
	{
		return -1;
	}

	text += "\n";
	return LogFileAdd_Internal(0, text.c_str());
}

int LogFileTabAdd(void)
{
	std::lock_guard<std::mutex> lock(g_Mutex);
	g_TabNum++;
	return 0;
}

int LogFileTabSub(void)
{
	std::lock_guard<std::mutex> lock(g_Mutex);
	if (g_TabNum != 0)
	{
		g_TabNum--;
	}
	return 0;
}

int AppLogAdd(const char* String, ...)
{
	if (String == nullptr)
	{
		return -1;
	}

	std::string text;
	va_list args;
	va_start(args, String);
	const bool ok = FormatString(&text, String, args);
	va_end(args);
	if (ok)
	{
		LogFileAdd(text.c_str());
	}
	return -1;
}

// ------------------------------------------------------------------------------------------------
// 設定
// ------------------------------------------------------------------------------------------------
int SetUseTimeStampFlag(int UseFlag)
{
	std::lock_guard<std::mutex> lock(g_Mutex);
	g_NonUseTimeStamp = UseFlag == 0;
	return 0;
}

int SetUseDateNameLogFile(int Flag)
{
	std::lock_guard<std::mutex> lock(g_Mutex);
	g_UseLogDateName = Flag != 0;
	return 0;
}

int SetOutApplicationLogValidFlag(int Flag)
{
	std::lock_guard<std::mutex> lock(g_Mutex);
	g_NotLogOut = Flag == 0;
	return 0;
}

int SetOutApplicationSystemLogValidFlag(int Flag)
{
	std::lock_guard<std::mutex> lock(g_Mutex);
	g_NotSystemLogOut = Flag == 0;
	return 0;
}

int SetApplicationLogSaveDirectory(const char* DirectoryPath)
{
	if (DirectoryPath == nullptr)
	{
		return -1;
	}

	std::lock_guard<std::mutex> lock(g_Mutex);
	g_OutDirectory = DirectoryPath;
	return 0;
}

int SetApplicationLogFileName(const char* FileName)
{
	if (FileName == nullptr)
	{
		return -1;
	}

	std::lock_guard<std::mutex> lock(g_Mutex);
	g_UserFileName = FileName;
	return 0;
}

int SetApplicationLogFileNameWithStrLen(const char* FileName, size_t FileNameLength)
{
	if (FileName == nullptr)
	{
		return -1;
	}
	return SetApplicationLogFileName(MakeString(FileName, FileNameLength).c_str());
}

// ------------------------------------------------------------------------------------------------
// ログファイルの後始末
// ------------------------------------------------------------------------------------------------
int LogFileTerminate(void)
{
	std::lock_guard<std::mutex> lock(g_Mutex);
	g_Initialized = false;
	return 0;
}

// Escape.cpp : 定义应用程序的入口点。
//

#include "stdafx.h"
#include "Escape.h"
#include "App.h"
#include <stdarg.h>
#include <ShellAPI.h>
#include <dbghelp.h>
#include <string>

JTApp * currentApp = nullptr;
LoggerInternal * currentLogger = nullptr;

BOOL GenerateCrashInfo(PEXCEPTION_POINTERS pExInfo, LPCWSTR info_file_name, LPCWSTR file_name, SYSTEMTIME tm, LPCWSTR dir) {
	
	currentLogger->LogError(L"应用程序崩溃 ：Address : 0x%08x  Code : 0x%08X  (0x%08X)",
		(ULONG_PTR)pExInfo->ExceptionRecord->ExceptionAddress, pExInfo->ExceptionRecord->ExceptionCode,
		pExInfo->ExceptionRecord->ExceptionFlags);
	currentLogger->LogError(L"已创建运行转储文件：%s", file_name);

	FILE*fp = NULL;
	_wfopen_s(&fp, info_file_name, L"w");
	if (fp) {
		fwprintf_s(fp, L"=== Escape ===== %04d/%02d/%02d %02d:%02d:%02d ===========", tm.wYear, tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond);
		fwprintf_s(fp, L"\r\n应用程序错误 ：Address : 0x%08x  Code : 0x%08X  (0x%08X)",
			(ULONG_PTR)pExInfo->ExceptionRecord->ExceptionAddress, pExInfo->ExceptionRecord->ExceptionCode,
			pExInfo->ExceptionRecord->ExceptionFlags);
		fwprintf_s(fp, L"\r\n=== Escape =====================================");
		fwprintf_s(fp, L"\r\n我们生成了关于描述这个错误的错误报告(不包含您的个人信息)：");
		fwprintf_s(fp, L"\r\n=== 文件内容 =====================================");
		fwprintf_s(fp, L"\r\n[错误转储文件] %s", file_name);
		fwprintf_s(fp, L"\r\n[程序运行日志] %s\\Escape.log", dir);
		fwprintf_s(fp, L"\r\n=== %hs =================================", CURRENT_VERSION);
		fclose(fp);
		return TRUE;
	}
	return FALSE;
}
LONG GenerateMiniDump(PEXCEPTION_POINTERS pExInfo)
{
	TCHAR dmp_path[MAX_PATH];
	wcscpy_s(dmp_path, currentApp->GetCurrentDir());

	SYSTEMTIME tm;
	GetLocalTime(&tm);//获取时间
	TCHAR file_name[128];
	swprintf_s(file_name, L"%s\\EscapeCrashDump%d%02d%02d-%02d%02d%02d.dmp", dmp_path,
		tm.wYear, tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond);//设置dmp文件名称
	TCHAR info_file_name[128];
	swprintf_s(info_file_name, L"%s\\EscapeCrashInfo%d%02d%02d-%02d%02d%02d.txt", dmp_path,
		tm.wYear, tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond);

	//Create file
	HANDLE hFile = CreateFile(file_name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL, NULL);

	//Generate Crash info
	BOOL hasCrashInfo = GenerateCrashInfo(pExInfo, info_file_name, file_name, tm, dmp_path);

	//Gen Dump File and show dialog

	TCHAR expInfo[128];
	swprintf_s(expInfo, L"Exception !!! Address : 0x%08x  Code : 0x%08X  (0x%08X)",
		(ULONG_PTR)pExInfo->ExceptionRecord->ExceptionAddress, pExInfo->ExceptionRecord->ExceptionCode,
		pExInfo->ExceptionRecord->ExceptionFlags);

	if (hFile != INVALID_HANDLE_VALUE)
	{
		MINIDUMP_EXCEPTION_INFORMATION expParam;
		expParam.ThreadId = GetCurrentThreadId();
		expParam.ExceptionPointers = pExInfo;
		expParam.ClientPointers = FALSE;
		MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile, MiniDumpWithDataSegs, (pExInfo ? &expParam : NULL), NULL, NULL);
		CloseHandle(hFile);

		TCHAR info[300];
		swprintf_s(info, L"应用程序出现了一个错误，%s。\n%s", (hasCrashInfo ? L"需要关闭，已生成关于此错误的报告" : L"并且无法生成错误转储文件"), expInfo);
		MessageBoxTimeoutW(NULL, info, L"Escape 应用程序错误", MB_ICONERROR | MB_SYSTEMMODAL, 0, 3600);

		if (hasCrashInfo)
		{
			WCHAR arg[320];
			swprintf_s(arg, L"-bugreport -bugfile \"%s\"", info_file_name);
			ShellExecute(NULL, L"open", currentApp->GetFullPath(), arg, NULL, SW_NORMAL);
		}
	}
	else
	{
		TCHAR info[300];
		swprintf_s(info, L"应用程序出现了一个错误，并且无法生成错误转储文件。\n%s\nFail to create dump file: %s \nLast Error : %d\n现在应用程序即将关闭。", expInfo, file_name, GetLastError());
		MessageBox(NULL, info, L"Escape 应用程序错误", MB_ICONERROR | MB_SYSTEMMODAL);
	}
	return EXCEPTION_EXECUTE_HANDLER;
}
EXPORT_CFUNC(LONG) WINAPI AppUnhandledExceptionFilter(PEXCEPTION_POINTERS pExInfo)
{
	if (IsDebuggerPresent())
		return EXCEPTION_CONTINUE_SEARCH;
	return GenerateMiniDump(pExInfo);
}

EXPORT_CFUNC(void*) GetSciterAPI()
{
	return currentApp->GetSciterAPI();
}
EXPORT_CFUNC(VOID) ShowAppStartupFail(int rs) {
	if (rs == APP_FAIL_SYSTEM_NOT_SUPPORT)
		MessageBox(NULL, L"运行本程序最低要求 Windows XP，请使用更高版本的系统", L"Escape - 错误", MB_ICONERROR);
	else if (rs == APP_FAIL_ALEDAY_RUN)
		MessageBox(0, L"已经有一个程序正在运行，同时只能运行一个实例，请关闭之前那个", L"Escape - 错误", MB_ICONERROR);
	else if (rs == APP_FAIL_PIRACY_VERSION)
		MessageBox(0, L"您可能是盗版软件的受害者，您现在运行的是被修改过的 Escape ，我们建议您至官网下载使用安全版本。", L"Escape - 错误", MB_ICONERROR);
	else if (rs == APP_FAIL_INSTALL) {
		FAST_STR_BINDER(err, L"安装失败，具体错误请查看日志文件 : \n%s", 300, currentApp->GetPartFullPath(PART_LOG));
		MessageBox(0, err, L"Escape - 错误", MB_ICONERROR);
	}
}
EXPORT_CFUNC(void*) GetApp() { return currentApp; }
EXPORT_CFUNC(void) ForceExit() { currentApp->Exit(0); }

/* -------------------------------------------------------------------------
 * 管理员权限
 * 便携模式（U 盘/移动硬盘）需要先把自身复制到 %TEMP%\Escape 再重新启动，
 * 安装钩子、加载驱动与自我保护同样需要管理员权限；普通权限下 CopyFile 会以
 * ERROR_ACCESS_DENIED(5) 失败，最终只提示“安装失败”。
 * 因此进程一启动就确认已提权，否则用 runas 重新拉起自己（子进程带 -runas-child 标记）。
 * ------------------------------------------------------------------------- */
static const WCHAR ESCAPE_RUNAS_CHILD_ARG[] = L"-runas-child";

// 当前令牌是否属于 Administrators 组（Vista 之前的系统没有 UAC，用它判断即可）
static bool IsUserInAdministratorsGroup()
{
	BYTE adminSid[SECURITY_MAX_SID_SIZE] = { 0 };
	DWORD cbSid = sizeof(adminSid);
	if (!CreateWellKnownSid(WinBuiltinAdministratorsSid, NULL, adminSid, &cbSid))
		return false;
	BOOL isMember = FALSE;
	if (!CheckTokenMembership(NULL, adminSid, &isMember))
		return false;
	return isMember != FALSE;
}

// 当前进程是否已提权（Vista 之前取不到 TokenElevation，退回组成员判断）
static bool IsProcessElevated()
{
	HANDLE hToken = NULL;
	if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
	{
		TOKEN_ELEVATION elevation = { 0 };
		DWORD returned = 0;
		BOOL ok = GetTokenInformation(hToken, TokenElevation, &elevation, sizeof(elevation), &returned);
		CloseHandle(hToken);
		if (ok)
			return elevation.TokenIsElevated != 0;
	}
	return IsUserInAdministratorsGroup();
}

// 命令行是否已带 -runas-child（说明本进程就是提权后的新实例，避免递归提权）
static bool HasRunasChildArg()
{
	int argc = 0;
	LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!argv) return false;
	bool found = false;
	for (int i = 1; i < argc; i++)
	{
		if (wcscmp(argv[i], ESCAPE_RUNAS_CHILD_ARG) == 0) { found = true; break; }
	}
	LocalFree(argv);
	return found;
}

// 把原有参数（去掉 exe 路径与 -runas-child）重新拼成命令行字符串
static std::wstring BuildRunasArguments()
{
	std::wstring result;
	int argc = 0;
	LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!argv) return result;
	for (int i = 1; i < argc; i++)
	{
		std::wstring arg = argv[i];
		if (wcscmp(arg.c_str(), ESCAPE_RUNAS_CHILD_ARG) == 0) continue;
		if (!result.empty()) result += L' ';
		if (arg.empty() || arg.find_first_of(L" \t") != std::wstring::npos)
		{
			result += L'"';
			for (size_t j = 0; j < arg.size(); j++)
			{
				if (arg[j] == L'"') result += L'\\';	// 按 Windows 命令行规则转义引号
				result += arg[j];
			}
			result += L'"';
		}
		else
		{
			result += arg;
		}
	}
	LocalFree(argv);
	return result;
}

// 用 runas 重新启动自己；成功返回 true（调用方随即退出）
static bool RelaunchAsAdministrator()
{
	WCHAR szAppPath[MAX_PATH] = { 0 };
	if (GetModuleFileName(NULL, szAppPath, MAX_PATH) == 0)
		return false;

	std::wstring parameters = BuildRunasArguments();
	if (!parameters.empty()) parameters += L' ';
	parameters += ESCAPE_RUNAS_CHILD_ARG;

	WCHAR szWorkDir[MAX_PATH] = { 0 };
	GetCurrentDirectory(MAX_PATH, szWorkDir);

	SHELLEXECUTEINFO sei = { 0 };
	sei.cbSize = sizeof(sei);
	sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
	sei.lpVerb = L"runas";
	sei.lpFile = szAppPath;
	sei.lpParameters = parameters.c_str();
	sei.lpDirectory = szWorkDir[0] ? szWorkDir : NULL;
	sei.nShow = SW_SHOWNORMAL;

	if (!ShellExecuteEx(&sei))
	{
		DWORD error = GetLastError();
		if (error == ERROR_CANCELLED)
		{
			MessageBox(NULL, L"Escape 需要管理员权限才能运行（便携模式要复制自身到临时目录，安装驱动也需要提权）。\n已取消权限请求，程序退出。",
				L"Escape - 需要管理员权限", MB_ICONWARNING | MB_OK);
		}
		else
		{
			WCHAR szMessage[320];
			swprintf_s(szMessage, L"Escape 需要管理员权限，请求提权失败（错误码 %lu）。\n请右键程序选择“以管理员身份运行”。", error);
			MessageBox(NULL, szMessage, L"Escape - 需要管理员权限", MB_ICONERROR | MB_OK);
		}
		return false;
	}
	if (sei.hProcess) CloseHandle(sei.hProcess);
	return true;
}

// true：已是管理员，可以继续；false：本进程应直接退出（已提权重启或提权失败）
static bool EnsureAdministrator()
{
	if (IsProcessElevated())
		return true;
	if (HasRunasChildArg())
	{
		// 已经是 runas 拉起的新实例却仍未提权（例如 UAC 被策略关闭），不再递归
		MessageBox(NULL, L"Escape 需要管理员权限才能运行，请右键程序选择“以管理员身份运行”。",
			L"Escape - 权限不足", MB_ICONERROR | MB_OK);
		return false;
	}
	RelaunchAsAdministrator();	// 成功后由新实例继续，当前进程退出
	return false;
}

int APIENTRY wWinMain(_In_ HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow)
{
	SetUnhandledExceptionFilter(NULL);
	SetUnhandledExceptionFilter(AppUnhandledExceptionFilter);

	// 需要管理员权限：便携模式写临时目录、安装钩子与驱动都要求提权
	if (!EnsureAdministrator())
		return 0;

	currentLogger = new LoggerInternal();
	currentLogger->SetLogOutPut(LogOutPutConsolne);
	currentLogger->SetLogLevel(LogLevelText);
	currentApp = new JTAppInternal(hInstance);
	currentApp->Run(nCmdShow);
	int rs = currentApp->GetResult();
	ShowAppStartupFail(rs);
	delete currentApp;
	delete currentLogger;

	return rs;
}
// EscapeUI.cpp : 定义 DLL 应用程序的导出函数。
//

#include "stdafx.h"
#include "MainWindow.h"
#include "UpdaterWindow.h"
#include "ConfigWindow.h"
#include "BugReportWindow.h"
#include "../Escape/AppPublic.h"
#include "../Escape/Escape.h"
#include "EscapeUI.h"

MainWindow *currentMainWindow = nullptr;
extern JTApp * currentApp;

int EscapeUIRunMain()
{
	SciterSetOption(NULL, SCITER_SET_SCRIPT_RUNTIME_FEATURES, ALLOW_FILE_IO | ALLOW_SOCKET_IO | ALLOW_EVAL | ALLOW_SYSINFO);
#if _DEBUG
	SciterSetOption(NULL, SCITER_SET_DEBUG_MODE, TRUE);
#endif
	SciterClassName();

	currentMainWindow = new MainWindow();
	int result = currentMainWindow->RunLoop();
	delete currentMainWindow;
	return result;
}
int EscapeUIRunUpdate()
{
	UpdaterWindow updaterWindow(NULL);
	return updaterWindow.RunLoop();
}
int EscapeUIRunConfig()
{
	ShowMoreSettings(GetDesktopWindow());
	return 0;
}
int EscapeUIRunBugReport()
{
	ShowBugReportWindow();
	return 0;
}

UIEXPORT_CFUNC(int) EscapeUICommonEntry(int i)
{
	SetUnhandledExceptionFilter(AppUnhandledExceptionFilter);
	switch (i)
	{
	case 0: return EscapeUIRunMain();
	case 1: return EscapeUIRunUpdate();
	case 2: return EscapeUIRunConfig();
	case 3: return EscapeUIRunBugReport();
	case 4: currentApp->RunOperation(AppOperation3);  return 0;
	default: return 0;
	}
}

$ErrorActionPreference = 'Stop'
$p = 'D:\Project\Escape\EscapeUI\UpdaterWindow.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)

# 1) include EscapeUpdate.h
$old = '#include "../EscapeUpdater/EscapeUpdater.h"'
$new = '#include "../EscapeUpdater/EscapeUpdater.h"' + "`r`n" + '#include "../Escape/License/EscapeUpdate.h"'
if (-not $t.Contains($old)) { throw 'include anchor not found' }
$t = $t.Replace($old, $new)

# 2) file-scope download state + thread proc
$old = 'extern MainWindow *currentMainWindow;'
$block = @'
extern MainWindow *currentMainWindow;

#define WM_APP_UPDATE_DONE (WM_APP + 20)

static volatile LONG g_dlPercent = 0;
static std::wstring g_dlDest;

static void ProgressSt(int percent, void*) {
	InterlockedExchange(&g_dlPercent, percent);
}

static DWORD WINAPI UpdateDownloadThreadSt(LPVOID p) {
	UpdaterWindow* self = (UpdaterWindow*)p;
	wchar_t tmp[MAX_PATH];
	GetTempPathW(MAX_PATH, tmp);
	std::wstring dir = std::wstring(tmp) + L"Escape\\update\\";
	CreateDirectoryW(dir.c_str(), nullptr);
	g_dlDest = dir + EscapeUpdate::LastUpdate().filename;
	InterlockedExchange(&g_dlPercent, 0);
	EscapeUpdate::Status st = EscapeUpdate::DownloadUpdate(EscapeUpdate::LastUpdate(), g_dlDest, ProgressSt, nullptr);
	PostMessageW(self->_hWnd, WM_APP_UPDATE_DONE, (WPARAM)(INT_PTR)(int)st, 0);
	return 0;
}
'@
$block = $block -replace "`r?`n", "`r`n"
if (-not $t.Contains($old)) { throw 'extern anchor not found' }
$t = $t.Replace($old, $block)

# 3) WM_TIMER: read percent from g_dlPercent
$old = "	case WM_TIMER: {`r`n		if (wParam == 12) {`r`n			progress.set_style_attribute(`"width`", updateProgressPrect.c_str());`r`n			progress_value.set_text(updateProgressPrect.c_str());`r`n		}`r`n		break;`r`n	}"
$new = "	case WM_TIMER: {`r`n		if (wParam == 12) {`r`n			updateProgressPrect = std::to_wstring((int)g_dlPercent) + L`"%`";`r`n			progress.set_style_attribute(`"width`", updateProgressPrect.c_str());`r`n			progress_value.set_text(updateProgressPrect.c_str());`r`n		}`r`n		break;`r`n	}"
if (-not $t.Contains($old)) { throw 'WM_TIMER anchor not found' }
$t = $t.Replace($old, $new)

# 4) add WM_APP_UPDATE_DONE handler (before WM_COMMAND case)
$old = "	case WM_COMMAND: {`r`n		if (wParam == IDC_UPDATE_CLOSE)`r`n			Close();`r`n		break;`r`n	}"
$new = "	case WM_APP_UPDATE_DONE: {`r`n		int st = (int)wParam;`r`n		if (st == (int)EscapeUpdate::Status::Downloaded) {`r`n			progress_text.set_text(L`"更新下载完成！`");`r`n			ShellExecuteW(_hWnd, L`"open`", g_dlDest.c_str(), nullptr, nullptr, SW_SHOWNORMAL);`r`n			SendMessage(_hWnd, WM_COMMAND, IDC_UPDATE_CLOSE, NULL);`r`n		}`r`n		else {`r`n			progress_text.set_text(L`"更新下载失败！`");`r`n			MessageBox(_hWnd, EscapeUpdate::Describe((EscapeUpdate::Status)st).c_str(), L`"Escape - 更新错误`", MB_ICONEXCLAMATION);`r`n			SendMessage(_hWnd, WM_COMMAND, IDC_UPDATE_CLOSE, NULL);`r`n		}`r`n		break;`r`n	}`r`n	case WM_COMMAND: {`r`n		if (wParam == IDC_UPDATE_CLOSE)`r`n			Close();`r`n		break;`r`n	}"
if (-not $t.Contains($old)) { throw 'WM_COMMAND anchor not found' }
$t = $t.Replace($old, $new)

# 5) OnCancel -> EscapeUpdate
$old = "	if (JUpdater_Updatering()) {"
$new = "	if (EscapeUpdate::IsDownloading()) {"
if (-not $t.Contains($old)) { throw 'OnCancel anchor not found' }
$t = $t.Replace($old, $new)
$old = "			if (JUpdater_CancelDownLoadUpdateFile())"
$new = "			if (true) { EscapeUpdate::CancelDownload();"
if (-not $t.Contains($old)) { throw 'OnCancel2 anchor not found' }
$t = $t.Replace($old, $new)

# 6) OnFirstShow -> start thread
$old = "	JUpdater_DownLoadUpdateFile(UpdateDownloadCallback, (LPARAM)this);"
$new = "	CloseHandle(CreateThread(nullptr, 0, UpdateDownloadThreadSt, this, 0, nullptr));"
if (-not $t.Contains($old)) { throw 'OnFirstShow anchor not found' }
$t = $t.Replace($old, $new)

# 7) remove old UpdateDownloadCallback + OnUpdateDownloadCallback bodies
$oldBlock = @'
void UpdaterWindow::UpdateDownloadCallback(LPCWSTR precent, LPARAM lParam, int status)
{
	UpdaterWindow*ptr = (UpdaterWindow*)lParam;
	ptr->OnUpdateDownloadCallback(precent, status);
}
void UpdaterWindow::OnUpdateDownloadCallback(LPCWSTR precent, int status)
{
	if (status == UPDATE_STATUS_COULD_NOT_CONNECT) {
		progress_text.set_text(L"更新下载失败！");
		MessageBox(_hWnd, L"无法连接至更新服务器", L"Escape - 更新错误", MB_ICONEXCLAMATION);
		SendMessage(_hWnd, WM_COMMAND, IDC_UPDATE_CLOSE, NULL);
	}
	else if (status == UPDATE_STATUS_COULD_NOT_CREATE_FILE) {
		progress_text.set_text(L"更新安装失败！");
		MessageBox(_hWnd, L"无法写入更新文件，您可以尝试使用管理员身份运行本程序", L"Escape - 更新错误", MB_ICONEXCLAMATION);
		SendMessage(_hWnd, WM_COMMAND, IDC_UPDATE_CLOSE, NULL);
	}
	else if (status == UPDATE_STATUS_DWONLAODING) {
		if (!setDt1) {
			progress_text.set_text(L"正在下载更新：");
			setDt1 = true;
		}
		updateProgressPrect = precent;
	}
	else if (status == UPDATE_STATUS_FINISHED) {
		progress_text.set_text(L"更新下载完成！");
		SendMessage(_hWnd, WM_COMMAND, IDC_UPDATE_CLOSE, NULL);
		if (JUpdater_RunInstallion())
			SendMessage(currentMainWindow->get_hwnd(), WM_COMMAND, IDC_UPDATE_CLOSE, NULL);
	}
}
'@
$oldBlock = $oldBlock -replace "`r?`n", "`r`n"
if (-not $t.Contains($oldBlock)) { throw 'callback block not found' }
$t = $t.Replace($oldBlock, '')

[IO.File]::WriteAllText($p, $t, $enc)
"UpdaterWindow.cpp patched"

#include "stdafx.h"
#include "UpdaterWindow.h"
#include "MainWindow.h"
#include "resource.h"
#include "../EscapeUpdater/EscapeUpdater.h"
#include "../Escape/License/EscapeUpdate.h"
#include "../Escape/TrainerWorker.h"
#include "../Escape/SysHlp.h"
#include "../Escape/Escape.h"
#include "EscapeUI.h"

extern int screenWidth, screenHeight;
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

UpdaterWindow::UpdaterWindow(HWND parentHWnd) : CommonWindow(parentHWnd, 430, 220, L"sciter-jytrainer-update-window", L"Escape Update Window", IDR_HTML_UPDATER)
{
	init();
	Show();
}
UpdaterWindow::~UpdaterWindow()
{
}

bool UpdaterWindow::on_event(HELEMENT he, HELEMENT target, BEHAVIOR_EVENTS type, UINT_PTR reason)
{
	sciter::dom::element ele(he);
	if (type == HYPERLINK_CLICK)
	{
		if (ele.get_attribute("id") == L"link_exit")
		{
			SendMessage(_hWnd, WM_SYSCOMMAND, SC_CLOSE, NULL);
			return true;
		}
	}
	if (type == DOCUMENT_COMPLETE) {
		sciter::dom::element root(get_root());
		progress = root.get_element_by_id(L"progress");
		progress_text = root.get_element_by_id(L"progress_text");
		progress_value = root.get_element_by_id(L"progress_value");
	}
	return false;
}
LRESULT UpdaterWindow::onWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam, BOOL* handled)
{
	switch (message)
	{
	case WM_CREATE: {
		SetTimer(hWnd, 12, 1000, 0);
		break;
	}
	case WM_SYSCOMMAND: {
		if (wParam == SC_CLOSE) {
			OnCancel();
			return TRUE;
		}
	}
	case WM_DESTROY: {
		KillTimer(hWnd, 12);
		SetWindowLong(hWnd, GWL_USERDATA, 0);
		PostQuitMessage(0);
		break;
	}
	case WM_QUERYENDSESSION: {
		DestroyWindow(hWnd);
		break;
	}
	case WM_SHOWWINDOW: {
		if (firstShow) {
			firstShow = false;
			//窗口居中
			RECT rect; GetWindowRect(hWnd, &rect);
			rect.left = (screenWidth - (rect.right - rect.left)) / 2;
			rect.top = (screenHeight - (rect.bottom - rect.top)) / 2 - 60;
			SetWindowPos(hWnd, 0, rect.left, rect.top, 0, 0, SWP_NOZORDER | SWP_NOSIZE);

			OnFirstShow();
		}
		break;
	}
	case WM_TIMER: {
		if (wParam == 12) {
			updateProgressPrect = std::to_wstring((int)g_dlPercent) + L"%";
			progress.set_style_attribute("width", updateProgressPrect.c_str());
			progress_value.set_text(updateProgressPrect.c_str());
		}
		break;
	}
	case WM_APP_UPDATE_DONE: {
		int st = (int)wParam;
		if (st == (int)EscapeUpdate::Status::Downloaded) {
			progress_text.set_text(L"更新下载完成！");
			if (currentApp->GetTrainerWorker())
				currentApp->GetTrainerWorker()->RunOperation(TrainerWorkerOpForceUnLoadVirus);
			if (SysHlp::RunApplicationPriviledge(g_dlDest.c_str(), currentApp->MakeFromSourceArg(L"-install-full")) && GetLastError() == ERROR_CANCELLED)
				MessageBox(_hWnd, L"您取消了更新", L"", MB_ICONEXCLAMATION);
			SendMessage(_hWnd, WM_COMMAND, IDC_UPDATE_CLOSE, NULL);
		}
		else {
			progress_text.set_text(L"更新下载失败！");
			MessageBox(_hWnd, EscapeUpdate::Describe((EscapeUpdate::Status)st).c_str(), L"Escape - 更新错误", MB_ICONEXCLAMATION);
			SendMessage(_hWnd, WM_COMMAND, IDC_UPDATE_CLOSE, NULL);
		}
		break;
	}
	case WM_COMMAND: {
		if (wParam == IDC_UPDATE_CLOSE)
			Close();
		break;
	}
	}
	return 0;
}

void UpdaterWindow::OnCancel()
{
	if (EscapeUpdate::IsDownloading()) {
		if (MessageBox(_hWnd, L"正在下载更新，您是否确定要取消升级？", L"提示", MB_ICONINFORMATION | MB_YESNO) == IDYES)
		{
			EscapeUpdate::CancelDownload();
			Close();
		}
	}
	else {
		Close();
	}
}
void UpdaterWindow::OnFirstShow()
{
	CloseHandle(CreateThread(nullptr, 0, UpdateDownloadThreadSt, this, 0, nullptr));
}


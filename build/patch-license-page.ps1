$ErrorActionPreference = 'Stop'

# ============ 1) EscapeUI/resource.h（字节保留，加授权页 ID） ============
$p = 'D:\Project\Escape\EscapeUI\resource.h'
$t = [IO.File]::ReadAllText($p, [Text.Encoding]::GetEncoding(28591))
$anchor = '#define IDC_HOTKEY_SHOWHIDE             1029'
$add = "`r`n#define IDD_SETTINGS_LICENSE            151`r`n" +
       "#define IDC_LICENSE_ID                  1030`r`n" +
       "#define IDC_LICENSE_EXPIRY              1031`r`n" +
       "#define IDC_LICENSE_TTL                 1032`r`n" +
       "#define IDC_LICENSE_FINGERPRINT         1033`r`n" +
       "#define IDC_BTN_LICENSE_COPY            1034`r`n" +
       "#define IDC_BTN_LICENSE_DEACTIVATE      1035"
if (-not $t.Contains($anchor)) { throw 'resource.h anchor not found' }
$t = $t.Replace($anchor, $anchor + $add)
[IO.File]::WriteAllText($p, $t, [Text.Encoding]::GetEncoding(28591))
"resource.h patched"

# ============ 2) EscapeUI.rc（UTF-16，加 IDD_SETTINGS_LICENSE） ============
$p = 'D:\Project\Escape\EscapeUI\EscapeUI.rc'
$t = [IO.File]::ReadAllText($p, [Text.Encoding]::Unicode)
$anchor = 'IDD_SETTINGS_DEBUG DIALOGEX 0, 0, 351, 223'
$block = @'
IDD_SETTINGS_LICENSE DIALOGEX 0, 0, 351, 223
STYLE DS_SETFONT | DS_FIXEDSYS | WS_CHILD | WS_SYSMENU
FONT 8, "MS Shell Dlg", 400, 0, 0x1
BEGIN
    GROUPBOX        "授权信息",IDC_STATIC,10,8,331,76
    LTEXT           "许可证 ID：",IDC_STATIC,20,26,64,9
    LTEXT           "(未知)",IDC_LICENSE_ID,90,26,240,10
    LTEXT           "许可证到期：",IDC_STATIC,20,44,64,9
    LTEXT           "(未知)",IDC_LICENSE_EXPIRY,90,44,240,10
    LTEXT           "离线有效期至：",IDC_STATIC,20,62,64,9
    LTEXT           "(未知)",IDC_LICENSE_TTL,90,62,240,10
    GROUPBOX        "本机机器码",IDC_STATIC,10,94,331,52
    EDITTEXT        IDC_LICENSE_FINGERPRINT,20,110,235,14,ES_AUTOHSCROLL | ES_READONLY
    PUSHBUTTON      "复制",IDC_BTN_LICENSE_COPY,265,109,60,16
    PUSHBUTTON      "解除绑定",IDC_BTN_LICENSE_DEACTIVATE,130,158,90,22
END
'@
$block = $block -replace "`r?`n", "`r`n"
if (-not $t.Contains($anchor)) { throw 'rc anchor not found' }
$t = $t.Replace($anchor, $block + "`r`n`r`n`r`n" + $anchor)
[IO.File]::WriteAllText($p, $t, [Text.Encoding]::Unicode)
"EscapeUI.rc patched"

# ============ 3) ConfigWindow.cpp（GBK） ============
$p = 'D:\Project\Escape\EscapeUI\ConfigWindow.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)

# 3.1 include
$old = '#include "resource.h"'
$new = '#include "resource.h"' + "`r`n" + '#include "../Escape/License/LicenseService.h"'
if (-not $t.Contains($old)) { throw 'cpp include anchor not found' }
$t = $t.Replace($old, $new)

# 3.2 global hTabLicense
$old = 'HWND hTabDebug = NULL;'
$new = 'HWND hTabDebug = NULL;' + "`r`n" + 'HWND hTabLicense = NULL;'
if (-not $t.Contains($old)) { throw 'cpp hTabDebug anchor not found' }
$t = $t.Replace($old, $new)

# 3.3 RefreshLicensePage function (before SettingsDlgFunc)
$fn = @'
void RefreshLicensePage(HWND hPage) {
	using namespace EscapeLicense;
	LicenseService& lic = LicenseService::Instance();
	std::wstring id, expiry, ttl;
	lic.GetLicenseInfo(id, expiry, ttl);
	SetDlgItemText(hPage, IDC_LICENSE_ID, id.empty() ? L"(未知)" : id.c_str());
	SetDlgItemText(hPage, IDC_LICENSE_EXPIRY, expiry.empty() ? L"(未知)" : expiry.c_str());
	SetDlgItemText(hPage, IDC_LICENSE_TTL, ttl.empty() ? L"(未知)" : ttl.c_str());
	SetDlgItemText(hPage, IDC_LICENSE_FINGERPRINT, lic.GetMachineFingerprint().c_str());
}

'@
$fn = $fn -replace "`r?`n", "`r`n"
$anchor = 'INT_PTR CALLBACK SettingsDlgFunc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)'
if (-not $t.Contains($anchor)) { throw 'cpp SettingsDlgFunc anchor not found' }
$t = $t.Replace($anchor, $fn + $anchor)

# 3.4 tab switch: add case 2 (SELCHANGING -> hide)
$t = $t -replace '(ShowWindow\(hTabDebug, SW_HIDE\);)(\s*\r?\n\s*break;)',
    "`$1`$2`r`n`t`t`tcase 2:`r`n`t`t`t`tShowWindow(hTabLicense, SW_HIDE);`r`n`t`t`t`tbreak;"

# 3.5 tab switch: add case 2 (SELCHANGE -> show)
$t = $t -replace '(ShowWindow\(hTabDebug, SW_SHOW\);)(\s*\r?\n\s*break;)',
    "`$1`$2`r`n`t`t`tcase 2:`r`n`t`t`t`tShowWindow(hTabLicense, SW_SHOW);`r`n`t`t`t`tbreak;"

# 3.6 WM_COMMAND handlers in SettingsDlgPageFunc
$handlers = @'
		if (LOWORD(wParam) == IDC_BTN_LICENSE_DEACTIVATE) {
			using namespace EscapeLicense;
			LicenseService& lic = LicenseService::Instance();
			if (MessageBox(hDlg, L"确定解除本机绑定？解除后需重新激活。", L"Escape - 解除绑定", MB_ICONQUESTION | MB_YESNO) != IDYES)
				return TRUE;
			Status rs = lic.Deactivate();
			MessageBox(hDlg, lic.Describe(rs).c_str(), L"Escape - 授权", MB_ICONINFORMATION | MB_OK);
			RefreshLicensePage(hDlg);
			return TRUE;
		}
		if (LOWORD(wParam) == IDC_BTN_LICENSE_COPY) {
			WCHAR buf[256] = { 0 };
			GetDlgItemText(hDlg, IDC_LICENSE_FINGERPRINT, buf, 255);
			if (buf[0] && OpenClipboard(hDlg)) {
				EmptyClipboard();
				size_t bytes = (lstrlenW(buf) + 1) * sizeof(WCHAR);
				HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
				if (hMem) {
					lstrcpyW((LPWSTR)GlobalLock(hMem), buf);
					GlobalUnlock(hMem);
					SetClipboardData(CF_UNICODETEXT, hMem);
				}
				CloseClipboard();
			}
			return TRUE;
		}

'@
$handlers = $handlers -replace "`r?`n", "`r`n"
$old = "`tcase WM_COMMAND: {`r`n`t`tif (LOWORD(wParam) == IDC_CHECK_INI_11) {"
if (-not $t.Contains($old)) { throw 'cpp WM_COMMAND anchor not found' }
$t = $t.Replace($old, "`tcase WM_COMMAND: {`r`n" + $handlers + "`t`tif (LOWORD(wParam) == IDC_CHECK_INI_11) {")

# 3.7 InitTab: create + move + insert tab
$old = 'hTabDebug = CreateDialog(currentApp->GetInstance(), MAKEINTRESOURCE(IDD_SETTINGS_DEBUG), hTab, SettingsDlgPageFunc);'
$new = $old + "`r`n`thTabLicense = CreateDialog(currentApp->GetInstance(), MAKEINTRESOURCE(IDD_SETTINGS_LICENSE), hTab, SettingsDlgPageFunc);"
if (-not $t.Contains($old)) { throw 'cpp InitTab create anchor not found' }
$t = $t.Replace($old, $new)

$old = 'MoveWindow(hTabDebug, rc.left + 1, rc.top + 23, rc.right - rc.left - 6, rc.bottom - rc.top - 2 - 23, FALSE);'
$new = $old + "`r`n`tMoveWindow(hTabLicense, rc.left + 1, rc.top + 23, rc.right - rc.left - 6, rc.bottom - rc.top - 2 - 23, FALSE);"
if (-not $t.Contains($old)) { throw 'cpp InitTab move anchor not found' }
$t = $t.Replace($old, $new)

$old = "tie.pszText = (LPWSTR)L`"调试配置`";`r`n`tTabCtrl_InsertItem(hTab, 1, &tie);"
$new = $old + "`r`n`ttie.pszText = (LPWSTR)L`"授权`";`r`n`tTabCtrl_InsertItem(hTab, 2, &tie);"
if (-not $t.Contains($old)) { throw 'cpp InitTab insert anchor not found' }
$t = $t.Replace($old, $new)

# 3.8 InitSettings: populate license page at the end
$old = 'FreeStringPtr(setInjectMode);'
$new = 'FreeStringPtr(setInjectMode);' + "`r`n`tRefreshLicensePage(hTabLicense);"
if (-not $t.Contains($old)) { throw 'cpp InitSettings anchor not found' }
$t = $t.Replace($old, $new)

[IO.File]::WriteAllText($p, $t, $enc)
"ConfigWindow.cpp patched"

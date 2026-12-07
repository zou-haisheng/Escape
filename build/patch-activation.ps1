$ErrorActionPreference = 'Stop'
$p = 'D:\Project\Escape\Escape\App.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)

# --- 1) 把占位 MessageBox 换成激活对话框 ---
$old = @'
	std::wstring msg = lic.Describe(st);
	msg += L"\n\n（激活/解绑界面开发中，当前为占位提示）";
	MessageBox(NULL, msg.c_str(), L"Escape - 未授权", MB_ICONWARNING | MB_OK);
	return false;
}
'@
$old = $old -replace "`r?`n", "`r`n"

$new = @'
	INT_PTR rs = _DialogBoxParamW(hInstance, MAKEINTRESOURCE(IDD_DIALOG_ACTIVATION), NULL, ActivationWndProc, (LPARAM)(INT_PTR)(int)st);
	return rs == TRUE;
}
'@
$new = $new -replace "`r?`n", "`r`n"

if (-not $t.Contains($old)) { throw 'placeholder block not found' }
$t = $t.Replace($old, $new)

# --- 2) 在文件末尾追加 ActivationWndProc ---
$method = @'

INT_PTR CALLBACK JTAppInternal::ActivationWndProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
	using namespace EscapeLicense;
	LicenseService& lic = LicenseService::Instance();

	switch (message)
	{
	case WM_INITDIALOG: {
		SendMessage(hDlg, WM_SETICON, ICON_SMALL, (LPARAM)LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APP_MAIN)));
		SetDlgItemText(hDlg, IDC_STATIC_HWID, lic.GetMachineFingerprint().c_str());
		Status st = (Status)(INT_PTR)lParam;
		SetDlgItemText(hDlg, IDC_STATIC_STATUS, lic.Describe(st).c_str());
		if (st == Status::NotActivated)
			EnableWindow(GetDlgItem(hDlg, IDC_BTN_DEACTIVATE), FALSE);
		SetFocus(GetDlgItem(hDlg, IDC_EDIT_KEY));
		return FALSE;
	}
	case WM_COMMAND: {
		switch (LOWORD(wParam))
		{
		case IDC_BTN_ACTIVATE: {
			WCHAR key[2048] = { 0 };
			GetDlgItemText(hDlg, IDC_EDIT_KEY, key, 2047);
			std::wstring k(key);
			while (!k.empty() && (k.front() == L' ' || k.front() == L'\t')) k.erase(k.begin());
			while (!k.empty() && (k.back() == L' ' || k.back() == L'\t')) k.pop_back();
			if (k.empty()) {
				SetDlgItemText(hDlg, IDC_STATIC_STATUS, L"请输入激活码。");
				return TRUE;
			}
			EnableWindow(GetDlgItem(hDlg, IDC_BTN_ACTIVATE), FALSE);
			SetDlgItemText(hDlg, IDC_STATIC_STATUS, L"正在激活，请稍候…");
			Status rs = lic.Activate(k);
			EnableWindow(GetDlgItem(hDlg, IDC_BTN_ACTIVATE), TRUE);
			if (rs == Status::Allowed) {
				EndDialog(hDlg, TRUE);
				return TRUE;
			}
			SetDlgItemText(hDlg, IDC_STATIC_STATUS, lic.Describe(rs).c_str());
			return TRUE;
		}
		case IDC_BTN_DEACTIVATE: {
			if (MessageBox(hDlg, L"确定解除本机绑定？解除后需重新激活。", L"Escape - 解除绑定", MB_ICONQUESTION | MB_YESNO) != IDYES)
				return TRUE;
			Status rs = lic.Deactivate();
			SetDlgItemText(hDlg, IDC_STATIC_STATUS, lic.Describe(rs).c_str());
			if (rs == Status::NotActivated)
				EnableWindow(GetDlgItem(hDlg, IDC_BTN_DEACTIVATE), FALSE);
			return TRUE;
		}
		case IDCANCEL:
			EndDialog(hDlg, FALSE);
			return TRUE;
		}
		break;
	}
	}
	return FALSE;
}
'@
$method = $method -replace "`r?`n", "`r`n"

$t = $t + $method
[IO.File]::WriteAllText($p, $t, $enc)
"App.cpp activation dialog patched OK"

$ErrorActionPreference = 'Stop'
$p = 'D:\Project\Escape\Escape\App.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)

# 1) include（无缩进）
$old = '#include "../EscapeUI/MainWindow.h"'
$new = '#include "../EscapeUI/MainWindow.h"' + "`r`n" + '#include "License/LicenseService.h"'
if (-not $t.Contains($old)) { throw 'anchor include not found' }
$t = $t.Replace($old, $new)

# 2) -killst gate（锚点不含行首 tab）
$old = 'if (appKillStMode) {'
$new = 'if (appKillStMode) {' + "`r`n`t`tif (!CheckLicenseAllowed())`r`n`t`t`treturn APP_FAIL_LICENSE;"
if (-not $t.Contains($old)) { throw 'anchor killst not found' }
$t = $t.Replace($old, $new)

# 3) RUN_MAIN gate（锚点无缩进）
$old = 'RUN_MAIN:'
$new = 'RUN_MAIN:' + "`r`n`r`n`t// 授权门禁：除 -config 外，任何模式未激活都不得使用。`r`n`tif (!appIsConfigMode && !CheckLicenseAllowed())`r`n`t`treturn APP_FAIL_LICENSE;"
if (-not $t.Contains($old)) { throw 'anchor RUN_MAIN not found' }
$t = $t.Replace($old, $new)

# 4) method（单引号 here-string，字面 tab + 换行，之后统一成 CRLF）
$method = @'
// 授权门禁：未激活/失效返回 false 并提示（占位：真实激活框后续接）
bool JTAppInternal::CheckLicenseAllowed()
{
	using namespace EscapeLicense;
	LicenseService& lic = LicenseService::Instance();
	Status st = lic.CheckAtStartup();

	if (st == Status::Allowed)
		return true;

	if (st == Status::NeedsRecheck) {
		Status re = lic.Renew();
		if (re == Status::Allowed)
			return true;
		st = re;
	}

	std::wstring msg = lic.Describe(st);
	msg += L"\n\n（激活/解绑界面开发中，当前为占位提示）";
	MessageBox(NULL, msg.c_str(), L"Escape - 未授权", MB_ICONWARNING | MB_OK);
	return false;
}
'@
$method = $method -replace "`r?`n", "`r`n"

$anchor = 'void JTAppInternal::Exit(int code)'
if (-not $t.Contains($anchor)) { throw 'anchor Exit not found' }
$t = $t.Replace($anchor, $method + "`r`n" + $anchor)

[IO.File]::WriteAllText($p, $t, $enc)
"App.cpp patched OK"

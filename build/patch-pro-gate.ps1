$ErrorActionPreference = 'Stop'
$p = 'D:\Project\Escape\EscapeUI\MainWindow.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)

# 1) include LicenseService.h
$old = '#include "AttackWindow.h"'
$new = '#include "AttackWindow.h"' + "`r`n" + '#include "../Escape/License/LicenseService.h"'
if (-not $t.Contains($old)) { throw 'include anchor not found' }
$t = $t.Replace($old, $new)

# 2) IsProCommand helper before OnRunCmd
$helper = @'
static bool IsProCommand(const std::wstring& cmd)
{
	return cmd == L"killst" || cmd == L"rerunst" || cmd == L"kill" || cmd == L"findps" ||
		cmd == L"ss" || cmd == L"sss" || cmd == L"ssr" || cmd == L"sst" ||
		cmd == L"ssss" || cmd == L"sssr" || cmd == L"ckend" ||
		cmd == L"unloaddrv" || cmd == L"floaddrv" || cmd == L"fuljydrv" ||
		cmd == L"jypasswd" || cmd == L"attack" || cmd == L"unload_netfilter" || cmd == L"uj";
}

'@
$helper = $helper -replace "`r?`n", "`r`n"
$anchor = 'void MainWindow::OnRunCmd(LPCWSTR cmd)'
if (-not $t.Contains($anchor)) { throw 'OnRunCmd anchor not found' }
$t = $t.Replace($anchor, $helper + $anchor)

# 3) gate in OnRunCmd after extracting cmd
$old = "`t`twstring cmd = (cmds)[0];"
$block = @'
		if (IsProCommand(cmd) && !EscapeLicense::LicenseService::Instance().IsPro()) {
			ShowFastMessage(L"需要 Pro 版授权", L"该功能需要 Pro 版，当前为基础版（仅支持阻止极域全屏）。");
			input_cmd.set_value(sciter::value(L""));
			return;
		}
'@
$block = $block -replace "`r?`n", "`r`n"
if (-not $t.Contains($old)) { throw 'gate anchor not found' }
$t = $t.Replace($old, $old + "`r`n" + $block)

[IO.File]::WriteAllText($p, $t, $enc)
"MainWindow.cpp patched"

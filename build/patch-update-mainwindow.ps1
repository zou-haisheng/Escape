$ErrorActionPreference = 'Stop'
$p = 'D:\Project\Escape\EscapeUI\MainWindow.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)

# 1) include EscapeUpdate.h
$old = '#include "../Escape/License/LicenseService.h"'
$new = '#include "../Escape/License/LicenseService.h"' + "`r`n" + '#include "../Escape/License/EscapeUpdate.h"'
if (-not $t.Contains($old)) { throw 'include anchor not found' }
$t = $t.Replace($old, $new)

# 2) link_checkupdate block
$oldBlock = @'
			ShowFastTip(L"正在检查更新... ");
			if (JUpdater_CheckInternet()) {
				int updateStatus = JUpdater_CheckUpdate(true);
				CloseFastTip();
				if (updateStatus == UPDATE_STATUS_LATEST)  ShowUpdateMessage(L"您的 Escape 是最新版本", L"您的 Escape 是最新的版本！时常更新是个好习惯，可以给你带来更好的软件使用体验");
				else if (updateStatus == UPDATE_STATUS_HAS_UPDATE) GetUpdateInfo();
				else if (updateStatus == UPDATE_STATUS_COULD_NOT_CONNECT) ShowUpdateMessage(L"更新失败",  L"检查更新失败，请检查您的网络连接？");
				else if (updateStatus == UPDATE_STATUS_NOT_SUPPORT) ShowUpdateMessage(L"更新服务器返回了错误的结果", L"(⊙o⊙)？糟糕，更新服务器出了一点故障，请你稍后再试");
			}
			else ShowFastTip(L"检查更新失败，请检查您的网络连接？");
'@
$oldBlock = $oldBlock -replace "`r?`n", "`r`n"
$newBlock = @'
			ShowFastTip(L"正在检查更新... ");
			EscapeUpdate::UpdateInfo ui;
			EscapeUpdate::Status us = EscapeUpdate::CheckForUpdate(ui);
			CloseFastTip();
			if (us == EscapeUpdate::Status::UpToDate) ShowUpdateMessage(L"您的 Escape 是最新版本", L"您的 Escape 是最新的版本！时常更新是个好习惯，可以给你带来更好的软件使用体验");
			else if (us == EscapeUpdate::Status::UpdateAvailable) GetUpdateInfo();
			else ShowUpdateMessage(L"更新失败", EscapeUpdate::Describe(us).c_str());
'@
$newBlock = $newBlock -replace "`r?`n", "`r`n"
if (-not $t.Contains($oldBlock)) { throw 'link_checkupdate block not found' }
$t = $t.Replace($oldBlock, $newBlock)

# 3) GetUpdateInfo
$old = @'
	CHAR newUpdateMessage[256];
	if (JUpdater_GetUpdateNew(newUpdateMessage, 256))
		update_message_text.set_html((UCHAR*)newUpdateMessage, strlen(newUpdateMessage));
	update_message_newver.set_text(JUpdater_GetUpdateNewVer());
'@
$old = $old -replace "`r?`n", "`r`n"
$new = @'
	const EscapeUpdate::UpdateInfo& ui = EscapeUpdate::LastUpdate();
	update_message_newver.set_text((std::wstring(L"新版本 v") + ui.version).c_str());
	update_message_text.set_text(ui.description.c_str());
'@
$new = $new -replace "`r?`n", "`r`n"
if (-not $t.Contains($old)) { throw 'GetUpdateInfo anchor not found' }
$t = $t.Replace($old, $new)

# 4) UpdateThread
$old = "	if (JUpdater_CheckInternet() && JUpdater_CheckUpdate(false) == UPDATE_STATUS_HAS_UPDATE)`r`n		self->GetUpdateInfo();"
$new = "	EscapeUpdate::UpdateInfo ui;`r`n	if (EscapeUpdate::CheckForUpdate(ui) == EscapeUpdate::Status::UpdateAvailable)`r`n		self->GetUpdateInfo();"
if (-not $t.Contains($old)) { throw 'UpdateThread anchor not found' }
$t = $t.Replace($old, $new)

[IO.File]::WriteAllText($p, $t, $enc)
"MainWindow.cpp patched"

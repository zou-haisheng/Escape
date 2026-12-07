$ErrorActionPreference = 'Stop'

# ---- 1) revert HelpWindow.html: remove edition <p> ----
$p = 'D:\Project\Escape\EscapeUI\HelpWindow.html'
$t = [IO.File]::ReadAllText($p, [Text.Encoding]::UTF8)
$added = '<p id="license_edition" style="text-align:center; color:#888; margin:0 0 8px 0; font-size:13px;">授权版本：未激活</p>'
$t = $t.Replace("`r`n" + $added, '')
$t = $t.Replace($added, '')
$bytes = [Text.Encoding]::UTF8.GetBytes($t)
if (-not ($bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)) { $bytes = ([byte[]](0xEF,0xBB,0xBF)) + $bytes }
[IO.File]::WriteAllBytes($p, $bytes)
"HelpWindow.html reverted"

# ---- 2) revert HelpWindow.cpp: remove include + set_text ----
$p = 'D:\Project\Escape\EscapeUI\HelpWindow.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)
$t = $t.Replace("`r`n#include `"../Escape/License/LicenseService.h`"", '')
$oldblock = "`troot = get_root();`r`n`tsciter::dom::element licenseEd = root.get_element_by_id(L`"license_edition`");`r`n`tif (licenseEd) {`r`n`t`tlicenseEd.set_text(EscapeLicense::LicenseService::Instance().IsPro() ? L`"授权版本：Pro 版`" : L`"授权版本：基础版`");`r`n`t}`r`n`treturn sciter::value(true);"
$newblock = "`troot = get_root();`r`n`treturn sciter::value(true);"
if (-not $t.Contains($oldblock)) { throw 'HelpWindow.cpp block anchor not found' }
$t = $t.Replace($oldblock, $newblock)
[IO.File]::WriteAllText($p, $t, $enc)
"HelpWindow.cpp reverted"

# ---- 3) MainWindow.html (GBK): add edition <p> in #page_about ----
$p = 'D:\Project\Escape\EscapeUI\MainWindow.html'
$enc2 = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc2)
$anchor = "`t\t\t\t\t<div style=`"text-align:center`">`r`n`t\t\t\t\t\tV.1.0.0`r`n`t\t\t\t\t\t&copy; 2026 邹海升`r`n`t\t\t\t\t</div>"
if (-not $t.Contains($anchor)) { throw 'MainWindow.html version anchor not found' }
$edition = "`r`n`t\t\t\t\t<p id=`"license_edition`" style=`"text-align:center; color:#888; margin:2px 0 0 0;`">授权版本：未激活</p>"
$t = $t.Replace($anchor, $anchor + $edition)
[IO.File]::WriteAllText($p, $t, $enc2)
"MainWindow.html patched"

# ---- 4) MainWindow.cpp (GBK): set edition in docunmentComplete ----
$p = 'D:\Project\Escape\EscapeUI\MainWindow.cpp'
$enc3 = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc3)
$anchor = "`tstatus_protect = root.get_element_by_id(L`"status_protect`");"
if (-not $t.Contains($anchor)) { throw 'MainWindow.cpp anchor not found' }
$add = "`r`n`t{`r`n`t`tsciter::dom::element licenseEd = root.get_element_by_id(L`"license_edition`");`r`n`t`tif (licenseEd) {`r`n`t`t`tlicenseEd.set_text(EscapeLicense::LicenseService::Instance().IsPro() ? L`"授权版本：Pro 版`" : L`"授权版本：基础版`");`r`n`t`t}`r`n`t}"
$t = $t.Replace($anchor, $anchor + $add)
[IO.File]::WriteAllText($p, $t, $enc3)
"MainWindow.cpp patched"

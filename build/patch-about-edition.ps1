$ErrorActionPreference = 'Stop'

# ---- 1) HelpWindow.html (UTF-8 BOM): add edition element after title ----
$p = 'D:\Project\Escape\EscapeUI\HelpWindow.html'
$t = [IO.File]::ReadAllText($p, [Text.Encoding]::UTF8)
$old = '<h2 style="text-align: center; padding-top: 0;margin-top: 0;">帮助文档</h2>'
$new = $old + "`r`n" + '<p id="license_edition" style="text-align:center; color:#888; margin:0 0 8px 0; font-size:13px;">授权版本：未激活</p>'
if (-not $t.Contains($old)) { throw 'html anchor not found' }
$t = $t.Replace($old, $new)
$bytes = [Text.Encoding]::UTF8.GetBytes($t)
if (-not ($bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)) {
  $bytes = ([byte[]](0xEF,0xBB,0xBF)) + $bytes
}
[IO.File]::WriteAllBytes($p, $bytes)
"HelpWindow.html patched"

# ---- 2) HelpWindow.cpp (GBK): include + set edition text ----
$p = 'D:\Project\Escape\EscapeUI\HelpWindow.cpp'
$enc = [Text.Encoding]::GetEncoding(936)
$t = [IO.File]::ReadAllText($p, $enc)

$old = '#include "../Escape/SysHlp.h"'
$new = '#include "../Escape/SysHlp.h"' + "`r`n" + '#include "../Escape/License/LicenseService.h"'
if (-not $t.Contains($old)) { throw 'cpp include anchor not found' }
$t = $t.Replace($old, $new)

$old = "`troot = get_root();`r`n`treturn sciter::value(true);"
$new = "`troot = get_root();`r`n`tsciter::dom::element licenseEd = root.get_element_by_id(L`"license_edition`");`r`n`tif (licenseEd) {`r`n`t`tlicenseEd.set_text(EscapeLicense::LicenseService::Instance().IsPro() ? L`"授权版本：Pro 版`" : L`"授权版本：基础版`");`r`n`t}`r`n`treturn sciter::value(true);"
if (-not $t.Contains($old)) { throw 'cpp docunmentComplete anchor not found' }
$t = $t.Replace($old, $new)
[IO.File]::WriteAllText($p, $t, $enc)
"HelpWindow.cpp patched"

$ErrorActionPreference = 'Stop'
$p = 'D:\Project\Escape\Escape\Escape.rc'
$t = [IO.File]::ReadAllText($p, [Text.Encoding]::Unicode)

$anchor = '"不再提示",IDC_CHECK_DONOT_SHOW_AGAIN,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,13,65,48,10' + "`r`n" + 'END'
if (-not $t.Contains($anchor)) { throw 'anchor AVTIP END not found' }

$block = @'
IDD_DIALOG_ACTIVATION DIALOGEX 0, 0, 322, 132
STYLE DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU
EXSTYLE WS_EX_APPWINDOW
CAPTION "激活 Escape"
FONT 8, "MS Shell Dlg", 400, 0, 0x1
BEGIN
    LTEXT           "输入激活码后点击激活；激活码绑定本机，可解除后换机。",IDC_STATIC,10,10,302,10
    LTEXT           "本机机器码：",IDC_STATIC,10,28,50,8
    EDITTEXT        IDC_STATIC_HWID,62,26,250,12,ES_AUTOHSCROLL | ES_READONLY
    LTEXT           "激活码：",IDC_STATIC,10,48,50,8
    EDITTEXT        IDC_EDIT_KEY,62,46,250,12,ES_AUTOHSCROLL
    LTEXT           "尚未激活，请输入激活码。",IDC_STATIC_STATUS,10,66,302,20
    DEFPUSHBUTTON   "激活",IDC_BTN_ACTIVATE,72,96,64,16
    PUSHBUTTON      "解除绑定",IDC_BTN_DEACTIVATE,144,96,64,16
    PUSHBUTTON      "关闭",IDCANCEL,216,96,64,16
END
'@
$block = $block -replace "`r?`n", "`r`n"

$new = $anchor + "`r`n`r`n" + $block
$t = $t.Replace($anchor, $new)

[IO.File]::WriteAllText($p, $t, [Text.Encoding]::Unicode)
"Escape.rc patched OK"

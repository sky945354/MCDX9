# patch-lang.ps1
# 给 assets\mcdx9\lang\*.json 打 0.3.0 补丁
#
# 规则（严格）：
#   1. 文件里没有的键 -> 追加，值优先取 lang-patch.json 的 translations，
#      没有就走 default（英文）。
#   2. 文件里已有的键 -> 一律不动，除非键名在 lang-patch.json 的 overwrite 里。
#   3. 不新建文件，不删除文件，不重排顺序，不改变缩进风格以外的东西。
#
# 用法（在工程根目录执行）：
#   powershell -ExecutionPolicy Bypass -File .\scripts\patch-lang.ps1

param(
    [string]$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path
)

$ErrorActionPreference = 'Stop'

$langDir   = Join-Path $ProjectRoot 'src\main\resources\assets\mcdx9\lang'
$patchFile = Join-Path $ProjectRoot 'lang-patch.json'

if (-not (Test-Path $langDir)) {
    Write-Host "[ERROR] lang dir not found: $langDir" -ForegroundColor Red
    exit 1
}
if (-not (Test-Path $patchFile)) {
    Write-Host "[ERROR] patch file not found: $patchFile" -ForegroundColor Red
    exit 1
}

$patch = Get-Content $patchFile -Raw -Encoding UTF8 | ConvertFrom-Json
$defaults = $patch.default
$overwrite = @()
if ($patch.overwrite) { $overwrite = @($patch.overwrite) }

$files = Get-ChildItem -Path $langDir -Filter '*.json'
Write-Host "patching $($files.Count) lang files ..."

$addedTotal = 0
$overwrittenTotal = 0

foreach ($f in $files) {
    $code = [System.IO.Path]::GetFileNameWithoutExtension($f.Name)

    $raw = Get-Content $f.FullName -Raw -Encoding UTF8
    if ([string]::IsNullOrWhiteSpace($raw)) {
        Write-Host "  [skip] $code is empty" -ForegroundColor Yellow
        continue
    }

    try {
        $obj = $raw | ConvertFrom-Json
    } catch {
        Write-Host "  [skip] $code is not valid JSON" -ForegroundColor Yellow
        continue
    }

    # 该语言自己的译文（没有就用英文默认）
    $trans = $null
    if ($patch.translations) {
        $prop = $patch.translations.PSObject.Properties | Where-Object { $_.Name -eq $code }
        if ($prop) { $trans = $prop.Value }
    }

    $added = 0
    $overwritten = 0

    foreach ($key in $defaults.PSObject.Properties.Name) {
        $value = $defaults.$key
        if ($trans) {
            $t = $trans.PSObject.Properties | Where-Object { $_.Name -eq $key }
            if ($t) { $value = $t.Value }
        }

        $exists = $obj.PSObject.Properties | Where-Object { $_.Name -eq $key }

        if (-not $exists) {
            $obj | Add-Member -NotePropertyName $key -NotePropertyValue $value -Force
            $added++
        } elseif ($overwrite -contains $key) {
            $obj.$key = $value
            $overwritten++
        }
    }

    if ($added -eq 0 -and $overwritten -eq 0) { continue }

    $json = $obj | ConvertTo-Json -Depth 8

    # ConvertTo-Json 会把中文转成 \uXXXX，虽然合法但文件看着乱。
    # 这里还原回真字符，保持和原文件一样的可读性。
    $json = [regex]::Replace($json, '\\u([0-9a-fA-F]{4})', {
        param($m)
        [char][Convert]::ToInt32($m.Groups[1].Value, 16)
    })

    [System.IO.File]::WriteAllText($f.FullName, $json, (New-Object System.Text.UTF8Encoding $false))

    $addedTotal += $added
    $overwrittenTotal += $overwritten
    Write-Host "  $code : +$added added, $overwritten overwritten"
}

Write-Host ""
Write-Host "done. added=$addedTotal overwritten=$overwrittenTotal" -ForegroundColor Green
Write-Host "existing translations were left untouched."
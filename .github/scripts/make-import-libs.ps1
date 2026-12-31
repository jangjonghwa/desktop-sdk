# Import libraries for the unchanged ONLYOFFICE libraries, made from the released DLLs
param([string]$App, [string]$Out)
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force -Path $Out, "$Out/mediaplayer" | Out-Null

function New-ImportLib([string]$Dll, [string]$Lib) {
  $names = @()
  $inTable = $false
  foreach ($line in (& dumpbin /nologo /exports $Dll)) {
    if ($line -match '^\s+ordinal\s+hint\s+RVA\s+name') { $inTable = $true; continue }
    if ($line -match '^\s+Summary') { break }
    if ($inTable -and $line -match '^\s+\d+\s+[0-9A-F]+\s+([0-9A-F]{8}\s+)?(\S+)') { $names += $Matches[2] }
  }
  if (-not $names.Count) { throw "no exports in $Dll" }
  $def = "$Lib.def"
  # 'public: static' variables have type code 2 ('@@2'), global variables 3: they are data, not code
  $text = @("LIBRARY `"$(Split-Path $Dll -Leaf)`"", "EXPORTS") + ($names | ForEach-Object {
    if ($_ -cmatch '^\?[^?].*@@[23]' -or $_ -cmatch '^\?\?_[78]') { "  $_ DATA" } else { "  $_" } })
  Set-Content -Path $def -Value $text -Encoding ascii
  & lib /nologo /machine:x64 "/def:$def" "/out:$Lib"
  if ($LASTEXITCODE) { throw "lib failed for $Dll" }
  Write-Host "$(Split-Path $Lib -Leaf): $($names.Count) exports"
}

foreach ($n in "kernel", "kernel_network", "UnicodeConverter", "graphics", "PdfFile", "DjVuFile", "XpsFile", "OFDFile", "ooxmlsignature", "doctrenderer") {
  New-ImportLib "$App/converter/$n.dll" "$Out/$n.lib"
}
New-ImportLib "$App/hunspell.dll" "$Out/hunspell.lib"
New-ImportLib "$App/qtascdocumentscore.dll" "$Out/qtascdocumentscore.lib"
New-ImportLib "$App/videoplayer.dll" "$Out/mediaplayer/videoplayer.lib"
New-ImportLib "$App/libcef.dll" "$Out/libcef.lib"
New-ImportLib "$App/converter/icuuc74.dll" "$Out/icuuc.lib"

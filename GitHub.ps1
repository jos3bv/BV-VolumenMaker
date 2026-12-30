$ErrorActionPreference = 'Stop'
$base = 'D:\bv'
New-Item -ItemType Directory -Path $base | Out-Null
$url = 'https://developers.maxon.net/downloads/Cinema_4D_CPP_SDK_2025_1_0.zip'
curl.exe -fLsS --retry 3 --output "$base\sdk.zip" $url
if ($LASTEXITCODE) {throw 'No se pudo descargar el SDK de Maxon.'}
function Unpack([string]$zip,[string]$folder) {
  & 7z x $zip "-o$folder" -y -bso0
  if ($LASTEXITCODE) {throw "No se pudo extraer $zip"}
}
Unpack "$base\sdk.zip" "$base\files"
Get-Content "$base\files\generate_solution_win.bat" | Select-String "kernel_app|updateproject"
foreach ($i in 1..3) {
  $pt = Get-ChildItem "$base\files" -File -Recurse -Filter kernel_app_64bit.exe | Select-Object -First 1
  $header = Get-ChildItem "$base\files" -File -Recurse -Filter operatingsystem.h | Where-Object { $_.FullName -like '*frameworks\cinema.framework\source\operatingsystem.h' } | Select-Object -First 1
  if ($pt -and $header) { break }
  $nested = Get-ChildItem "$base\files" -Recurse -File -Filter '*.zip' | Where-Object { $_.Name -match 'project|tool|sdk|framework' -and $_.Name -notmatch 'doc|asset|macos|osx' -and !(Test-Path ($_.FullName+'.extracted')) }
  foreach ($item in $nested) { Unpack $item.FullName ($item.FullName+'.extracted') }
}
if (!$pt -or !$header) {throw "No se encontro la herramienta o el SDK. Project Tool $pt / header $header"}
$root = $header.Directory.Parent.Parent.Parent.FullName
Write-Host "Maxon SDK $root | Project Tool $pt"
if ((Get-Content $header.FullName -Raw) -notmatch '#define\s+API_VERSION\s+2025100\b') {throw 'API incorrecta'}
& "$PSScriptRoot\Compilar.ps1" -SdkRoot $root -ProjectTool $pt.FullName
$out = Get-ChildItem $PSScriptRoot -Directory -Filter 'BVVolume_2025.1.1_*' | Select-Object -First 1
if (!$out) {throw 'Sin paquete'}
New-Item -ItemType Directory dist | Out-Null
Copy-Item $out.FullName dist/BVVolume -Recurse
$xdl = Get-ChildItem dist/BVVolume -Filter '*.xdl64' | Select-Object -First 1
if (!$xdl -or $xdl.Length -lt 1024 -or (Get-Item dist/BVVolume/res/demo.bvf).Length -ne 3670016) {throw 'Paquete incompleto'}
Get-ChildItem dist/BVVolume

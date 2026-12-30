# Windows PowerShell 5.1+; works in a new scratch tree, leaving the SDK untouched.
param([string]$SdkZip,[string]$ProjectTool,[string]$SdkRoot)
$Target='2025.1.1'
$ErrorActionPreference='Stop'
if (!$SdkRoot -and !$SdkZip) {
  $SdkZip = @(
    (Join-Path $PSScriptRoot 'sdk.zip'),
    (Join-Path $env:ProgramFiles 'Maxon Cinema 4D 2025\sdk.zip'),
    (Join-Path $env:ProgramFiles 'Maxon Cinema 4D 2025.1.1\sdk.zip')
  ) | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
}
if (!$SdkRoot -and !$SdkZip) { throw 'Copia el sdk.zip de Cinema 4D 2025.1.1 junto a Compilar.ps1.' }
if (!$ProjectTool) {
  $tools = @(Get-ChildItem -LiteralPath $PSScriptRoot -Filter 'kernel_app_64bit.exe' -File -Recurse)
  if ($tools.Count -ne 1) {
    throw 'Se requiere un Project Tool de Maxon 2025.1 extraido dentro de esta carpeta. Consulta LEEME.txt.'
  }
  $ProjectTool = $tools[0].FullName
}
if (!$SdkRoot) {
$SdkZip = (Resolve-Path -LiteralPath $SdkZip).Path
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead($SdkZip)
try {
  $entry = $archive.Entries | Where-Object { $_.FullName -match '(^|/)frameworks/cinema.framework/source/operatingsystem.h$' } | Select-Object -First 1
  if (!$entry) { throw "No se encuentra operatingsystem.h en el SDK." }
  $reader = [IO.StreamReader]::new($entry.Open())
  try { $header = $reader.ReadToEnd() } finally { $reader.Dispose() }
  if ($header -notmatch '#define\s+API_VERSION\s+(\d+)') { throw "API desconocida." }
  $versionCode = $Matches[1]
} finally { $archive.Dispose() }
Write-Host "SDK $SdkZip / API $versionCode / destino $Target"
if ($versionCode -ne '2025100') {
  throw "La API del ZIP no corresponde al destino. No se genero ningun plugin."
}
}
$ProjectTool = (Resolve-Path -LiteralPath $ProjectTool).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path -LiteralPath $vswhere)) { throw 'Falta Visual Studio con desarrollo de escritorio C++.' }
$range='[16.0,18.0)'
$builder = & $vswhere -latest -products '*' -version $range -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (!$builder) { throw "Falta Visual Studio con las herramientas C++ del destino." }
if ($SdkRoot) { $root = $SdkRoot } else {
$work = Join-Path $env:TEMP ('BVVolume_' + [Guid]::NewGuid().ToString('N').Substring(0,8))
[IO.Compression.ZipFile]::ExtractToDirectory($SdkZip,$work)
$root = (Get-ChildItem -LiteralPath $work -Filter frameworks -Directory -Recurse | Select-Object -First 1).Parent.FullName
if (!$root) { throw "Raiz del SDK ausente." }
}
if (!$SdkRoot -and !(Test-Path "$PSScriptRoot/plugin/res/demo.bvf")) {throw "Genera demo.bvf antes de compilar. Consulta LEEME.txt."}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'plugin') -Destination "$root\plugins\bvvolume" -Recurse
Set-Content -LiteralPath "$root\plugins\project\projectdefinition.txt" -Encoding ASCII -Value @('Platform=Win64','Type=Solution','Solution=plugins/bvvolume')
Write-Host "Directorio de compilacion $root"
$proc = Start-Process -FilePath $ProjectTool -ArgumentList ('g_updateproject="' + $root + '"') -WorkingDirectory (Split-Path $ProjectTool) -Wait -PassThru -NoNewWindow
Write-Host "Project Tool termino con codigo $($proc.ExitCode)"
$sln = "$root\plugins\project\plugins.sln"
if (!(Test-Path $sln)) {
  Get-ChildItem "$root\plugins\project" | Select-Object -ExpandProperty Name
  $sln = Get-ChildItem "$root\plugins" -Recurse -File -Filter '*.sln' | Select-Object -First 1 -ExpandProperty FullName
  if (!$sln) {throw "Falta plugins.sln."}
}
$cfg = Select-String -Path $sln -Pattern '^\s*Release\|([^ =]+)\s*=' | Select-Object -First 1
if (!$cfg) { throw "Configuracion Release ausente." }
$platform = $cfg.Matches[0].Groups[1].Value
& $builder $sln /m:3 /v:minimal /p:Configuration=Release "/p:Platform=$platform" "/flp:logfile=$PSScriptRoot\compilacion.log"
if ($LASTEXITCODE -ne 0) { throw "MSBuild fallo. Revisa compilacion.log" }
$binary = Get-ChildItem -LiteralPath $root -Filter '*bvvolume*.xdl64' -Recurse | Select-Object -First 1
if (!$binary) { throw "No se encontro el modulo xdl64 generado." }
$out = Join-Path $PSScriptRoot ("BVVolume_" + $Target + "_" + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Path $out | Out-Null
Copy-Item -LiteralPath $binary.FullName -Destination $out
Copy-Item -LiteralPath "$root\plugins\bvvolume\res" -Destination $out -Recurse
if (!(Test-Path "$out\res\demo.bvf")) { throw 'Falta la cache de prueba.' }
$zipOut = $out + '.zip'
Compress-Archive -LiteralPath $out -DestinationPath $zipOut
Write-Host "Resultado para copiar a plugins en $out"
Write-Host "Copia comprimida en $zipOut"

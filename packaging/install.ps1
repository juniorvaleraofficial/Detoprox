# Instalador oficial de Detoprox para Windows (PowerShell).
# Uso:
#   irm https://juniorvaleraofficial.github.io/Detoprox/install.ps1 | iex
#   $env:DPX_WITH_VSCODE = "1"; irm https://juniorvaleraofficial.github.io/Detoprox/install.ps1 | iex
#
# Parámetros / variables opcionales:
#   -WithVSCode (o $env:DPX_WITH_VSCODE = "1")
#   $env:DPX_VERSION = "1.3.0"
#   $env:DPX_INSTALL_DIR = "$env:LOCALAPPDATA\Programs\Detoprox"
#   $env:DPX_RELEASE_BASE_URL = "..."
param(
  [switch]$WithVSCode
)

$ErrorActionPreference = "Stop"
$Repo = "juniorvaleraofficial/Detoprox"
$Version = if ($env:DPX_VERSION) { $env:DPX_VERSION.TrimStart('v') } else { "latest" }
if (-not $WithVSCode -and $env:DPX_WITH_VSCODE -eq "1") { $WithVSCode = $true }

if ($Version -eq "latest") {
  if ($env:DPX_RELEASE_BASE_URL) {
    throw "Especifica DPX_VERSION cuando uses DPX_RELEASE_BASE_URL."
  }
  $Rel = Invoke-RestMethod -Uri "https://api.github.com/repos/$Repo/releases/latest" -Headers @{ "User-Agent" = "detoprox-installer" }
  $Tag = $Rel.tag_name
  if (-not $Tag) { throw "No se pudo resolver la última versión de $Repo." }
  $Version = $Tag.TrimStart('v')
} else {
  $Tag = "v$Version"
}

$BaseUrl = if ($env:DPX_RELEASE_BASE_URL) { $env:DPX_RELEASE_BASE_URL.TrimEnd('/') } else { "https://github.com/$Repo/releases/download/$Tag" }
$ZipName = "dpx-$Tag-Windows-x86_64.zip"
$ShaName = "$ZipName.sha256"
$InstallDir = if ($env:DPX_INSTALL_DIR) { $env:DPX_INSTALL_DIR } else { Join-Path $env:LOCALAPPDATA "Programs\Detoprox" }

$Tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("detoprox_" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $Tmp -Force | Out-Null

try {
  $ZipPath = Join-Path $Tmp $ZipName
  $ShaPath = Join-Path $Tmp $ShaName
  Write-Host "Descargando $ZipName ($Tag)..." -ForegroundColor Cyan
  Invoke-WebRequest -Uri "$BaseUrl/$ZipName" -OutFile $ZipPath -UseBasicParsing
  Invoke-WebRequest -Uri "$BaseUrl/$ShaName" -OutFile $ShaPath -UseBasicParsing

  $Expected = ((Get-Content $ShaPath -Raw).Trim() -split '\s+')[0].ToUpperInvariant()
  $Actual = (Get-FileHash -Path $ZipPath -Algorithm SHA256).Hash.ToUpperInvariant()
  if (-not $Expected -or $Expected -ne $Actual) {
    throw "Verificación SHA-256 fallida para $ZipName (esperado: $Expected, obtenido: $Actual)."
  }
  Write-Host "SHA-256 verificado." -ForegroundColor Green

  $ExtractDir = Join-Path $Tmp "extract"
  Expand-Archive -Path $ZipPath -DestinationPath $ExtractDir -Force
  $SrcDir = Join-Path $ExtractDir "dpx-$Tag-Windows-x86_64"
  if (-not (Test-Path (Join-Path $SrcDir "dpx.exe"))) {
    throw "El paquete descargado no contiene dpx.exe en $SrcDir."
  }

  New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
  # Copiar dpx.exe y todas las DLLs adjuntas (SQLite, runtime UCRT64)
  Get-ChildItem -Path $SrcDir -File | Where-Object { $_.Name -eq "dpx.exe" -or $_.Extension -eq ".dll" } | ForEach-Object {
    Copy-Item -Path $_.FullName -Destination (Join-Path $InstallDir $_.Name) -Force
  }
  Write-Host "Detoprox instalado en $InstallDir" -ForegroundColor Green

  # Añadir al PATH del usuario si no está presente
  $UserPath = [Environment]::GetEnvironmentVariable("Path", "User")
  $Entries = if ($UserPath) { $UserPath -split ';' | Where-Object { $_ -ne "" } } else { @() }
  if ($Entries -notcontains $InstallDir) {
    $NewPath = ($Entries + $InstallDir) -join ';'
    [Environment]::SetEnvironmentVariable("Path", $NewPath, "User")
    $env:Path = "$env:Path;$InstallDir"
    Write-Host "Se añadió $InstallDir al PATH del usuario (abre una terminal nueva si ya tenías otra abierta)." -ForegroundColor Yellow
  }

  if ($WithVSCode) {
    $VsixName = "detoprox-$Version.vsix"
    $VsixPath = Join-Path $Tmp $VsixName
    $VsixSha = Join-Path $Tmp "$VsixName.sha256"
    Write-Host "Descargando extensión de VS Code ($VsixName)..." -ForegroundColor Cyan
    Invoke-WebRequest -Uri "$BaseUrl/$VsixName" -OutFile $VsixPath -UseBasicParsing
    Invoke-WebRequest -Uri "$BaseUrl/$VsixName.sha256" -OutFile $VsixSha -UseBasicParsing
    $ExpV = ((Get-Content $VsixSha -Raw).Trim() -split '\s+')[0].ToUpperInvariant()
    $ActV = (Get-FileHash -Path $VsixPath -Algorithm SHA256).Hash.ToUpperInvariant()
    if (-not $ExpV -or $ExpV -ne $ActV) {
      throw "Verificación SHA-256 fallida para $VsixName."
    }
    if (Get-Command code -ErrorAction SilentlyContinue) {
      code --install-extension $VsixPath
    } else {
      Write-Warning "No se encontró el comando 'code'. Instala manualmente $VsixName."
    }
  }

  & (Join-Path $InstallDir "dpx.exe") version
} finally {
  if (Test-Path $Tmp) { Remove-Item -Path $Tmp -Recurse -Force }
}

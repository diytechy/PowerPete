# Builds the Mighty Mike / Power Pete web (WebAssembly) target.
# Usage: pwsh -File packaging/ottertube/build-web.ps1 [-Mode ASYNCIFY|JSPI] [-BuildDir build-web] [-BuildType Release] [-RepoRoot <path>] [-SdlSourceDir <path>] [-EmsdkDir <path>] [-Jobs 6] [-Clean]
# Environment changes are process-scoped (nothing system-wide).
param(
  [string]$Mode = "ASYNCIFY",
  [string]$BuildDir = "build-web",
  [string]$BuildType = "Release",
  [string]$RepoRoot = "",
  [string]$SdlSourceDir = "",
  [string]$EmsdkDir = "",
  [int]$Jobs = 6,
  [switch]$Clean
)
$ErrorActionPreference = "Stop"

$Src = if ($RepoRoot) { (Resolve-Path $RepoRoot).Path } else { (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path }
$Out = if ([System.IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $Src $BuildDir }

# Resolve SDL3 3.2.x source tree: explicit param -> SDL3_SOURCE_DIR env -> in-repo extern/SDL3-src -> local X:\Pangea\deps fallback
if (-not $SdlSourceDir) {
  if ($env:SDL3_SOURCE_DIR) {
    $SdlSourceDir = $env:SDL3_SOURCE_DIR
  } elseif (Test-Path (Join-Path $Src "extern\SDL3-src\CMakeLists.txt")) {
    $SdlSourceDir = Join-Path $Src "extern\SDL3-src"
  } elseif (Test-Path "X:\Pangea\deps\SDL3-3.2.30\CMakeLists.txt") {
    $SdlSourceDir = "X:\Pangea\deps\SDL3-3.2.30"
  }
}
if (-not $SdlSourceDir -or -not (Test-Path (Join-Path $SdlSourceDir "CMakeLists.txt"))) {
  throw "SDL3 source tree not found. Pass -SdlSourceDir <path to SDL3 3.2.x source> or set SDL3_SOURCE_DIR."
}
$Sdl = ((Resolve-Path $SdlSourceDir).Path) -replace '\\', '/'

# emsdk environment for this process only
if (-not (Get-Command emcmake -ErrorAction SilentlyContinue)) {
  $emsdkRoot = if ($EmsdkDir) { $EmsdkDir } elseif ($env:EMSDK) { $env:EMSDK } else { "X:\emsdk" }
  $emsdkEnv = Join-Path $emsdkRoot "emsdk_env.ps1"
  if (-not (Test-Path $emsdkEnv)) {
    throw "emcmake not found in PATH and '$emsdkEnv' does not exist. Install Emscripten SDK or pass -EmsdkDir."
  }
  $env:EMSDK_QUIET = "1"
  . $emsdkEnv | Out-Null
  if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) {
    $ninjaDir = Get-ChildItem (Join-Path $emsdkRoot "ninja") -Directory -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
    if ($ninjaDir) {
      $env:PATH = "$ninjaDir;" + $env:PATH
    }
  }
}

if ($Clean -and (Test-Path $Out)) { Remove-Item -Recurse -Force $Out }

$t0 = Get-Date
& emcmake cmake -G Ninja -S $Src -B $Out "-DCMAKE_BUILD_TYPE=$BuildType" "-DSDL3_SOURCE_DIR=$Sdl" "-DWEB_ASYNC_MODE=$Mode"
if ($LASTEXITCODE -ne 0) { throw "configure failed" }
& cmake --build $Out -j $Jobs
if ($LASTEXITCODE -ne 0) { throw "build failed" }
$t1 = Get-Date
"Build time: {0:n0} s" -f ($t1 - $t0).TotalSeconds
Get-ChildItem $Out -File | Where-Object { $_.Name -like "MightyMike.*" } | Select-Object Name, Length

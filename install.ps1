# winfetch installer / updater / builder
#   .\install.ps1          install or update
#   .\install.ps1 -Build   build the local winfetch.c only
param([switch]$Build)

$ErrorActionPreference = 'Stop'

$repo   = 'ShardlyPwned/winfetch'
$api    = "https://api.github.com/repos/$repo"
$root   = Join-Path $env:LOCALAPPDATA 'winfetch'
$binDir = Join-Path $root 'bin'
$cfg    = Join-Path $root 'winfetch.conf'
$exe    = Join-Path $binDir 'winfetch.exe'
$verTxt = Join-Path $root 'version.txt'

function Find-Cl {
    if (Get-Command cl.exe -ErrorAction SilentlyContinue) { return }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) {
        throw "no MSVC found. Install VS 2022 or Build Tools with the C++ workload, or use the prebuilt exe."
    }
    $vs = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath
    if (-not $vs) { throw "no MSVC x64 toolchain in Visual Studio." }

    # vcvars64 puts cl.exe and the SDK paths into this process
    $envLines = & cmd.exe /d /c "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && set"
    foreach ($line in $envLines) {
        $i = $line.IndexOf('=')
        if ($i -gt 0) { Set-Item "Env:$($line.Substring(0, $i))" $line.Substring($i + 1) }
    }
    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) { throw "cl.exe missing after vcvars64." }
}

function Build-App([string]$srcDir, [string]$outExe) {
    Find-Cl
    $objDir = Join-Path $srcDir 'build'
    New-Item -ItemType Directory -Force -Path $objDir | Out-Null
    & cl.exe /nologo /std:c17 /W4 /O2 /MT /utf-8 (Join-Path $srcDir 'winfetch.c') `
        "/Fo$objDir\winfetch.obj" "/Fe$outExe" `
        /link kernel32.lib user32.lib advapi32.lib iphlpapi.lib
    if ($LASTEXITCODE -ne 0) { throw "compilation failed." }
}

if ($Build) {
    if (-not $PSScriptRoot -or -not (Test-Path (Join-Path $PSScriptRoot 'winfetch.c'))) {
        Write-Host "winfetch.c not next to this script." -ForegroundColor Red
        exit 1
    }
    $out = Join-Path $PSScriptRoot 'winfetch.exe'
    Build-App $PSScriptRoot $out
    Write-Host ("OK  {0} ({1:N0} bytes)" -f $out, (Get-Item $out).Length)
    exit 0
}

# PS 5.1 defaults to TLS 1.0 and github refuses it
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$release = $null
try {
    $release = Invoke-RestMethod "$api/releases/latest" -Headers @{ 'User-Agent' = 'winfetch' } -UseBasicParsing
} catch {}
$tag  = if ($release) { $release.tag_name } else { 'main' }
$base = "https://raw.githubusercontent.com/$repo/$tag"

$installed = if (Test-Path $verTxt) { (Get-Content $verTxt -Raw).Trim() } else { $null }

Write-Host ""
Write-Host "  winfetch installer"
Write-Host "  latest: $tag" -ForegroundColor DarkGray
if ($installed) { Write-Host "  installed: $installed" -ForegroundColor DarkGray }
Write-Host ""

if ($installed -and $installed -eq $tag) {
    Write-Host "  already up to date." -ForegroundColor Green
    Read-Host "  Press Enter to close" | Out-Null
    exit 0
}

if ($installed) { Write-Host "  updating $installed -> $tag" -ForegroundColor Yellow }
else { Write-Host "  first install" -ForegroundColor Yellow }
Write-Host ""
Write-Host "  Select:"
Write-Host "  [1] Use prebuilt exe"
Write-Host "  [2] Compile from source (need a C compiler, MSVC)"
Write-Host ""
$choice = Read-Host "  Your choice"

try {
    New-Item -ItemType Directory -Force -Path $binDir | Out-Null

    switch ($choice) {
        '1' {
            $asset = if ($release) {
                $release.assets | Where-Object name -eq 'winfetch.exe' | Select-Object -First 1
            } else { $null }
            $url = if ($asset) { $asset.browser_download_url } else { "$base/dist/winfetch.exe" }
            Write-Host "    downloading $url"
            Invoke-WebRequest $url -OutFile $exe -UseBasicParsing
        }
        '2' {
            if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'winfetch.c'))) {
                $srcDir = $PSScriptRoot
                Write-Host "    building local source"
            } else {
                $srcDir = Join-Path $root 'src'
                New-Item -ItemType Directory -Force -Path $srcDir | Out-Null
                Write-Host "    downloading source ($tag)"
                Invoke-WebRequest "$base/winfetch.c" -OutFile (Join-Path $srcDir 'winfetch.c') -UseBasicParsing
            }
            $built = Join-Path $srcDir 'winfetch.exe'
            Build-App $srcDir $built
            Copy-Item $built $exe -Force
        }
        default {
            Write-Host "  invalid choice" -ForegroundColor Red
            Read-Host "  Press Enter to close" | Out-Null
            exit 1
        }
    }
    Write-Host "    OK  $exe"

    Set-Content $verTxt $tag -Encoding ASCII

    if (-not (Test-Path $cfg)) {
        try {
            Invoke-WebRequest "$base/winfetch.conf" -OutFile $cfg -UseBasicParsing
            Write-Host "    OK  config created"
        } catch {
            Write-Host "    config not downloaded, defaults will be used"
        }
    }

    $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
    if ($userPath -notlike "*$binDir*") {
        $newPath = if ($userPath) { "$binDir;$userPath" } else { $binDir }
        [Environment]::SetEnvironmentVariable('Path', $newPath, 'User')
        Write-Host "    OK  $binDir added to user PATH"
    }

    Write-Host ""
    Write-Host "  done. reopen your terminal and run: winfetch" -ForegroundColor Green
    Write-Host "  config: $cfg"
}
catch {
    Write-Host "  !! $($_.Exception.Message)" -ForegroundColor Red
}

Read-Host "  Press Enter to close" | Out-Null

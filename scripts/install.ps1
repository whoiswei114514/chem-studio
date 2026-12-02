param(
    [string]$BuildDirectory,
    [string]$InstallDirectory = 'D:\Program Files\Chem Studio PNG',
    [string]$ToolchainDirectory = $env:MSYS2_UCRT64,
    [switch]$Elevated
)
$ErrorActionPreference = 'Stop'
$projectDirectory = Split-Path $PSScriptRoot -Parent
if (-not $BuildDirectory) {
    $BuildDirectory = Join-Path $projectDirectory 'build'
}
$buildDir = [IO.Path]::GetFullPath($BuildDirectory)
$installDir = [IO.Path]::GetFullPath($InstallDirectory).TrimEnd('\')

if (-not $ToolchainDirectory) {
    foreach ($candidate in @('D:\msys2\ucrt64', 'C:\msys64\ucrt64')) {
        if (Test-Path -LiteralPath $candidate) {
            $ToolchainDirectory = $candidate
            break
        }
    }
}

$deployItems = @()
foreach ($name in @('ChemStudio.exe', 'chem-studio-mcp.exe')) {
    $src = Join-Path $buildDir $name
    if (-not (Test-Path -LiteralPath $src)) {
        throw "找不到编译产物: $src"
    }
    $deployItems += [ordered]@{
        name = $name
        src = $src
        rel = $name
        sha256 = (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
    }
}

if ($ToolchainDirectory) {
    $toolchainDir = [IO.Path]::GetFullPath($ToolchainDirectory)
    $offscreenSrc = Join-Path $toolchainDir 'share\qt6\plugins\platforms\qoffscreen.dll'
    if (Test-Path -LiteralPath $offscreenSrc) {
        $deployItems += [ordered]@{
            name = 'platforms\qoffscreen.dll'
            src = $offscreenSrc
            rel = 'platforms\qoffscreen.dll'
            sha256 = (Get-FileHash -LiteralPath $offscreenSrc -Algorithm SHA256).Hash
        }
    }
}

$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
$isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    if ($Elevated) {
        throw 'Windows administrator privileges were not granted.'
    }
    $hostExecutable = (Get-Process -Id $PID).Path
    $arguments = @(
        '-NoProfile',
        '-ExecutionPolicy', 'Bypass',
        '-File', ('"' + $PSCommandPath + '"'),
        '-BuildDirectory', ('"' + $buildDir + '"'),
        '-InstallDirectory', ('"' + $installDir + '"')
    )
    if ($ToolchainDirectory) {
        $arguments += @('-ToolchainDirectory', ('"' + [IO.Path]::GetFullPath($ToolchainDirectory) + '"'))
    }
    $arguments += '-Elevated'
    $child = Start-Process -FilePath $hostExecutable -Verb RunAs -WindowStyle Hidden -ArgumentList $arguments -PassThru
    $child.WaitForExit()
    if ($child.ExitCode -ne 0) {
        throw "Installation failed with exit code $($child.ExitCode)."
    }
    $verified = [ordered]@{
        installed = $true
        installDirectory = $installDir
        files = @()
    }
    foreach ($item in $deployItems) {
        $dest = Join-Path $installDir $item.rel
        if (-not (Test-Path -LiteralPath $dest)) {
            throw "未找到已安装文件: $dest"
        }
        $actualHash = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
        if ($actualHash -ne $item.sha256) {
            throw "已安装文件哈希不匹配: $dest"
        }
        $verified.files += [ordered]@{
            name = $item.name
            path = $dest
            sha256 = $actualHash
        }
    }
    $verified | ConvertTo-Json -Depth 4
    return
}

if (-not (Test-Path -LiteralPath $installDir)) {
    New-Item -ItemType Directory -Path $installDir -Force | Out-Null
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($item in $deployItems) {
    $src = $item.src
    $dest = Join-Path $installDir $item.rel
    $destParent = Split-Path -Parent $dest
    if (-not (Test-Path -LiteralPath $destParent)) {
        New-Item -ItemType Directory -Path $destParent -Force | Out-Null
    }
    if ((Test-Path -LiteralPath $dest) -and ((Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash -eq $item.sha256)) {
        continue
    }
    try {
        Copy-Item -LiteralPath $src -Destination $dest -Force
    } catch {
        if (Test-Path -LiteralPath $dest) {
            $dirName = Split-Path -Parent $dest
            $base = [IO.Path]::GetFileNameWithoutExtension($dest)
            $ext = [IO.Path]::GetExtension($dest)
            $backup = Join-Path $dirName "$base.before-$stamp$ext"
            Move-Item -LiteralPath $dest -Destination $backup -Force
            Copy-Item -LiteralPath $src -Destination $dest -Force
        } else {
            throw
        }
    }
}

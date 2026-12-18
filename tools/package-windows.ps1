# Run in the Qt MinGW 64-bit environment with CMake and Ninja on PATH.
# Example: .\tools\package-windows.ps1 -QtDir C:\Qt\6.12.1\mingw_64
param(
    [string] $QtDir = $env:QT_ROOT_DIR,
    [string] $Platforms = (Join-Path $PSScriptRoot "..\build-ts\platforms")
)

$ErrorActionPreference = "Stop"
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    throw "Run this script on Windows in a Qt MinGW 64-bit shell."
}
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $root "build-ts\windows-native"
$target = "windows-x86_64"
$output = Join-Path $Platforms $target
if (Test-Path -LiteralPath $output) {
    throw "Template already exists at $output. Choose a fresh -Platforms directory."
}
if (-not $QtDir) {
    $QtDir = Split-Path (Split-Path (Get-Command windeployqt.exe).Source -Parent) -Parent
}
$QtDir = (Resolve-Path -LiteralPath $QtDir).Path
$deploy = Join-Path $QtDir "bin\windeployqt.exe"
if (-not (Test-Path -LiteralPath $deploy -PathType Leaf)) {
    throw "Set -QtDir to a Qt 6 MinGW 64-bit kit containing bin\windeployqt.exe."
}
$compiler = (Get-Command g++.exe -CommandType Application).Source
$bin = Split-Path $compiler -Parent
if ((& $compiler -dumpmachine) -ne "x86_64-w64-mingw32") {
    throw "The selected compiler must target x86_64-w64-mingw32."
}

$oldPath = $env:PATH
$stage = Join-Path $Platforms (".windows-" + [Guid]::NewGuid().ToString("N"))
try {
    $env:PATH = "$QtDir\bin;$bin;$oldPath"
    & cmake -S $root -B $build -G Ninja -DRPG_PLAYER_ONLY=ON -DBUILD_TESTING=OFF `
        -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtDir" `
        "-DCMAKE_C_COMPILER=$bin\gcc.exe" "-DCMAKE_CXX_COMPILER=$compiler"
    if ($LASTEXITCODE) { throw "CMake configuration failed." }
    & cmake --build $build --target RPGPlayer
    if ($LASTEXITCODE) { throw "RPGPlayer build failed." }

    $null = New-Item -ItemType Directory -Path $stage -Force
    $player = Join-Path $stage "RPGPlayer.exe"
    Copy-Item -LiteralPath (Join-Path $build "RPGPlayer.exe") -Destination $player
    Copy-Item -LiteralPath (Join-Path $build "ThirdPartyNotices.txt") -Destination $stage
    & $deploy --release --no-translations --dir $stage $player
    if ($LASTEXITCODE) { throw "Qt deployment failed." }

    # Some Qt kits omit compiler libraries or the Windows TLS plugin during deployment.
    foreach ($dll in "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll") {
        if (-not (Test-Path -LiteralPath (Join-Path $stage $dll))) {
            Copy-Item -LiteralPath (Join-Path $bin $dll) -Destination $stage
        }
    }
    foreach ($plugin in "platforms\qwindows.dll", "tls\qschannelbackend.dll") {
        $file = Join-Path $stage $plugin
        if (-not (Test-Path -LiteralPath $file)) {
            $null = New-Item -ItemType Directory -Path (Split-Path $file -Parent) -Force
            Copy-Item -LiteralPath (Join-Path "$QtDir\plugins" $plugin) -Destination $file
        }
    }
    foreach ($dll in "Qt6Core.dll", "Qt6Gui.dll", "Qt6Network.dll", "Qt6Widgets.dll") {
        if (-not (Test-Path -LiteralPath (Join-Path $stage $dll) -PathType Leaf)) {
            throw "Missing Qt dependency: $dll"
        }
    }
    foreach ($file in Get-ChildItem -LiteralPath $stage -File -Recurse) {
        if ($file.Extension -notin ".exe", ".dll") { continue }
        $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($file.FullName))
        try {
            $reader.BaseStream.Position = 0x3c
            $reader.BaseStream.Position = $reader.ReadUInt32()
            if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
                throw "Expected an AMD64 binary: $file"
            }
        } finally {
            $reader.Dispose()
        }
    }
    $version = Select-String -LiteralPath (Join-Path $build "CMakeCache.txt") -Pattern '^CMAKE_PROJECT_VERSION:STATIC=([\d.]+)$'
    if (-not $version) { throw "CMake project version missing." }
    $metadata = [ordered]@{ platform = $target; version = $version.Matches[0].Groups[1].Value }
    $stage = (Resolve-Path -LiteralPath $stage).Path
    [IO.File]::WriteAllText((Join-Path $stage "runtime.json"), ($metadata | ConvertTo-Json -Compress), [Text.UTF8Encoding]::new($false))
    [IO.Directory]::Move($stage, (Join-Path (Split-Path $stage -Parent) $target))
    Write-Host "Created $output"
} finally {
    $env:PATH = $oldPath
    if (Test-Path -LiteralPath $stage) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}

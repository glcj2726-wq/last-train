[CmdletBinding()]
param(
    [switch]$TestsOnly,
    [switch]$Run,
    [string]$PackageOutput
)
$ErrorActionPreference = 'Stop'
if ($TestsOnly -and $Run) { throw 'Use -TestsOnly or -Run, not both.' }
if ($PackageOutput -and ($TestsOnly -or $Run)) { throw 'Packaging requires a full build without -Run.' }
$root = Split-Path -Parent $PSScriptRoot

# Resolve tools without changing PATH. Prefer the CMake shipped with the selected VS.
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio Installer / vswhere not found.' }
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json |
    ConvertFrom-Json
if (-not $vs) { throw 'Visual Studio with x86/x64 C++ tools not found.' }
$major = ([version]$vs.installationVersion).Major
$generator = switch ($major) {
    18 { 'Visual Studio 18 2026' }
    17 { 'Visual Studio 17 2022' }
    default { throw "Unsupported Visual Studio version $major." }
}
$bin = Join-Path $vs.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
if (-not (Test-Path -LiteralPath "$bin\cmake.exe")) {
    $bin = Split-Path -Parent (Get-Command cmake.exe -CommandType Application -ErrorAction Stop).Source
}
$cmake = Join-Path $bin 'cmake.exe'
$ctest = Join-Path $bin 'ctest.exe'
if (-not (Test-Path -LiteralPath $ctest)) { throw "CTest not found in $bin" }
Write-Host "$generator / Win32 / Release / $cmake"
if ($TestsOnly) {
    $out = Join-Path $root 'build\tests'
    $game = 'OFF'
} else {
    & "$PSScriptRoot\prepare.ps1"
    if ($PackageOutput) {
        # Never certify an incremental build or overwrite an earlier package build.
        $out = (New-Item -ItemType Directory -Path $PackageOutput).FullName
    } else {
        $out = Join-Path $root 'build\win32'
    }
    $game = 'ON'
}

& $cmake -S $root -B $out -G $generator -A Win32 "-DCMAKE_GENERATOR_INSTANCE=$($vs.installationPath)" "-DBUILD_GAME=$game" -DBUILD_TESTING=ON
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
if ($PackageOutput) {
    & $cmake --build $out --config Release --parallel 2 -- /p:CL_MPCount=3
} else {
    & $cmake --build $out --config Release --parallel 4
}
if ($LASTEXITCODE) { throw 'Build failed.' }
if ($PackageOutput) {
    $beforeTests = (Get-FileHash -LiteralPath "$out\Release\CoopDeckbuilder.exe").Hash
}
& $ctest --test-dir $out -C Release --output-on-failure --no-tests=error
if ($LASTEXITCODE) { throw 'CTest failed.' }

if (-not $TestsOnly) {
    $dir = Join-Path $out 'Release'
    $exe = Join-Path $dir 'CoopDeckbuilder.exe'
    foreach ($file in @($exe, "$dir\glew32.dll", "$dir\zlib1.dll")) {
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing build output: $file" }
    }
    Write-Host "Application: $exe"
    if ($PackageOutput -and $beforeTests -ne (Get-FileHash -LiteralPath $exe).Hash) {
        throw 'Game executable changed during CTest.'
    }
    if ($Run) {
        $process = Start-Process -FilePath $exe -WorkingDirectory $dir -PassThru -Wait
        if ($process.ExitCode -ne 0) { throw "Window exited with code $($process.ExitCode)." }
    }
}

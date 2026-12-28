[CmdletBinding()]
param([string]$Zip)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$engine = Join-Path $root 'third_party\cocos2d-x'
$sha256 = '08cb55b7f3f545c4515f608b4576e99e8457d27e6d0b5b50ccbc01acc6f61b37'

function Test-CocosDistribution([string]$Dir) {
    $required = @(
        'cmake/Modules/CocosBuildSet.cmake', 'cocos/CMakeLists.txt',
        'cocos/cocos2d.h', 'cocos/cocos2d.cpp', 'external/CMakeLists.txt',
        'external/config.json', 'external/glfw3/prebuilt/win32/glfw3.lib',
        'external/win32-specific/gles/prebuilt/glew32.dll',
        'external/win32-specific/zlib/prebuilt/zlib1.dll'
    )
    foreach ($item in $required) {
        if (-not (Test-Path -LiteralPath (Join-Path $Dir $item) -PathType Leaf)) {
            throw "Incomplete Cocos2d-x distribution at $Dir. Missing $item. Existing files will not be overwritten."
        }
    }
    if (-not (Select-String -LiteralPath "$Dir/cocos/cocos2d.cpp" -SimpleMatch '"cocos2d-x-4.0"' -Quiet) -or
        (Get-Content -Raw -LiteralPath "$Dir/external/config.json" | ConvertFrom-Json).version -ne 'metal-support-22') {
        throw "Expected Cocos2d-x 4.0 with metal-support-22 at $Dir."
    }
}

if ($Zip) {
    $Zip = (Get-Item -LiteralPath $Zip).FullName
    if ((Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash -ne $sha256) {
        throw "Unexpected SHA256. Use the official complete 4.0 ZIP listed in README.md."
    }
    Write-Host 'ZIP SHA256 verified.'
}
if (Test-Path -LiteralPath $engine) {
    Test-CocosDistribution $engine
    Write-Host "Reusing $engine"
    return
}
if (-not $Zip) {
    throw 'Missing Cocos2d-x. Run scripts\prepare.ps1 -Zip <official-zip> first. No automatic downloads.'
}

# Only extract the pinned archive. Publish the checked directory without merging existing files.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$stage = Join-Path $root ('.cache\unpack-' + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($stage) | Out-Null
[IO.Compression.ZipFile]::ExtractToDirectory($Zip, $stage)
$source = Join-Path $stage 'cocos2d-x-4.0'
Test-CocosDistribution $source
[IO.Directory]::CreateDirectory((Split-Path -Parent $engine)) | Out-Null
[IO.Directory]::Move($source, $engine)
[IO.Directory]::Delete($stage)
Write-Host "Prepared $engine"

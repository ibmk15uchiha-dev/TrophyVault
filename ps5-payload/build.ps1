$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RootDir = Split-Path -Parent $ScriptDir
$Sdk = $env:PS5_PAYLOAD_SDK

if (-not $Sdk -or -not (Test-Path "$Sdk\win\prospero-lld.exe")) {
    throw "PS5_PAYLOAD_SDK is not set or win\prospero-lld.exe was not found."
}

$Sources = @(
    "main.c",
    "sha256.c",
    "json_util.c",
    "trophy_file.c",
    "catalog.c",
    "ps5_env.c",
    "ps5_app.c",
    "storage.c",
    "http_server.c"
)

# Use a space-free staging dir for prospero-lld.exe (it splits paths containing spaces/parens)
$StageDir = Join-Path $env:TEMP "ps5tu_stage"
if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

$env:SCE_PROSPERO_SDK_DIR = $Sdk
$env:PATH = "$Sdk\win;$env:PATH"

$ClangFlags = @(
    "-target", "x86_64-sie-ps5",
    "-fvisibility-nodllstorageclass=default",
    "-isysroot", $Sdk,
    "-isystem", "$Sdk\target\include",
    "-fno-stack-protector", "-fno-plt", "-femulated-tls",
    "-c", "-O2", "-Wall", "-Wextra", "-D__PS5__"
)

$Objects = @()
foreach ($src in $Sources) {
    $srcPath = Join-Path $ScriptDir $src
    $objPath = Join-Path $StageDir ($src -replace '\.c$', '.o')
    Write-Host "Compiling $src ..."
    & clang @ClangFlags -o $objPath $srcPath
    if ($LASTEXITCODE -ne 0) { throw "Failed to compile $src" }
    $Objects += $objPath
}

$StageElf = Join-Path $StageDir "TrophyVault.elf"
$OutElf = Join-Path $RootDir "TrophyVault.elf"

Write-Host "Linking with SDK win\prospero-lld.exe ..."
& "$Sdk\win\prospero-lld.exe" `
    -L "$Sdk\target\lib" `
    -L "$Sdk\target\user\homebrew\lib" `
    "$Sdk\target\lib\crt1.o" `
    @Objects `
    -lc `
    -lkernel_web `
    -lSceLibcInternal `
    -lSceNet `
    -o $StageElf

if ($LASTEXITCODE -ne 0) { throw "Failed to link $StageElf" }

if (Test-Path $OutElf) { Remove-Item -Force $OutElf }
Copy-Item -Force $StageElf $OutElf
Remove-Item -Recurse -Force $StageDir

Write-Host "Built: $OutElf ($((Get-Item $OutElf).Length) bytes)"

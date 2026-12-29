# Runs every check that must pass before a commit.
#   -Asan        : builds and runs the tests with AddressSanitizer instead
#   -SkipFormat  : for the CI, which checks the format with a pinned clang-format elsewhere
param([switch] $Asan, [switch] $SkipFormat)

. (Join-Path $PSScriptRoot 'Common.ps1')
Set-Location $Root

$visualStudio = Find-VisualStudio
$cmakeFolder = Find-CMakeFolder $visualStudio
$cmake = Join-Path $cmakeFolder 'cmake.exe'
$ctest = Join-Path $cmakeFolder 'ctest.exe'
# Two threads are left alone, so that the machine stays usable. The machines of GitHub only have two.
$jobs = if ($env:CI) { [Environment]::ProcessorCount } else { [Math]::Max(1, [Environment]::ProcessorCount - 2) }

if (-not $SkipFormat) {
    Invoke-Step 'Format' {
        $clangFormat = Join-Path $visualStudio 'VC\Tools\Llvm\x64\bin\clang-format.exe'
        $files = git ls-files --cached --others --exclude-standard '*.h' '*.cpp'
        & $clangFormat --dry-run --Werror $files
    }
}

if ($Asan) {
    # The sanitizer runtime is not on the PATH outside a developer prompt.
    $library = 'VC\Tools\MSVC\*\bin\Hostx64\x64\clang_rt.asan_dynamic-x86_64.dll'
    $runtime = Get-ChildItem (Join-Path $visualStudio $library) | Select-Object -Last 1
    if (-not $runtime) { throw 'The AddressSanitizer runtime is not installed.' }
    $env:PATH = "$($runtime.DirectoryName);$env:PATH"

    Invoke-Step 'Configure (ASan)' { & $cmake --preset windows-asan --log-level=WARNING }
    Invoke-Step 'Build (ASan)' {
        & $cmake --build build\windows-asan --config Release --parallel $jobs `
            --target silverland_dsp_tests silverland_plugin_tests
    }
    Invoke-Step 'Tests (ASan)' {
        & $ctest --test-dir build\windows-asan -C Release -j $jobs --timeout 180 `
            --output-on-failure --no-tests=error
    }
    Write-Host 'All AddressSanitizer checks passed.' -ForegroundColor Green
    exit 0
}

# What install.ps1 is allowed to copy. Written again at the end, once everything has passed.
Remove-Item $Checked -ErrorAction SilentlyContinue

# pluginval is downloaded and checked by CMake, like the other dependencies.
Invoke-Step 'Configure' { & $cmake --preset windows --log-level=WARNING }
foreach ($configuration in 'Release', 'Debug') {
    Invoke-Step "Build ($configuration)" {
        & $cmake --build build\windows --config $configuration --parallel $jobs
    }
}
foreach ($configuration in 'Release', 'Debug') {
    Invoke-Step "Tests ($configuration)" {
        & $ctest --test-dir build\windows -C $configuration -j $jobs --timeout 180 `
            --output-on-failure --no-tests=error
    }
}

Get-ProductHashes | Set-Content $Checked
Write-Host 'All checks passed.' -ForegroundColor Green
exit 0

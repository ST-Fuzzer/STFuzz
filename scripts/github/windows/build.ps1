$ErrorActionPreference = "Stop"

# Use ccache when it is installed (CI sets it up, locally it is optional).
$launcher = @()
if (Get-Command ccache -ErrorAction SilentlyContinue) {
    $launcher = @(
        "-DCMAKE_C_COMPILER_LAUNCHER=ccache",
        "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
    )
}

cmake -S . -B build -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON `
    -DCMAKE_C_COMPILER=gcc `
    -DCMAKE_CXX_COMPILER=g++ `
    @launcher

if ($LASTEXITCODE -ne 0) {
    throw "CMake configuration failed."
}

cmake --build build

if ($LASTEXITCODE -ne 0) {
    throw "Build failed."
}

Write-Host "Build completed successfully."

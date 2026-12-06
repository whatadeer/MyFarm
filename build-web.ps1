# Builds the web (WebAssembly) version of MyFarm into build-web/out/.
#
#   .\build-web.ps1          build
#   .\build-web.ps1 serve    build, then serve it at http://localhost:8080
#   .\build-web.ps1 clean
#
# Needs Python + Pillow on the host (asset step) and Podman (Emscripten runs
# in the official emscripten/emsdk image - nothing else to install).
param([string]$Action = "build")
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$Image = "docker.io/emscripten/emsdk:latest"

if ($Action -eq "clean") {
    if (Test-Path build-web) { Remove-Item -Recurse -Force build-web }
    return
}

python tools/web_assets.py build-web/gen
if ($LASTEXITCODE -ne 0) { throw "asset step failed" }

podman run --rm -v "${PWD}:/src" -w /src $Image sh -c `
    "emcmake cmake -S . -B build-web/out -DMYFARM_GEN_DIR=build-web/gen -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build build-web/out -j"
if ($LASTEXITCODE -ne 0) { throw "web build failed" }

Write-Host "Built build-web/out/index.html"

if ($Action -eq "serve") {
    Write-Host "Serving at http://localhost:8080 (Ctrl+C to stop)"
    python -m http.server 8080 --directory build-web/out
}

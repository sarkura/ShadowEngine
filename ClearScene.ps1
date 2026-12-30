# Clear the scene without importing.
# Engine directory. This empties Assets\Mesh and writes an empty Config\Scene.json.
# Config\Light.json stays.
$ProjectRoot = "F:\Render\ShadowEngine"

$Tool = Join-Path $ProjectRoot "build\bin\AssetImportTool.exe"
if (-not (Test-Path $Tool)) {
    Write-Error "Cannot find $Tool. Build AssetImportTool first."
    exit 1
}

# AssetImportTool.exe needs the UCRT64 runtime. Ordinary PowerShell does not put it on PATH.
$UcrtBin = "C:\msys64\ucrt64\bin"
if (-not (Test-Path (Join-Path $UcrtBin "libstdc++-6.dll")) -or -not (Test-Path (Join-Path $UcrtBin "libgcc_s_seh-1.dll"))) {
    Write-Error "Cannot find libstdc++-6.dll and libgcc_s_seh-1.dll in $UcrtBin."
    exit 1
}
$env:PATH = "$UcrtBin;" + $env:PATH

& $Tool clear $ProjectRoot
exit $LASTEXITCODE

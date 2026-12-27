param(
  [string]$Port = "COM3",
  [switch]$Upload,
  [switch]$Demo,
  [switch]$Clean
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$sketch = Join-Path $root "AerisWeather"
$cli = Join-Path $env:LOCALAPPDATA "Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
if (-not (Test-Path -LiteralPath $cli)) {
  $cmd = Get-Command arduino-cli -ErrorAction SilentlyContinue
  if (-not $cmd) { throw "arduino-cli was not found. Install Arduino IDE 2 or put arduino-cli on PATH." }
  $cli = $cmd.Source
}
$fqbn = "esp32:esp32:esp32:UploadSpeed=921600,CPUFreq=240,FlashFreq=80,FlashMode=qio,FlashSize=4M,PartitionScheme=default,DebugLevel=none,PSRAM=disabled,LoopCore=1,EventsCore=1,EraseFlash=none,JTAGAdapter=default,ZigbeeMode=default"
$build = if ($Demo) { Join-Path $root "build\demo" } else { Join-Path $root "build\final" }
if ($Clean -and (Test-Path -LiteralPath $build)) { Remove-Item -LiteralPath $build -Recurse -Force }
$compileArgs = @("compile", "--fqbn", $fqbn, "--warnings", "default", "--build-path", $build)
if ($Demo) { $compileArgs += @("--build-property", "compiler.cpp.extra_flags=-DAERIS_DEMO_BUILD=1") }
$compileArgs += $sketch
& $cli @compileArgs
if ($LASTEXITCODE -ne 0) { throw "Compilation failed (exit $LASTEXITCODE)" }
if ($Upload) {
  & $cli upload -p $Port --fqbn $fqbn --input-dir $build
  if ($LASTEXITCODE -ne 0) { throw "Upload failed (exit $LASTEXITCODE)" }
}

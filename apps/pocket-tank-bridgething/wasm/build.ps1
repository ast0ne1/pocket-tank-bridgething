# Build Pocket Tank to WebAssembly for the Bridgething webapp.
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Vendor = Join-Path $Root "vendor\pocket-tank"
$OutDir = Join-Path $Root "public"
$Build = Join-Path $PSScriptRoot "build"

$emcc = Get-Command emcc -ErrorAction SilentlyContinue
if (-not $emcc) {
  $envFile = Join-Path $env:USERPROFILE "emsdk\emsdk_env.ps1"
  if (Test-Path $envFile) {
    # emsdk prints bash syntax when MSYSTEM is set, so a build from git bash would never find emcc
    Remove-Item Env:MSYSTEM -ErrorAction SilentlyContinue
    $env:EMSDK_QUIET = "1"
    . $envFile
  }
  $emcc = Get-Command emcc -ErrorAction SilentlyContinue
}
if (-not $emcc) { throw "emcc not found. Install emsdk and activate it, then rerun." }

New-Item -ItemType Directory -Force -Path $OutDir, $Build | Out-Null

$common = @(
  "tank.c","update.c","wifi_nets.c","advanced.c","shelf.c","boot_show.c","advisor.c","render.c",
  "backgrounds.c","icons.c","icons4.c","progression.c","setup.c","audio.c","notice.c","sounds.c",
  "battery.c","passport.c","link.c","tank_link.c","collection.c","gift.c","sdgift.c",
  "vicons.c","swap.c","lib_thumbs.c","school.c","piranha_spike.c","jelly.c","lib_pics.c",
  "octopus.c","octo.c","xt_notice.c"
)
$llm = @("llm\q4_model.c","llm\word_tok.c","llm\advisor_core.c")
$sim = @("persist_port_sim.c","net_port_sim.c","pt_inflate.c")

# asserts embed source paths, which would put the builder's home folder in the wasm
$includes = @(
  "-ffile-prefix-map=$Root=.",
  "-I$(Join-Path $Vendor 'sim\touchhost')",
  "-I$(Join-Path $Vendor 'fw')",
  "-I$(Join-Path $Vendor 'sim')",
  "-I$(Join-Path $Vendor 'common')",
  "-I$(Join-Path $Vendor 'common\llm')",
  "-I$(Join-Path $Vendor 'host')",
  "-I$PSScriptRoot"
)

$emccArgs = New-Object System.Collections.Generic.List[string]
foreach ($f in $common) { [void]$emccArgs.Add((Join-Path $Vendor "common\$f")) }
foreach ($f in $llm) { [void]$emccArgs.Add((Join-Path $Vendor "common\$f")) }
foreach ($f in $sim) { [void]$emccArgs.Add((Join-Path $Vendor "sim\$f")) }
[void]$emccArgs.Add((Join-Path $Vendor "fw\touch_port_ft3168.c"))
[void]$emccArgs.Add((Join-Path $Vendor "host\host_board.c"))
[void]$emccArgs.Add((Join-Path $PSScriptRoot "advisor_llm_wasm.c"))
[void]$emccArgs.Add((Join-Path $PSScriptRoot "tankwasm.c"))

@(
  $includes
  "-DTANK_CARTHING",
  "-DTOUCH_PORT_HOST",
  "-O2",
  "-std=c11",
  "-Wall",
  "-Wno-unused-parameter",
  "-Wno-sign-compare",
  "-s", "WASM=1",
  "-s", "MODULARIZE=1",
  "-s", "EXPORT_NAME=createTank",
  "-s", "ENVIRONMENT=web",
  "-s", "ALLOW_MEMORY_GROWTH=1",
  "-s", "INITIAL_MEMORY=67108864",
  "-s", "FORCE_FILESYSTEM=1",
  "-s", "EXPORTED_FUNCTIONS=[_pt_init,_pt_tick,_pt_touch,_pt_key,_pt_dial,_pt_page_open,_pt_take_brightness,_pt_set_brightness,_pt_sleep,_pt_save,_pt_set_unix,_pt_rgba,_pt_width,_pt_height,_pt_llm_ok,_pt_fish,_pt_asleep,_pt_advisor_ready,_pt_advisor_done,_malloc,_free]",
  "-s", "EXPORTED_RUNTIME_METHODS=[FS,HEAPU8,IDBFS]",
  "-lidbfs.js",
  "-o", (Join-Path $OutDir "tank.js")
) | ForEach-Object {
  if ($_ -is [array]) { foreach ($x in $_) { [void]$emccArgs.Add($x) } }
  else { [void]$emccArgs.Add($_) }
}

& emcc @($emccArgs.ToArray())
if ($LASTEXITCODE -ne 0) { throw "emcc tank failed" }

$advArgs = New-Object System.Collections.Generic.List[string]
foreach ($f in $llm) { [void]$advArgs.Add((Join-Path $Vendor "common\$f")) }
[void]$advArgs.Add((Join-Path $PSScriptRoot "advisor_worker.c"))
[void]$advArgs.Add((Join-Path $PSScriptRoot "advisor_stubs.c"))
@(
  $includes
  "-DTANK_CARTHING",
  "-O2",
  "-std=c11",
  "-Wall",
  "-Wno-unused-parameter",
  "-Wno-sign-compare",
  "-s", "WASM=1",
  "-s", "MODULARIZE=1",
  "-s", "EXPORT_NAME=createAdvisor",
  "-s", "ENVIRONMENT=worker",
  "-s", "ALLOW_MEMORY_GROWTH=1",
  "-s", "INITIAL_MEMORY=33554432",
  "-s", "EXPORTED_FUNCTIONS=[_aw_init,_aw_infer,_aw_goal,_aw_damaged,_aw_schema,_malloc,_free]",
  "-s", "EXPORTED_RUNTIME_METHODS=[HEAPU8,HEAPF32]",
  "-o", (Join-Path $OutDir "advisor.js")
) | ForEach-Object {
  if ($_ -is [array]) { foreach ($x in $_) { [void]$advArgs.Add($x) } }
  else { [void]$advArgs.Add($_) }
}

& emcc @($advArgs.ToArray())
if ($LASTEXITCODE -ne 0) { throw "emcc advisor failed" }

Copy-Item (Join-Path $Vendor "model\out\model_q4.bin") (Join-Path $OutDir "model_q4.bin") -Force
Copy-Item (Join-Path $Vendor "model\out\tokenizer.bin") (Join-Path $OutDir "tokenizer.bin") -Force
# the license asks that its terms and notices travel with every copy
Copy-Item (Join-Path $Vendor "LICENSE") (Join-Path $OutDir "LICENSE.txt") -Force
Copy-Item (Join-Path $Vendor "NOTICE") (Join-Path $OutDir "NOTICE.txt") -Force
# the font license must travel with the fonts
Copy-Item (Join-Path $Root "src\fonts\*-OFL.txt") $OutDir -Force
Write-Output "wrote $(Join-Path $OutDir 'tank.js') and advisor.js"

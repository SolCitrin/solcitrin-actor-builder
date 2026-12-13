# Builds NPCBMenu.dll (SolCitrin Actor Builder), runs the native tests and stages the DLL, the Prisma UI view and the
# 28 starter looks in build\menu-package\ (the folder tools\package_release.py reads).
# Dependencies go in deps\ (see README.md, "Building"). Run from any folder:
#   powershell -ExecutionPolicy Bypass -File tools\Build.ps1
# 'Continue', not 'Stop': in Windows PowerShell 5.1 a native tool's stderr line (CMake's status messages) becomes an
# error record, which 'Stop' turns into a failure. Failures are checked via $LASTEXITCODE / throw.
$ErrorActionPreference = 'Continue'
$project = Split-Path $PSScriptRoot -Parent
$deps = "$project\deps"
$common = "$deps\CommonLibSSE-NG-v16.12.0"              # alandtse/CommonLibSSE-NG, tag v16.12.0
$directxtk = "$deps\directxtk-install\share\directxtk"  # DirectXTK, built and installed here
$headers = "$deps\headers"                              # contains rapidcsv-8.84\src
$spdlog = "$deps\spdlog-install\lib\cmake\spdlog"       # spdlog 1.14.1, built and installed here
$skse = "$deps\skse"                                    # PluginAPI.h from ianpatt/skse64
$framework = "$deps\framework"                          # SKSEMenuFramework.h from QTR-Modding/SKSE-Menu-Framework-3-API
$prisma = "$deps\prisma"                                # PrismaUI_API.h from PrismaUI-SKSE/framework
$starters = "$deps\starters"                            # output of tools\beast_starters\gen_starters.py
foreach ($p in @("$common\CMakeLists.txt", "$directxtk\directxtk-config.cmake", "$headers\rapidcsv-8.84\src", $spdlog,
        "$skse\PluginAPI.h", "$framework\SKSEMenuFramework.h", "$prisma\PrismaUI_API.h")) {
    if (!(Test-Path $p)) { throw "Missing dependency: $p (see README.md, Building)" }
}

$vs = & 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe' -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC not found' }
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$ctest = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe"
$build = "$project\build\menu"
$package = "$project\build\menu-package"
if (Test-Path $package) { throw "Package exists, not overwriting: $package" }

& $cmake -S "$project\src\MenuPrototype" -B $build -G 'Visual Studio 17 2022' -A x64 "-DNPCB_SDK_DIR=$skse" "-DNPCB_FRAMEWORK_DIR=$framework" "-DNPCB_COMMONLIB_DIR=$common" "-DNPCB_HEADERS_DIR=$headers" "-Dspdlog_DIR=$spdlog" "-DNPCB_PRISMA_DIR=$prisma" "-Ddirectxtk_DIR=$directxtk" -DSKSE_SUPPORT_PATCH_SAFETY=OFF -DBUILD_TESTING=ON
if ($LASTEXITCODE) { throw "configure failed ($LASTEXITCODE)" }
& $cmake --build $build --config Release --parallel 2
if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
& $ctest --test-dir $build -C Release --output-on-failure
if ($LASTEXITCODE) { throw "native tests failed ($LASTEXITCODE)" }

$dll = "$build\Release\NPCBMenu.dll"
$dump = Get-ChildItem "$vs\VC\Tools\MSVC" -Recurse -Filter dumpbin.exe | Where-Object FullName -Match 'Hostx64\\x64' | Select-Object -First 1
$exports = (& $dump.FullName /exports $dll) -join "`n"
foreach ($s in 'SKSEPlugin_Load', 'SKSEPlugin_Query', 'SKSEPlugin_Version') { if ($exports -notmatch "\b$s\b") { throw "Missing export $s" } }

New-Item -ItemType Directory -Path "$package\SKSE\Plugins", "$package\PrismaUI\views\NPCBuilder" | Out-Null
Copy-Item $dll "$package\SKSE\Plugins"
# Prisma UI loads the view from Data\PrismaUI\views\NPCBuilder\ (the folder name stays from the mod's first name).
foreach ($f in 'index.html', 'menu.css', 'menu.js') { Copy-Item "$project\src\PrismaMenu\$f" "$package\PrismaUI\views\NPCBuilder" }
# The 28 read-only starter looks (one per race and sex, and one per child race and sex), generated from vanilla Skyrim.esm by gen_starters.py.
$keys = foreach ($race in 'Argonian', 'Khajiit', 'Breton', 'DarkElf', 'HighElf', 'Imperial', 'Nord', 'Orc', 'Redguard', 'WoodElf') { foreach ($sex in 'Male', 'Female') { "NPCB_Start_$race$sex" } }
$keys += foreach ($race in 'Nord', 'Imperial', 'Redguard', 'Breton') { foreach ($sex in 'Male', 'Female') { "NPCB_Start_${race}Child$sex" } }
foreach ($key in $keys) {
    foreach ($pair in @(@('SKSE\Plugins\CharGen\Exported', "$key.jslot"), @('Textures\CharGen\Exported', "$key.dds"))) {
        $from = Join-Path (Join-Path $starters $pair[0]) $pair[1]
        if (!(Test-Path -LiteralPath $from)) { throw "Missing starter look: $from (run tools\beast_starters\gen_starters.py)" }
        New-Item -ItemType Directory -Force -Path (Join-Path $package $pair[0]) | Out-Null
        Copy-Item -LiteralPath $from (Join-Path $package $pair[0])
    }
}
Write-Host "PASS $package"
Write-Host ("SHA256 " + (Get-FileHash "$package\SKSE\Plugins\NPCBMenu.dll").Hash)

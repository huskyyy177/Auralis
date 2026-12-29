param(
  [string]$Qt = 'D:\Qt\6.8.3\msvc2022_64',
  [string]$Target = 'Auralis',
  [switch]$Deploy,
  [switch]$Lite,
  [switch]$Inspect,
  [switch]$UseAvFft,
  [int]$Jobs = [Math]::Max(1,[Math]::Min(12,[Environment]::ProcessorCount))
)
$ErrorActionPreference = 'Stop'
if ($Inspect -and $Deploy) { throw 'Use -Deploy with the Release target. -Inspect has a separate developer directory.' }
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Visual C++ Build Tools not found' }
if (!(Test-Path "$Qt\bin\qmake.exe")) { throw "Qt not found at $Qt" }
$cmake = (Get-Command cmake.exe).Source
$ninja = (Get-Command ninja.exe).Source
Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64 -no_logo'
$env:PATH = "$Qt\bin;$env:PATH"
$qa = if($Inspect) {'ON'} else {'OFF'}
$fftw = if($UseAvFft) {'OFF'} else {'ON'}
$liteBuild = if($Lite) {'ON'} else {'OFF'}
$buildDir = if($Lite) {'.build/lite'} else {'.build/out'}
$python = if($Lite) {(Get-Command python.exe).Source}
& $cmake -S . -B $buildDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_PREFIX_PATH=$Qt" "-DAURALIS_QA=$qa" "-DAURALIS_LITE=$liteBuild" "-DAURALIS_FFTW=$fftw" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
if ($LASTEXITCODE) { throw 'Configuration failed' }
& $cmake --build $buildDir --target $Target.Split(',') --parallel $Jobs
if ($LASTEXITCODE) { throw 'Compilation failed' }
if ($Deploy) {
    $application = if($Lite) {'AuralisLite\AuralisLite.exe'} else {'Auralis\Auralis.exe'}
    $views = if($Lite) {"$buildDir/lite-ui/qml"} else {'qml'}
    $options = @('--release', '--no-translations', '--no-compiler-runtime', '--no-opengl-sw',
                 '--no-system-d3d-compiler', '--no-system-dxc-compiler',
                 '--skip-plugin-types', 'qmltooling,generic',
                 '--exclude-plugins', 'qsqlpsql,qsqlmimer,qsqlodbc',
                 '--include-plugins', 'qsqlite,qsvg,qjpeg',
                 '--qmldir', $views, '--verbose', '1')
    if ($Lite) {
        $options += @('--dir', "$buildDir/qt-runtime")
    }
    & "$Qt\bin\windeployqt.exe" @options $application
    if ($LASTEXITCODE) { throw 'Qt deployment failed' }
    $crt = Join-Path $env:VCToolsRedistDir 'x64\Microsoft.VC143.CRT'
    if (!(Test-Path -LiteralPath "$crt\vcruntime140.dll")) {
        $crt = Get-ChildItem -LiteralPath "$vs\VC\Redist\MSVC" -Directory |
            Where-Object { $_.Name -match '^[0-9.]+' } | Sort-Object Name -Descending |
            ForEach-Object { Join-Path $_.FullName 'x64\Microsoft.VC143.CRT' } |
            Where-Object { Test-Path -LiteralPath "$_\vcruntime140.dll" } | Select-Object -First 1
        if (!$crt) { throw 'MSVC 143 runtime missing' }
    }
    & (Join-Path $PSScriptRoot 'make-report.ps1')
    if ($Lite) {
        & $python -B -X utf8 tools/deploy-lite.py $crt
        if ($LASTEXITCODE) { throw 'Lite deployment failed' }
        Write-Host "Ready: $application"
        return
    }
    Copy-Item -Path "$crt\*.dll" -Destination Auralis -Force
    foreach ($name in 'docs','licenses','tests','tools','sdk','mcp','third_party\gstpeaq') {
        [void][IO.Directory]::CreateDirectory((Join-Path $PWD "Auralis\$name"))
    }
    Copy-Item -Path 'assets\licenses\*' -Recurse -Destination 'Auralis\licenses' -Force
    Copy-Item -Path 'sdk\CMakeLists.txt','sdk\README.md','sdk\auralis_analysis.h','sdk\example' -Recurse -Destination 'Auralis\sdk' -Force
    Copy-Item -LiteralPath 'mcp\auralis_client.py','mcp\codex.toml','mcp\servers.json' -Destination 'Auralis\mcp' -Force
    Get-ChildItem -LiteralPath 'third_party\gstpeaq' -File | Copy-Item -Destination 'Auralis\third_party\gstpeaq' -Force
    Copy-Item -Path 'docs\*' -Recurse -Destination 'Auralis\docs' -Force
    Copy-Item -LiteralPath 'tests\Accuracy.cpp','tests\DsdChecks.cpp' -Destination 'Auralis\tests' -Force
    Copy-Item -LiteralPath 'tools\prepare-demucs.py','tools\prepare-roformer.py','tools\roformer-runtime.py' -Destination 'Auralis\tools' -Force
    $readme = [IO.File]::ReadAllText((Join-Path $PWD 'README.md')).Replace('assets/licenses/SOURCES.md','licenses/SOURCES.md')
    [IO.File]::WriteAllText((Join-Path $PWD 'Auralis\README.md'), $readme, [Text.UTF8Encoding]::new($false))
    Set-Content -LiteralPath 'Auralis\qt.conf' -Encoding Ascii -Value @(
        '[Paths]', 'Prefix=.', 'Plugins=.', 'QmlImports=qml'
    )
    foreach ($required in @('platforms\qwindows.dll','sqldrivers\qsqlite.dll','Qt6Quick.dll',
            'qml\QtQuick\Controls\Basic\qmldir','qml\QtQuick\Layouts\qmldir','qml\QtQuick\Dialogs\qmldir',
            'qml\QtCore\qmldir','AuralisVst.exe','AuralisMcp.exe','AuralisGpu.exe','AuralisPeaq.dll','analyzers\dynamics\AuralisDynamics.exe','analyzers\dynamics\analyzer.json','msvcp140_atomic_wait.dll',
            'onnxruntime.dll','onnxruntime_providers_shared.dll','DirectML.dll',
            'docs\Accuracy.md','docs\Accuracy.html','docs\accuracy\itu.json','docs\accuracy\ebu.json','docs\accuracy\bench.json',
            'licenses\SOURCES.md','licenses\CC-BY-NC-4.0.txt','docs\MCP.md','docs\Validation-1.2.md','docs\Validation-1.3.md',
            'third_party\gstpeaq\COPYING','third_party\gstpeaq\CMakeLists.txt','third_party\gstpeaq\stream.c','third_party\gstpeaq\PORT.md',
            'sdk\auralis_analysis.h','sdk\README.md','sdk\example\Dynamics.cpp','sdk\example\analyzer.json',
            'mcp\auralis_client.py','mcp\codex.toml','mcp\servers.json',
            'models\clap-audio.onnx','models\clap-text.onnx','models\tokenizer.json','models\mert.onnx',
            'models\htdemucs-core.onnx','models\bs-roformer.onnx','models\bs-roformer.fp16.onnx','models\basic-pitch.onnx',
            'models\rmvpe_cnn.onnx','models\rmvpe_gru.onnx','models\whisper-decoder.onnx',
            'models\whisper-encoder.onnx','models\whisper-config.json','models\whisper-tokenizer.json')) {
        if (!(Test-Path -LiteralPath "Auralis\$required" -PathType Leaf)) { throw "Missing runtime file $required" }
    }
    Write-Host 'Ready: Auralis\Auralis.exe'
}

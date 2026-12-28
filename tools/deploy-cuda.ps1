# Run once after placing the CUDA 13 ONNX Runtime and cuDNN 9 for Windows
# x64 with their license files in Auralis\cuda. No system DLLs or drivers.
param([string]$Toolkit = $env:CUDA_PATH)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$target = Join-Path $root 'Auralis\cuda'
if (-not $Toolkit) { throw 'Specify a CUDA 13 toolkit path.' }
$bin = Join-Path $Toolkit 'bin\x64'
$files = @('cudart64_13.dll','cublas64_13.dll','cublasLt64_13.dll','cufft64_12.dll','curand64_10.dll',
           'nvJitLink_130_0.dll','nvrtc64_130_0.dll','nvrtc-builtins64_134.dll')
foreach ($name in $files) {
    if (!(Test-Path -LiteralPath (Join-Path $bin $name) -PathType Leaf)) { throw "CUDA 13.4 component missing: $name" }
}
foreach ($name in @('onnxruntime.dll','onnxruntime_providers_cuda.dll','onnxruntime_providers_shared.dll',
                    'ort-LICENSE.txt','ort-ThirdPartyNotices.txt','cudnn64_9.dll','cudnn_ops64_9.dll',
                    'cudnn_cnn64_9.dll','cudnn_adv64_9.dll','cudnn_graph64_9.dll','cudnn_heuristic64_9.dll',
                    'cudnn_engines_precompiled64_9.dll','cudnn_engines_runtime_compiled64_9.dll',
                    'cudnn_engines_tensor_ir64_9.dll','cudnn_ext64_9.dll','nvidia-cudnn-cu13-LICENSE.txt')) {
    if (!(Test-Path -LiteralPath (Join-Path $target $name) -PathType Leaf)) { throw "Missing in Auralis\cuda: $name" }
}
foreach ($name in $files) {
    Copy-Item -LiteralPath (Join-Path $bin $name) -Destination $target -Force
}
Copy-Item -LiteralPath (Join-Path $Toolkit 'EULA.txt') -Destination (Join-Path $target 'CUDA-EULA.txt') -Force
Copy-Item -LiteralPath (Join-Path $Toolkit 'LICENSE') -Destination (Join-Path $target 'CUDA-LICENSE.txt') -Force
Write-Host 'CUDA 13.4 runtime staged in Auralis\cuda.'

# Dot-source from the repository root.
$nativePython = (Get-Command python.exe).Source
$prefix = (Resolve-Path "$PSScriptRoot/../build-deps/ucrt64").Path
$env:Path = "$prefix\bin;$env:Path"
$env:PKG_CONFIG_LIBDIR = "$prefix\lib\pkgconfig;$prefix\share\pkgconfig"
$env:PYTHONPATH = "$PSScriptRoot\..\build-deps\python"

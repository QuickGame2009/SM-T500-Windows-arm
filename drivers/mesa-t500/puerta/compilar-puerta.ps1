# compilar-puerta.ps1 carpeta : T500D3D.dll y T500GL.dll para System32.
# Son DLL dobles (ARM64X), sin codigo: a un programa ARM64 le dan T500xxx_arm64.dll, y a uno x64, T500xxx_x64.dll.  Hace falta Visual Studio 2022 con ARM64 y ARM64EC.
param([string]$sal)
$ErrorActionPreference = 'Stop'
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$anf = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'amd64_arm64' }
$w = "$env:TEMP\puerta"; New-Item -ItemType Directory $w, $sal -Force | Out-Null
$f = @{
    T500D3D = @('OpenAdapter', 'OpenAdapter10', 'OpenAdapter10_2') + @('AcquireKeyedMutex CloseAdapter ConfigureSharedResource CreateAllocation2 CreateAllocation CreateContext CreateDevice CreateKeyedMutex CreateSynchronizationObject2 CreateSynchronizationObject DestroyAllocation DestroyContext DestroyDevice DestroyKeyedMutex DestroySynchronizationObject Escape GetContextSchedulingPriority GetDeviceState GetDisplayModeList GetMultisampleMethodList GetRuntimeData GetSharedPrimaryHandle Lock OpenAdapterFromDeviceName OpenAdapterFromGdiDisplayName OpenKeyedMutex OpenResource2 OpenResource OpenSynchronizationObject Present QueryAdapterInfo QueryAllocationResidency QueryResourceInfo ReleaseKeyedMutex Render SetAllocationPriority SetContextSchedulingPriority SetDisplayMode SetDisplayPrivateDriverFormat SetGammaRamp SetVidPnSourceOwner SignalSynchronizationObject2 SignalSynchronizationObject Unlock WaitForSynchronizationObject2 WaitForSynchronizationObject WaitForVerticalBlankEvent' -split ' ' | ForEach-Object { "D3DKMT$_" })     # las D3DKMT, para usarla como dibujante por software (pruebas)
    T500GL  = 'CopyContext', 'CreateContext', 'CreateLayerContext', 'DeleteContext', 'DescribeLayerPlane', 'DescribePixelFormat', 'GetLayerPaletteEntries', 'GetProcAddress', 'PresentBuffers', 'RealizeLayerPalette', 'ReleaseContext', 'SetCallbackProcs', 'SetContext', 'SetLayerPaletteEntries', 'SetPixelFormat', 'ShareLists', 'SwapBuffers', 'SwapLayerBuffers', 'ValidateVersion' | ForEach-Object { "Drv$_" }
}
Set-Content "$w\vacio.cpp" ' '
$o = @("call `"$vs\VC\Auxiliary\Build\vcvarsall.bat`" $anf || exit /b 1", 'cl /nologo /c /Fovacio_a.obj vacio.cpp || exit /b 1', 'cl /nologo /c /arm64EC /Fovacio_x.obj vacio.cpp || exit /b 1')
foreach ($n in $f.Keys) {
    foreach ($a in 'arm64', 'x64') { Set-Content "$w\$($n)_$a.def" (@("LIBRARY $n", 'EXPORTS') + @($f[$n] | ForEach-Object { "$_ = $($n)_$a.$_" })); Set-Content "$w\$($n)_$a.lib.def" (@("LIBRARY $($n)_$a", 'EXPORTS') + $f[$n]); $o += "lib /nologo /machine:$a /def:$($n)_$a.lib.def /out:$($n)_$a.lib || exit /b 1" }
    $o += "link /nologo /dll /noentry /machine:arm64x /defArm64Native:$($n)_arm64.def /def:$($n)_x64.def vacio_a.obj vacio_x.obj $($n)_arm64.lib $($n)_x64.lib /out:$n.dll || exit /b 1"
}
Set-Content "$w\h.cmd" (@('@echo off', "cd /d $w") + $o)
cmd /c "$w\h.cmd"; if ($LASTEXITCODE) { throw 'no se enlaza la puerta' }
Copy-Item "$w\T500D3D.dll", "$w\T500GL.dll" $sal

param(
    [Parameter(Mandatory)][string]$Compiler,
    [Parameter(Mandatory)][string]$OpenXRInclude
)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$cc=(Resolve-Path $Compiler).Path
$inc=(Resolve-Path $OpenXRInclude).Path
$dist=Join-Path $root 'dist'
New-Item -ItemType Directory -Force "$dist\layer","$dist\plugin" | Out-Null
& $cc -std=c11 -Wall -O2 "$PSScriptRoot\geometry_test.c" -o "$dist\geometry_test.exe"
if($LASTEXITCODE){throw 'Geometry test compile failed'}
& "$dist\geometry_test.exe"
if($LASTEXITCODE){throw 'Geometry test failed'}
Remove-Item "$dist\geometry_test.exe"
& $cc -std=c11 -Wall -O2 -shared "-I$inc" "$PSScriptRoot\align.c" -luser32 -o "$dist\layer\SmartAlign.dll"
if($LASTEXITCODE){throw 'Layer compilation failed'}
& $cc -std=c11 -Wall -O2 -shared "$PSScriptRoot\plugin.c" -ladvapi32 -lversion -luser32 -o "$dist\plugin\SmartAlignPlugin.dll"
if($LASTEXITCODE){throw 'Plugin compilation failed'}
Copy-Item "$root\layer\SmartAlign.json" "$dist\layer\"
Copy-Item "$root\plugin\plugin.cfg" "$dist\plugin\"
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 "/out:$dist\SmartAlign.exe" /reference:System.Windows.Forms.dll /reference:System.Drawing.dll "$PSScriptRoot\SmartAlign.cs"
if($LASTEXITCODE){throw 'Settings app compilation failed'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:exe /platform:x64 /main:BindingTests "/out:$dist\binding_test.exe" /reference:System.Windows.Forms.dll /reference:System.Drawing.dll "$PSScriptRoot\SmartAlign.cs" "$PSScriptRoot\BindingTests.cs"
if($LASTEXITCODE){throw 'Binding test compilation failed'}
& "$dist\binding_test.exe"
if($LASTEXITCODE){throw 'Binding tests failed'}
Remove-Item "$dist\binding_test.exe"
Copy-Item "$root\README.md","$root\LICENSE" $dist
Write-Host "Package: $dist"

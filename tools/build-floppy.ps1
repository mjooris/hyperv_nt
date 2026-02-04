<#
  Hyper-V drivers for Windows NT floppy build script
  Copyright (c) 2026 John Davis. All rights reserved.

  Args:
  Target: Debug or Release
  ProjectDir: Main project directory
  OutputFile: Location of output floppy vfd image.
#>
param(
  [string]$Target = "Release",
  [string]$ProjectDir = ".",
  [string]$OutputFile
)

$binPath          = "$ProjectDir\build\bin\$Target"
$floppyBuildPath  = "$ProjectDir\build\floppy"
$sourcePath       = "$ProjectDir\src"
$txtSetupPath     = "$sourcePath\txtsetup.oem"

function Copy-HvNtDriver {
  [CmdletBinding()]
  param (
    [string]$DeviceType,
    [string]$DriverName,
    [string]$InfName = $null,
    [array]$DllNames = $null
  )

  $sysFileName        = "$DriverName.sys"
  $infFileName        = "$InfName.inf"
  
  $deviceSourcePath   = "$sourcePath\$DeviceType"
  $deviceFloppyPath   = "$floppyBuildPath\$DeviceType"

  $sysBinPath         = "$binPath\$sysFileName"
  $sysFloppyPath      = "$deviceFloppyPath\$sysFileName"
  $infSourcePath      = "$deviceSourcePath\$infFileName"
  $infFloppyPath      = "$deviceFloppyPath\$infFileName"
  $oemInfSourcePath   = "$deviceSourcePath\oemsetup.inf"
  $oemInfFloppyPath   = "$deviceFloppyPath\oemsetup.inf"

  # Create device folder if it does not exist.
  if (-Not (Test-Path -Path $deviceFloppyPath)) {
    New-Item -Path $deviceFloppyPath -ItemType Directory | Out-Null
  }

  # Copy .sys, oemsetup.inf, and .inf if specified.
  Write-Host "Copying $DeviceType sys: $sysFileName..."
  Copy-Item -Path $sysBinPath -Destination $sysFloppyPath -Force
  Copy-Item -Path $oemInfSourcePath -Destination $oemInfFloppyPath -Force
  if ($InfName) {
    Write-Host "Copying $DeviceType inf: $infFileName..."
    Copy-Item -Path $infSourcePath -Destination $infFloppyPath -Force
  }

  # Copy any DLLs.
  foreach ($dllName in $DllNames) {
    $dllFileName    = "$dllName.dll"
    $dllBinPath     = "$binPath\$dllFileName"
    $dllFloppyPath  = "$deviceFloppyPath\$dllFileName"

    Write-Host "Copying $DeviceType dll: $dllFileName..."
    Copy-Item -Path $dllBinPath -Destination $dllFloppyPath -Force
  }
}

Write-Host "Building Hyper-V driver floppy for '$Target'"

# Cleanup floppy directory.
if (Test-Path -Path $floppyBuildPath) {
  Remove-Item -Path $floppyBuildPath -Recurse -Force | Out-Null
}
New-Item -Path $floppyBuildPath -ItemType Directory | Out-Null

# Create the disk tag file.
New-Item -Path $floppyBuildPath -Name "hvdisk" -ItemType File -Value "fdsjk" | Out-Null

# Copy the txtsetup.oem file.
Copy-Item -Path $txtSetupPath -Destination "$floppyBuildPath\txtsetup.oem" -Force

# Copy all drivers.

# VMBus driver.
Copy-HvNtDriver -DeviceType "vmbus" -DriverName "hvvmbus"
# Display miniport driver and display driver DLLs.
Copy-HvNtDriver -DeviceType "display" -DriverName "hvdispm" -InfName "hvdisp" -DllNames "hvdispd3","hvdispd4"
# Mouse driver.
Copy-HvNtDriver -DeviceType "mouse" -DriverName "hvmouse" -InfName "hvmouse"
# Network driver + dialog DLL.
Copy-HvNtDriver -DeviceType "network" -DriverName "hvnet" -DllNames "hvnetdlg"

# Build the completed floppy image.
& "$PSScriptRoot\bfi.exe" "-v" "-t=144" "-l=HYPERVNT" "-f=$OutputFile" "$floppyBuildPath"

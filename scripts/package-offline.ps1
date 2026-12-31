# Compatibility entry point for the offline-only build.
[CmdletBinding()]
param([string]$CrtDir, [string]$Dumpbin, [string]$Eigen=$env:VD_EIGEN_DIR)
& "$PSScriptRoot\package.ps1" @PSBoundParameters

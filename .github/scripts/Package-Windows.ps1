[CmdletBinding()]
param(
    [ValidateSet('x64')]
    [string] $Target = 'x64',
    [ValidateSet('Debug', 'RelWithDebInfo', 'Release', 'MinSizeRel')]
    [string] $Configuration = 'RelWithDebInfo'
)

$ErrorActionPreference = 'Stop'

if ( $DebugPreference -eq 'Continue' ) {
    $VerbosePreference = 'Continue'
    $InformationPreference = 'Continue'
}

if ( $env:CI -eq $null ) {
    throw "Package-Windows.ps1 requires CI environment"
}

if ( ! ( [System.Environment]::Is64BitOperatingSystem ) ) {
    throw "Packaging script requires a 64-bit system to build and run."
}

if ( $PSVersionTable.PSVersion -lt '7.2.0' ) {
    Write-Warning 'The packaging script requires PowerShell Core 7. Install or upgrade your PowerShell version: https://aka.ms/pscore6'
    exit 2
}

function Package {
    trap {
        Write-Error $_
        exit 2
    }

    $ScriptHome = $PSScriptRoot
    $ProjectRoot = Resolve-Path -Path "$PSScriptRoot/../.."
    $BuildSpecFile = "${ProjectRoot}/buildspec.json"

    $UtilityFunctions = Get-ChildItem -Path $PSScriptRoot/utils.pwsh/*.ps1 -Recurse

    foreach( $Utility in $UtilityFunctions ) {
        Write-Debug "Loading $($Utility.FullName)"
        . $Utility.FullName
    }

    $BuildSpec = Get-Content -Path ${BuildSpecFile} -Raw | ConvertFrom-Json
    $ProductName = $BuildSpec.name
    $DisplayName = if ($BuildSpec.displayName) { $BuildSpec.displayName } else { 'Stream Watchparty' }
    $ProductVersion = $BuildSpec.version
    $Publisher = if ($BuildSpec.author) { $BuildSpec.author } else { 'Stream Watchparty' }
    $Website = if ($BuildSpec.website) { $BuildSpec.website } else { 'https://streamwatchparty.com' }

    $OutputName = "${ProductName}-${ProductVersion}-windows-${Target}"
    $InstallerBaseName = "${OutputName}-Installer"

    $RemoveArgs = @{
        ErrorAction = 'SilentlyContinue'
        Path = @(
            "${ProjectRoot}/release/${ProductName}-*-windows-*.zip"
            "${ProjectRoot}/release/${ProductName}-*-windows-*.exe"
        )
    }

    Remove-Item @RemoveArgs

    Log-Group "Archiving ${ProductName}..."
    $CompressArgs = @{
        Path = (Get-ChildItem -Path "${ProjectRoot}/release/${Configuration}" -Exclude "${OutputName}*.*")
        CompressionLevel = 'Optimal'
        DestinationPath = "${ProjectRoot}/release/${OutputName}.zip"
        Verbose = ($Env:CI -ne $null)
    }
    Compress-Archive -Force @CompressArgs
    Log-Group

    Log-Group "Building Windows Installer..."
    $IsccPath = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
    if ( ! (Test-Path $IsccPath) ) {
        $IsccCmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
        if ( $IsccCmd ) {
            $IsccPath = $IsccCmd.Source
        } else {
            Invoke-External choco install innosetup -y --no-progress
            if ( Test-Path "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" ) {
                $IsccPath = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
            } else {
                $IsccPath = (Get-Command ISCC.exe).Source
            }
        }
    }

    $IssFile = "${ProjectRoot}\cmake\windows\resources\installer-Windows.iss"
    $SourceDir = "${ProjectRoot}\release\${Configuration}\${ProductName}"
    $OutputDir = "${ProjectRoot}\release"
    $LicenseFile = "${ProjectRoot}\LICENSE"
    $IconFile = "${ProjectRoot}\cmake\windows\resources\installer.ico"

    & $IsccPath `
        "/DMyAppName=${DisplayName}" `
        "/DMyAppVersion=${ProductVersion}" `
        "/DMyAppPublisher=${Publisher}" `
        "/DMyAppURL=${Website}" `
        "/DPluginName=${ProductName}" `
        "/DSourceDir=${SourceDir}" `
        "/DOutputDir=${OutputDir}" `
        "/DOutputBaseFilename=${InstallerBaseName}" `
        "/DLicenseFile=${LicenseFile}" `
        "/DIconFile=${IconFile}" `
        $IssFile

    if ( $LASTEXITCODE -ne 0 ) {
        throw "Inno Setup compiler failed with exit code ${LASTEXITCODE}"
    }

    $InstallerExe = "${ProjectRoot}\release\${InstallerBaseName}.exe"
    if ( ! (Test-Path $InstallerExe) -or ((Get-Item $InstallerExe).Length -le 0) ) {
        throw "Expected installer was not produced at ${InstallerExe}"
    }
    Log-Group
}

Package

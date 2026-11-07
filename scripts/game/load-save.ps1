<#
.SYNOPSIS
    Loads a savegame by name in the running game, or lists the savegames.

.DESCRIPTION
    Calls GI_SinglePlayer_C.ManualLoad(SaveName, 0), which is what the game's Load Game menu
    calls. It works from the title screen and from the game. The name is the save file's name
    without ".sav", for example "QuickSave", "AutoSave" or "Save 12"; the caption shown in the
    game's load menu is a different text.

    The list comes from the save folder on disk, and the script loads only a name that has a
    file there. The game's StreamingSaveGameFunctionLibrary.IsValidSaveName is not used: it
    returned false for an existing QuickSave.

    Needs the game running with UEVR and the UEVR MCP plugin (see UevrGameApi.ps1).

.PARAMETER Name
    The save to load.

.PARAMETER List
    List the saves, newest first, and load nothing.

.PARAMETER Wait
    Wait until the loading screen has come and gone.

.PARAMETER SaveDir
    The save folder. Defaults to the Steam install's folder D:\Steam\userdata\<id>\482400\remote.

.PARAMETER Port
    The UEVR MCP plugin's HTTP port.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\game\load-save.ps1 -List

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\game\load-save.ps1 -Name 'Save 44' -Wait
#>
[CmdletBinding(DefaultParameterSetName = 'Load')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Load', Position = 0)]
    [string]$Name,
    [Parameter(Mandatory, ParameterSetName = 'List')]
    [switch]$List,
    [Parameter(ParameterSetName = 'Load')]
    [switch]$Wait,
    [string]$SaveDir,
    [int]$Port = 8899
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'UevrGameApi.ps1')
Set-UevrApiPort $Port

$steamAppId = '482400'
$steamUserData = 'D:\Steam\userdata'

function Get-SaveDir {
    if ($SaveDir) { return $SaveDir }
    $found = Get-ChildItem $steamUserData -Directory -ErrorAction SilentlyContinue |
        ForEach-Object { Join-Path $_.FullName "$steamAppId\remote" } |
        Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $found) { throw "No save folder found under $steamUserData. Pass -SaveDir." }
    return $found
}

function Get-SaveFiles {
    Get-ChildItem (Get-SaveDir) -Filter '*.sav' | Sort-Object LastWriteTime -Descending
}

function Show-Saves {
    Get-SaveFiles | ForEach-Object {
        '{0:yyyy-MM-dd HH:mm}  {1}' -f $_.LastWriteTime, $_.BaseName
    }
}

function Assert-SaveExists([string]$SaveName) {
    $saves = Get-SaveFiles
    if ($saves | Where-Object { $_.BaseName -eq $SaveName }) { return }
    $names = ($saves | Select-Object -First 10 -ExpandProperty BaseName) -join ', '
    throw "There is no save named '$SaveName'. Newest saves: $names"
}

function Start-SaveLoad([string]$SaveName) {
    $gameInstance = Get-GameInstanceAddress
    Invoke-UevrMethod $gameInstance 'ManualLoad' @{ SaveName = $SaveName; UserIndex = 0 } | Out-Null
    Write-Host "Loading '$SaveName'."
}

if ($List) {
    Show-Saves
    return
}

Assert-SaveExists $Name
Start-SaveLoad $Name
if (-not $Wait) { return }

switch (Wait-GameLoaded) {
    'loaded' { Write-Host 'The save is loaded.' }
    'no-loading-screen' { Write-Warning 'No loading screen appeared. The game may still have been loading a level and ignored the request.' }
    'timeout' { throw 'The loading screen did not go away in time.' }
}

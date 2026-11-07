<#
.SYNOPSIS
    Goes to the title screen and opens its main menu.

.DESCRIPTION
    From the game: calls GI_SinglePlayer_C.OpenPersistentMapByType(0), which is what the pause
    menu's "Quit to title" calls after its confirmation. It opens /Game/Maps/Menu/00_Menu.
    Progress since the last save is lost, as in the game.

    On the title screen: waits for the "press any key" prompt and calls
    WIDGET_SplashScreen_Title_C.TryAnyKey, which is what a key press calls. The main menu then
    opens. This also works right after the game has started.

    The script returns when the main menu is open. The title screen's pawn is PAWN_PlayerGhost.

    Needs the game running with UEVR and the UEVR MCP plugin (see UevrGameApi.ps1).

.PARAMETER TimeoutSeconds
    How long to wait for the title screen and its prompt.

.PARAMETER Port
    The UEVR MCP plugin's HTTP port.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\game\main-menu.ps1
#>
[CmdletBinding()]
param(
    [int]$TimeoutSeconds = 120,
    [int]$Port = 8899
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'UevrGameApi.ps1')
Set-UevrApiPort $Port

$titlePawnClass = 'PAWN_PlayerGhost'
$titleLevelType = 0

$pawn = Get-UevrPawn
if (-not $pawn -or $pawn.class -notlike "*$titlePawnClass*") {
    $gameInstance = Get-GameInstanceAddress
    Invoke-UevrMethod $gameInstance 'OpenPersistentMapByType' @{ LevelType = $titleLevelType } | Out-Null
    Write-Host 'Opening the title screen.'
    if (-not (Wait-UevrPawnClass $titlePawnClass $TimeoutSeconds)) { throw 'The title screen did not open in time.' }
}

Show-TitleMenu $TimeoutSeconds
Write-Host 'The main menu is open.'

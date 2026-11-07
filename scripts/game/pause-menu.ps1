<#
.SYNOPSIS
    Opens or closes the in-game pause menu.

.DESCRIPTION
    Calls WIDGET_MainMenu_InGame_C.TrySetMainMenuEnabled on the menu of the current pawn. That
    is the function the game's own pause toggle calls: it shows the menu and locks the game for
    menus, or the reverse.

    The menu is found from the pawn, not by searching widgets, because old HUD widgets stay in
    memory after a level change:
    - on the station and in pseudospace: pawn.PlayerHUDWidget.WIDGET_MainMenu_InGame;
    - in cyberspace (PAWN_Avatar): pawn.CyberspaceUI.WIDGET_MainMenu_InGame.

    The title screen has no pause menu.

    Needs the game running with UEVR and the UEVR MCP plugin (see UevrGameApi.ps1).

.PARAMETER Close
    Close the menu instead of opening it.

.PARAMETER Port
    The UEVR MCP plugin's HTTP port.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\game\pause-menu.ps1

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\game\pause-menu.ps1 -Close
#>
[CmdletBinding()]
param(
    [switch]$Close,
    [int]$Port = 8899
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'UevrGameApi.ps1')
Set-UevrApiPort $Port

function Get-PauseMenuAddress {
    $pawn = Get-UevrPawn
    if (-not $pawn) { throw 'There is no player pawn.' }
    if ($pawn.class -like '*PlayerGhost*') { throw 'The title screen has no pause menu.' }
    $uiField = if ($pawn.class -like '*Avatar*') { 'CyberspaceUI' } else { 'PlayerHUDWidget' }
    $hud = Get-UevrFieldAddress $pawn.address $uiField
    return Get-UevrFieldAddress $hud 'WIDGET_MainMenu_InGame'
}

$open = -not $Close
$menu = Get-PauseMenuAddress
$call = Invoke-UevrMethod $menu 'TrySetMainMenuEnabled' @{ NewState = $open; PlayAnimation = $true }
$state = if ($open) { 'open' } else { 'closed' }

if ($call.outParams.Result -eq $true) {
    Write-Host "The pause menu is $state."
    return
}
$enabled = Get-UevrField $menu 'IsMainMenuEnabled'
if ([bool]$enabled -eq $open) {
    Write-Host "The pause menu was already $state."
    return
}
throw 'The game refused to change the pause menu. It does not open while levels are streaming in.'

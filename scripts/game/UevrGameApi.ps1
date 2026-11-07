<#
.SYNOPSIS
    Helpers for the game control scripts in this folder. Dot-source it; do not run it.

.DESCRIPTION
    The scripts drive the running game through the HTTP API of the UEVR MCP plugin
    (uevr_mcp.dll), which UEVR loads into the game. The API listens on 127.0.0.1:8899, or on
    the next free port when 8899 is taken. Every call runs on the game thread.
    See .claude\skills\uevr-mcp\SKILL.md.
#>

$script:UevrApiBase = 'http://127.0.0.1:8899/api'

function Set-UevrApiPort([int]$Port) {
    $script:UevrApiBase = "http://127.0.0.1:$Port/api"
}

function ConvertTo-QueryString([hashtable]$Query) {
    if (-not $Query -or $Query.Count -eq 0) { return '' }
    $pairs = foreach ($key in $Query.Keys) {
        '{0}={1}' -f $key, [uri]::EscapeDataString([string]$Query[$key])
    }
    return '?' + ($pairs -join '&')
}

# Throws with the API's own message when the response has an "error" field.
function Invoke-UevrApi([string]$Method, [string]$Path, [hashtable]$Query, $Body) {
    $uri = $script:UevrApiBase + $Path + (ConvertTo-QueryString $Query)
    $request = @{ Method = $Method; Uri = $uri; TimeoutSec = 30; UseBasicParsing = $true }
    if ($null -ne $Body) {
        $request.Body = [Text.Encoding]::UTF8.GetBytes(($Body | ConvertTo-Json -Depth 10 -Compress))
        $request.ContentType = 'application/json; charset=utf-8'
    }
    try { $response = Invoke-RestMethod @request }
    catch [System.Net.WebException] {
        if ($_.Exception.Response) { throw "UEVR API $Path failed: $($_.ErrorDetails.Message)" }
        throw "The UEVR MCP plugin does not answer at $script:UevrApiBase. Is the game running with UEVR injected?"
    }
    if ($response.PSObject.Properties['error']) { throw "UEVR API ${Path}: $($response.error)" }
    return $response
}

# The value of an object field. An object reference comes back as an object with "address".
function Get-UevrField([string]$Address, [string]$Name) {
    $result = Invoke-UevrApi GET '/explorer/field' @{ address = $Address; fieldName = $Name }
    return $result.value
}

function Get-UevrFieldAddress([string]$Address, [string]$Name) {
    $value = Get-UevrField $Address $Name
    if (-not $value -or -not $value.PSObject.Properties['address']) {
        throw "Field $Name of $Address is not set."
    }
    return $value.address
}

# Calls a UFunction. $Arguments maps parameter names to values. The result has "result" for
# the return value and "outParams" for out parameters.
function Invoke-UevrMethod([string]$Address, [string]$Name, [hashtable]$Arguments = @{}) {
    $body = @{ address = $Address; methodName = $Name; args = $Arguments }
    return Invoke-UevrApi POST '/explorer/method' $null $body
}

# The local player's pawn: address and class name, or $null when there is none.
function Get-UevrPawn {
    $player = Invoke-UevrApi GET '/player'
    return $player.pawn
}

# The engine's GameInstance, from the singletons list. A class lookup by name finds only native
# classes, not Blueprint classes such as GI_SinglePlayer_C.
function Get-GameInstanceAddress {
    $singletons = (Invoke-UevrApi GET '/explorer/singletons').singletons
    $gameInstance = $singletons | Where-Object { $_.name -eq 'GameInstance' } | Select-Object -First 1
    if (-not $gameInstance) { throw 'The game has no GameInstance yet.' }
    return $gameInstance.address
}

function Test-GameLoading {
    $gameInstance = Get-GameInstanceAddress
    $call = Invoke-UevrMethod $gameInstance 'IsLoadingScreenVisible'
    return [bool]$call.outParams.Result
}

# A failed call counts as loading: the API can stop answering while a level loads.
function Test-GameLoadingSafe {
    try { return Test-GameLoading } catch { return $true }
}

# Waits for the loading screen to appear and then to go away.
# Returns 'loaded', 'no-loading-screen' (none appeared within StartSeconds) or 'timeout'.
function Wait-GameLoaded([int]$StartSeconds = 20, [int]$TimeoutSeconds = 180) {
    $start = (Get-Date).AddSeconds($StartSeconds)
    while (-not (Test-GameLoadingSafe)) {
        if ((Get-Date) -gt $start) { return 'no-loading-screen' }
        Start-Sleep -Milliseconds 250
    }
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while (Test-GameLoadingSafe) {
        if ((Get-Date) -gt $deadline) { return 'timeout' }
        Start-Sleep -Milliseconds 500
    }
    return 'loaded'
}

# WIDGET_SplashScreen_Title_C.TitleScreenMenuState (ENUM_TitleScreenSubScreens): 0 while the title
# fades in, 1 while "press any key" shows, 3 with the main menu open, higher values for its sub-screens.
$script:TitleStateWaitingForKey = 1
$script:TitleStateMainMenu = 3

# The live title screen widget, or $null when the player is not on the title screen. Found through the
# title pawn (PAWN_PlayerGhost.PreGameScreenWidget), because widget searches also return templates.
function Get-TitleWidgetAddress {
    try { $pawn = Get-UevrPawn } catch { return $null }
    if (-not $pawn -or $pawn.class -notlike '*PlayerGhost*') { return $null }
    $preGame = Get-UevrFieldAddress $pawn.address 'PreGameScreenWidget'
    return Get-UevrFieldAddress $preGame 'WIDGET_SplashScreen_Title'
}

function Get-TitleMenuState([string]$Title) {
    return [int](Get-UevrField $Title 'TitleScreenMenuState')
}

# TryAnyKey is what the widget's key handlers call. It only acts while "press any key" shows.
function Wait-TitleMenuOpen([string]$Title, [int]$TimeoutSeconds = 10) {
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Get-Date) -lt $deadline) {
        if ((Get-TitleMenuState $Title) -ge $script:TitleStateMainMenu) { return }
        Start-Sleep -Milliseconds 250
    }
    throw 'The main menu did not open after the key press.'
}

# Waits for the title screen and presses "any key" there. Returns when the main menu is open.
function Show-TitleMenu([int]$TimeoutSeconds = 120) {
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Get-Date) -lt $deadline) {
        $title = Get-TitleWidgetAddress
        $state = if ($title) { Get-TitleMenuState $title } else { -1 }
        if ($state -ge $script:TitleStateMainMenu) { return }
        if ($state -eq $script:TitleStateWaitingForKey) {
            Invoke-UevrMethod $title 'TryAnyKey' @{ InputKey = 'AnyKey' } | Out-Null
            Wait-TitleMenuOpen $title
            return
        }
        Start-Sleep -Milliseconds 500
    }
    throw 'The title screen did not show "press any key" in time.'
}

# Waits until the player's pawn is of a class whose name contains $ClassPart.
function Wait-UevrPawnClass([string]$ClassPart, [int]$TimeoutSeconds = 120) {
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Get-Date) -lt $deadline) {
        try { $pawn = Get-UevrPawn } catch { $pawn = $null }
        if ($pawn -and $pawn.class -like "*$ClassPart*") { return $true }
        Start-Sleep -Milliseconds 500
    }
    return $false
}

"""Test saves: one save per feature, named test-save_{feature}, for example
test-save_weapon-auto-equip.

The game must write a test save itself. A .sav file copied into the Steam save folder is not
seen while Steam runs (the load is ignored), Steam Cloud puts its own version back when the game
starts, and replacing a file the game wrote crashed the game once. So ensure() loads a source
save and lets the game save it under the test name (GI_SinglePlayer.SaveGameInternal). It shows
up in the player's Load menu like any other save.
"""
import game_session
from game_api import cdo, game_instance, method, out, pawn
from waits import wait_until

PREFIX = "test-save_"


def name_for(feature):
    return f"{PREFIX}{feature}"


def exists(name):
    return bool(method(cdo("GameplayStatics"), "DoesSaveGameExist", {"SlotName": name, "UserIndex": 0})["result"])


def create(feature, source_save, prepare=None):
    """Loads source_save, runs prepare() to set up the state the feature needs (optional), and
    saves it as the feature's test save. Returns the save name."""
    name = name_for(feature)
    game_session.load_save(source_save)
    if prepare:
        prepare()
    if not out(game_instance(), "SaveGameInternal", {"SaveName": name, "UserIndex": 0}).get("Result"):
        raise RuntimeError(f"the game did not write {name}")
    # The game writes the save in the background; it exists a moment later.
    try:
        wait_until(lambda: exists(name), bool, timeout_s=10.0)
    except TimeoutError:
        raise RuntimeError(f"{name} was written but the game does not find it") from None
    return name


def ensure(feature, source_save, prepare=None):
    """The feature's test save; created from source_save (and prepare) the first time. Returns
    its name. Delete the save when source_save or prepare change."""
    name = name_for(feature)
    return name if exists(name) else create(feature, source_save, prepare)


def delete(feature):
    """Deletes the feature's test save through the game, which also removes the file."""
    method(cdo("StreamingSaveGameFunctionLibrary"), "DeleteSaveGameByName",
           {"WorldContextObject": pawn(), "SaveName": name_for(feature), "UserIndex": 0})

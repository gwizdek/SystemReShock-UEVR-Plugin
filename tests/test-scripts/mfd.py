"""Reads the MFD (the inventory, map and media screens of the station HUD) and where its
elements are on screen.

Every position is a viewport pixel: (0, 0) is the top-left corner of the game's client area.
The MFD widgets are perspective mesh widgets; GetProjectedWindowBounds and
GetProjectedCellLocationFromGridCoordinates give their projected positions in that space,
the same space as the hand's hit on the MFD mask (Get2DHitLocation).
"""
from dataclasses import dataclass

from game_api import cdo, class_name, method, out, pawn, uevr

# CurrentMFDTab values. The generated enumerator names do not match the tabs.
TAB_INVENTORY, TAB_MAP, TAB_MEDIA = 0, 1, 3
TAB_WIDGETS = {TAB_INVENTORY: "TAB_Inventory", TAB_MAP: "TAB_Map", TAB_MEDIA: "TAB_Media"}
# Aiming at a point within this share of the element's smaller side counts as on the element.
TOLERANCE_SHARE = 0.3


@dataclass
class Target:
    name: str
    centre: tuple
    tolerance: float


def _bounds_target(name, mesh):
    box = uevr.call(mesh, "GetProjectedWindowBounds")
    (x0, y0), (x1, y1) = (box["Min"]["X"], box["Min"]["Y"]), (box["Max"]["X"], box["Max"]["Y"])
    return Target(name, ((x0 + x1) / 2, (y0 + y1) / 2), TOLERANCE_SHARE * min(x1 - x0, y1 - y0))


class Mfd:
    """The MFD of the current station pawn. Create it again after a level change."""

    def __init__(self):
        self.pawn = pawn()
        self.hud = uevr.field_address(self.pawn, "PlayerHUDWidget")
        self.panel = uevr.field_address(self.hud, "PANEL_Camera")
        body = uevr.vr_body()
        self.interaction = uevr.field_address(body, "WidgetInteractionRight")
        self.mask = uevr.field_address(body, "MFDMaskComponent")

    # --- state ---------------------------------------------------------------------------

    def is_open(self):
        return bool(uevr.field(self.hud, "bIsMFDVisible"))

    def toggle(self):
        """Opens or closes the MFD with the game's own input event (setup, not under test)."""
        method(self.pawn, "InpActEvt_Real_ToggleMFD_K2Node_InputActionEvent_43", {"Key": {"KeyName": "None"}})

    def tab(self):
        return uevr.field(self.hud, "CurrentMFDTab")

    def hover_item(self):
        return class_name(uevr.field(self.hud, "HoverItem"))

    def cursor_item(self):
        """The inventory item picked up onto the cursor, or None."""
        return class_name(out(self.hud, "GetCursorItem").get("Result"))

    def undo_cursor_item(self):
        """Puts an item on the cursor back where it came from (teardown, not under test)."""
        method(self.hud, "UndoCursorItemMove")

    # --- pointer -------------------------------------------------------------------------

    def pointer_on_mask(self):
        hovered = uevr.field(self.interaction, "HoveredWidgetComponent")
        return isinstance(hovered, dict) and hovered["address"] == self.mask

    def hit_pixel(self):
        """The viewport pixel the right hand points at on the MFD mask."""
        hit = uevr.call(self.interaction, "Get2DHitLocation")
        return hit["X"], hit["Y"]

    def virtual_pixel(self):
        """The game's virtual mouse position as a viewport pixel."""
        desktop = uevr.call(self.panel, "GetVirtualMouseScreenLocation")
        pixel = out(cdo("SlateBlueprintLibrary"), "AbsoluteToViewport",
                    {"WorldContextObject": self.pawn, "AbsoluteDesktopCoordinate": desktop})["PixelPosition"]
        return pixel["X"], pixel["Y"]

    # --- targets -------------------------------------------------------------------------

    def tab_target(self, tab):
        tabs = uevr.field_address(self.hud, "WIDGET_MultiFunctionDisplayTabs")
        hit_area = uevr.field_address(uevr.field_address(tabs, TAB_WIDGETS[tab]), "MESH_HitArea")
        return _bounds_target(TAB_WIDGETS[tab], hit_area)

    def map_target(self):
        return _bounds_target("map", uevr.field_address(uevr.field_address(self.hud, "WIDGET_AutoMap"), "MESH_AutoMap"))

    def first_inventory_item(self):
        """(item class, Target on the item's first cell) for the lowest occupied inventory slot."""
        panel = uevr.field_address(self.hud, "WIDGET_MainInventoryPanel")
        bag, grid = uevr.field_address(panel, "InventoryBag"), uevr.field_address(panel, "MESH_Inventory")
        for slot in range(200):
            item = class_name(out(bag, "GetSlotItem", {"SlotIndex": slot}).get("Item"))
            if item:
                break
        else:
            raise RuntimeError("the inventory is empty")
        coords = out(bag, "GetGridCoordinatesFromSlotIndex", {"SlotIndex": slot})["GridCoords"]
        centre = out(grid, "GetProjectedCellLocationFromGridCoordinates",
                     {"GridCoords": coords, "CursorGridOffset": {"X": 0.5, "Y": 0.5}})["OutProjectedLocation"]
        box = uevr.call(grid, "GetProjectedWindowBounds")
        cell_size = (box["Max"]["X"] - box["Min"]["X"]) / max(1, out(bag, "GetGridWidth")["Result"])
        return item, Target(item, (centre["X"], centre["Y"]), TOLERANCE_SHARE * cell_size)

    # --- context menu --------------------------------------------------------------------

    def _context_menu(self):
        return uevr.field_address(self.hud, "WIDGET_InventoryContextMenu")

    def context_menu_open(self):
        return bool(uevr.field(self._context_menu(), "IsInventoryContextMenuEnabled"))

    def context_entries(self):
        """Targets for the open context menu's entries, top to bottom."""
        box = uevr.field_address(self._context_menu(), "VBOX_ContextOptions")
        entries = []
        for index in range(uevr.call(box, "GetChildrenCount")):
            entry = uevr.call(box, "GetChildAt", {"Index": index})
            mesh = out(entry["address"], "GetMesh")["Mesh"]["address"]
            entries.append(_bounds_target(entry["className"], mesh))
        return entries

    def selected_context_entry(self):
        return class_name(uevr.field(self._context_menu(), "SelectedOptionWidget"))

    def close_context_menu(self):
        """Closes the context menu without choosing an entry (teardown, not under test)."""
        method(self._context_menu(), "SetInventoryContextMenuEnabled",
               {"Enabled": False, "MousePosition": {"X": 0, "Y": 0}, "BagSlot": 0})

    # --- map and media -------------------------------------------------------------------

    def map_zoom(self):
        return round(uevr.field(uevr.field_address(self.hud, "WIDGET_AutoMap"), "TargetOrthoScale"), 3)

    def media_list(self):
        return uevr.field_address(uevr.field_address(self.hud, "WIDGET_MediaPanel"), "VSCROLL_MediaSelection")

    def media_header_target(self):
        """A point on the column labels just above the media list: the pointer can rest there
        without hovering a list entry."""
        separator = uevr.field_address(uevr.field_address(self.hud, "WIDGET_MediaPanel"), "MESH_Separator_ColumnLabels")
        box = uevr.call(separator, "GetProjectedWindowBounds")
        row = _bounds_target("row", uevr.field_address(
            uevr.call(self.media_list(), "GetChildAt", {"Index": 0})["address"], "MESH_BG_Input"))
        row_height = row.tolerance / TOLERANCE_SHARE
        centre = ((box["Min"]["X"] + box["Max"]["X"]) / 2, box["Min"]["Y"] - row_height / 2)
        return Target("media column labels", centre, TOLERANCE_SHARE * row_height)

    def media_highlighted_row(self):
        """Index of the highlighted media list row, or None."""
        panel = uevr.field_address(self.hud, "WIDGET_MediaPanel")
        highlighted = uevr.field(panel, "HighlightedMediaListItem")
        if not isinstance(highlighted, dict):
            return None
        media = self.media_list()
        for index in range(uevr.call(media, "GetChildrenCount")):
            if uevr.call(media, "GetChildAt", {"Index": index})["address"] == highlighted["address"]:
                return index
        return None

    def media_row_target(self, index):
        row = uevr.call(self.media_list(), "GetChildAt", {"Index": index})["address"]
        return _bounds_target(f"media row {index}", uevr.field_address(row, "MESH_BG_Input"))

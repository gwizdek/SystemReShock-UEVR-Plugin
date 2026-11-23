#pragma once

// Development helper: loads game assets that the running level does not use, so they can be tried
// live with the UEVR MCP tools. Those tools find only objects that are already in memory and
// cannot load an asset by path.
//
// To use it, add the asset's object path to kDevAssets in dev_assets.cpp, for example
// L"/Game/Art/Props/Groves/Chess_Board/Materials/M_Chess_Pieces.M_Chess_Pieces", build the plugin
// and hot-deploy it. The new plugin instance loads the list on its first level change, and the
// log shows "[plugin_utils][load_object] Loaded ..." for each asset. Keep the list empty in
// commits: a listed asset stays in memory for the whole session.
namespace DevAssets
{
// Loads each listed asset and roots it, so the garbage collector keeps it although nothing
// references it. Once per plugin load, on the game thread.
void load();
}

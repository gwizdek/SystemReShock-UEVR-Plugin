# BytecodeExporter

A command line tool that reads one `.uasset` and writes its Blueprint bytecode, variables,
components, widget tree and enums as pretty JSON. It has no window. It uses the `UAssetAPI` NuGet package (the same
library that UAssetGUI is built on), so the output format of the bytecode is the same as
UAssetGUI's "pretty bytecode" view.

## Build

From PowerShell at the repository root:

```powershell
dotnet build tools\BytecodeExporter\BytecodeExporter.csproj -c Release
```

The EXE lands in `tools\BytecodeExporter\bin\Release\net8.0\BytecodeExporter.exe`. The first build
downloads `UAssetAPI` from NuGet; nothing has to be copied by hand.

## Run

```powershell
tools\BytecodeExporter\bin\Release\net8.0\BytecodeExporter.exe <asset.uasset> [--out <dir>] [--engine 4.27] [--mappings <file.usmap>]
```

- The `.uexp` file must sit next to the `.uasset`. Cooked assets always have one.
- `--out` picks another output folder. Without it, the tool creates a folder named like the asset,
  next to the asset. For `...\Hacker\PAWN_Hacker_Simple.uasset` that is `...\Hacker\PAWN_Hacker_Simple\`.
- `--engine` defaults to `4.27`, the version System Shock uses. Any `UAssetAPI` version name works,
  written as `4.27` or `5.3`.
- `--mappings` loads a `.usmap` file. The System Shock pak does not need one.

Exit code 0 means success, 1 means the asset could not be read, 2 means bad arguments.

`scripts\export-bytecode.ps1 <name>` finds an asset by name under `dumps\assets\`, builds the
exporter when the EXE is missing, and runs it. The `/bytecode-exporter <name>` skill calls that
script.

## Output

| File | Content |
|---|---|
| `<FunctionName>.bytecode` | One file per function (and per any other struct export that carries script, such as the class itself). Holds the function flags, its parameters and locals with their pin types, and the `Script` array from `KismetSerializer`. The `Script` array is the same JSON that UAssetGUI shows under `ScriptBytecode`. |
| `variables.json` | Every variable of the `BlueprintGeneratedClass`: name, property type, pin type, property flags, replication settings, and the default value taken from the class default object. `InheritedDefaults` lists the values the default object sets on variables of a parent class, such as the `ItemName` of an option row. |
| `components.json` | The `SimpleConstructionScript` tree: each `SCS_Node` with its variable name, component class, parent attachment, the component template with all its properties, and its child nodes. `OtherComponents` lists component templates that are not in the tree: components inherited from the native parent class (outer is the default object), `NODE_Add*` templates added by the construction script, and anything whose class name ends in `Component`. |
| `widgets.json` | For a widget Blueprint: the `WidgetTree` as nested widgets, each with its class, its slot (class and layout, such as anchors, offsets, padding, row and column) and its own properties (brushes, fonts, text, visibility). Then the widget animations with their tracks and sections, and the `ComponentDelegateBinding` entries that connect a child widget's event to a function. |
| `enums.json` | Every enum in the package: entry names, values and the display names from `DisplayNameMap`. |
| `class.json` | The class header (super class, flags, interfaces, function map) and an index of every export in the package with its class, outer and `UAssetAPI` export kind. Use it to see what else the package holds, such as timelines, curves and delegate bindings. |

A function whose bytecode `KismetSerializer` cannot read still gets a file. Its `Script` value is
then an object with an `Error` key, and the error is printed to stderr.

Assets that are not Blueprints (textures, data tables, materials) produce only `class.json` and an
empty `components.json`. The tool does not fail on them. A user-defined enum asset produces `enums.json`.

Object references inside property values are written by `UAssetAPI` as a bare package index. The tool
adds an `Object` key next to each one with the resolved name: the full path for an import such as a
material, the export name for an object in the same package.

## Reading the output as text

The JSON is exact but long: one statement can take forty lines. Two Python scripts in this folder
print the same data in a short form. They need Python 3 and nothing else.

| Script | Input | Output |
|---|---|---|
| `bytecode_to_text.py` | export folders or `.bytecode` files | One block per function with its parameters and flags, then one line per statement: its offset and the statement as pseudo-code, for example `  695: this.CurrentEquippedWeapon.Activate(HackerPawn, CallFunc_Activate_Result)`. |
| `properties_to_text.py` | export folders | The component tree with each template's edited properties, the variables with their default values, and the inherited defaults, each as `name = value`. |

```powershell
python tools\BytecodeExporter\bytecode_to_text.py <export folder> [--out functions.txt]
python tools\BytecodeExporter\properties_to_text.py <export folder> [--out properties.txt]
```

Both scripts write to standard output, or with `--out` to a UTF-8 file.
`scripts\export-bytecode.ps1 <name> -Text` exports the asset and then writes `functions.txt` and
`properties.txt` into the output folder.

How to read the pseudo-code:

- `goto 358` and `if not (...) goto 358` jump to the statement with offset 358.
- `push_flow 830` and `pop_flow` are the Blueprint execution stack. `pop_flow` goes on at the offset
  that was pushed last. A sequence node or a branch inside a loop compiles to these.
- `this.X` is a variable of the object, `default.X` a class default, `frame.X` a variable on the
  persistent frame of the event graph.
- A call to a function with the function's own name is the call to the parent version (`Super`).
- An event such as `ReceiveTick` only stores its parameters and calls
  `ExecuteUbergraph_<Class>(<offset>)`. The code of the event starts at that offset in the
  `ExecuteUbergraph_` function.
- An instruction without a rule in the script prints as `{Kind {...json...}}`. Add a rule to
  `EXPRESSIONS` or `STATEMENTS` in `bytecode_to_text.py` when one shows up.

## Where the data comes from

- Functions are `FunctionExport` objects whose outer is the `BlueprintGeneratedClass` export (the
  `..._C` class). The cooked pak holds only that class; the editor-side `Blueprint` object is not
  cooked.
- Variables are the `LoadedProperties` of the class export. Default values are the matching entries
  in the `Default__..._C` export.
- Components are `SCS_Node` exports owned by the `SimpleConstructionScript` export. Each node points
  to a `..._GEN_VARIABLE` template export that holds the component's edited properties.
- Widgets are the exports owned by the `WidgetTree` export. The tree starts at its `RootWidget`; a panel
  lists its slot exports in `Slots`, and each slot points to its child widget in `Content`. A widget
  Blueprint that only changes functions of its parent, such as `OPTION_Gameplay_AutoReload`, has an
  empty tree; the game then uses the parent's tree at runtime.

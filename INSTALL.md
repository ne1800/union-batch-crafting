<a id="player"></a>

# Union Batch Crafting 0.0.78 for players

[English](INSTALL.md) · [Deutsch](INSTALL.de.md) · [Tested with](TESTED-WITH.md)

<a id="install"></a>

## Install

1. Install **Union 1.0m** for Gothic II: Night of the Raven. Close the game and the Workshop launcher. In Steam, open the game's **Properties → Installed Files → Browse**. The right folder contains `system/Gothic2.exe`.
2. Open `union-batch-crafting-player-0.0.78.zip`. Copy its `system/autorun/UnionBatchCraftingExtended.dll` into the matching folder in the game. Use the existing spelling of the autorun folder on Linux/Proton. The final path, relative to the game folder, is `system/autorun/UnionBatchCraftingExtended.dll`. If that DLL already exists, move it outside the game first and keep it for rollback. Keep the guides and licences wherever you like.
3. Start Gothic as usual, select the original game or Marcello L’Hiver DE 2.0.4, and start or load a game. At a supported station with a learned recipe, choose the recipe and quantity and confirm Craft. The DLL stays enabled on subsequent starts. Union loads it from the autorun directory.

For a first check, take two pieces of raw meat to a stove and select quantity 2.

<a id="configure"></a>

## Configure

Close Gothic. To override the defaults, edit `system/Gothic.INI` beside `Gothic2.exe`. Add this section once or edit its existing keys. Changes apply at the next start.

```ini
[UNIONBATCHCRAFTING]
Enabled=1
Language=auto
MenuStyle=gothic
TolerantScripts=1
StrictEngineCode=0
SharedHooks=0
```

`MenuStyle=gothic` is the default. The recipe menu uses the game's inventory frames and gold selection. The product shows the yield (+) and the ingredients show the cost (−) for the selected quantity. Small layouts give the product priority. The text balance stays available when a model is missing. Set `MenuStyle=classic` for the previous appearance. Unrecognized values are logged and use `gothic`.

`Enabled=0` turns the plugin off. Removing the key or setting it to 1 enables it. For the quantity menu, `auto` detects German game text and otherwise uses English. Choose `de` or `en` to force a language.

**Campaign scripts.** With `TolerantScripts=1` (default), selecting Marcello L’Hiver checks an unfamiliar script set recipe by recipe. If any recipes match, a notice gives their number. Quantity selection requires matching recipe and station functions, including their script text. The other recipes keep the original dialogue. If the script set cannot be read, every recipe uses the original dialogue. Station objects and animations must also match. Set `TolerantScripts=0` to require the exact tested script file.

**Other Union plugins.** The crafting menu uses its own window. With `StrictEngineCode=0` (default), it accepts recognized redirects from other plugins and checks that it owns the window before taking input. If another plugin occupies a required hook, the original dialogue stays available. Set `StrictEngineCode=1` to require the previously verified function versions. `SharedHooks=0` (default) keeps the existing strict hook path; if a foreign call patch is detected on `zCViewDialogChoice::AddChoice`, it is logged and only that dialogue observer is disabled so dialogue-based stations keep the original dialogue while the rest of the plugin keeps running. The experimental `SharedHooks=1` option routes that first dialogue observer through Union 1.0m's hook manager at runtime after verifying the expected Union 1.0m binary, and falls back to the strict path on any detected mismatch (unrecognized values are logged once and treated as `0`). Inventory operations retain their own checks. [Tested plugins and load orders](TESTED-WITH.md#union-plugins)

With zGamepad, press A or D-pad Right on a recipe to choose an amount. D-pad Left and Right change it by one. Press A to select Craft and A again to confirm, or B to go back. If a safety check blocks the recipe, A opens the original dialogue.

<a id="compatibility"></a>

## Supported editions and stations

The supported unmodded edition is German 2.6, using the loose `_work/Data/Scripts/_compiled/GOTHIC.DAT` shipped with Gothic II: Gold Classic on Steam (Workshop branch, build 9820952). Other script versions of Night of the Raven stay idle.

- **Night of the Raven without a campaign mod** – alchemy table (20 potion and specialty recipes, three tobacco blends), anvil (five regular and eight ore weapons), forge, frying pan and stove.
- **Marcello L’Hiver DE 2.0.4** – 98 recipe profiles across the stove, alchemy table, leather bench, saw, forge, anvil, bow bench, cooling tub and grindstone.

In Night of the Raven, the forge, frying pan and stove offer 1, a custom quantity or the maximum. Each piece plays its original animation. With zGamepad 1.0.0.1, the forge quantity menu also works with the D-pad and A. Cancelling in the quantity menu costs nothing. As in the original game, pressing Marvin F8 after reservation can cost one cold raw steel at the forge or one raw meat at the stove. A hard interruption of the stove animation can also consume the reserved meat.

The plugin checks engine compatibility and the script functions and symbols needed for each recipe. A mismatch leaves the original crafting selection available. A shared engine-layout mismatch can disable the entire plugin. For a loaded plugin, `system/autorun/UnionBatchCraftingExtended.log` contains the current run's diagnostics. The autorun folder must be writable to create the log. Earlier in-game results and the scope of this build's tests are listed in [Tested with](TESTED-WITH.md).

<a id="uninstall"></a>

## Uninstall

Close Gothic and the launcher. Delete the installed `system/autorun/UnionBatchCraftingExtended.dll` and its `UnionBatchCraftingExtended.log` if present. If you backed up an earlier DLL and want it back, restore it now. You can also remove the `[UNIONBATCHCRAFTING]` section from `Gothic.INI`, including its settings. Keep other INI sections, Union plugins and saves. Crafting changes inventory during play and persists if you save.

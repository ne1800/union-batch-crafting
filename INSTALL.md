<a id="player"></a>

# Union Batch Crafting 0.1.2 for players

[English](INSTALL.md) · [Deutsch](INSTALL.de.md) · [Tested with](TESTED-WITH.md)

<a id="install"></a>

## Install

**Steam Workshop.** Subscribe to [Union Batch Crafting](https://steamcommunity.com/sharedfiles/filedetails/?id=3847018907). Steam offers [Union](https://steamcommunity.com/sharedfiles/filedetails/?id=2787458679) as a required item. Enable Union and the addon in the Gothic Workshop launcher, select the original game or a supported campaign, and start. If you installed the DLL manually before, remove the loose `system/autorun/UnionBatchCraftingExtended.dll` first. The Workshop updates the addon by itself.

**Manual install.** Use these steps without the Workshop addon:

1. Install **Union 1.0m** for Gothic II: Night of the Raven. Close the game and the Workshop launcher. In Steam, open the game's **Properties → Installed Files → Browse**. The right folder contains `system/Gothic2.exe`.
2. Open `union-batch-crafting-player-0.1.2.zip`. Copy its `system/autorun/UnionBatchCraftingExtended.dll` into the matching folder in the game. Use the existing spelling of the autorun folder on Linux/Proton. The final path, relative to the game folder, is `system/autorun/UnionBatchCraftingExtended.dll`. If that DLL already exists, move it outside the game first and keep it for rollback. Keep the guides and licences wherever you like.
3. Start Gothic as usual, select the original game, Marcello L’Hiver DE 2.0.4 or L’Hiver Edition 1.3 (German, English, Russian or Polish), and start or load a game. At a supported station with a learned recipe, choose the recipe and quantity and confirm Craft. The DLL stays enabled on subsequent starts. Union loads it from the autorun directory.

For a first check, take two pieces of raw meat to a stove and select quantity 2. In the Polish Edition, try a learned potion recipe at the alchemy table instead.

<a id="verify"></a>

### Verify the player ZIP

If the release notes include a provenance check, run the following GitHub CLI command in your download folder before extracting the ZIP. Replace `<zip>` with the downloaded file name. A successful check confirms that this repository's workflow produced the file.

```sh
gh attestation verify <zip> --repo ne1800/union-batch-crafting
```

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

`Enabled=0` turns the plugin off. Removing the key or setting it to 1 enables it. With `Language=auto`, UBC checks several game messages for German, Polish or Russian. If the language is unclear, the menu appears in English. Set `Language=de`, `Language=pl`, `Language=ru` or `Language=en` in `Gothic.INI` to choose the menu language yourself. The Polish and Russian menu texts are machine translations. Corrections are welcome.

**Campaign scripts.** With `TolerantScripts=1` (default), the plugin checks unfamiliar scripts for each recipe group and its station. After an update to Marcello L’Hiver or L’Hiver Edition, verified recipes keep their profiles. Experimental generic mode can offer batches for changed recipes and stations. In Marcello, verified recipes stay available when Ikarus sets values during play. The plugin checks that the recipe callback is valid before crafting. Set `GenericMode=0` to turn off this fallback. If the scripts cannot be read, the original dialogue stays in control. Station objects and animations must also match. With `TolerantScripts=0`, an unfamiliar script set falls back to generic mode. Set `GenericMode=0` as well to require an exact match.

**Generic mode.** This is on by default in mods without a dedicated profile. It is experimental outside Legend of Ahssûn 1.2.0 DE. Set `GenericMode=0` to turn it off. Remove the key or set `GenericMode=1` to turn it back on. Please report problems with the mod version, station and recipe.

Select a recipe in the original dialogue. The first craft already counts towards the amount you choose. The plugin checks the inventory after each craft. Press Esc to stop after the current craft. If another plugin intercepts Esc, Gothic may open the main menu. When a recipe closes the dialogue, the plugin waits up to 30 seconds for the original craft and exit animation to finish. If the same recipe sometimes leaves the dialogue open, the plugin can continue there or return to the station after it closes.

In unfamiliar mods, the plugin skips recipes when it detects quest or journal effects, a pure money exchange or unclear costs or results. Changes to your character’s progress stop the batch. You can earn XP as long as each craft awards the same amount. A level increase still stops the batch. Completed crafts count even if the batch stops.

**Die Rückkehr 1.15 (Saebler’s Edition 1.6 DE).** We made arrows, mana essences and healing essences in batches, while cooling a blade, forging a sword (“Schwert”) and frying meat at the farmhouse stove each ran once without a quantity menu.

**Legend of Ahssûn 1.2.0 DE.** We tested 81 recipes in game. We used the diagnostic build for the improved rune axe, bandit hammer, both armour recipes at the anvil and all three mage robes.

For 2 bottles of apple schnapps, bring 4 flasks. For 10 tinctures from weak poison, bring 9 flasks. You get one back. In town, bring scissors for monk’s robes or heavy studded armour. Two +10 mana or +20 health upgrades leave the robe unequipped. A third +20 health upgrade puts it back on. The batch continues when the robe’s bonus wears off. Taking damage stops it. Bring one extra log to the workbench. Choosing 2 yields 200 or 800 arrows or bolts, 100 fire or obsidian arrows, or 50 explosive arrows.

Bring blank parchment to the writing desk. Choosing 2 makes 4 Dragon Transformation scrolls or 2 Open Locks scrolls. Both recipes leave your blank sheet intact. The temporary extra sheet does not raise your limit. For Light, use a Light scroll as the template and spend one sheet and one gold piece per copy. Fireball takes a matching scroll, circle 2 parchment and pitch. Rain of Fire takes a matching rune, circle 6 parchment, pitch and sulphuric acid. You keep the template.

If the plugin cannot verify the items in use or the next interaction, it leaves the original dialogue in control or stops the batch. Check your inventory before starting again. Other recipes and mods may behave differently. Known campaign profiles keep their usual menus.

**Other Union plugins.** The crafting menu uses its own window. With `StrictEngineCode=0` (default), it accepts recognized redirects from other plugins and checks that it owns the window before taking input. If another plugin occupies a required hook, the original dialogue stays available. Set `StrictEngineCode=1` to require the previously verified function versions. Inventory operations have their own checks.

**Shared dialogue hooks.** With the default `SharedHooks=0`, the plugin checks both calls that add lines to the original dialogue. If either call points elsewhere, dialogue-based stations keep the original menu for that session. The log records `hooks_strict_callsite_mismatch`. A hint at the affected dialogue suggests trying `SharedHooks=1`.

`SharedHooks=1` is an experimental opt-in. It shares the dialogue observer through Union's hook manager. It was tested only with Union 1.0m and up to three test observers. If Union calls `Game_Exit` on a different thread from the one that installed the shared hook, the hook stays active until the game process exits. Other Union versions fall back to the normal hook and its two call checks. Unrecognized values are logged once and use the default. [Tested plugins and load orders](TESTED-WITH.md#union-plugins)

With zGamepad, press A or D-pad Right on a recipe to choose an amount. D-pad Left and Right change it by one. Press A to select Craft and A again to confirm, or B to go back. If a safety check blocks the recipe, A opens the original dialogue.

<a id="compatibility"></a>

## Supported editions and stations

The supported unmodded edition is German 2.6, using the loose `_work/Data/Scripts/_compiled/GOTHIC.DAT` shipped with Gothic II: Gold Classic on Steam (Workshop branch, build 9820952). If UBC can read the Night of the Raven scripts but does not recognize the version, it uses experimental generic mode by default.

- **Night of the Raven without a campaign mod** – alchemy table (20 potion and specialty recipes, three tobacco blends), anvil (five regular and eight ore weapons), forge, frying pan and stove.
- **Marcello L’Hiver DE 2.0.4** – 98 recipe profiles across the stove, alchemy table, leather bench, saw, forge, anvil, bow bench, cooling tub and grindstone.
- **L’Hiver Edition 1.3 (German, English and Russian)** – 44 recipe profiles across the alchemy table (all six healing and mana potions, swampweed reefer, Green Novice and four flavoured tobaccos), saw, stove, campfire, frying pan, leather bench, cauldron, forge, bow bench and enchanting table. At the bow bench, choose arrows in the original dialogue. Select a bundle size of 25, 50 or 100 arrows and set how many bundles to make. At the enchanting table, choose whether to combine fragments or grind gems into dust. You need at least the first circle of magic. At the forge, choose steel or magic ore bars in the original dialogue first. Then set the quantity. After smelting, select Back before End so you can choose the category again next time. Other Edition recipes keep the original dialogue.
- **L’Hiver Edition 1.3 in Polish (`Lhiver_pl.ini`).** Choose quantities for 33 recipe profiles at the alchemy table, saw, cauldron, forge, bow bench and enchanting table. Frying meat and working hides keep the original Polish quantity choices. The standard, OWW and WOA variants use the same DLL. At the forge, choose “WRÓĆ” to leave the category and then “KONIEC” to finish.

In Night of the Raven, the forge, frying pan and stove offer 1, a custom quantity or the maximum. Each piece plays its original animation. With zGamepad 1.0.0.1, the forge quantity menu also works with the D-pad and A. Cancelling in the quantity menu costs nothing. As in the original game, pressing Marvin F8 after reservation can cost one cold raw steel at the forge or one raw meat at the stove. A hard interruption of the stove animation can also consume the reserved meat.

The plugin checks engine compatibility and the script functions and symbols needed for each recipe. A mismatch leaves the original crafting selection available. A shared engine-layout mismatch can disable the entire plugin. For a loaded plugin, `system/autorun/UnionBatchCraftingExtended.log` contains the current run's diagnostics. The autorun folder must be writable to create the log. Earlier in-game results and the scope of this build's tests are listed in [Tested with](TESTED-WITH.md).

<a id="uninstall"></a>

## Uninstall

Close Gothic and the launcher. Delete the installed `system/autorun/UnionBatchCraftingExtended.dll` and its `UnionBatchCraftingExtended.log` if present. If you backed up an earlier DLL and want it back, restore it now. You can also remove the `[UNIONBATCHCRAFTING]` section from `Gothic.INI`, including its settings. Keep other INI sections, Union plugins and saves. Crafting changes inventory during play and persists if you save.

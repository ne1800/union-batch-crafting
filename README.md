<a id="overview"></a>

# Union Batch Crafting

[English](README.md) · [Deutsch](README.de.md)

Choose a learned recipe at a crafting station and set how many to make. The menu shows what the order will use and what you will receive before you confirm. It supports Gothic II: Night of the Raven (German 2.6), Marcello L’Hiver DE 2.0.4 and L’Hiver Edition 1.3 (German, English, Russian and Polish). In mods without a dedicated profile, an experimental [generic mode](INSTALL.md#configure) lets you choose quantities.

![Gothic-style menu at the outdoor saw in the Valley of Mines. For five bundles, the three item pictures show +150 arrows, −5 wood and −5 raw steel.](docs/images/quantity-menu-en.webp)

Each bundle makes 30 arrows. Five bundles take the arrow count from 881 to 1,031. The saw returns to your inventory when you leave the station. The footer shows the keyboard controls. [See the same menu with zGamepad](docs/STATIONS.md#controls)

<a id="install"></a>

## Installation

**Steam Workshop.** Subscribe to [Union Batch Crafting](https://steamcommunity.com/sharedfiles/filedetails/?id=3847018907). Steam also offers Union as a required item. Enable both in the Gothic Workshop launcher and start the game.

**Manual install.** Install **Union 1.0m** and close the game. Download the player ZIP from the **GitHub releases** page. Copy its `system/autorun/UnionBatchCraftingExtended.dll` into the matching folder in your Gothic II installation. [Download the player ZIP](https://github.com/ne1800/union-batch-crafting/releases) · [Settings and removal](INSTALL.md)

<a id="features"></a>

## Features

- At the alchemy table, select **Recharge the Eye of Innos** and press Enter or A once. In Marcello L’Hiver you can also choose how many sharpening attempts to make at the grindstone. The game rolls each attempt separately.
- The recipe list uses Gothic’s inventory frames and highlights the selected recipe in gold. The product picture shows the yield (+n). When there is room, up to two ingredient pictures show their costs (−n). The text lists the full balance. For the classic layout, set `MenuStyle=classic` in `system/Gothic.INI`.
- At recipe stations, choose 1, 5, 10, maximum or a custom amount up to the material limit. Blocked recipes give a reason, such as “[equipped]” or “[missing ingredients]”.
- Use the keyboard or the game’s existing controller mapping. You can return to the original controls or cancel in the quantity menu without spending materials.
- With `Language=auto`, UBC checks several game messages so it can detect German, Polish and Russian even when a mod changes individual messages. If the language is unclear, the menu appears in English. Set `Language=de`, `Language=pl`, `Language=ru` or `Language=en` in `Gothic.INI` to choose the menu language yourself. The Polish and Russian menu texts are machine translations. Corrections are welcome.

[Station guide](docs/STATIONS.md) · [Controls](docs/STATIONS.md#controls) · [Add a language](docs/STATIONS.md#adding-a-language)

<a id="status"></a>

## Compatibility

<a id="campaigns"></a>

### Campaigns and script mods

- **Night of the Raven without a campaign mod.** The German 2.6 scripts from Gothic II: Gold Classic support the alchemy table (20 potion and specialty recipes plus three tobacco blends), the anvil (five regular and eight ore weapons), the forge, the frying pan and the stove. With zGamepad 1.0.0.1, the forge quantity menu also works with the D-pad and A. With unsupported script sets, the plugin stays idle.
- **Marcello L’Hiver DE 2.0.4.** There are 98 recipe profiles across nine stations. [Tested stations and quantities](docs/STATIONS.md#coverage)
- **L’Hiver Edition 1.3 (German, English and Russian).** Supports 44 recipe profiles across the alchemy table (all six healing and mana potions, swampweed reefer, Green Novice and four flavoured tobaccos), saw, stove, campfire, frying pan, leather bench, cauldron, forge, bow bench and enchanting table. At the bow bench, choose arrows in the original dialogue. Select a bundle size of 25, 50 or 100 arrows and set how many bundles to make. At the enchanting table, choose whether to combine fragments or grind gems into dust. You need at least the first circle of magic. At the forge, choose steel or magic ore bars in the original dialogue first. Bows, armour, runes and jewellery keep their original dialogues. [Edition stations and recipes](docs/STATIONS.md#lhiver-edition) · [Tobacco recipes](docs/STATIONS.md#tobacco)
- **L’Hiver Edition 1.3 in Polish (`Lhiver_pl.ini`).** Choose quantities for 33 recipe profiles at the alchemy table, saw, cauldron, forge, bow bench and enchanting table. Frying meat and working hides keep the original Polish quantity choices.

After an update to Marcello L’Hiver or L’Hiver Edition, verified recipes keep their profiles. Experimental generic mode can offer batches for changed recipes and stations. Set `GenericMode=0` to turn off this fallback.

**[Generic mode](INSTALL.md#configure).** Mods without a dedicated profile use it by default. Set `GenericMode=0` to turn it off. Esc stops after the current item. This mode is experimental outside Legend of Ahssûn 1.2.0 DE. Please report problems with the mod version, station and recipe.

**Legend of Ahssûn 1.2.0 DE.** The 81 tested recipes include apple schnapps, poison tinctures, heavy studded armour, explosive arrows, scrolls and runes. The second +20 health upgrade takes the monk’s robe off and the third puts it back on. [Recipes and batch sizes](docs/STATIONS.md#evidence)

**Other mods tested in generic mode.** In Die Rückkehr 1.15 (Saebler’s Edition 1.6 DE) we made arrows and potions. In Dirty Swamp 3.0.18 DE we fried two pieces of meat, brewed two mana essences and made two Light runes. At one rune table, losing focus stopped the batch after the first rune.

<a id="union-plugins"></a>

### Other Union plugins

The crafting menu opens its own window. With the default `StrictEngineCode=0`, it accepts recognized changes that other Union plugins make to Gothic’s menu functions. If another plugin already occupies a required hook, the original dialogue stays available.

The menu was tested with **zGamepad** and **zBugFixes**, with Screen Info loading before and after Union Batch Crafting. With zGamepad, a virtual controller navigated the menu and the gameplay hints returned after closing it. In Marcello L’Hiver DE 2.0.4, a player used UBC 0.1.2, zGamepad and a physical controller to complete one order for a single item and another for nine. [Tested builds and load orders](TESTED-WITH.md#union-plugins) · [Changelog](CHANGELOG.md#english)

<a id="build"></a>
<a id="ci"></a>
<a id="renovate"></a>
<a id="development"></a>

## Contributing

Report bugs and suggestions in GitHub issues. The contributor guide covers building from source, tests, pull requests, CI and dependency updates. [Open an issue](https://github.com/ne1800/union-batch-crafting/issues) · [Contributor guide](CONTRIBUTING.md)

<a id="license"></a>

## License

The project’s own code uses the [MIT licence](LICENSE). The [third-party notices](THIRD-PARTY-NOTICES) cover the Microsoft runtime linked into the DLL. The repository contains no game files, original scripts or saves.

The screenshots in `docs/images/` show scenes from Gothic II and the Marcello L’Hiver mod. That game content belongs to its rights holders and is not covered by the MIT licence.

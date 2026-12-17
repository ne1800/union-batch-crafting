<a id="guide"></a>

# Union Batch Crafting

[English](STATIONS.md) · [Deutsch](STATIONEN.md)

This guide covers the five supported stations in German Night of the Raven 2.6, the 98 recipe profiles across nine stations in Marcello L’Hiver DE 2.0.4 and the 44 recipe profiles across ten stations in L’Hiver Edition 1.3 (German, English and Russian). The Polish edition supports 33 profiles across six stations. At recipe stations you can check your materials, stock and output before you confirm.

<a id="install"></a>

## Player installation

Installing the player ZIP enables the plugin. To turn it off, set `Enabled=0` in `system/Gothic.INI`. [Install and uninstall the player ZIP](../INSTALL.md)

<a id="compatibility"></a>

## Tested with

These module fingerprints identify the Marcello L’Hiver DE 2.0.4 test setup with Union 1.0m.

| Module | SHA-256 |
| --- | --- |
| Union 1.0m · Shw32.dll | `78d9312f07ebdf978d301fde63841ddcbe265b59cb7c2753e01d2dbdc5742888` |
| zGamepad 1.0.0.1 · ZGAMEPAD.DLL | `081ba2e5db8f9454bf1a00cd7cce6d0443ebd5b258cd41f214fa53e91b11aaec` |
| zBugFixes.dll | `50c3dc669a451dc084c4691b6e6fb7a39838d40627629e59e884579873811963` |
| New Vob Locator · UNION_VOB_LOCATOR.DLL | `72fc040ffe3d9ee6995493d4e5879336bbccf2f2301f5daa4578ff8f31b234fc` |
| Screen Info · UNION_GOTHIC_SCREEN_INFO.DLL | `c311eb0e3ef2416f4ba6f9c7beed7d1e01692622cdaa97e0ee0120ee086fc236` |

The crafting menu and receipt use the plugin’s own window. With zGamepad and zBugFixes loaded, the grindstone menu opened with Screen Info both before and after Union Batch Crafting in the load order. In the virtual-controller test, the D-pad navigated the menu and the gameplay hints returned after closing it. [Tested versions and load orders](../TESTED-WITH.md#union-plugins)

Newer versions of zBugFixes, zParserExtender, zGamepad or the DX11 renderer can work with batch crafting. UBC checks the call targets it uses, including executable entry hooks and private trampolines. It logs known builds as `tested` and unfamiliar builds as `module_untested`. Unfamiliar builds have been tested in an isolated Windows host.

UBC checks the ingredients, the output and the hands used by the recipe. At the bow bench and for tobacco it also checks the packed quantities of those items. Gold, quest items and other unrelated stock may change during an order. At the forge, pan and stove, listed and packed output count toward the same total. UBC retries a temporarily unreadable balance on two later frames at these stations, the bow bench, the tobacco table and after the cooling predebit. A confirmed discrepancy or an unreadable balance after those retries displays a warning and locks quantity orders until a save is loaded.

<a id="controls"></a>

## Controls

With zGamepad, use the D-pad to browse recipes. Press A or Right to open the amount. Left and Right change it by one. Press A to move to Craft, then A again to confirm. B returns to the list and B from the list opens the original dialogue. For steps of five, select the −5 or +5 control with the D-pad and press A.

![The zGamepad footer reads “A next · B back · D-pad left/right ±1”. At the saw, two bundles add 60 bolts and use two wood and two raw steel.](images/controller-menu-en.webp)

On the keyboard, Up/Down selects a recipe, Enter opens the amount and Tab changes focus. Left/Right changes the amount by one. Enter confirms and Escape goes back. After you press Esc in the quantity selector, the amount is kept as long as the menu stays open, the same recipe stays selected and its recipe and stock data stay the same.

On a recipe blocked by a safety check, A or Enter opens the original dialogue for single crafting. If ingredients are missing, the recipe stays selected and the menu shows the shortage.

In Marcello L’Hiver, you can go straight from heating steel to forming blades. If Gothic lists two hot billets and keeps one packed, the forge offers three. The bow bench also counts split leather. With two pieces listed and four packed, six pieces count towards the recipe. Split sheepskins can be turned into leather. The saw distinguishes cold steel from packed hot steel. When several recipe ingredients have both listed and packed stock, UBC checks each supported stack before opening the amount menu. Equipped items retain their usual restriction.

At the grindstone, a learned recipe for a weapon you do not own shows a maximum of zero and the reason “[missing ingredients]”.

At the anvil and grindstone, a failed inventory check before unpacking leaves you in the original dialogue for that visit. If any station starts unpacking and UBC cannot verify the result, it locks quantity menus at all stations and repeats a warning on each visit. Quit without saving and load an earlier save. Loading a save or starting a new game clears this lock. Travelling to another area keeps it active.

The `>` arrow marks the active control. When you edit an amount, `[x]` marks the selected recipe in the list. Page Up adds five and Page Down subtracts five. An ingredient marked as held counts toward the amount used.

Blocked recipes show the reason in brackets, such as “[missing ingredients]” or “[no space]”. If you see “[equipped]”, unequip the ingredient first. The craft action shows the reason for the selected amount when known. While its availability is being checked, it shows “[locked]”.

<a id="night-of-the-raven"></a>

## Night of the Raven without a campaign mod

In German 2.6, the alchemy table offers 20 potion and specialty recipes and three tobacco blends. The anvil supports five regular and eight ore weapons. The forge, frying pan and stove offer one, a custom quantity or the maximum. Each piece plays its original animation.

At the forge with zGamepad 1.0.0.1, A opens the quantity menu. Use the D-pad to select the amount, then A to confirm or B to cancel. Movement controls resume when you leave the menu.

Cancelling in the quantity menu costs nothing. Once the animation has reserved an item, pressing F8 in Marvin mode can cost one cold raw steel at the forge or one raw meat at the stove. A hard interruption of the stove animation can also consume the reserved meat.

<a id="configuration"></a>

## Configuration and language selection

You can set the menu language and appearance in `system/Gothic.INI`.

```ini
[UNIONBATCHCRAFTING]
Enabled=1
Language=auto
MenuStyle=gothic
```

`MenuStyle=gothic` is the default. The recipe menu uses the game's inventory frames and gold selection. The product shows the yield (+) and the ingredients show the cost (−) for the selected quantity. Small layouts give the product priority. The text balance stays available when a model is missing. Set `MenuStyle=classic` for the previous appearance. Unrecognized values are logged and use `gothic`. Texture packs can replace `INV_BACK.TGA`, `INV_DESC.TGA`, `INV_SLOT.TGA`, `MENU_CHOICE_BACK.TGA`, `MENU_SLIDER_BACK.TGA` and `MENU_SLIDER_POS.TGA`, changing the border width and contrast.

With `Language=auto`, UBC checks several game messages so it can detect German, Polish and Russian even when a mod changes individual messages. At least three of the five messages must match the same language. If fewer match or the matches point to different languages, the menu appears in English. Set `Language=de`, `Language=pl`, `Language=ru` or `Language=en` in `Gothic.INI` to choose the menu language yourself. A blank or missing entry acts like `auto`. Unknown values select English. Original dialogues stay in the game's language. Use a game font that supports your chosen language. The Polish and Russian menu texts are machine translations. Corrections are welcome.

<a id="adding-a-language"></a>

## Adding a language

1. In the source repository, copy `include/ubc/text/locales/en.hpp` to a sibling file such as `fr.hpp`. Use a lowercase two-letter code and change the namespace in that copy to `locale_fr`.
2. Translate the text in `messages`, `items` and `recipes`. Preserve every key, the numerically sorted IDs, and the order and types of printf arguments. Save the source as UTF-8 and write the actual characters in the Unicode literals. Set `codepage` to the Windows codepage used by the game (1252 for German and English, 1250 for Polish, 1251 for Russian). The build converts each character to one game byte and rejects unrepresentable characters.
3. Run `mise run test:report-WRITES -- --apply`. CMake registers the file at configure time. The tests compare every table against the reference keys. After rebuilding for Windows and packaging the DLL, select the translation with `Language=fr`.
4. UBC compares the game bytes of five `PRINT_*` messages. For another language, add all five translations in `include/ubc/text/ui_language.hpp` and test them against the local game. Uncertain matches must fall back to English. Check the font, long names and keyboard and gamepad hints in the game.

<a id="coverage"></a>

## Marcello L’Hiver: quantities tested in the game

The quantity menu offers 1, 5, 10, maximum and custom steps up to the material limit. In-game orders through 0.0.65 cover all 98 of the 98 profiles across all nine stations: all three at the stove, all 23 at the alchemy table (with both spirit potion branches), all nine at the leather bench, all five at the saw, both at the forge, all 13 at the anvil, all 20 at the bow bench, the cooling tub profile and all 22 at the grindstone.

| Station (profiles) | Recipe families | Examples crafted in the game |
| --- | --- | --- |
| Stove (3) | Meat, molerat dish and mushroom stew | Meat ×7, molerat dish ×2, mushroom stew ×2 |
| Alchemy table (23) | Healing and mana potions, additional recipes including swampweed rolls, spirit potion, refined tobacco | Healing essence ×2, healing extract ×2, healing elixir ×7, mana essence/extract/elixir ×2, compound healing/mana potion ×2, Lou’s/sleep/fish booze ×2, permanent health/mana/dexterity/strength ×2, speed potion ×2, dragon egg potion ×2, simple roll ×1/2/MAX 15, Green Novice ×2, enriched spirit ×1 and ordinary spirit ×2, honey/swampweed/mushroom tobacco ×1/2/MAX 3 |
| Leather bench (9) | Leather from hides and skins | With two hides per order, sheep, lurker, boar and warg each yielded 2 leather, swampshark 4, shadowbeast 6 and troll 8. Earlier orders yielded 5 leather from 5 wolf skins and 12 from 2 black troll hides. |
| Saw (5) | Arrows and bolts, including special ammunition | 2 bundles each of ordinary arrows (60), fire arrows (20), magic arrows (20), bolts (60) and magic bolts (20) |
| Forge (2) | Heat raw steel, form hot blades | Raw steel ×2/5, hot blades ×6 |
| Anvil (13) | Ordinary and ore weapons | Ordinary sword ×1/2; fine sword, fine longsword, ruby blade, El Bastardo and all eight ore weapons (ore longsword through great ore dragon slayer) ×2 each |
| Bow bench (20) | Bow and crossbow upgrades | All 20 profiles: willow bow, composite bow, ash bow, longbow and light crossbow ×1; shortbow, fine bow, hunting bow, elm bow, beech bow, bone bow, oak bow, war bow, dragon bow, crossbow, fine crossbow, war crossbow, heavy crossbow and dragon hunter’s crossbow ×2; hunting crossbow at MAX 2. |
| Cooling tub (1) | Cool hot blades | ×2/1/MAX 3, including the last two stored blades together |
| Grindstone (22) | Grind weapons | All 22 profiles: rough sword ×1/2/5/MAX 3; fine sword, ruby blade and paladin’s two-hander ×1; paladin’s sword, all six blessed ore blades (1H/2H raw, blessed/order, Innos’ Wrath, Holy Executioner), rough two-hander, rough bastard sword, two-hander and all eight dragon hunter’s ore weapons (ore longsword through great ore dragon slayer) ×2 each. |

You can go straight to the anvil with hot raw steel stored partly in a stack and partly in Gothic’s packed inventory. The bow bench also uses packed ingredients with zBugFixes (tested in the game with the version listed above; unknown or newer versions take the same functional path, log `module_untested`, and have so far only been tested in the Windows host). If the stock cannot be verified, the original dialogue remains available.

The campfire also offers the original 1/5/10/all choices for ordinary meat. Choosing END before selecting a quantity preserves stock. The original can also offer mushroom ragout when the save meets its requirements. This dialogue is separate from the nine stations with a quantity menu.

**Untested profiles.** None. All 98 integrated profiles across all nine stations have been verified with in-game orders.

**Sharpening in Marcello L’Hiver.** Choose a rusty sword, two-hander, axe or cold blade at the grindstone. The maximum counts attempts. Each attempt can also consume a cold blade if you have one. Each attempt uses the original dialogue action, including its own roll and proficiency changes. Esc stops after the current attempt. The receipt counts successes and failures.

**Recharge the Eye of Innos.** In all three profiles, the alchemy table lists the action when the original dialogue offers it. Enter or A recharges once. Bring the discharged Eye, a dragon heart and a lab flask. The table can consume the flask. The game takes one heart in priority order (swamp, rock, fire, ice).

**Outside the quantity menu.** One rune per spell suffices. Rune upgrades spend learning points once and change learned abilities. Armour exchanges and water mage robes concern individual equipment pieces.

<a id="lhiver-edition"></a>

## L’Hiver Edition 1.3

L’Hiver Edition 1.3 (Steam Workshop 2807488408) in German (`Lhiver_de.ini`), English (`Lhiver_en.ini`) and Russian (`Lhiver.ini`) offers quantity selection for 44 recipe profiles across ten stations:

- **Alchemy table (12)** – all six healing and mana potion tiers, swampweed reefer, Green Novice and four flavoured tobaccos (honey, swampweed, mushroom and double apple).
- **Saw (1)** – cutting wooden logs into wood.
- **Stove, campfire and frying pan (1)** – frying raw meat (the stove keeps the original dialogue if a portion of raw meat is reserved differently).
- **Leather bench (10)** – making leather from hides and skins (sheep, wolf, hound, ice wolf, boar, warg, swampshark, shadowbeast, troll and black troll).
- **Cauldron (1)** – Snaf’s meatbug ragout after learning the recipe.
- **Forge (2)** – steel bars and magic ore bars.
- **Bow bench (3)** – bundles of 25, 50 or 100 arrows.
- **Enchanting table (14)** – combine fragments or grind a gem into dust. Both recipes work for amber, amethyst, topaz, ruby, emerald, sapphire and diamond.

**Polish Edition (`Lhiver_pl.ini`).** In the standard (`GOTHIC.DAT`), OWW (`GOTHIC_OWW.DAT`) and WOA (`GOTHIC_WOA.DAT`) variants, quantity selection covers 33 of the profiles above. The six stations are the alchemy table (12), saw (1), cauldron (1), forge (2), bow bench (3) and enchanting table (14). Frying meat and working hides use the Polish edition’s own quantity choices. At the bow bench, choose “Wytwarzanie strzał” to make arrows. At the forge, choose “WRÓĆ” to return to the categories and “KONIEC” to leave.

**At the bow bench**, choose arrows in the original dialogue. Select a bundle size you have learned, then set the number of bundles. Each bundle of 25 takes two pieces of wood and one steel bar. Bundles of 50 and 100 arrows cost twice and four times as much. Two bundles of 50 give you 100 arrows for eight pieces of wood and four steel bars.

**At the enchanting table**, you need at least the first circle of magic. Choose the category in the original dialogue. Three matching fragments make one gem. Grinding one gem yields one unit of dust. Max uses the available materials for the selected recipe. Press Esc or B once to return to the recipe list and again to return to the original dialogue at either station.

**At Carl’s forge**, choose “Melting Steel Ingots” or “Melting magic bars” in the original dialogue to open the quantity menu. Each bar takes two pieces of iron ore. A magic ore bar also takes one piece of magic ore. With six pieces of iron ore and two pieces of magic ore, you can make up to three steel bars or two magic ore bars.

Press Esc or B to go from the amount to the list. Press it again to return to the original choices of 1, 5 and 10. Select Back before End to leave the category. If you have an unfinished blade, the forge keeps its original dialogue. You still work on one blade at a time at the anvil, cooling trough and assembly bench. The grindstone keeps its original dialogue too.

Packed ingredients are unpacked automatically when entering a supported station. Other Edition recipes, including bows, armour, runes, jewellery and additional specialty or quest potions, remain available through the original dialogue.

<a id="tobacco"></a>

## Refined tobacco

**Marcello L’Hiver.** Choose honey, swampweed or mushroom tobacco at the alchemy table. Each portion costs one apple tobacco and one laboratory flask. One honey, swampweed or mushroom is sufficient for the entire order. Cancelling the mod menu before Craft preserves stock. Multiple portions require safe removal of the extra apple tobacco and flasks from storage. The three profiles passed the in-game comparison in 0.0.52. In the original dialogue, choosing BACK after opening the variety selector consumes one apple tobacco.

**L’Hiver Edition 1.3.** Honey, swampweed, mushroom and double apple tobacco each use one apple tobacco, one laboratory flask and one flavouring per portion. Three portions of honey tobacco use three units of honey. The quantity menu counts the flask already in the hero’s hand and unpacks packed stacks automatically; if unpacking is rejected, the original dialogue remains available.

<a id="cooling"></a>

## Cooling two hot blades

**To avoid the extra debit, cool one hot blade per tub visit.** Leave the tub and return for the second blade.

Form both blades at the forge. At the cooling tub, select the blade recipe, choose quantity 2 and confirm Craft. This works with exactly two hot blades in storage. The hot blade in the hand belongs to the station animation. During acceptance the hot stock fell from two to zero and the cold stock rose from six to eight. A quantity receipt appeared after normal station exit.

When exactly two hot blades are in storage and you select both, UBC checks the animation controller (AniCtrl) and takes one blade. Gothic then makes two cold blades and takes the second hot blade when the animation ends. If AniCtrl fails between the first debit and crafting, you can lose one hot blade and receive no cold blades. UBC blocks further orders when the stock is uncertain.

The tested modules were Union/Shw32 (`78d9312f…742888`) and zBugFixes (`50c3dc66…11963`). The plugin logs new module versions.

The 0.0.43 build also passed cooling at 2/1/maximum 3 and rough swords at 1/2/preset 5/maximum 3. If a grinding check fails, the log shows the check name and its expected and observed values.

<a id="recipes"></a>

## Recipes and quantities

After a verified order the receipt shows the output and updated stocks. Reopening the same station retains the recipe and resets quantity to one. Ammunition quantities count bundles. Three ordinary bundles make 90 arrows or bolts. Original work sequences and learning requirements apply.

The catalogue includes 13 additional alchemy recipes, five ordinary anvil weapons, eight ore weapons and both original spirit potion outputs. The learned branch determines the output. Changing branches discards an open order. Both potion stocks are checked afterwards. Crafting requires a match to the recipe's verified material and station conditions. Additional alchemy accounts for the reserved laboratory flask and every other required flask. When the anvil shows unclear stock for hot steel split between listed and packed stacks, open and close the regular inventory, then reopen the anvil. This made a two-sword order available in the tested save. The original selection is also available.

The bow bench supports 20 upgrades. “parts for” is the material limit. The menu checks the actual inventory path for the selected quantity before confirmation. Changing the quantity requires a new check. Craft stays locked until it passes. With zBugFixes and a packed inventory, Craft can stay locked even with enough parts. Opening and closing the regular inventory before using the bench enabled a two-shortbow order in the tested save. Equipped base weapons remain blocked until unequipped. The UI distinguishes minimum stock from consumption when the original requires different values. Two dragon hunter crossbows need at least 24 raw steel on hand but consume 20 steel and 24 leather.

<a id="evidence"></a>

## Test coverage and limits

In-game tests covered all 98 profiles in the [station table](#coverage). At the alchemy table, the tests confirmed the German recipe text and the reasons shown for blocked recipes. Crafting two portions of swamp tobacco consumed two apple tobaccos and two laboratory flasks. A player also completed orders with a physical controller and zGamepad 1.0.0.1 in Marcello L’Hiver DE. The log does not record which stations were used.

After an update to Marcello L’Hiver or L’Hiver Edition, verified recipes keep their profiles. Experimental generic mode can offer batches for changed recipes and stations. Set `GenericMode=0` to turn off this fallback. At a station with both kinds of recipes, press Esc or B in the recipe list to return to the original dialogue. Select the changed recipe there once. The first craft counts towards the total.

**Generic mode.** Mods without a dedicated profile use it by default. Set `GenericMode=0` to turn it off. Esc stops after the current item. This mode is experimental outside Legend of Ahssûn 1.2.0 DE. Please report problems with the mod version, station and recipe.

**Die Rückkehr 1.15 (Returning), Saebler’s Edition 1.6 DE.** At the saw, choosing 2 uses two pieces of raw steel to make 60 arrows. At the alchemy table, two mana or healing essences cost four fire nettles or four healing plants respectively, plus two meadow knotweeds. You get the flask back when you leave. Cooling a blade and forging a “Schwert” at the anvil each ran once without a quantity menu.

**Legend of Ahssûn 1.2.0 DE.** We tested 81 recipes in game. We used the diagnostic build for the improved rune axe, bandit hammer, both armour recipes at the anvil and all three mage robes. Choosing 2 runs the original recipe twice. For bundles, that gives you two full bundles.

| Station | Output for 2 orders |
| --- | --- |
| Writing desk, scroll as template | 2 scrolls of Light, Heal Light Wounds (circle 1), Fireball or Ice Lance (circle 2), or Ice Block (circle 3). You keep the matching scroll. Heal Light Wounds uses 2 sheets of circle 1 parchment and 2 healing plants. Ice Block uses 2 sheets of circle 3 parchment, 2 raw sapphires and 2 glacier quartz. |
| Writing desk, rune as template | 2 scrolls of Heal Heavy Wounds or Large Fire Storm (both circle 5), or Rain of Fire (circle 6). You keep the rune. Heal Heavy Wounds uses 2 sheets of circle 5 parchment and 2 healing roots. |
| Writing desk, no circle required | 4 Dragon Transformation scrolls or 2 Open Locks scrolls. Bring blank parchment. You keep the sheet. |
| Rune table | 2 Light, Fireball, Large Fireball, Ice Block, Summon Golem, Ice Wave, Rain of Fire, Destroy Undead or Army of Darkness runes. Bring 2 rune blanks and 2 matching scrolls. Fireball also takes 2 pitch, Summon Golem takes 2 stone golem hearts, and Ice Block and Ice Wave each take 2 glacier quartz and 2 aquamarines. You keep the sulphur required for Rain of Fire. |
| Rune table, Manasucht | For 2 runes, bring 2 rune blanks, 2 matching scrolls, 2 pitch, 2 sulphur and 2 fire roots. |
| Rune table, teleport | Choose “Das Geheimnis der Bibliothek!” under “Teleportrune erschaffen”. 2 rune blanks and 2 bottles of holy water give you 2 teleport runes. |
| Alchemy table | 2 healing essences, healing extracts, healing potions, mana essences or pure mana potions. Bring 2 flasks and 2 meadow knotweeds. For healing extracts add 4 healing herbs, for mana essences 4 fire nettles. The healing and mana potion recipes each take 6 matching essences. |
| Alchemy table, drinks | 2 flasks for 2 bottles of rice schnapps, grain schnapps, Fast Herring or Lou’s Hammer (both recipes). Rice schnapps also takes 2 bags of rice and 2 water. For 2 bottles of apple schnapps, bring 4 flasks, 12 apples and 2 water. |
| Alchemy table, tobacco | 2 Green Novices, 2 swampweed stalks or 2 portions of swamp tobacco (Krauttabak). Bring 2 flasks. For Krauttabak, the submenu also takes 2 portions of apple tobacco. The salt pouch for the plain stalks stays in your inventory. |
| Alchemy table, remedies and tinctures | 2 bottles of cough syrup from 2 honey, 2 water, 4 healing plants and 2 flasks. For 2 poison tinctures, use the single-dose recipe with 4 portions of lurker venom and 1 flask. For 10, use the five-dose recipe with 100 portions of weak poison and 9 flasks. Either way, you get 1 flask back when you leave. |
| Alchemy table, special potions and dyes | 2 speed potions, 2 Elixirs of Spirit, 2 mind-altering elixirs (Elixier der Geistveränderung) or 2 portions of red dye. Each batch uses 2 flasks. Speed potions also take 2 snapperweeds and 2 meadow knotweeds. If the special potions menu is still open, select “(zurück)” to reach the dye menu. |
| Workbench | 200 arrows, 200 bolts, 100 fire or obsidian arrows, or 50 explosive arrows for 11 logs each. The 200 bolts and 100 obsidian arrows each take 2 raw steel and 2 packs of feathers. Add 2 obsidian for the arrows. The 400-piece recipes yield 800 arrows or bolts for 41 logs, 8 raw steel and 8 packs of feathers. These totals include one log to start. |
| Anvil, axes and hammers | 2 bandit axes take 4 hot steel blanks and 2 reptile hides. For 2 improved rune axes, add 2 pieces of troll oak and 2 ore nuggets. For 2 bandit hammers, bring 8 hot steel blanks and 4 ore nuggets. |
| Anvil, armour | 2 light crawler plate armours take 16 crawler plates and 2 hot steel blanks. You get 2 cold blanks back. For 2 medium fighter armours, bring 2 hot steel blanks, 4 wolf skins, 2 hardened leather rolls, 2 brown leather rolls, 8 metal plates and 4 logs. |
| Anvil | 2 basic swords, 2 fine swords (Edles Schwert), 2 simple two-handers or 4 sickles. Each pair of swords takes 2 hot steel blanks. |
| Stove and cauldron | Roast 2 or 20 pieces of meat at the stove. Goose and venison yield 2 pieces each. At the cauldron, 2 servings of goulash (2 bacon), pumpkin soup, apple-pumpkin soup, apple pie, hearty meat broth or extra spicy fire stew. The broth takes 20 pieces of roast meat, 4 Blauflieder and 2 salt. |
| Tanning rack | 2 troll hides yield 2 pieces of extravagant leather. Wolf skins yield 2 or 20 pieces of thin leather. Bring one portion of molerat fat per hide. For 20 pieces, choose “10 Wolfsfelle gerben” for thin leather or “10 Schattenläuferfelle gerben” for thick leather. |
| Tailoring bench | 2 sets of light peasant clothing at the monastery. In town, bring scissors for 2 suits of light leather or heavy studded armour, or 2 monk’s robes. The robes take 2 pieces of thin leather and 8 cloth. |
| Tailoring bench, mage robes | As a novice or mage, bring scissors and choose “Roben schneidern” in town. For 2 white mage robes, use 2 pieces of extravagant leather, 14 cloth and 4 silk. For 2 heavy water mage robes, use the same leather and cloth with 8 silk. For 2 medium water mage robes, use 2 pieces of thick leather, 10 cloth and 2 silk. You keep the scissors. |
| Tailoring bench, +10 mana upgrade | 2 monk’s robes, 2 cloth and 2 magic crystals yield 2 magical monk’s robes. With or without a monk’s robe on, the first upgrade equipped the magical robe and the second took it off, just like two separate clicks. Equip it again to regain protection. |
| Tailoring bench, +20 health upgrade | 2 monk’s robes, 2 cloth and 2 strength crystals yield 2 upgraded robes. Whether or not you start with a monk’s robe on, the first upgrade equips it and the second removes it. Choose 3 with one more of each ingredient to finish with the upgraded robe on. |

[In-game test details](../TESTED-WITH.md) · [Changes by version](../CHANGELOG.md#english) · [Project overview](../README.md)

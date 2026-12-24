# Changelog

[English](#english) · [Deutsch](#deutsch)

## English

- **Unreleased** Recharge the Eye of Innos directly from the recipe list. In Marcello L’Hiver, choose the number of sharpening attempts at the grindstone and see how many succeeded or failed.

- **0.1.4** Loading a save while UBC is still checking a result no longer turns the quantity menu off until you restart the game. Interrupted orders at the cooling tub and alchemy table, orders cancelled before payment at the tobacco table, and orders refused before anything was used, no longer lock the menu or ask you to quit without saving. The saw shows later notices again after you dismiss a batch notice. In generic mode, UBC no longer repeats an order if leaving and re-entering a station could refund materials, and it checks quest changes and helper calls more strictly.

- **0.1.3** Generic mode now leaves entries in the original dialogue if the script contains invalid jump targets, function calls, symbol references or array indices.

- **0.1.2** Fixed a case where one recipe could trigger extra effects during a batch. UBC stops repeating a dialogue option if its action changes. If the game stops processing events, the quantity menu releases the controls. You can still take as long as you like to choose a quantity. UBC stays off if it cannot read the game scripts. The updated guides cover Die Rückkehr and [81 recipes tested in Legend of Ahssûn](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONS.md#evidence).

- **0.1.1** In mods without a dedicated profile, the log now correctly reports when you turn off generic mode with `GenericMode=0`. After Legend of Ahssûn, Die Rückkehr is the second mod where we tested generic mode in game.

- **0.1.0** Mods without a dedicated profile now use experimental generic mode by default. Craft one item, then choose a total that includes it. Press Esc to keep just that item or set `GenericMode=0` to turn the mode off. Quest effects, progress changes, pure money exchanges and unclear costs or results stop repeats. Fixed XP per item is allowed until you level up. After a L’Hiver update, verified recipes keep their profiles and changed stations can use generic mode. In Marcello, verified recipes now keep working in tolerant mode when Ikarus sets runtime values. UBC also checks recipe callbacks. See [78 recipes tested in Legend of Ahssûn](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONS.md#evidence).

- **0.0.99** In Legend of Ahssûn 1.2.0 DE, the “Vitaler Kern” robe upgrade (+20 health) now works at any batch size. Previously, the batch stopped after the first robe because losing the health bonus counted as damage. Taking damage still stops the batch. See the [60 tested recipes and their batch sizes](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONS.md#evidence).

- **0.0.98** In Legend of Ahssûn 1.2.0 DE, you can now craft in batches without editing `Gothic.INI`. Set `GenericMode=0` to turn it off. See the [33 tested recipes and their batch sizes](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONS.md#evidence). In other mods without a dedicated profile, generic mode remains optional (`GenericMode=1`).

- **0.0.97** In mods without a dedicated profile, experimental generic mode (`GenericMode=1`) now waits up to 30 seconds for long crafting animations to finish. If a recipe sometimes closes the dialogue, the batch can continue in the open dialogue or by returning to the station. The default remains `GenericMode=0`.

- **0.0.96** In Legend of Ahssûn, experimental generic mode (`GenericMode=1`) now lets you craft in batches at stations such as the town tailor’s bench. You can make several sets of light leather armour and keep your scissors. The [17 recipes tested so far](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONS.md#evidence) include higher-circle scrolls and runes, pure mana potions, fire arrows and sickles. The default remains `GenericMode=0`.

- **0.0.95** In Legend of Ahssûn, you can now craft light scrolls in batches at the writing desk with experimental generic mode enabled (`GenericMode=1`). The temporary sheet of paper the desk provides does not count towards the maximum. The default remains `GenericMode=0`.

- **0.0.94** With `Language=auto`, UBC now checks several game messages to detect the menu language more reliably in mods. In the German version of Legend of Ahssûn, the menu now appears in German. If the language is unclear, UBC uses English. The default remains `GenericMode=0`.

- **0.0.93** UBC menus are now available in Polish and Russian. With `Language=auto`, UBC detects German, Polish and Russian game text and falls back to English. To choose the menu language yourself, set `Language=de`, `Language=en`, `Language=pl` or `Language=ru` in `Gothic.INI`. The Polish and Russian menu texts are machine translations. Please send us corrections. The default remains `GenericMode=0`.

- **0.0.92** In the Polish version of L’Hiver Edition 1.3, you can now choose quantities for 33 recipe profiles. UBC menus default to English. Frying meat and working hides keep the original Polish quantity choices. The default remains `GenericMode=0`.

- **0.0.91** In L’Hiver Edition 1.3, the bow bench now lets you make multiple bundles of 25, 50 or 100 arrows. At the enchanting table, 14 recipes let you combine fragments into gems or grind gems into dust from the first circle of magic. Choose the category in the original dialogue, then select the recipe and quantity. Bows, jewellery, the armour bench and the rune table keep their original dialogues. The default remains `GenericMode=0`.

- **0.0.90** At Carl’s forge in L’Hiver Edition 1.3, choose steel or magic ore bars in the original dialogue, then set the quantity. The anvil, cooling trough, assembly bench and grindstone still work as before. We expanded the optional experimental mode and tested recipes at the cauldron, anvil, alchemy table, tanning rack, rune table, workbench and monastery tailoring bench in Legend of Ahssûn 1.2.0 DE. The writing desk keeps its original dialogue. Set `GenericMode=1` to try it. Esc stops the order after the current item. The default is `GenericMode=0`. Other recipes and mods may behave differently.

- **0.0.89** Added an optional, experimental generic mode. Set `GenericMode=1` under `[UNIONBATCHCRAFTING]` in `system/Gothic.INI` to repeat recognized recipes one item at a time. Esc stops the order after the current item. We tested pumpkin soup in the cooking dialogue and roast meat at the stove in Legend of Ahssûn 1.2.0 DE. During development we also forced this mode at the Marcello L’Hiver anvil and the alchemy tables in Night of the Raven and L’Hiver Edition 1.3 DE. Other mods and recipes may behave differently. The default `GenericMode=0` keeps existing behaviour unchanged.

- **0.0.88** Added support for English and Russian L’Hiver Edition 1.3 (Steam Workshop) across the same 25 recipe profiles as the German Edition. The Polish Edition remains unsupported and keeps its original dialogue.

- **0.0.87** Added support for German L’Hiver Edition 1.3 (Steam Workshop) at the alchemy table (all six healing and mana potions, swampweed reefer, Green Novice and four flavoured tobaccos), saw, stove, campfire, frying pan, leather bench and cauldron. Packed ingredients can be used directly after loading. Other Edition recipes, including the bow bench and smithing chain, remain available through the original dialogue.

- **0.0.86** In Marcello L’Hiver you can saw ammunition in batches even when UBC does not recognize the version of an installed Union plugin, provided its saw hook works. This includes Vob Locator, zBugFixes, Ext Stat and zTorchControl.

- **0.0.85** In Night of the Raven the anvil opens the quantity selector when you start smithing. The alchemy table and anvil can use packed or split ingredients. The forge, frying pan and stove count output already in your pack. In Marcello L’Hiver the grindstone reuses its preview while the selection and stock stay the same. UBC checks the functions it needs from unfamiliar versions of supported Union plugins. At the bow bench, when mixing tobacco and at animated stations, UBC retries a temporarily unreadable stock check up to twice. An interrupted bow or tobacco order with matching stock leaves the next order available.

- **0.0.84** The alchemy menu now stays open in busy places instead of falling back to the original dialogue.

- **0.0.83** At the alchemy table, the recipe menu can keep your selection when script data changes during a stock check. It rechecks the full recipe list once per opening.

- **0.0.82** The grindstone shows “[missing ingredients]” when a learned recipe requires a weapon you do not own. Recipe stations can check several split ingredient stacks in one visit. At the cooling tub, the hint introduced in 0.0.81 advises taking one hot blade per visit.

- **0.0.81** In Marcello L’Hiver you can form blades from split hot steel and upgrade bows using split leather without opening your inventory first. The leather bench also accepts split sheepskins. The saw can use split cold steel while hot steel is packed. The cooling tub also shows the advice to take one hot blade per visit more prominently.

- **0.0.80** The anvil and grindstone now pass debugger and stack exceptions on to Windows when unpacking inventory. The cooling guide explains when selecting both remaining hot blades can cost one blade and how to avoid the extra debit. In this version, if the forge shows a maximum of zero after heating, open and close the inventory before forming blades.

- **0.0.79** Shared dialogue hooks are an experimental opt-in (`SharedHooks=1`) for Union 1.0m. With the default `SharedHooks=0`, the plugin checks both dialogue call sites. If another plugin redirects either call, affected stations keep the original menu and show a hint.

- **0.0.78** The anvil and grindstone catch inventory unpacking faults. If the result is uncertain, a warning appears on station visits. Quantity orders unlock when a saved game or a new game finishes loading. Travelling between areas keeps the lock in place.

- **0.0.77** In Marcello L’Hiver, you can now make swords from a split hot steel stack and upgrade bows with packed ingredients when using the tested zBugFixes version. You can go straight to either station.

- **0.0.76** With zGamepad 1.0.0.1, the Night of the Raven forge can heat multiple pieces of raw steel. Cancelling leaves the inventory intact. The progress display now accepts the game screen between pieces.

- **0.0.75** The quantity menu now works with repeated shield slots in L’Hiver saves. It explains blocked recipes, offers original crafting when a safety check fails, and shows controller buttons with zGamepad. Changing the selection during an alchemy preview rebuild keeps the menu open. The saw counts bundles.

- **0.0.74** The recipe menu now uses Gothic’s inventory frames and gold selection. Item pictures show the product yield and ingredient costs for the chosen quantity. Set `MenuStyle=classic` in `Gothic.INI` to use the previous appearance. Marcello L’Hiver prepares alchemy recipes across frames and checks stock and hands again when you confirm. On the same save at 2560 × 1440, opening alchemy took 13 ms, down from 271 ms in 0.0.73. Confirming two swamp tobaccos took 16 ms, down from 651 ms. Sharpening two rough two-handers took 10 ms to confirm, down from 1,781 ms.

- **0.0.73** The grindstone can refresh its recipe and quantity previews faster. The supported zGamepad version is identified before the crafting menu opens. If Gothic delays releasing the menu controls, the plugin retries on subsequent frames.

- **0.0.72** The crafting menu now uses its own window and input handler. Other plugins can change Gothic’s menu functions without blocking quantity selection at those functions. The recipe list, quantity and stock preview, key hints, font and dark background keep their familiar layout. With the tested zGamepad version, opening the crafting menu hides gameplay hints and switches the D-pad to menu navigation. Losing focus immediately closes the recipe selection and returns you to the station dialogue.

- **0.0.71** The crafting menu now recognizes redirects from other plugins even when their load addresses change. It checks the menu window and input owner before taking over a station. The player log identifies the affected instruction and target module. Set `StrictEngineCode=1` in Gothic.INI to use the previous strict profile. Inventory operations retain their existing checks.

- **0.0.70** If Marcello L’Hiver is selected with an untested script file, the plugin now checks each recipe on its own (`TolerantScripts=1`, default). A notice at the start shows how many of the 98 recipes match. Matching recipes offer quantity selection, and changed ones keep the original dialogue. `TolerantScripts=0` in `Gothic.INI` keeps batch crafting limited to the exactly tested `GOTHIC.DAT`. The grindstone menu bundles its protected memory reads, so the first calculation after loading takes about 30 ms instead of up to 50 ms.

- **0.0.69** In Marcello L’Hiver, the grindstone now offers the available quantity of rough swords directly after loading a save, including swords still packed in a large inventory. The preview reads long inventories in chunks and logs identical consecutive rejections once.

- **0.0.68** The player DLL now supports German Gothic II: Night of the Raven 2.6 from Steam alongside Marcello L’Hiver DE 2.0.4. Choose quantities for 23 alchemy recipes, 13 anvil weapons, heating steel and roasting meat at the pan or stove. Each piece at the forge, pan and stove uses its original animation. A hard interruption after reservation can cost one raw meat at the stove, and Marvin F8 can cost one cold steel at the forge, as in the original game. Selecting Marcello L’Hiver with an unsupported script version still shows the compatibility notice. With other campaigns, unknown script files leave the plugin idle. The Workshop addon requires Union. Marcello is optional.

- **0.0.67** The plugin checks the compiled scripts loaded by the game. In other campaigns with different scripts, it leaves crafting to the game without showing a notice or installing hooks. Selecting Marcello L’Hiver with an unsupported script version still shows the compatibility notice. The new Steam Workshop package contains the player DLL and licence notices. The README clarifies the licence for the game and mod content shown in the screenshots.

- **0.0.66** The grindstone preview now refreshes once when you open the menu and once per recipe, quantity or inventory change. A brief hitch of about 50 ms remains. In 0.0.65, opening the menu could cause repeated pauses, and a refresh could take a quarter of a second. If an ingredient is equipped, the recipe now shows `[equipped]` and asks you to unequip it first.

- **0.0.65** At the grindstone and other stations, the quantity menu reuses the preview while its values stay the same to reduce stutter. The grindstone can still stutter several times as the menu opens. Changing the quantity or recipe can cause a single pause of about a quarter of a second. Each time the menu opens, the plugin checks the game's menu functions. It recognizes the variant seen in the L’Hiver Workshop setup. If the check fails, you can still use the station's original controls.

- **0.0.64** Clearer detail lines explain returned tools, held items, zero-quantity previews, unknown stock counts, honing skill progress and bow material limits. If the menu window is rejected, no text is drawn to it and the original station controls remain usable.

- **0.0.63** A translucent black background makes the recipe list and quantity details easier to read. If the drawing code is unrecognized, the menu uses its text-only layout and logs the reason.

- **0.0.62** The quantity menu keeps one focus arrow. On wide screens, more recipes fit on a page, and `[x]` identifies the selected recipe while you adjust its quantity. The preview shows starting stock, output and final stock. The footer lists the keys for the active control.

- **0.0.61** Wrapped recipe names align with the text above them. Each recipe has the same spacing before the next entry.

- **0.0.60** Blocked recipes show the reason in the list. The craft action also shows a specific reason for the selected amount. An unknown sharpening recipe now fails the diagnostic check safely.

- **0.0.59** German menus, recipe names and item names now use umlauts and ß. The German quantity menu displayed “2 / 6 Durchgänge” with the expected Windows-1252 bytes while crafting two swamp tobaccos.

- **0.0.58** packages the in-game results with the byte-identical 0.0.57 player DLL.

- **0.0.57** splits the native crafting code into separate modules. The player and one-run test packages have been rebuilt. The player installation and an order of two swamp tobaccos passed the combined in-game test.

- **0.0.56** adds the permanent player ZIP, INI switch, scoped compatibility checks and bilingual install and removal instructions. The player installation awaits an in-game test.

- **0.0.55** documents tested recipes, quantities, module versions and removal of the one-run installation.
- **0.0.53–0.0.54** added automatic German menu text with English fallback, manual language selection, and bilingual guides.
- **0.0.52** accounts for apple tobacco and laboratory flasks when crafting refined tobacco.
- **0.0.51** added 20 bow and crossbow upgrade profiles.
- **0.0.45** verified the campfire's original meat quantities and cancellation.
- **0.0.43–0.0.44** enabled cooling the last two stored hot blades together and added diagnostics for rejected grinding orders.
- **0.0.30–0.0.35** measured and bounded the grinding preview. Rough swords passed the in-game comparison at 1, 2, 5 and maximum 3 in 0.0.35.

## Deutsch

- **Unreleased** Lade das Auge Innos direkt aus der Rezeptliste auf. In Marcello L’Hiver kannst du am Schleifstein die Anzahl der Schärfversuche wählen. Die Quittung zeigt Erfolge und Fehlschläge.

- **0.1.4** Lädst du einen Spielstand, während UBC noch ein Ergebnis prüft, bleibt die Mengenwahl nicht mehr bis zum Neustart aus. Unterbrochene Aufträge am Kühlfass und am Alchemietisch, vor der Bezahlung abgebrochene Tabakaufträge sowie Aufträge, die abgelehnt werden, bevor etwas verbraucht wurde, sperren das Menü nicht mehr und fordern nicht mehr zum Beenden ohne Speichern auf. Die Säge zeigt nach einem verworfenen Serienhinweis wieder spätere Hinweise. Im generischen Modus wiederholt UBC keinen Auftrag mehr, wenn Verlassen und erneutes Betreten einer Station Material zurückgeben könnte, und prüft Queständerungen und Hilfsaufrufe strenger.

- **0.1.3** Der generische Modus lässt Einträge jetzt im Originaldialog, wenn das Skript ungültige Sprungziele, Funktionsaufrufe, Symbolverweise oder Arrayindizes enthält.

- **0.1.2** UBC verhindert jetzt zusätzliche Effekte, die ein Rezept während einer Serie auslösen konnte. UBC wiederholt eine Dialogzeile nur, solange sie dieselbe Aktion ausführt. Verarbeitet das Spiel keine Ereignisse mehr, gibt die Mengenwahl die Steuerung wieder frei. Für die Auswahl selbst hast du weiterhin beliebig viel Zeit. Bei unlesbaren Spielskripten bleibt UBC aus. Die aktualisierten Anleitungen beschreiben „Die Rückkehr“ und [81 geprüfte Rezepte in Legend of Ahssûn](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONEN.md#evidence).

- **0.1.1** In Mods ohne eigenes Profil zeigt das Log jetzt den richtigen Grund an, wenn du den generischen Modus mit `GenericMode=0` ausschaltest. „Die Rückkehr“ ist nach Legend of Ahssûn die zweite Mod, in der wir diesen Modus im Spiel geprüft haben.

- **0.1.0** In Mods ohne eigenes Profil ist der experimentelle generische Modus jetzt standardmäßig an. Stelle ein Stück her und wähle dann die Gesamtmenge einschließlich dieses Stücks. Mit Esc bleibt es beim ersten Stück. Mit `GenericMode=0` schaltest du den Modus aus. Questwirkungen, Fortschrittsänderungen, reiner Geldtausch und unklare Kosten oder Erträge stoppen die Serie. Gleiche XP pro Stück sind bis zum Stufenaufstieg erlaubt. Nach einem L’Hiver-Update behalten geprüfte Rezepte ihr Profil. An geänderten Stationen kann der generische Modus übernehmen. In Marcello bleiben geprüfte Rezepte im toleranten Modus nutzbar, wenn Ikarus zur Laufzeit Werte setzt. UBC prüft auch die Rezept-Callbacks. Hier findest du [78 geprüfte Rezepte in Legend of Ahssûn](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONEN.md#evidence).

- **0.0.99** In Legend of Ahssûn 1.2.0 DE funktioniert die Robenaufwertung „Vitaler Kern“ (+20 Leben) jetzt für jede gewählte Menge. Bisher stoppte die Serie nach der ersten Robe, weil der Wegfall des Lebensbonus als Schaden zählte. Echter Schaden stoppt die Serie weiterhin. Die [Liste der 60 geprüften Rezepte](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONEN.md#evidence) zeigt auch die Mengen pro Serie.

- **0.0.98** In Legend of Ahssûn 1.2.0 DE kannst du jetzt ohne Änderung an der `Gothic.INI` in Serie fertigen. Mit `GenericMode=0` schaltest du die Serienherstellung aus. Die [Liste der 33 geprüften Rezepte](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONEN.md#evidence) zeigt auch die Mengen pro Serie. In anderen Mods ohne eigenes Profil bleibt der generische Modus optional (`GenericMode=1`).

- **0.0.97** In Mods ohne eigenes Profil wartet der experimentelle generische Modus (`GenericMode=1`) bei langen Herstellungsanimationen jetzt bis zu 30 Sekunden auf deren Ende. Schließt ein Rezept den Dialog nur manchmal, kann die Serie im offenen Dialog oder nach der Rückkehr zur Station weiterlaufen. Die Voreinstellung bleibt `GenericMode=0`.

- **0.0.96** Im experimentellen generischen Modus (`GenericMode=1`) kannst du in Legend of Ahssûn jetzt auch an Stationen wie der Stadtschneiderei in Serie fertigen. Du kannst mehrere leichte Lederrüstungen herstellen und behältst die Schere. Zu den [17 bisher geprüften Rezepten](https://github.com/ne1800/union-batch-crafting/blob/main/docs/STATIONEN.md#evidence) gehören Schriftrollen und Runen höherer Kreise, Manatränke, Feuerpfeile und Sicheln. Die Voreinstellung bleibt `GenericMode=0`.

- **0.0.95** Im experimentellen generischen Modus (`GenericMode=1`) kannst du in Legend of Ahssûn jetzt Lichtschriftrollen am Schreibpult in Serie herstellen. Das Blatt, das du beim Hinsetzen vorübergehend erhältst, zählt bei der Höchstmenge nicht mit. Die Voreinstellung bleibt `GenericMode=0`.

- **0.0.94** Mit `Language=auto` prüft UBC jetzt mehrere Spieltexte und erkennt so die Menüsprache in Mods zuverlässiger. In der deutschen Fassung von Legend of Ahssûn erscheint das Menü jetzt auf Deutsch. Bei Unsicherheit verwendet UBC Englisch. Die Voreinstellung bleibt `GenericMode=0`.

- **0.0.93** Die UBC-Menüs gibt es jetzt auch auf Polnisch und Russisch. Mit `Language=auto` erkennt UBC deutsche, polnische und russische Spieltexte. Sonst erscheinen die Menüs auf Englisch. Mit `Language=de`, `Language=en`, `Language=pl` oder `Language=ru` in der `Gothic.INI` wählst du die Menüsprache selbst. Die polnischen und russischen Texte wurden maschinell übersetzt. Bitte schick uns Korrekturen. Die Voreinstellung bleibt `GenericMode=0`.

- **0.0.92** In der polnischen L’Hiver Edition 1.3 kannst du jetzt für 33 Rezeptprofile die Menge wählen. UBC zeigt die Menüs standardmäßig auf Englisch an. Beim Braten von Fleisch und an der Lederbank bleibt die polnische Mengenauswahl erhalten. Die Voreinstellung bleibt `GenericMode=0`.

- **0.0.91** In der L’Hiver Edition 1.3 kannst du an der Bogenbank mehrere Bündel zu je 25, 50 oder 100 Pfeilen herstellen. Am Verzauberungstisch stehen dir ab dem ersten Magiekreis 14 Rezepte zur Verfügung, um Splitter zu Edelsteinen zu verbinden oder Edelsteine zu Staub zu zermahlen. Wähle zuerst die Kategorie im Originaldialog, dann das Rezept und die Menge. Bögen, Schmuck, Rüstungsbank und Runentisch bleiben im Originaldialog. Standard bleibt `GenericMode=0`.

- **0.0.90** An Carls Esse in der L’Hiver Edition 1.3 wählst du zuerst Stahl- oder Erzbarren im Originaldialog und dann die Menge. Amboss, Kühlbecken, Montagebank und Schleifstein funktionieren wie bisher. Wir haben den optionalen experimentellen Modus erweitert und in Legend of Ahssûn 1.2.0 DE Rezepte am Kochtopf, am Amboss, am Alchemietisch, beim Gerben, am Runentisch, an der Werkbank und in der Klosterschneiderei geprüft. Das Schreibpult bleibt im Originaldialog. Mit `GenericMode=1` aktivierst du den Modus. Esc stoppt den Auftrag nach dem laufenden Stück. Standard ist `GenericMode=0`. Andere Rezepte und Mods können sich anders verhalten.

- **0.0.89** Der neue generische Modus ist optional und experimentell. Mit `GenericMode=1` im Abschnitt `[UNIONBATCHCRAFTING]` der `system/Gothic.INI` wiederholt das Plugin erkannte Rezepte Stück für Stück. Esc stoppt den Auftrag nach dem laufenden Stück. In Legend of Ahssûn 1.2.0 DE haben wir Kürbissuppe im Kochdialog und gebratenes Fleisch am Herd geprüft. Während der Entwicklung haben wir den Modus auch am Amboss in Marcello L’Hiver und an den Alchemietischen in Die Nacht des Raben und L’Hiver Edition 1.3 DE erzwungen. Andere Mods und Rezepte können sich anders verhalten. Mit dem Standardwert `GenericMode=0` bleibt das bisherige Verhalten unverändert.

- **0.0.88** Neu: L’Hiver Edition 1.3 (Steam Workshop) wird jetzt auch auf Englisch und Russisch mit denselben 25 Rezeptprofilen unterstützt wie die deutsche Fassung. Die polnische Ausgabe bleibt nicht unterstützt und nutzt den Originaldialog.

- **0.0.87** Neu: Unterstützung für die deutsche L’Hiver Edition 1.3 (Steam Workshop) an Alchemietisch (alle sechs Heil- und Manatränke, Sumpfkrautstängel, Grüner Novize und vier aromatisierte Tabaksorten), Säge, Herd, Lagerfeuer, Pfanne, Lederbank und Kochkessel. Gepackte Zutaten lassen sich direkt nach dem Laden verwenden. Andere Rezepte der Edition, darunter Bogenbank und Schmiedekette, bleiben über den Originaldialog erreichbar.

- **0.0.86** In Marcello L’Hiver kannst du an der Säge auch dann mehrere Bündel Munition herstellen, wenn UBC die Version eines installierten Union-Plugins nicht kennt. Das gilt etwa für Vob Locator, zBugFixes, Ext Stat und zTorchControl, sofern ihre Anbindung an die Säge funktioniert.

- **0.0.85** In Die Nacht des Raben öffnet der Amboss beim Schmieden die Mengenwahl. Alchemietisch und Amboss können gepackte und aufgeteilte Zutaten verwenden. Esse, Pfanne und Herd zählen bereits gepackte Exemplare des Ergebnisses mit. In Marcello L’Hiver verwendet der Schleifstein die Vorschau weiter, solange Auswahl und Bestand gleich bleiben. Bei unbekannten Versionen unterstützter Union-Plugins prüft UBC die benötigten Funktionen. An der Bogenbank, beim Tabakmischen und an Animationsstationen liest UBC einen vorübergehend unlesbaren Bestand noch bis zu zweimal nach. Nach einem unterbrochenen Bogen- oder Tabakauftrag mit passender Bilanz bleibt der nächste Auftrag möglich.

- **0.0.84** Das Alchemiemenü bleibt auch an belebten Orten offen und fällt dort nicht mehr zum Originaldialog zurück.

- **0.0.83** Am Alchemietisch kann die Rezeptauswahl offen bleiben, wenn sich während der Bestandsprüfung Skriptdaten ändern. Das Menü prüft die vollständige Rezeptliste dafür einmal pro Öffnung neu.

- **0.0.82** Am Schleifstein erscheint „[Zutaten fehlen]“, wenn du die Waffe für ein gelerntes Rezept nicht besitzt. Rezeptstationen können mehrere geteilte Zutatenstapel in einem Besuch prüfen. An der Kühlwanne empfiehlt der seit 0.0.81 besser sichtbare Hinweis eine heiße Klinge pro Wannenbesuch.

- **0.0.81** In Marcello L’Hiver kannst du Klingen aus geteiltem heißem Rohstahl formen und Bögen mit geteiltem Leder verbessern, ohne vorher das Inventar zu öffnen. Die Lederbank verarbeitet auch geteilte Schafsfelle. Die Säge kann geteilten kalten Rohstahl verwenden, wenn heißer Rohstahl im Packbestand liegt. An der Kühlwanne ist der Hinweis „eine heiße Klinge pro Besuch“ besser sichtbar.

- **0.0.80** Amboss und Schleifstein reichen Debug- und Stapelausnahmen beim Entpacken des Inventars an Windows weiter. Die Stationsanleitung erklärt, wann beim Kühlen der letzten zwei heißen Klingen eine verloren gehen kann und wie du den Vorentzug vermeidest. Zeigt die Esse in dieser Version nach dem Erhitzen Maximum null, öffne und schließe vor dem Formen einmal das Inventar.

- **0.0.79** Geteilte Dialog-Hooks sind mit Union 1.0m als experimentelles Opt-in verfügbar (`SharedHooks=1`). Mit dem Standardwert `SharedHooks=0` prüft das Plugin beide Dialog-Aufrufstellen. Leitet ein anderes Plugin einen der Aufrufe um, behalten betroffene Stationen das Originalmenü und zeigen einen Hinweis.

- **0.0.78** Amboss und Schleifstein fangen Fehler beim Entpacken des Inventars ab. Bleibt der Bestand unklar, erscheint bei Stationsbesuchen ein Warnhinweis. Mengenaufträge sind wieder möglich, sobald ein Spielstand oder ein neues Spiel vollständig geladen ist. Bei einem Gebietswechsel bleibt die Sperre bestehen.

- **0.0.77** In Marcello L’Hiver kannst du Schwerter aus einem geteilten Stapel glühenden Rohstahls schmieden und mit der geprüften zBugFixes-Version Bögen aus gepackten Zutaten verbessern. Du kannst direkt zur jeweiligen Station gehen.

- **0.0.76** In „Die Nacht des Raben“ kannst du an der Esse mit zGamepad 1.0.0.1 mehrere Stücke Rohstahl erhitzen. Ein Abbruch erhält das Inventar. Die Fortschrittsanzeige zwischen den Stücken erkennt jetzt den Spielbildschirm.

- **0.0.75** Das Mengenmenü funktioniert auch mit mehrfachen Schildplätzen in L’Hiver-Spielständen. Es erklärt gesperrte Rezepte, bietet bei fehlgeschlagenen Prüfungen die Originalherstellung an und zeigt mit zGamepad die Controllertasten. Ein Auswahlwechsel beim Neuaufbau der Alchemievorschau lässt das Menü offen. Die Säge zählt Bündel.

- **0.0.74** Das Rezeptmenü verwendet jetzt Gothics Inventarrahmen und goldene Auswahl. Bei den Gegenstandsbildern stehen Ertrag und Verbrauch für die gewählte Menge. Mit `MenuStyle=classic` in der `Gothic.INI` lässt sich die bisherige Darstellung wählen. In Marcello L’Hiver bereitet der Alchemietisch die Rezepte über mehrere Frames vor. Beim Bestätigen prüft das Menü Bestand und Hände erneut. Im selben Spielstand bei 2560 × 1440 sank die Öffnungszeit am Alchemietisch gegenüber 0.0.73 von 271 auf 13 ms. Zwei Sumpftabake zu bestätigen dauerte 16 statt 651 ms, das Schärfen zweier grober Zweihänder 10 statt 1.781 ms.

- **0.0.73** Der Schleifstein kann die Rezept- und Mengenvorschau schneller aktualisieren. Die unterstützte zGamepad-Version wird vor dem Öffnen des Herstellungsmenüs erkannt. Verzögert Gothic die Freigabe der Spielsteuerung, wiederholt das Plugin den Abbau in späteren Frames.

- **0.0.72** Das Herstellungsmenü verwendet ein eigenes Fenster und verarbeitet seine Eingaben selbst. Dadurch verträgt sich die Mengenwahl besser mit Plugins, die Gothics Menüs verändern. Rezeptliste, Menge und Bilanz, Tastenhilfe, Schrift und dunkler Hintergrund behalten ihre vertraute Anordnung. Mit der getesteten zGamepad-Version verschwinden beim Öffnen die Spielhinweise, und das Steuerkreuz bedient das Menü. Verliert das Spielfenster den Fokus, schließt die Rezeptauswahl sofort und gibt den Stationsdialog wieder frei.

- **0.0.71** Das Herstellungsmenü erkennt Weiterleitungen anderer Plugins auch dann, wenn sich deren Ladeadresse ändert. Vor der Übernahme einer Station prüft es das Menüfenster und den Eingabebesitzer. Im Spielerlog stehen die betroffene Stelle und das Zielmodul. Mit `StrictEngineCode=1` in der Gothic.INI gilt das bisherige strenge Profil. Für Inventareingriffe gelten weiterhin die bisherigen Prüfungen.

- **0.0.70** Ist Marcello L’Hiver mit einer ungetesteten Skriptdatei gewählt, prüft das Plugin jetzt jedes Rezept einzeln (`TolerantScripts=1`, Standard). Ein Hinweis beim Start zeigt, wie viele der 98 Rezepte passen. Passende Rezepte bieten die Mengenwahl, geänderte bleiben im Originaldialog. Mit `TolerantScripts=0` in der `Gothic.INI` bleibt die Mengenwahl auf die exakt geprüfte `GOTHIC.DAT` beschränkt. Das Schleifsteinmenü bündelt seine geschützten Lesezugriffe. Die erste Berechnung nach dem Laden dauert dadurch rund 30 ms statt bis zu 50 ms.

- **0.0.69** In Marcello L’Hiver bietet der Schleifstein direkt nach dem Laden eines Spielstands die verfügbare Menge grober Schwerter an, auch wenn sie noch in einem großen Inventar gepackt sind. Die Vorschau liest lange Inventarlisten abschnittsweise und protokolliert gleichartige aufeinanderfolgende Ablehnungen einmal.

- **0.0.68** Die Spieler-DLL unterstützt neben Marcello L’Hiver DE 2.0.4 jetzt die deutsche Steam-Fassung von Gothic II: Die Nacht des Raben 2.6. Die Mengenwahl gilt für 23 Alchemierezepte, 13 Ambosswaffen, Rohstahl an der Esse und Fleisch an Pfanne und Herd. Jedes Stück an Esse, Pfanne und Herd durchläuft seine Originalanimation. Wie im Original kann ein harter Abbruch nach der Reservierung am Herd ein Rohfleisch kosten, Marvin-F8 an der Esse einen kalten Rohstahl. Wer Marcello L’Hiver mit einem unbekannten Skriptstand wählt, sieht weiterhin den Kompatibilitätshinweis. In anderen Kampagnen bleibt das Plugin bei unbekannten Skripten untätig. Das Workshop-Addon benötigt Union. Marcello ist optional.

- **0.0.67** Das Plugin prüft die vom Spiel geladenen kompilierten Skripte. In anderen Kampagnen mit abweichenden Skripten bleibt die Herstellung beim Original, ohne Hinweis und ohne Hooks. Ist Marcello L’Hiver mit einem nicht unterstützten Skriptstand gewählt, erscheint weiterhin der Fehlerhinweis. Das neue Steam-Workshop-Paket enthält die Spieler-DLL und die Lizenzhinweise. Die README erläutert den Lizenzumfang für die auf den Screenshots gezeigten Spiel- und Modinhalte.

- **0.0.66** Am Schleifstein wird die Vorschau beim Öffnen des Menüs und bei jedem Rezept-, Mengen- oder Bestandswechsel nur noch einmal berechnet. Ein kurzer Hänger von etwa 50 ms bleibt. In 0.0.65 konnte das Menü beim Öffnen mehrmals stocken, und eine Neuberechnung dauerte bis zu einer Viertelsekunde. Ist eine Zutat ausgerüstet, zeigt das Rezept jetzt `[ausgerüstet]` und bittet dich, sie zuerst abzulegen.

- **0.0.65** Am Schleifstein und an anderen Stationen verwendet das Mengenmenü die Vorschau weiter, solange ihre Werte gleich bleiben. Das verringert Ruckler. Beim Öffnen kann das Schleifsteinmenü noch mehrmals kurz hängen. Ein Mengen- oder Rezeptwechsel kann einen einzelnen Hänger von etwa einer Viertelsekunde auslösen. Bei jedem Öffnen prüft das Plugin die Menüfunktionen des Spiels. Es erkennt auch die Variante aus der L’Hiver-Workshop-Installation. Schlägt die Prüfung fehl, kannst du die Station wie im Original bedienen.

- **0.0.64** Verständlichere Detailzeilen erklären zurückgegebene Werkzeuge, gehaltene Gegenstände, Vorschauen bei Menge null, unbekannte Bestände, Schleifkunst und Materialgrenzen an der Bogenbank. Wird das Menüfenster abgewiesen, schreibt das Plugin keinen Text hinein und die Originalbedienung der Station bleibt bedienbar.

- **0.0.63** Ein halbtransparenter schwarzer Hintergrund macht die Rezeptliste und die Mengendetails besser lesbar. Bei einer unbekannten Zeichenroutine zeigt das Menü die bisherige Textansicht und protokolliert den Grund.

- **0.0.62** Im Mengenmenü zeigt ein Pfeil den Fokus. Auf breiten Bildschirmen passen mehr Rezepte auf eine Seite. Beim Einstellen der Menge bleibt das Rezept mit `[x]` markiert. Die Vorschau zeigt Anfangsbestand, Ausgabemenge und Endbestand als Rechnung. Die Fußzeile nennt die Tasten für das gewählte Feld.

- **0.0.61** Umgebrochene Rezeptnamen stehen bündig unter dem Text der ersten Zeile. Der Abstand zum nächsten Eintrag ist bei allen Rezepten gleich.

- **0.0.60** Gesperrte Rezepte zeigen den Grund in der Liste. Bei der Herstellung erscheint auch der konkrete Grund für die gewählte Menge. Die Diagnose behandelt unbekannte Schleifrezepte sicher.

- **0.0.59** Deutsche Menüs, Rezept- und Gegenstandsnamen verwenden jetzt Umlaute und ß. Bei der Herstellung von zwei Sumpftabaken zeigte das Mengenmenü „2 / 6 Durchgänge“ mit den erwarteten Windows-1252-Bytes.

- **0.0.58** enthält den Spielnachweis und die bytegleiche Spieler-DLL aus 0.0.57.

- **0.0.57** teilt den nativen Herstellungscode in einzelne Module auf. Spieler- und Einmal-Testpaket wurden neu gebaut. Die Spielerinstallation und ein Auftrag über zwei Sumpftabake bestanden den gemeinsamen Weltlauf.

- **0.0.56** bringt das dauerhaft aktive Spieler-ZIP, den INI-Schalter, abgestufte Versionsprüfungen und die zweisprachige Anleitung für Installation und Deinstallation. Der Spielnachweis mit diesem ZIP steht aus.

- **0.0.55** dokumentiert geprüfte Rezepte, Mengen, Modulstände und die Entfernung der Einmalinstallation.
- **0.0.53–0.0.54** brachten die automatische deutsche Menüanzeige mit englischem Rückfall, manuelle Sprachwahl und zweisprachige Anleitungen.
- **0.0.52** rechnet Apfeltabak und Laborflaschen bei der Herstellung von veredeltem Tabak ab.
- **0.0.51** ergänzte 20 Profile für die Verbesserung von Bögen und Armbrüsten.
- **0.0.45** bestätigte die originalen Fleischmengen und den Abbruch am Lagerfeuer.
- **0.0.43–0.0.44** ermöglichten das gemeinsame Kühlen der letzten beiden heißen Lagerklingen und ergänzten Diagnosen für abgelehnte Schleifaufträge.
- **0.0.30–0.0.35** erfassten und begrenzten den Aufwand für die Schleifvorschau. Grobe Schwerter bestanden in 0.0.35 den Weltvergleich mit 1, 2, 5 und Maximum 3.

<a id="player"></a>

# Union Batch Crafting 0.1.4 für Spieler

[English](INSTALL.md) · [Deutsch](INSTALL.de.md) · [Getestet mit](TESTED-WITH.md)

<a id="install"></a>

## Installieren

**Steam Workshop.** Abonniere [Union Batch Crafting](https://steamcommunity.com/sharedfiles/filedetails/?id=3847018907). Steam bietet [Union](https://steamcommunity.com/sharedfiles/filedetails/?id=2787458679) als erforderlichen Gegenstand mit an. Aktiviere Union und das Addon im Gothic-Workshop-Launcher, wähle das Originalspiel oder eine unterstützte Kampagne und starte. Hast du die DLL vorher manuell installiert, entferne zuerst die lose `system/autorun/UnionBatchCraftingExtended.dll`. Der Workshop aktualisiert das Addon selbst.

**Manuell.** Ohne das Workshop-Addon gehst du so vor:

1. Installiere **Union 1.0m** für Gothic II: Die Nacht des Raben. Beende Gothic und den Workshop-Launcher. Öffne in Steam die **Eigenschaften → Installierte Dateien → Durchsuchen**. Im richtigen Spielverzeichnis findest du `system/Gothic2.exe`.
2. Öffne `union-batch-crafting-player-0.1.4.zip`. Kopiere daraus `system/autorun/UnionBatchCraftingExtended.dll` in den entsprechenden Ordner im Spiel. Unter Linux/Proton übernimmst du die Schreibweise des vorhandenen autorun-Ordners. Vom Spielverzeichnis aus lautet der fertige Pfad `system/autorun/UnionBatchCraftingExtended.dll`. Liegt dort schon eine gleichnamige DLL, verschiebe sie vorher zur Sicherung aus dem Spielverzeichnis. Anleitungen und Lizenzen kannst du separat aufbewahren.
3. Starte Gothic wie gewohnt, wähle das Originalspiel, Marcello L’Hiver DE 2.0.4 oder die L’Hiver Edition 1.3 (Deutsch, Englisch, Russisch oder Polnisch) und starte oder lade ein Spiel. Wähle an einer unterstützten Station ein gelerntes Rezept, stelle die Menge ein und bestätige die Herstellung. Union lädt die DLL bei jedem Start aus dem autorun-Ordner.

Zum Ausprobieren nimm zwei Stück rohes Fleisch an einen Herd mit und stelle die Menge auf 2. In der polnischen Edition kannst du die Mengenwahl mit einem erlernten Trankrezept am Alchemietisch ausprobieren.

<a id="verify"></a>

### Herkunft des Spieler-ZIPs prüfen

Wenn die Release-Notizen einen Herkunftsnachweis nennen, führe vor dem Entpacken im Downloadordner den folgenden Befehl der GitHub CLI aus. Ersetze `<zip>` durch den Dateinamen des Downloads. Eine erfolgreiche Prüfung bestätigt, dass der Workflow dieses Repositories die Datei erstellt hat.

```sh
gh attestation verify <zip> --repo ne1800/union-batch-crafting
```

<a id="configure"></a>

## Konfigurieren

Beende Gothic. Die optionalen Einstellungen gehören in `system/Gothic.INI` neben `Gothic2.exe`. Ergänze den Abschnitt einmal oder ändere die vorhandenen Schlüssel. Änderungen gelten ab dem nächsten Spielstart.

```ini
[UNIONBATCHCRAFTING]
Enabled=1
Language=auto
MenuStyle=gothic
TolerantScripts=1
StrictEngineCode=0
SharedHooks=0
```

`MenuStyle=gothic` ist der Standard. Das Rezeptmenü verwendet die Inventarrahmen und die goldene Auswahl des Spiels. Am Produkt steht der Ertrag (+), an den Zutaten der Verbrauch (−) für die gewählte Menge. Auf kleinen Flächen hat das Produkt Vorrang. Fehlt ein Modell, bleibt die Textbilanz lesbar. Mit `MenuStyle=classic` erhältst du die bisherige Darstellung. Unbekannte Werte werden protokolliert und verwenden `gothic`.

`Enabled=0` schaltet das Plugin ab. Fehlt der Schlüssel oder steht er auf 1, ist es aktiv. Mit `Language=auto` erkennt UBC Deutsch, Polnisch und Russisch anhand mehrerer Spieltexte. Bei Unsicherheit erscheint das Menü auf Englisch. Mit `Language=de`, `Language=pl`, `Language=ru` oder `Language=en` in der `Gothic.INI` legst du die Menüsprache selbst fest. Die polnischen und russischen Menütexte wurden maschinell erstellt. Korrekturen sind willkommen.

**Kampagnenskripte.** Mit `TolerantScripts=1` (Standard) prüft das Plugin unbekannte Skripte für jede Rezeptgruppe und ihre Station. Nach einem Update von Marcello L’Hiver oder L’Hiver Edition behalten geprüfte Rezepte ihr Profil. Für geänderte Rezepte und Stationen kann der experimentelle generische Modus eine Serie anbieten. In Marcello bleiben geprüfte Rezepte auch dann verfügbar, wenn Ikarus beim Spielen Werte setzt. Das Plugin prüft vor der Herstellung, ob der Rezept-Callback gültig ist. Mit `GenericMode=0` schaltest du diesen Rückfall aus. Bei unlesbaren Skripten bleibt der Originaldialog. Stationsobjekte und Animationen müssen ebenfalls passen. Mit `TolerantScripts=0` greift bei unbekannter Skriptfassung der generische Modus. Setze zusätzlich `GenericMode=0`, wenn du eine exakte Übereinstimmung verlangst.

**Generischer Modus.** In Mods ohne eigenes Profil ist er automatisch aktiv. Außerhalb von Legend of Ahssûn 1.2.0 DE ist der Modus experimentell. `GenericMode=0` schaltet ihn aus. Entferne den Schlüssel oder setze `GenericMode=1`, um ihn wieder einzuschalten. Bitte melde Probleme mit Mod-Version, Station und Rezept.

Wähle ein Rezept im Originaldialog. Die erste Herstellung zählt bereits zur gewählten Menge. Das Plugin prüft nach jeder Herstellung das Inventar. Mit Esc stoppst du nach der laufenden Herstellung. Fängt ein anderes Plugin Esc ab, kann Gothic das Hauptmenü öffnen. Schließt das Rezept den Dialog, wartet das Plugin bis zu 30 Sekunden, bis die Herstellung und die Ausstiegsanimation abgeschlossen sind. Bleibt der Dialog bei demselben Rezept manchmal offen, kann das Plugin dort weitermachen oder nach dem Schließen wieder an die Station zurückkehren.

In unbekannten Mods wiederholt das Plugin ein Rezept nur, wenn Verbrauch und Ertrag eindeutig sind. Erkannte Quest- oder Tagebucheffekte und reiner Geldtausch schließen eine Serie aus. Änderungen am Spielfortschritt stoppen die Serie. Du darfst pro Stück gleich viele XP erhalten. Ein Stufenaufstieg beendet die Serie. Bereits gefertigte Stücke zählen auch nach einem Stopp.

**Die Rückkehr 1.15 (Saebler’s Edition 1.6 DE).** Im Test gelangen Pfeile, Mana- und Heilessenzen in Serie, beim Abkühlen einer Klinge, Schmieden von „Schwert“ und Braten von Fleisch am Hofherd blieb es bei je einem Durchgang ohne Mengenwahl.

**Legend of Ahssûn 1.2.0 DE.** Wir haben 81 Rezepte im Spiel geprüft. Für die verbesserte Runenaxt, den Banditenhammer, beide Rüstungen am Amboss und die drei Magierroben kam die Diagnoseversion zum Einsatz.

Bring 4 Laborwasserflaschen für 2 Apfelschnäpse mit. Für 10 Tinkturen aus schwachem Gift brauchst du 9 Flaschen und bekommst eine zurück. In der Stadt brauchst du eine Schere für Mönchsroben oder schwere Nietenrüstungen. Nach zwei Aufwertungen um je 10 Mana oder 20 Leben ist die Robe abgelegt. Beim dritten vitalen Kern legt der Held sie wieder an. Die Serie läuft auch dann weiter, wenn der Lebensbonus der Robe wegfällt. Bei Schaden stoppt sie. Die Werkbank braucht ein Holzscheit extra. Menge 2 ergibt 200 oder 800 Pfeile oder Bolzen, 100 Feuer- oder Obsidianpfeile oder 50 Explosionspfeile.

Nimm leeres Pergament zum Schreibpult mit. Menge 2 ergibt 4 Rollen „Verwandlung Drache“ oder 2 Rollen „Schlösser öffnen“. Bei beiden bleibt dein Blatt erhalten. Das vorübergehend zusätzliche Blatt erhöht die Höchstmenge nicht. Für Licht brauchst du eine Lichtschriftrolle als Vorlage und pro Kopie ein Blatt und ein Goldstück. Feuerball braucht die passende Rolle, Pergament für Kreis 2 und Pech. Feuerregen braucht die Rune, Pergament für Kreis 6, Pech und Schwefelsäure. Die Vorlage bleibt erhalten.

Kann das Plugin die benutzten Gegenstände oder den nächsten Stationseinstieg nicht sicher prüfen, bleibt der Originaldialog aktiv oder die Serie endet. Prüfe vor einem neuen Auftrag dein Inventar. Andere Rezepte und Mods können sich anders verhalten. Bekannte Kampagnenprofile behalten ihre gewohnten Menüs.

**Andere Union-Plugins.** Das Herstellungsmenü öffnet ein eigenes Fenster. Mit `StrictEngineCode=0` (Standard) akzeptiert es bekannte Weiterleitungen anderer Plugins und prüft vor der Eingabeübernahme, ob ihm das Fenster gehört. Belegt ein anderes Plugin bereits eine benötigte Eingriffsstelle, bleibt der Originaldialog zugänglich. Mit `StrictEngineCode=1` müssen die bisher geprüften Funktionsfassungen vorliegen. Für Inventarzugriffe gelten eigene Prüfungen.

**Geteilte Dialog-Hooks.** Mit dem Standardwert `SharedHooks=0` prüft das Plugin beide Aufrufe, die dem Originaldialog Zeilen hinzufügen. Zeigt einer davon auf ein anderes Ziel, behalten dialogbasierte Stationen für diese Sitzung ihr Originalmenü. Im Log steht `hooks_strict_callsite_mismatch`. Ein Hinweis am betroffenen Dialog empfiehlt, `SharedHooks=1` zu versuchen.

`SharedHooks=1` schaltet die experimentelle gemeinsame Dialogbeobachtung über den Hook-Verwalter von Union ein. Getestet wurde sie ausschließlich mit Union 1.0m und bis zu drei Testbeobachtern. Ruft Union `Game_Exit` auf einem anderen Thread auf als dem, der den geteilten Hook installiert hat, bleibt der Hook bis zum Ende des Spielprozesses aktiv. Andere Union-Versionen fallen auf den normalen Hook mit der Prüfung beider Aufrufstellen zurück. Unbekannte Werte werden einmal protokolliert und verwenden den Standard. [Geprüfte Plugins und Ladereihenfolgen](TESTED-WITH.md#union-plugins)

Mit zGamepad öffnest du die Menge eines Rezepts mit A oder Steuerkreuz Rechts. Links und Rechts ändern sie um eins. Mit A wählst du „Herstellen“, ein zweites A bestätigt. B führt zurück. Ist das Rezept wegen einer Sicherheitsprüfung gesperrt, öffnet A den Originaldialog.

<a id="compatibility"></a>

## Unterstützte Fassungen und Stationen

Geprüft ist die deutsche Version 2.6 mit der mitgelieferten losen `_work/Data/Scripts/_compiled/GOTHIC.DAT` aus Gothic II: Gold Classic auf Steam (Workshop-Zweig, Build 9820952). Bei lesbaren, aber unbekannten Skriptfassungen von „Die Nacht des Raben“ ist der experimentelle generische Modus standardmäßig aktiv.

- **Die Nacht des Raben ohne Kampagnenmod** – Alchemietisch (20 Trank- und Sonderrezepte, drei Tabaksorten), Amboss (fünf normale und acht Erzwaffen), Esse, Pfanne und Herd.
- **Marcello L’Hiver DE 2.0.4** – 98 Rezeptprofile an Herd, Alchemietisch, Lederbank, Säge, Esse, Amboss, Bogenbank, Kühlbecken und Schleifstein.
- **L’Hiver Edition 1.3 (Deutsch, Englisch und Russisch)** – 44 Rezeptprofile an Alchemietisch (alle sechs Heil- und Manatränke, Sumpfkrautstängel, Grüner Novize und vier aromatisierte Tabaksorten), Säge, Herd, Lagerfeuer, Pfanne, Lederbank, Kochkessel, Esse, Bogenbank und Verzauberungstisch. Wähle an der Bogenbank im Originaldialog „Pfeile herstellen“ und stelle die Anzahl der Bündel zu 25, 50 oder 100 Pfeilen ein. Am Verzauberungstisch kannst du ab dem ersten Magiekreis Splitter verbinden oder Edelsteine zu Staub zerlegen. Wähle an der Esse zuerst im Originaldialog, ob du Stahlbarren oder Erzbarren gießen möchtest. Stelle dann die Menge ein. Wähle nach dem Guss „Zurück“ vor „Ende“, damit die Esse beim nächsten Mal wieder beide Kategorien anbietet. Andere Rezepte der Edition bleiben im Originaldialog.
- **L’Hiver Edition 1.3 auf Polnisch (`Lhiver_pl.ini`).** Die Mengenwahl umfasst 33 Rezeptprofile an Alchemietisch, Säge, Kochkessel, Esse, Bogenbank und Verzauberungstisch. Beim Braten von Fleisch und an der Lederbank bleibt die polnische Mengenauswahl erhalten. Die Standardfassung, OWW und WOA verwenden dieselbe DLL. Wähle an der Esse zuerst „WRÓĆ“ und dann „KONIEC“, um die Kategorie zu verlassen und die Arbeit zu beenden.

In Die Nacht des Raben bieten Esse, Pfanne und Herd die Auswahl zwischen 1, freier Menge und Maximum. Jedes Stück durchläuft seine Originalanimation. Mit zGamepad 1.0.0.1 bedienst du die Mengenwahl an der Esse mit Steuerkreuz und A. Ein Abbruch im Mengenmenü ist kostenlos. Marvin-F8 nach der Reservierung kann wie im Original an der Esse einen kalten Rohstahl und am Herd ein rohes Fleisch kosten. Auch bei einem anderen harten Abbruch der Herdanimation kann das reservierte Rohfleisch verloren gehen.

Das Plugin prüft die Kompatibilität der Engine und die für das Rezept benötigten Skriptfunktionen und Symbole. Bei Abweichungen bleibt die Originalauswahl zugänglich. Ein abweichendes gemeinsames Engine-Layout kann das ganze Plugin abschalten. Bei geladenem Plugin findest du die Diagnose des aktuellen Starts in `system/autorun/UnionBatchCraftingExtended.log`. Der autorun-Ordner muss zum Anlegen des Logs beschreibbar sein. Frühere Spielnachweise und den Prüfumfang dieser Version nennt die [Kompatibilitätsliste](TESTED-WITH.md).

<a id="uninstall"></a>

## Deinstallieren

Beende Gothic und den Launcher. Entferne die installierte `system/autorun/UnionBatchCraftingExtended.dll` und, falls vorhanden, ihre `UnionBatchCraftingExtended.log`. Eine vorher gesicherte DLL kannst du jetzt zurückkopieren. Bei Bedarf kannst du den Abschnitt `[UNIONBATCHCRAFTING]` samt seinen Einstellungen aus der `Gothic.INI` entfernen. Behalte andere INI-Abschnitte, Union-Plugins und Spielstände. Die Herstellung verändert das Inventar im Spiel. Beim Speichern wird dieser Stand übernommen.

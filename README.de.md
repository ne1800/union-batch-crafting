<a id="overview"></a>

# Union Batch Crafting

[English](README.md) · [Deutsch](README.de.md)

Wähle an einer Werkstation ein gelerntes Rezept und stelle die Menge ein. Vor dem Bestätigen zeigt das Menü, was der Auftrag verbraucht und was du erhältst. Es unterstützt Gothic II: Die Nacht des Raben (deutsche Fassung 2.6), Marcello L’Hiver DE 2.0.4 und die L’Hiver Edition 1.3 (Deutsch, Englisch, Russisch und Polnisch). In Mods ohne eigenes Profil bietet ein experimenteller [generischer Modus](INSTALL.de.md#configure) die Mengenwahl an.

![Mengenmenü in Gothic-Optik an der Außensäge im Minental. Für fünf Bündel zeigen die drei Gegenstandsbilder +150 Pfeile, −5 Holz und −5 Rohstahl.](docs/images/quantity-menu-de.webp)

Ein Bündel ergibt 30 Pfeile. Mit fünf Bündeln steigt der Pfeilbestand von 881 auf 1031. Beim Verlassen der Station wandert die Säge zurück ins Inventar. Die Fußzeile zeigt die Tastaturbedienung. [So sieht das Menü mit zGamepad aus](docs/STATIONEN.md#controls)

<a id="install"></a>

## Installation

**Steam Workshop.** Abonniere [Union Batch Crafting](https://steamcommunity.com/sharedfiles/filedetails/?id=3847018907). Steam bietet Union als erforderlichen Gegenstand mit an. Aktiviere beides im Gothic-Workshop-Launcher und starte das Spiel.

**Manuell.** Installiere **Union 1.0m** und beende das Spiel. Lade das Spieler-ZIP von der **Releases-Seite auf GitHub** herunter. Kopiere daraus `system/autorun/UnionBatchCraftingExtended.dll` in den entsprechenden Ordner deiner Gothic-II-Installation. [Spieler-ZIP herunterladen](https://github.com/ne1800/union-batch-crafting/releases) · [Einstellungen und Deinstallation](INSTALL.de.md)

<a id="features"></a>

## Funktionen

- Wähle am Alchemietisch **Auge Innos aufladen** und drücke einmal Enter oder A. In Marcello L’Hiver kannst du am Schleifstein außerdem die Anzahl der Schärfversuche wählen. Das Spiel würfelt für jeden Versuch neu.
- Die Rezeptliste verwendet Gothics Inventarrahmen und markiert das gewählte Rezept in Gold. Am Produktbild steht der Ertrag (+n). Bei genügend Platz zeigen bis zu zwei Zutatenbilder den jeweiligen Verbrauch (−n). Die vollständige Rechnung steht im Text. Für die klassische Darstellung setze `MenuStyle=classic` in der `system/Gothic.INI`.
- An Stationen mit Rezeptauswahl kannst du 1, 5, 10, das Maximum oder eine freie Menge bis zur Materialgrenze wählen. Bei gesperrten Rezepten steht der Grund dabei, etwa „[ausgerüstet]“ oder „[Zutaten fehlen]“.
- Bediene das Menü mit der Tastatur oder der vorhandenen Controllerbelegung des Spiels. Du kannst zur Originalbedienung zurückkehren oder im Mengenmenü abbrechen, ohne Material zu verbrauchen.
- Mit `Language=auto` prüft UBC mehrere Spieltexte. So erkennt es Deutsch, Polnisch und Russisch auch dann, wenn eine Mod einzelne Meldungen ändert. Bei Unsicherheit erscheint das Menü auf Englisch. Mit `Language=de`, `Language=pl`, `Language=ru` oder `Language=en` in der `Gothic.INI` legst du die Menüsprache selbst fest. Die polnischen und russischen Menütexte wurden maschinell erstellt. Korrekturen sind willkommen.

[Stationsanleitung](docs/STATIONEN.md) · [Bedienung](docs/STATIONEN.md#controls) · [Sprache ergänzen](docs/STATIONEN.md#adding-a-language)

<a id="status"></a>

## Verträglichkeit

<a id="campaigns"></a>

### Kampagnen und Skriptmods

- **Die Nacht des Raben ohne Kampagnenmod.** Mit den deutschen 2.6-Skripten aus Gothic II: Gold Classic gibt es die Mengenwahl an Alchemietisch (20 Trank- und Sonderrezepte sowie drei Tabaksorten), Amboss (fünf normale und acht Erzwaffen), Esse, Pfanne und Herd. Mit zGamepad 1.0.0.1 bedienst du die Mengenwahl an der Esse mit Steuerkreuz und A. Bei nicht unterstützten Skriptfassungen bleibt das Plugin untätig.
- **Marcello L’Hiver DE 2.0.4.** Neun Stationen bieten 98 Rezeptprofile. [Geprüfte Stationen und Mengen](docs/STATIONEN.md#coverage)
- **L’Hiver Edition 1.3 (Deutsch, Englisch und Russisch).** Unterstützt 44 Rezeptprofile an Alchemietisch (alle sechs Heil- und Manatränke, Sumpfkrautstängel, Grüner Novize und vier aromatisierte Tabaksorten), Säge, Herd, Lagerfeuer, Pfanne, Lederbank, Kochkessel, Esse, Bogenbank und Verzauberungstisch. Wähle an der Bogenbank im Originaldialog „Pfeile herstellen“ und stelle die Anzahl der Bündel zu 25, 50 oder 100 Pfeilen ein. Am Verzauberungstisch kannst du ab dem ersten Magiekreis Splitter verbinden oder Edelsteine zu Staub zerlegen. Wähle an der Esse zuerst im Originaldialog, ob du Stahlbarren oder Erzbarren gießen möchtest. Bögen, Rüstungen, Runen und Schmuck bleiben im Originaldialog. [Stationen und Rezepte der Edition](docs/STATIONEN.md#lhiver-edition) · [Tabakrezepte](docs/STATIONEN.md#tobacco)
- **L’Hiver Edition 1.3 auf Polnisch (`Lhiver_pl.ini`).** Die Mengenwahl umfasst 33 Rezeptprofile an Alchemietisch, Säge, Kochkessel, Esse, Bogenbank und Verzauberungstisch. Beim Braten von Fleisch und an der Lederbank bleibt die polnische Mengenauswahl erhalten.

Nach einem Update von Marcello L’Hiver oder L’Hiver Edition behalten geprüfte Rezepte ihr Profil. Für geänderte Rezepte und Stationen kann der experimentelle generische Modus eine Serie anbieten. Mit `GenericMode=0` schaltest du diesen Rückfall aus.

**[Generischer Modus](INSTALL.de.md#configure).** In Mods ohne eigenes Profil ist er automatisch aktiv. `GenericMode=0` schaltet ihn aus. Esc stoppt nach dem laufenden Stück. Außerhalb von Legend of Ahssûn 1.2.0 DE ist der Modus experimentell. Bitte melde Probleme mit Mod-Version, Station und Rezept.

**Legend of Ahssûn 1.2.0 DE.** Zu den 81 geprüften Rezepten gehören Apfelschnaps, Gifttinkturen, schwere Nietenrüstungen, Explosionspfeile, Rollen und Runen. Bei „Vitaler Kern“ legt der Held die Mönchsrobe beim zweiten Aufwerten ab und beim dritten wieder an. [Rezepte und Mengen](docs/STATIONEN.md#evidence)

**Weitere Tests im generischen Modus.** In „Die Rückkehr“ 1.15 (Saebler’s Edition 1.6 DE) haben wir Pfeile und Tränke hergestellt. In Dirty Swamp 3.0.18 DE haben wir zwei Stück Fleisch gebraten, zwei Manaessenzen gebraut und zwei Lichtrunen hergestellt. An einem der Runentische endete der Auftrag nach der ersten Rune, weil der Tisch den Fokus verlor.

<a id="union-plugins"></a>

### Andere Union-Plugins

Das Herstellungsmenü öffnet ein eigenes Fenster. Mit der Voreinstellung `StrictEngineCode=0` erkennt es bestimmte Änderungen anderer Union-Plugins an Gothics Menüfunktionen. Belegt ein anderes Plugin bereits eine benötigte Eingriffsstelle, bleibt der Originaldialog zugänglich.

Geprüft wurde das Menü mit **zGamepad** und **zBugFixes**. Dabei lud Screen Info einmal vor und einmal nach Union Batch Crafting. Mit zGamepad ließ sich das Menü per virtuellem Controller bedienen. Nach dem Schließen erschienen die Spielhinweise wieder. In Marcello L’Hiver DE 2.0.4 schloss ein Spieler mit UBC 0.1.2, zGamepad und einem echten Controller einen Auftrag über ein Stück und einen über neun Stück ab. [Geprüfte Fassungen und Ladereihenfolgen](TESTED-WITH.md#union-plugins) · [Changelog](CHANGELOG.md#deutsch)

<a id="build"></a>
<a id="ci"></a>
<a id="renovate"></a>
<a id="development"></a>

## Mitwirken

Fehler und Vorschläge kannst du als GitHub-Issue melden. Der Leitfaden für Mitwirkende beschreibt den Bau aus dem Quellcode, Tests, Pull Requests, CI und Aktualisierungen von Abhängigkeiten. [Issue eröffnen](https://github.com/ne1800/union-batch-crafting/issues) · [Leitfaden für Mitwirkende](CONTRIBUTING.md)

<a id="license"></a>

## Lizenz

Der eigene Code steht unter der [MIT-Lizenz](LICENSE). Die [Hinweise zu Drittkomponenten](THIRD-PARTY-NOTICES) betreffen die in die DLL gelinkte Microsoft-Laufzeit. Das Repository enthält keine Spieldateien, Originalskripte oder Spielstände.

Die Bildschirmfotos unter `docs/images/` zeigen Szenen aus Gothic II und der Mod Marcello L’Hiver. Diese Spielinhalte gehören ihren Rechteinhabern und fallen nicht unter die MIT-Lizenz.

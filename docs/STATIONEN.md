<a id="guide"></a>

# Union Batch Crafting

[English](STATIONS.md) · [Deutsch](STATIONEN.md)

Diese Anleitung beschreibt die fünf unterstützten Stationen der deutschen Nacht des Raben 2.6, die 98 Rezeptprofile an neun Stationen in Marcello L’Hiver DE 2.0.4 sowie die 44 Rezeptprofile an zehn Stationen in der L’Hiver Edition 1.3 (Deutsch, Englisch und Russisch). Die polnische Fassung unterstützt 33 Profile an sechs Stationen. An Stationen mit Rezeptauswahl kannst du vor dem Bestätigen Materialbedarf, Vorrat und Ertrag prüfen.

<a id="install"></a>

## Installation für Spieler

Die Installation des Spieler-ZIPs aktiviert das Plugin. Zum Abschalten setze `Enabled=0` in der `system/Gothic.INI`. [Spielerinstallation und Deinstallation](../INSTALL.de.md)

<a id="compatibility"></a>

## Getestet mit

Diese Modul-Prüfsummen kennzeichnen den geprüften Aufbau von Marcello L’Hiver DE 2.0.4 mit Union 1.0m.

| Modul | SHA-256 |
| --- | --- |
| Union 1.0m · Shw32.dll | `78d9312f07ebdf978d301fde63841ddcbe265b59cb7c2753e01d2dbdc5742888` |
| zGamepad 1.0.0.1 · ZGAMEPAD.DLL | `081ba2e5db8f9454bf1a00cd7cce6d0443ebd5b258cd41f214fa53e91b11aaec` |
| zBugFixes.dll | `50c3dc669a451dc084c4691b6e6fb7a39838d40627629e59e884579873811963` |
| New Vob Locator · UNION_VOB_LOCATOR.DLL | `72fc040ffe3d9ee6995493d4e5879336bbccf2f2301f5daa4578ff8f31b234fc` |
| Screen Info · UNION_GOTHIC_SCREEN_INFO.DLL | `c311eb0e3ef2416f4ba6f9c7beed7d1e01692622cdaa97e0ee0120ee086fc236` |

Herstellungsmenü und Quittung verwenden das eigene Fenster des Plugins. Mit geladenem zGamepad und zBugFixes öffnete sich das Schleifsteinmenü in beiden geprüften Reihenfolgen. Screen Info lud einmal vor und einmal nach Union Batch Crafting. Beim Test mit virtuellem Controller steuerte das Steuerkreuz das Menü. Nach dem Schließen erschienen die Spielhinweise wieder. [Geprüfte Fassungen und Ladereihenfolgen](../TESTED-WITH.md#union-plugins)

Neuere Versionen von zBugFixes, zParserExtender, zGamepad oder dem DX11-Renderer können mit der Mengenherstellung funktionieren. UBC prüft die verwendeten Aufrufziele einschließlich ausführbarer Eingangshooks und privater Trampoline. Bekannte Versionen erscheinen als `tested` im Log, unbekannte als `module_untested`. Der Nachweis für unbekannte Versionen stammt aus einem isolierten Windows-Host.

UBC prüft Zutaten, Ergebnis und die vom Rezept benutzten Hände. An der Bogenbank und beim Tabak zählen auch die Packanteile dieser Gegenstände. Gold, Questgegenstände und andere unbeteiligte Bestände dürfen sich während eines Auftrags ändern. An Esse, Pfanne und Herd bilden gelistete und gepackte Ausgabe eine gemeinsame Summe. Eine vorübergehend unlesbare Bilanz liest UBC dort, an der Bogenbank, beim Tabak und nach dem Kühl-Vorentzug in zwei weiteren Frames erneut. Ein bestätigter Bilanzfehler oder eine danach weiterhin unlesbare Bilanz löst die Warnung aus und sperrt Mengenaufträge bis zum Laden eines Spielstands.

<a id="controls"></a>

## Bedienung

Mit zGamepad blätterst du mit dem Steuerkreuz durch die Rezepte. A oder Rechts öffnet die Menge. Links und Rechts ändern sie um eins. Mit A wechselst du zu „Herstellen“, ein zweites A bestätigt den Auftrag. B führt zur Liste zurück. B in der Liste öffnet den Originaldialog. Für Fünferschritte wählst du mit dem Steuerkreuz −5 oder +5 und drückst A.

![Die zGamepad-Fußzeile zeigt „A weiter · B zurück · links/rechts ±1“. An der Säge ergeben zwei Bündel 60 Bolzen und verbrauchen zwei Holz und zwei Rohstahl.](images/controller-menu-de.webp)

Auf der Tastatur wählst du mit Auf/Ab ein Rezept. Enter öffnet die Menge, Tab wechselt das Feld. Links/Rechts ändert die Menge um eins, Enter bestätigt und Esc geht zurück. Nach Esc aus der Mengenwahl bleibt die Menge erhalten, solange dasselbe Rezept im geöffneten Menü ausgewählt bleibt und sich die Rezept- und Bestandsdaten nicht ändern.

Scheitert eine Sicherheitsprüfung, öffnet A oder Enter auf dem Rezept den Originaldialog für die Einzelherstellung. Fehlen Zutaten, bleibt das Rezept ausgewählt und das Menü zeigt den Materialmangel an.

In Marcello L’Hiver kannst du nach dem Erhitzen direkt Klingen formen. Sind zwei heiße Rohstähle gelistet und einer gepackt, bietet die Esse drei an. Die Bogenbank berücksichtigt auch geteiltes Leder. Zwei gelistete und vier gepackte Stücke ergeben sechs für das Rezept. Geteilte Schafsfelle lassen sich zu Leder verarbeiten. Die Säge unterscheidet kalten Rohstahl vom gepackten heißen Rohstahl. Sind mehrere Rezeptzutaten zugleich gelistet und gepackt, prüft UBC jeden unterstützten Stapel vor dem Öffnen des Mengenmenüs. Für angelegte Gegenstände gilt weiterhin die Ausrüstungssperre.

Am Schleifstein zeigt ein gelerntes Rezept für eine Waffe, die du nicht besitzt, das Maximum null und den Grund „[Zutaten fehlen]“.

Scheitert die Inventarprüfung am Amboss oder Schleifstein vor dem Entpacken, bleibt für diesen Besuch der Originaldialog offen. Hat eine Station mit dem Entpacken begonnen und kann UBC das Ergebnis nicht bestätigen, sperrt es die Mengenmenüs an allen Stationen. Bei jedem Besuch erscheint ein Hinweis. Beende das Spiel ohne zu speichern und lade einen früheren Spielstand. Die Sperre endet beim Laden eines Spielstands oder beim Start eines neuen Spiels. Ein Gebietswechsel erhält sie.

Der Pfeil `>` zeigt das aktive Feld. Beim Einstellen der Menge markiert `[x]` das gewählte Rezept in der Liste. Bild auf erhöht die Menge um fünf, Bild ab verringert sie um fünf. Eine Zutat aus der Hand zählt zur angezeigten Verbrauchsmenge.

Bei gesperrten Rezepten steht der Grund in eckigen Klammern, etwa „[Zutaten fehlen]“ oder „[Platz fehlt]“. Bei „[ausgerüstet]“ lege die Zutat zuerst ab. Auch bei „Herstellen“ erscheint der Grund für die gewählte Menge, sobald er bekannt ist. Während der Prüfung steht dort „[gesperrt]“.

<a id="night-of-the-raven"></a>

## Die Nacht des Raben ohne Kampagnenmod

In der deutschen Fassung 2.6 bietet der Alchemietisch 20 Trank- und Sonderrezepte sowie drei Tabaksorten. Der Amboss unterstützt fünf normale und acht Erzwaffen. An Esse, Pfanne und Herd kannst du ein Stück, eine freie Menge oder das Maximum wählen. Jedes Stück durchläuft die Originalanimation.

An der Esse öffnet A mit zGamepad 1.0.0.1 die Mengenwahl. Stelle die Menge mit dem Steuerkreuz ein. A bestätigt den Auftrag, B bricht ab. Nach dem Menü kannst du die Figur wieder bewegen.

Ein Abbruch im Mengenmenü kostet nichts. Hat die Animation bereits einen Gegenstand reserviert, kann F8 im Marvin-Modus an der Esse einen kalten Rohstahl und am Herd ein rohes Fleisch kosten. Auch ein harter Abbruch der Herdanimation kann das reservierte Fleisch verbrauchen.

<a id="configuration"></a>

## Konfiguration und Sprachwahl

In der `system/Gothic.INI` kannst du Sprache und Darstellung des Menüs festlegen.

```ini
[UNIONBATCHCRAFTING]
Enabled=1
Language=auto
MenuStyle=gothic
```

`MenuStyle=gothic` ist der Standard. Das Rezeptmenü verwendet die Inventarrahmen und die goldene Auswahl des Spiels. Am Produkt steht der Ertrag (+), an den Zutaten der Verbrauch (−) für die gewählte Menge. Auf kleinen Flächen hat das Produkt Vorrang. Fehlt ein Modell, bleibt die Textbilanz lesbar. Mit `MenuStyle=classic` erhältst du die bisherige Darstellung. Unbekannte Werte werden protokolliert und verwenden `gothic`. Texturpakete können `INV_BACK.TGA`, `INV_DESC.TGA`, `INV_SLOT.TGA`, `MENU_CHOICE_BACK.TGA`, `MENU_SLIDER_BACK.TGA` und `MENU_SLIDER_POS.TGA` ersetzen. Randbreite und Kontrast hängen vom Paket ab.

Mit `Language=auto` prüft UBC mehrere Spieltexte. So erkennt es Deutsch, Polnisch und Russisch auch dann, wenn eine Mod einzelne Meldungen ändert. Mindestens drei von fünf Meldungen müssen zur selben Sprache passen. Bei weniger Treffern oder widersprüchlichen Sprachen erscheint das Menü auf Englisch. Mit `Language=de`, `Language=pl`, `Language=ru` oder `Language=en` in der `Gothic.INI` legst du die Menüsprache selbst fest. Ein leerer oder fehlender Eintrag entspricht `auto`. Unbekannte Werte ergeben Englisch. Die Originaldialoge bleiben in der Spielsprache. Verwende eine Spielschrift, die die gewählte Sprache unterstützt. Die polnischen und russischen Menütexte wurden maschinell erstellt. Korrekturen sind willkommen.

<a id="adding-a-language"></a>

## Eine Spielsprache hinzufügen

1. Kopiere im Quellrepository `include/ubc/text/locales/en.hpp` im selben Verzeichnis nach beispielsweise `fr.hpp`. Verwende einen zweibuchstabigen Kleinbuchstabencode und ändere in dieser Kopie den Namensraum zu `locale_fr`.
2. Übersetze die Texte in `messages`, `items` und `recipes`. Behalte jeden Schlüssel, die numerisch sortierten IDs und die Reihenfolge und Typen der printf-Platzhalter bei. Speichere die Datei als UTF-8 und schreibe die Zeichen direkt in die Unicode-Literale. Setze `codepage` auf die Windows-Codepage des Spiels (1252 für Deutsch und Englisch, 1250 für Polnisch, 1251 für Russisch). Der Build erzeugt pro Zeichen ein Spielbyte und meldet nicht darstellbare Zeichen als Fehler.
3. Führe `mise run test:report-WRITES -- --apply` aus. CMake registriert die Datei beim Konfigurieren. Die Tests vergleichen alle Tabellen mit den Referenzschlüsseln. Nach einem neuen Windows-Build und Paketbau wählt `Language=fr` die Übersetzung.
4. Für die automatische Erkennung vergleicht UBC die Spielbytes von fünf `PRINT_*`-Meldungen. Ergänze für eine neue Sprache die fünf Vergleichstexte in `include/ubc/text/ui_language.hpp` und teste sie mit der lokalen Spielfassung. Unklare Treffer müssen Englisch ergeben. Prüfe im Spiel die Schrift, lange Namen und die Hinweise für Tastatur und Gamepad.

<a id="coverage"></a>

## Im Spiel geprüfte Mengen in Marcello L’Hiver

Die Mengenwahl bietet 1, 5, 10, Maximum und freie Schritte bis zur Materialgrenze. Bis einschließlich 0.0.65 sind alle 98 von 98 Profilen an allen neun Stationen durch Aufträge im Spiel belegt: alle drei am Herd, alle 23 am Alchemietisch (mit beiden Geisttrank-Zweigen), alle neun an der Lederbank, alle fünf an der Säge, beide an der Esse, alle 13 am Amboss, alle 20 an der Bogenbank, das Profil an der Kühlwanne sowie alle 22 am Schleifstein.

| Station (Profile) | Rezeptfamilien | Im Spiel hergestellte Beispiele |
| --- | --- | --- |
| Herd (3) | Fleisch, Molerat- und Pilzgericht | Fleisch ×7, Moleratgericht ×2, Pilzragout ×2 |
| Alchemietisch (23) | Heil- und Manatränke, Zusatzrezepte einschließlich Stängeln, Geisttrank, veredelter Tabak | Heilessenz ×2, Heilextrakt ×2, Heilelixier ×7, Manaessenz/-extrakt/-elixier ×2, zusammengesetzter Heil-/Manatrank ×2, Lous/Schlaf-/Fischschnaps ×2, permanente Gesundheit/Mana/Geschicklichkeit/Stärke ×2, Geschwindigkeitstrank ×2, Dracheneiertrank ×2, einfacher Stängel ×1/2/MAX 15, Grüner Novize ×2, angereicherter Geist ×1 und gewöhnlicher Geist ×2, Honig-/Sumpf-/Pilztabak ×1/2/MAX 3 |
| Lederbank (9) | Leder aus Fellen und Häuten | Bei zwei Fellen oder Häuten pro Auftrag ergaben Schaf, Lurker, Keiler und Warg je 2 Leder, Sumpfhai 4, Schattenläufer 6 und Troll 8. Frühere Aufträge ergaben 5 Leder aus 5 Wolfsfellen und 12 aus 2 schwarzen Trollfellen. |
| Säge (5) | Pfeile und Bolzen, auch Sondermunition | Je 2 Bündel gewöhnliche Pfeile (60), Feuerpfeile (20), Magiepfeile (20), Bolzen (60) und Magiebolzen (20) |
| Esse (2) | Rohstahl erhitzen, heiße Klingen formen | Rohstahl ×2/5, heiße Klingen ×6 |
| Amboss (13) | Normal- und Erzwaffen | Gewöhnliches Schwert ×1/2; edles Schwert, edles Langschwert, Rubinklinge, El Bastardo und alle acht Erzwaffen (Erz-Langschwert bis großer Erz-Drachentöter) jeweils ×2 |
| Bogenbank (20) | Bögen und Armbrüste verbessern | Alle 20 Profile: Weidenbogen, Kompositbogen, Eschenbogen, Langbogen und leichte Armbrust ×1; Kurzbogen, guter Bogen, Jagdbogen, Ulmenbogen, Buchenbogen, Knochenbogen, Eichenbogen, Kriegsbogen, Drachenbogen, Armbrust, gute Armbrust, Kriegsarmbrust, schwere Armbrust und Drachenjägerarmbrust ×2; Jagdarmbrust bei MAX 2. |
| Kühlwanne (1) | Heiße Klingen abkühlen | ×2/1/MAX 3, auch die letzten zwei Lagerklingen gemeinsam |
| Schleifstein (22) | Waffen schleifen | Alle 22 Profile: grobes Schwert ×1/2/5/MAX 3; edles Schwert, Rubinklinge und Paladin-Zweihänder ×1; Paladinschwert, alle sechs gesegneten Erzklingen (1H/2H roh, gesegnet/Ordensschwert, Innos Zorn, Heiliger Vollstrecker), grober Zweihänder, grobes Bastardschwert, Zweihänder sowie alle acht Drachenjäger-Erzwaffen (Erz-Langschwert bis großer Erz-Drachentöter) jeweils ×2. |

Du kannst direkt zum Amboss gehen, wenn Gothic einen Teil des heißen Rohstahls als Stapel und den Rest gepackt lagert. Mit zBugFixes nutzt die Bogenbank auch gepackte Zutaten (im Spiel getestet mit der oben genannten Version; unbekannte oder neuere Versionen nehmen denselben funktionalen Weg, loggen `module_untested` und sind bisher nur im Windows-Host geprüft). Lässt sich der Vorrat nicht prüfen, bleibt der Originaldialog bedienbar.

Zusätzlich bietet das Lagerfeuer für gewöhnliches Fleisch den Originaldialog mit 1/5/10/alle. ENDE vor der Auswahl erhält den Bestand. Wenn die Voraussetzungen im Spielstand erfüllt sind, bietet das Original auch Pilzragout an. Dieser Originaldialog steht zusätzlich zu den neun Stationen mit Mengenmenü zur Verfügung.

**Offene Profile.** Keine. Alle 98 integrierten Profile an allen neun Stationen sind durch Aufträge im Spiel belegt.

**Schärfen in Marcello L’Hiver.** Wähle am Schleifstein ein rostiges Schwert, einen rostigen Zweihänder, eine rostige Axt oder eine kalte Klinge. Das Maximum zählt Versuche. Pro Versuch kann zusätzlich eine vorhandene kalte Klinge verloren gehen. Das Spiel würfelt für jeden Versuch neu und übernimmt den Fertigkeitsfortschritt wie im Originaldialog. Esc stoppt nach dem laufenden Versuch. Die Quittung zählt Erfolge und Fehlschläge.

**Auge Innos aufladen.** In allen drei Profilen erscheint der Eintrag am Alchemietisch, sobald ihn der Originaldialog anbietet. Enter oder A lädt das Auge einmal auf. Du brauchst das entladene Auge, ein Drachenherz und eine Laborflasche. Der Tisch kann die Flasche verbrauchen. Das Spiel verbraucht ein Herz in der Reihenfolge Sumpfdrache, Felsdrache, Feuerdrache, Eisdrache.

**Außerhalb der Mengenwahl.** Eine Rune je Zauber genügt. Runenverbesserungen kosten einmalig Lernpunkte und ändern den Lernzustand. Rüstungstausch und Wassermagierroben betreffen Einzelstücke.

<a id="lhiver-edition"></a>

## L’Hiver Edition 1.3

In der L’Hiver Edition 1.3 (Steam Workshop 2807488408) auf Deutsch (`Lhiver_de.ini`), Englisch (`Lhiver_en.ini`) und Russisch (`Lhiver.ini`) steht die Mengenwahl für 44 Rezeptprofile an zehn Stationen bereit:

- **Alchemietisch (12)** – alle sechs Heil- und Manatrank-Stufen, Sumpfkrautstängel, Grüner Novize und vier aromatisierte Tabaksorten (Honig-, Sumpf-, Pilz- und Doppelapfeltabak).
- **Säge (1)** – Holzstämme zu Holz verarbeiten.
- **Herd, Lagerfeuer und Pfanne (1)** – rohes Fleisch braten (weicht die Fleischreservierung an einem Herd ab, bleibt der Originaldialog aktiv).
- **Lederbank (10)** – Leder aus Fellen und Häuten (Schaf, Wolf, Hund, Eiswolf, Keiler, Warg, Sumpfhai, Schattenläufer, Troll und schwarzer Troll).
- **Kochkessel (1)** – Snafs Fleischwanzenragout nach dem Erlernen des Rezepts.
- **Esse (2)** – Stahlbarren und Erzbarren.
- **Bogenbank (3)** – Bündel zu 25, 50 oder 100 Pfeilen.
- **Verzauberungstisch (14)** – Splitter verbinden oder Edelsteine zu Staub zerlegen. Beides geht mit Bernstein, Amethyst, Topas, Rubin, Smaragd, Saphir und Diamant.

**Polnische Edition (`Lhiver_pl.ini`).** Die Mengenwahl funktioniert in der Standardfassung (`GOTHIC.DAT`), OWW (`GOTHIC_OWW.DAT`) und WOA (`GOTHIC_WOA.DAT`) für 33 der oben genannten Profile. Dazu gehören Alchemietisch (12), Säge (1), Kochkessel (1), Esse (2), Bogenbank (3) und Verzauberungstisch (14). Beim Braten von Fleisch und an der Lederbank verwendest du die eigene Mengenwahl der polnischen Fassung. Wähle an der Bogenbank „Wytwarzanie strzał“ für Pfeile. An der Esse kommst du mit „WRÓĆ“ zurück zur Kategorieauswahl und mit „KONIEC“ aus dem Dialog.

**An der Bogenbank** wählst du im Originaldialog „Pfeile herstellen“. Wähle eine erlernte Bündelgröße und stelle dann die Anzahl der Bündel ein. Für 25 Pfeile brauchst du zwei Stück Holz und einen Stahlbarren. Für 50 und 100 Pfeile brauchst du die doppelte bzw. vierfache Menge. Zwei 50er-Bündel ergeben also 100 Pfeile für acht Stück Holz und vier Stahlbarren.

**Am Verzauberungstisch** brauchst du mindestens den ersten Magiekreis. Wähle die Kategorie im Originaldialog. Drei gleiche Splitter ergeben einen Edelstein. Aus einem Edelstein erhältst du eine Portion Staub. Max richtet sich nach dem Material für das gewählte Rezept. An beiden Stationen kommst du mit Esc oder B zurück zur Rezeptliste und mit einem zweiten Druck zum Originaldialog.

**An Carls Esse** wählst du zuerst im Originaldialog „Stahlbarren schmelzen“ oder „Magische Barren schmelzen“. Dann öffnet sich die Mengenwahl. Jeder Barren kostet zwei Stück Eisenerz. Pro Erzbarren brauchst du zusätzlich ein Stück magisches Erz. Mit sechs Stück Eisenerz und zwei Stück magischem Erz kannst du also höchstens drei Stahlbarren oder zwei Erzbarren gießen.

Mit Esc oder B kommst du von der Menge zur Liste und mit einem zweiten Druck zum Originaldialog mit den Mengen 1, 5 und 10. Wähle dort „Zurück“ vor „Ende“, um die Kategorie zu verlassen. Solange eine Klinge unfertig ist, bleibt die Esse im Originaldialog. Am Amboss, im Kühlbecken und an der Montagebank bearbeitest du weiter eine Klinge nach der anderen. Auch der Schleifstein behält seinen Originaldialog.

Gepackte Zutaten werden beim Betreten einer unterstützten Station automatisch entpackt. Andere Rezepte der Edition, darunter Bögen, Rüstungen, Runen, Schmuck und weitere Spezial- und Questtränke, bleiben über den Originaldialog erreichbar.

<a id="tobacco"></a>

## Veredelten Tabak herstellen

**Marcello L’Hiver.** Am Alchemietisch kannst du Honigtabak, Sumpftabak oder Pilztabak wählen. Jeder Durchgang verbraucht einen Apfeltabak und eine Laborflasche. Ein Honig, ein Sumpfkraut oder ein Pilz genügt als Zusatz für die ganze Menge. Beim Verlassen der Modauswahl vor „Herstellen“ bleibt der Bestand erhalten. Mehrere Stücke werden nur angeboten, wenn die zusätzlichen Apfeltabake und Flaschen aus den Lagerstapeln sicher entnommen werden können. Die drei Profile bestanden den Vergleich in der Spielwelt mit 0.0.52. Im Original kostet ZURÜCK nach dem Öffnen der Sortenwahl einen Apfeltabak.

**L’Hiver Edition 1.3.** Honig-, Sumpf-, Pilz- und Doppelapfeltabak kosten pro Stück einen Apfeltabak, eine Laborwasserflasche und einen Zusatz. Drei Portionen Honigtabak verbrauchen drei Einheiten Honig. Die Mengenwahl zählt die Flasche in der Hand des Helden mit und entpackt gepackte Stapel automatisch; schlägt das Entpacken fehl, bleibt der Originaldialog erreichbar.

<a id="cooling"></a>

## Zwei heiße Klingen an der Kühlwanne

**Kühle eine heiße Klinge pro Wannenbesuch, wenn du den Vorentzug vermeiden möchtest.** Verlasse die Wanne und kehre für die zweite Klinge zurück.

Forme die beiden Klingen an der Esse. Öffne die Kühlwanne, wähle beim
Klingenrezept Menge 2 und bestätige „Herstellen“. Das ist auch
bei genau zwei heißen Klingen im Lager möglich. Die heiße Klinge in der Hand
gehört zur Stationsanimation. In der Weltabnahme sank der Lagerbestand von
zwei heißen auf null, der kalte Bestand stieg von sechs auf acht.
Nach dem regulären Stationsende erschien eine Mengenquittung.

Liegen genau zwei heiße Klingen im Lager und wählst du beide, prüft UBC die
Animationssteuerung (AniCtrl) und entnimmt eine Klinge. Gothic erzeugt dann
zwei kalte Klingen und verbraucht die zweite heiße am Ende der Animation.
Fällt AniCtrl zwischen der ersten Entnahme und der Herstellung aus, kannst
du eine heiße Klinge verlieren, ohne eine kalte zu erhalten. Bei unklarem
Bestand sperrt UBC Folgeaufträge.

Getestet mit Union/Shw32
(`78d9312f…742888`) und zBugFixes (`50c3dc66…11963`).
Neue Dateistände werden im Log vermerkt.

Die Auslieferung 0.0.43 ist außerdem mit Kühlung 2/1/Maximum 3 und mit
groben Schwertern in den Mengen 1/2/Schnellmenge 5/Maximum 3 weltgeprüft.
Bei einer abgelehnten Schleifprüfung nennt das Protokoll die
Prüfstelle und den erwarteten und beobachteten Wert.

<a id="recipes"></a>

## Rezepte und Mengen

Nach einem vollständig geprüften Erfolg erscheint die erzeugte Menge zusammen
mit den neuen Lagerbeständen. Beim nächsten Öffnen derselben Station bleibt
das Rezept gewählt; die Menge beginnt wieder bei eins. Bei Munition bezeichnet
die Menge Bündel. Drei gewöhnliche Bündel entsprechen 90 Pfeilen bzw. Bolzen.
Die originale Arbeitskette und ihre Lernvoraussetzungen bleiben bestehen.
Der Katalog umfasst 13 zusätzliche Alchemierezepte, fünf gewöhnliche Ambosswaffen und
acht Erzwaffen sowie der Geisttrank mit seinen beiden originalen Ausgabevarianten.
Der gelernte Rezeptzweig bestimmt die Ausgabe; ein Wechsel verwirft den offenen
Auftrag. Beide Trankbestände werden anschließend kontrolliert. Ein Rezept wird
nur freigegeben, wenn der aktuelle Spielzustand
seinen geprüften Material- und Stationsbedingungen entspricht. Zusatzalchemie
rechnet auch die reservierte Laborflasche und die übrigen benötigten Flaschen
vollständig ab. Zeigt der Amboss bei teils gelistetem, teils gepacktem heißem Stahl
„Vorrat unklar“, öffne und schließe das normale Inventar und rufe den Amboss erneut auf.
Im geprüften Spielstand ließen sich danach zwei Schwerter herstellen.
Die Originalauswahl ist ebenfalls erreichbar.

An der Bogenbank sind 20 Verbesserungen angebunden. „Teile für“ bezeichnet
die rechnerische Materialgrenze. Die gewählte Menge wird vor der Bestätigung
zusätzlich auf ihren tatsächlichen Inventarpfad geprüft. Ein Mengenwechsel
verlangt eine neue Prüfung. Mit zBugFixes und gepacktem Inventar kann „Herstellen“
trotz ausreichender Teile gesperrt bleiben. Im geprüften Spielstand ließen sich nach einmaligem Öffnen und Schließen des normalen Inventars zwei Kurzbögen verbessern.
Ausgerüstete Ausgangswaffen bleiben gesperrt, bis sie abgelegt werden.
Falls das Original unterschiedliche Mindestbestände und Verbrauchsmengen
verlangt, zeigt die Oberfläche beide Werte getrennt. Beispielsweise benötigen
zwei Drachenjägerarmbrüste mindestens 24 Rohstahl im Vorrat, verbrauchen aber
20 Rohstahl und 24 Leder. Diese originale Besonderheit bleibt erhalten.

<a id="evidence"></a>

## Prüfstand und Grenzen

Im Spiel wurden alle 98 Profile aus der [Stationstabelle](#coverage) geprüft. Am Alchemietisch bestätigten die Tests die deutschen Rezepttexte und die angezeigten Sperrgründe. Zwei Portionen Sumpftabak verbrauchten zwei Apfeltabake und zwei Laborflaschen. Ein Spieler hat in Marcello L’Hiver DE außerdem mit echtem Controller und zGamepad 1.0.0.1 Aufträge abgeschlossen. Welche Stationen er benutzte, steht nicht im Log.

Nach einem Update von Marcello L’Hiver oder L’Hiver Edition behalten geprüfte Rezepte ihr Profil. Für geänderte Rezepte und Stationen kann der experimentelle generische Modus eine Serie anbieten. Mit `GenericMode=0` schaltest du diesen Rückfall aus. Bei gemischten Stationen kehrst du mit Esc oder B aus der Rezeptliste in den Originaldialog zurück. Wähle dort das geänderte Rezept einmal von Hand. Das erste Stück zählt mit.

**Generischer Modus.** In Mods ohne eigenes Profil ist er automatisch aktiv. `GenericMode=0` schaltet ihn aus. Esc stoppt nach dem laufenden Stück. Außerhalb von Legend of Ahssûn 1.2.0 DE ist der Modus experimentell. Bitte melde Probleme mit Mod-Version, Station und Rezept.

**Die Rückkehr 1.15, Saebler’s Edition 1.6 DE.** An der Säge ergeben zwei Stück Rohstahl bei Menge 2 insgesamt 60 Pfeile. Am Alchemietisch kosten zwei Manaessenzen vier Feuernesseln, zwei Heilessenzen vier Heilpflanzen. Dazu kommen jeweils zwei Feldknöteriche. Die Laborwasserflasche bekommst du beim Aufstehen zurück. Beim Abkühlen einer Klinge und beim Schmieden von „Schwert“ am Amboss lief das Originalrezept jeweils einmal ohne Mengenfenster.

**Legend of Ahssûn 1.2.0 DE.** Wir haben 81 Rezepte im Spiel geprüft. Für die verbesserte Runenaxt, den Banditenhammer, beide Rüstungen am Amboss und die drei Magierroben kam die Diagnoseversion zum Einsatz. Menge 2 führt das Originalrezept zweimal aus. Bei Bündeln erhältst du also zwei ganze Bündel.

| Station | Ergebnis bei Menge 2 |
| --- | --- |
| Schreibpult, Rolle als Vorlage | Je 2 Rollen „Licht“, „Leichte Wunden heilen“ (Kreis 1), „Feuerball“, „Eislanze“ (beide Kreis 2) oder „Eisblock“ (Kreis 3). Die passende Rolle bleibt erhalten. Für „Leichte Wunden heilen“ brauchst du 2 Pergamente des 1. Kreises und 2 Heilpflanzen, für „Eisblock“ 2 Pergamente des 3. Kreises, 2 rohe Saphire und 2 Gletscherquarze. |
| Schreibpult, Rune als Vorlage | Je 2 Rollen „Schwere Wunden heilen“, „Großer Feuersturm“ (beide Kreis 5) oder „Feuerregen“ (Kreis 6). Die Rune bleibt erhalten. „Schwere Wunden heilen“ verbraucht 2 Pergamente des 5. Kreises und 2 Heilwurzeln. |
| Schreibpult, kreisunabhängige Zauber | 4 Rollen „Verwandlung Drache“ oder 2 Rollen „Schlösser öffnen“. Bring leeres Pergament mit. Das Blatt bleibt erhalten. |
| Runentisch | Je 2 Runen „Licht“, „Feuerball“, „Großer Feuerball“, „Eisblock“, „Golem erwecken“, „Eiswelle“, „Feuerregen“, „Untote vernichten“ oder „Armee der Finsternis“. Bring 2 Runensteine und 2 passende Rollen mit. „Feuerball“ braucht zusätzlich 2 Pech, „Golem erwecken“ 2 Steingolemherzen, „Eisblock“ und „Eiswelle“ jeweils 2 Gletscherquarze und 2 Aquamarine. Den Schwefel für „Feuerregen“ behältst du. |
| Runentisch, Manasucht | Für 2 Runen brauchst du je 2 Runensteine, passende Schriftrollen, Pech, Schwefel und Feuerwurzeln. |
| Runentisch, Teleport | Unter „Teleportrune erschaffen“ ergibt „Das Geheimnis der Bibliothek!“ aus 2 Runensteinen und 2 Flaschen Weihwasser 2 Teleportrunen. |
| Alchemietisch | Je 2 Heilessenzen, Heilungsextrakte, Heiltränke, Manaessenzen oder Tränke „Reines Mana“. Bring 2 Laborwasserflaschen und 2 Feldknöteriche mit. „Extrakt der Heilung“ braucht dazu 4 Heilkräuter, „Mana Essenz“ 4 Feuernesseln. „Heiltrunk“ und „Manatrunk“ verbrauchen jeweils 6 passende Essenzen. |
| Alchemietisch, Getränke | 2 Laborwasserflaschen für je 2 Flaschen Reisschnaps, Getreideschnaps, Schneller Hering oder Lous Hammer (beide Rezepte). Für Reisschnaps kommen 2 Reisbeutel und 2 Wasser dazu. Für 2 Apfelschnäpse brauchst du 4 Laborwasserflaschen, 12 Äpfel und 2 Wasser. |
| Alchemietisch, Tabak | 2 Grüne Novizen, 2 Sumpfkrautstängel oder 2 Portionen Krauttabak. Bring 2 Laborwasserflaschen mit. Für Krauttabak verbraucht schon das Untermenü 2 Portionen Apfeltabak. Den Peternsalzbeutel für die einfachen Stängel behältst du. |
| Alchemietisch, Säfte und Tinkturen | 2 Flaschen Hustensaft aus 2 Honig, 2 Wasser, 4 Heilpflanzen und 2 Laborwasserflaschen. Für 2 Gifttinkturen nimm das Einzelrezept mit 4 Portionen Lurkergift und 1 Flasche. Für 10 nimm das Fünferrezept mit 100 Portionen schwachem Gift und 9 Flaschen. In beiden Fällen bekommst du beim Verlassen 1 Flasche zurück. |
| Alchemietisch, spezielle Tränke und Farben | 2 Geschwindigkeitstränke, 2 Elixiere des Geistes, 2 Elixiere der Geistveränderung oder 2 Portionen rote Farbe. Jeder Auftrag verbraucht 2 Laborwasserflaschen. Für die Geschwindigkeitstränke kommen 2 Snapperkräuter und 2 Feldknöteriche dazu. Ist das Trankmenü noch offen, wähle „(zurück)“ vor „Farbe mischen“. |
| Werkbank | 200 Pfeile, 200 Bolzen, 100 Feuer- oder Obsidianpfeile oder 50 Explosionspfeile für je 11 Holzscheite. Für 200 Bolzen oder 100 Obsidianpfeile brauchst du jeweils 2 Rohstahl und 2 Federnpakete, für die Pfeile außerdem 2 Obsidianbrocken. Die 400er-Rezepte ergeben 800 Pfeile oder Bolzen für 41 Holzscheite, 8 Rohstahl und 8 Federnpakete. Das Scheit beim Einstieg ist jeweils mitgezählt. |
| Amboss, Äxte und Hämmer | 2 Banditenäxte brauchen 4 glühende Rohstahlstücke und 2 Reptilienhäute. Für 2 verbesserte Runenäxte kommen 2 Stück Trolleichenholz und 2 Erzbrocken dazu. Für 2 Banditenhämmer brauchst du 8 glühende Rohstahlstücke und 4 Erzbrocken. |
| Amboss, Rüstungen | Für 2 leichte Crawlerplattenrüstungen brauchst du 16 Crawlerplatten und 2 glühende Rohstahlstücke. Du bekommst 2 kalte Rohstahlstücke zurück. Für 2 mittlere Kämpferrüstungen brauchst du 2 glühende Rohstahlstücke, 4 Wolfsfelle, je 2 gehärtete und braune Lederrollen, 8 Metallplatten und 4 Holzscheite. |
| Amboss | 2 einfache Schwerter, 2 edle Schwerter, 2 einfache Zweihänder oder 4 Sicheln. Für jedes Schwertpaar brauchst du 2 glühende Rohstahlstücke. |
| Herd und Kochtopf | Am Herd 2 Stück gebratenes Gänse- oder Rehfleisch oder 2 bzw. 20 Stück gebratenes Fleisch. Am Kochtopf 2 Portionen Gulasch (2 Speck), Kürbissuppe, Apfel-Kürbis-Suppe, Apfelkuchen, deftige Fleischkeulenbrühe oder extra scharfes Feuergeschnetzeltes. Die Brühe verbraucht 20 Stück gebratenes Fleisch, 4 Blauflieder und 2 Salz. |
| Gerbbaum | 2 Trollfelle ergeben 2 Stück extravagantes Leder. Wolfsfelle ergeben 2 oder 20 Stück dünnes Leder. Pro Fell brauchst du eine Portion Moleratfett. Für 20 Stück wähle „10 Wolfsfelle gerben“ für dünnes oder „10 Schattenläuferfelle gerben“ für dickes Leder. |
| Schneiderbank | Im Kloster 2 × leichte Bauernkleidung. In der Stadt mit Schere 2 leichte Lederrüstungen, 2 schwere Nietenrüstungen oder 2 Mönchsroben. Für die Roben brauchst du 2 Stück dünnes Leder und 8 Stoff. |
| Schneiderbank, Magierroben | Als Novize oder Magier wählst du in der Stadt mit der Schere „Roben schneidern“. Für 2 weiße Magierroben brauchst du 2 Stück extravagantes Leder, 14 Stoff und 4 Seide. Für 2 schwere Wassermagierroben brauchst du genauso viel Leder und Stoff, aber 8 Seide. Für 2 mittlere Wassermagierroben brauchst du 2 Stück dickes Leder, 10 Stoff und 2 Seide. Die Schere behältst du. |
| Schneiderbank, magischer Kern (+10 Mana) | 2 Mönchsroben, 2 Stoff und 2 Magiekristalle ergeben 2 magische Mönchsroben. Mit und ohne angelegte Mönchsrobe war das Ergebnis wie bei zwei Einzelklicks. Der Held legte die magische Robe beim ersten Aufwerten an und beim zweiten wieder ab. Leg sie wieder an, damit du geschützt bist. |
| Schneiderbank, vitaler Kern (+20 Leben) | 2 Mönchsroben, 2 Stoff und 2 Stärkekristalle ergeben 2 vitale Mönchsroben. Mit oder ohne angelegte Mönchsrobe legt der Held die vitale Robe beim ersten Aufwerten an und beim zweiten ab. Bei Menge 3 brauchst du von jeder Zutat ein Stück mehr und trägst die Robe am Ende wieder. |

[Spielnachweise](../TESTED-WITH.md) · [Änderungen je Version](../CHANGELOG.md#deutsch) · [Projektübersicht](../README.de.md)

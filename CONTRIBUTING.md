# Contributing · Mitwirken

[English](#english) · [Deutsch](#deutsch)

## English

### Build from source

On Linux, use Clang with C++17 support, CMake 3.21 or later, Ninja, Python 3.10 or later and mise. From the root of this checkout, run the portable build and tests:

```sh
mise trust
mise run build:native
ctest --test-dir build/native --output-on-failure
mise run test:tools
```

The Python suite checks both translations and their links. The native tests use synthetic fixtures and the recipe table. Positive checks against the original executable and mod archive require a matching local game installation and are skipped in a portable run.

To cross-compile the plugin, you also need clang-cl, LLD, llvm-rc, llvm-mt and the x86 Windows SDK/CRT. If you accept Microsoft's SDK licence, the optional setup command below downloads the pinned xwin tool and prepares the SDK in `.tools/xwin`. If it is already present, start with the second command.

```sh
mise run setup:windows-WRITES -- --apply
mise run build:windows
```

The plugin is `build/windows/player/UnionBatchCraftingExtended.dll`. Building it requires no game files. The project's own code uses the [MIT licence](LICENSE). xwin uses MIT/Apache-2.0. Microsoft's terms apply to the SDK and to the release CRT linked into the Windows DLL.

Build the player ZIP with `mise run package:player-WRITES -- --apply`.

### Pull requests

Report bugs and suggest changes in GitHub issues. Send code changes as pull requests against `main`. A maintainer reviews each pull request.

Write commit subjects and pull request titles as English Conventional Commits, for example `fix(ui): handle empty recipe lists`. The scope is optional. Add `!` before the colon for a breaking change.

Run `mise run lint:all` to check all tracked files with the same prek hooks as CI. mise and prek install pinned versions of the tools. The hooks include zizmor for GitHub Actions, typos for spelling and lychee for local Markdown links and anchors. Link checks run offline. Run `mise run test:report-WRITES -- --apply` for the portable tests. After `mise x -- prek install` the checks run before each commit.

The automated tests do not start the game. If your change affects crafting in the game, describe in the pull request what you tested in the game and with which setup. [Tested with](TESTED-WITH.md) lists the reference setup.

### Continuous integration

GitHub Actions checks lint, history, documentation, package contents and release metadata on every push to `main` and every pull request update. It also checks PR titles. Run the documentation and packaging tests locally without a build with `python3 -B -m unittest discover -s tests/python/package -v`.

When a PR changes only documentation since the merge base, CI skips portable tests, sanitizers and the Windows x86 build from the first run. On a mixed PR, a documentation-only update can skip them if it extends the previous head and all three jobs plus the documentation check passed there. Every push to `main` runs all three.

The Windows build must reproduce the SHA-256 values of the player and test DLLs in `tools/ci/dll.sha256`. If your change alters a DLL, the job log shows the new values. Update the file in the same pull request, or run `mise run release:prepare-WRITES -- --pin-dlls --apply` after a Windows build.

The file `VERSION` names the current version. `mise run release:prepare-WRITES -- --version <x.y.z> --apply` sets it in the guides and adds changelog stubs in both languages. A pull request that changes `VERSION` must also record the player DLL from its in-game test in [Tested with](TESTED-WITH.md). When the maintainer merges it, GitHub Actions tags the version and publishes the release with the player ZIP, the changelog entry and the SHA-256 values.

### Dependency updates

Renovate proposes updates for pinned tools and GitHub Actions as pull requests, on Mondays before 06:00 (Europe/Berlin) and after a 14-day waiting period. Updates to the Windows build toolchain change the DLLs and wait for approval on the dependency dashboard.

## Deutsch

### Aus dem Quellcode bauen

Unter Linux brauchst du Clang mit C++17-Unterstützung, CMake ab 3.21, Ninja, Python ab 3.10 und mise. Baue und prüfe den portablen Teil im Stammverzeichnis dieses Checkouts:

```sh
mise trust
mise run build:native
ctest --test-dir build/native --output-on-failure
mise run test:tools
```

Die Python-Tests prüfen beide Sprachfassungen und ihre Links. Die nativen Tests nutzen synthetische Testdaten und die Rezepttabelle. Die positiven Prüfungen gegen Original-EXE und Modarchiv benötigen eine passende lokale Spielinstallation und werden beim portablen Lauf übersprungen.

Für den Windows-Bau brauchst du zusätzlich clang-cl, LLD, llvm-rc, llvm-mt und das x86-SDK mit CRT. Wenn du Microsofts SDK-Lizenz akzeptierst, lädt der optionale erste Befehl die festgelegte xwin-Version und richtet das SDK unter `.tools/xwin` ein. Liegt es dort bereits vor, genügt der zweite Befehl.

```sh
mise run setup:windows-WRITES -- --apply
mise run build:windows
```

Das Plugin liegt unter `build/windows/player/UnionBatchCraftingExtended.dll`. Der Bau benötigt keine Spieldateien. Der eigene Code steht unter der [MIT-Lizenz](LICENSE). Für xwin gilt MIT/Apache-2.0. Für das SDK und die statisch in die Windows-DLL eingebundene Release-CRT gelten Microsofts Bedingungen.

Das Spieler-ZIP entsteht mit `mise run package:player-WRITES -- --apply`.

### Pull Requests einreichen

Fehler und Vorschläge bitte als GitHub-Issue melden. Codeänderungen als Pull Request gegen `main` einreichen. Ein Maintainer prüft jeden Pull Request.

Commit-Betreffzeilen und Titel von Pull Requests sind auf Englisch und folgen Conventional Commits, etwa `fix(ui): handle empty recipe lists`. Der Scope ist optional. Ein `!` vor dem Doppelpunkt kennzeichnet eine inkompatible Änderung.

`mise run lint:all` prüft alle versionierten Dateien mit denselben prek-Hooks wie die CI. mise und prek installieren die Werkzeuge in festgelegten Versionen. zizmor prüft GitHub Actions, typos die Rechtschreibung und lychee lokale Markdown-Links und Anker. Die Linkprüfung läuft offline. Mit `mise run test:report-WRITES -- --apply` laufen die portablen Tests. Nach `mise x -- prek install` laufen die Prüfungen vor jedem Commit.

Die automatischen Tests starten das Spiel nicht. Wenn deine Änderung das Herstellen im Spiel betrifft, beschreibe im Pull Request, was du im Spiel und mit welchem Aufbau getestet hast. Den Referenzaufbau nennt [Getestet mit](TESTED-WITH.md).

### Kontinuierliche Integration

GitHub Actions prüft bei jedem Push nach `main` und jeder Aktualisierung eines Pull Requests Lint, Historie, Dokumentation, Paketinhalte und Release-Metadaten. Dazu kommt die Prüfung des PR-Titels. Die Doku- und Pakettests laufen auch lokal ohne Build mit `python3 -B -m unittest discover -s tests/python/package -v`.

Ändert ein PR seit der gemeinsamen Basis nur Dokumentation, entfallen portable Tests, Sanitizer und Windows-x86-Build ab dem ersten Lauf. Bei einem gemischten PR kann ein reiner Doku-Push diese Jobs überspringen, wenn er auf dem vorherigen Stand aufbaut und dort alle drei Jobs sowie die Dokuprüfung bestanden sind. Bei jedem Push nach `main` laufen alle drei.

Der Windows-Build muss die SHA-256-Werte von Spieler- und Test-DLL aus `tools/ci/dll.sha256` reproduzieren. Ändert dein Beitrag eine DLL, zeigt das Job-Log die neuen Werte. Trage sie im selben Pull Request in die Datei ein oder führe nach einem Windows-Build `mise run release:prepare-WRITES -- --pin-dlls --apply` aus.

Die Datei `VERSION` nennt die aktuelle Version. `mise run release:prepare-WRITES -- --version <x.y.z> --apply` setzt sie in den Anleitungen und legt Changelog-Platzhalter in beiden Sprachen an. Ein Pull Request, der `VERSION` ändert, muss außerdem die im Spiel getestete Spieler-DLL in [Getestet mit](TESTED-WITH.md) eintragen. Mergt der Maintainer ihn, setzt GitHub Actions den Versionstag und veröffentlicht das Release mit Spieler-ZIP, Changelog-Eintrag und SHA-256-Werten.

### Abhängigkeiten

Renovate schlägt Updates für gepinnte Werkzeuge und GitHub Actions als Pull Requests vor, montags vor 06:00 Uhr (Europe/Berlin) und nach 14 Tagen Wartezeit. Updates der Windows-Toolchain ändern die DLLs und warten im Dependency Dashboard auf Freigabe.

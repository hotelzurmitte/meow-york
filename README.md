# Parcours

First-Person-Parcours in Unreal Engine 5 (C++), Testumgebung ohne Texturen. Kamera wie eine GoPro am Kopf, Look wie eine Bodycam.

## Starten (Windows)

1. Unreal Engine 5.8 über den Epic Games Launcher installieren.
2. Visual Studio installieren, dabei „Spieleentwicklung mit C++“ anhaken.
3. `Parcours.uproject` doppelklicken. Die Frage, ob fehlende Module gebaut werden sollen, mit **Ja** beantworten. Das dauert beim ersten Mal einige Minuten.
4. Im Editor auf **Play** drücken. Die Map ist vorher leer und schwarz: Das Testlevel baut sich beim Start selbst auf.

Andere UE5-Version: Rechtsklick auf `Parcours.uproject` → „Switch Unreal Engine version“.

Level im Editor sehen: neue leere Map anlegen und die Klasse `ParcoursCourse` hineinziehen.

## Steuerung

| Taste | Aktion |
|---|---|
| W A S D, Maus | laufen, umsehen. Schwung baut sich in 1,6 s auf |
| Leertaste | springen |
| Leertaste halten | flanken, hochstemmen, Kante greifen, hochziehen |
| Strg kurz vor der Landung | abrollen |
| Im Hängen: W / A, D | hochziehen / seitlich hangeln |
| Im Hängen: S + Leertaste / Strg | abstoßen / loslassen |
| Umschalt | gehen |
| R / H | Neustart / Anzeige aus |
| Bild auf, Bild ab | Maustempo |

Gamepad: linker und rechter Stick, A springen, B loslassen und abrollen.

## Fallen und Abrollen

Gemessen wird der Höhenunterschied zwischen Absprung und Landung.

| Fallhöhe | Ohne Strg | Mit Strg |
|---|---|---|
| unter 1 m | normale Landung | normale Landung |
| 1 bis 2,5 m | tiefe Landung, Hände zum Boden | Rolle möglich |
| ab 2,5 m | harte Landung | Rolle nötig, Schwung bleibt erhalten |

Strg zählt von 0,5 s vor bis 0,1 s nach dem Aufsetzen.

**Rolle:** Bei rund 2 m geht sie schräg über die rechte Schulter (55°), ab 4 m gerader nach vorn (28°). Beide Hände stützen am Boden und drücken am Ende seitlich ab.

**Harte Landung:** Die Figur sackt zusammen, fängt sich mit den Händen ab und drückt sich wieder hoch (1,8 bis 2,4 s ohne Steuerung). Bild wackelt, wird grau und unscharf, kurzer RGB-Versatz, danach Humpeln. Der Schaden (0 bis 100) wird berechnet, aber noch nicht von Lebenspunkten abgezogen.

## Wände

Wer schnell gegen eine Wand läuft oder springt, prallt ab: Die Hände fangen den Stoß auf, der Schwung ist weg. Nach einem Aufprall in der Luft greift die Figur erst wieder, wenn sie am Boden war oder die Leertaste neu gedrückt wird. Im schnellen Fall rutschen die Hände von der Kante (`MaxCatchFall`). Hände, Beine und Kamera gehen nicht mehr durch Wände. Zum Testen steht links hinter den Übungskästen eine 4,5 m hohe Prallwand.

Zum Testen gibt es im Level die Fallstufen (1 bis 5 m). Ab den dunklen Stufen muss gerollt werden. Alle Werte stehen in `FTuning`.

## Was wo steht

| Datei | Inhalt |
|---|---|
| `Source/Parcours/ParcoursCore.*` | Bewegung, Körperpose, Kamera, Levelaufbau. Oben in der `.h` stehen die Stellschrauben (`FTuning`) |
| `ParcoursCharacter.*` | Spielfigur, Eingabe, Bodycam-Effekte |
| `ParcoursCourse.*` | baut das Level und das Licht |
| `ParcoursGameMode.*` | Spielstart und Einblendung |
| `Tools/Vorschau` | Testlauf ohne Unreal: `bauen.sh` lässt einen Bot die Strecke ablaufen |

## Animationen

Es gibt keine Animationsclips. Arme, Beine und Finger werden in jedem Bild berechnet (Inverse Kinematik) und laufen über Gewichte ineinander. Hände greifen deshalb genau an die Kante, egal wie hoch sie ist.

## Stand

Der Bewegungskern ist mit dem Testlauf geprüft. Die Unreal-Klassen wurden noch nicht in Unreal kompiliert.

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
| Im Hängen: W / A, D | hochziehen / seitlich hangeln |
| Im Hängen: S + Leertaste / Strg | abstoßen / loslassen |
| Umschalt | gehen |
| R / H | Neustart / Anzeige aus |
| Bild auf, Bild ab | Maustempo |

Gamepad: linker und rechter Stick, A springen, B loslassen.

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

// Laedt die von Content/Python/init_unreal.py angelegten Materialien.
// Fehlt eins, liefert Load nullptr und die Aufrufer nehmen das einfarbige Grundmaterial.
#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;

namespace ParcoursLook
{
	bool IsEnabled(); // Konsole: parcours.Grafik 0/1, wirkt beim naechsten Start
	UMaterialInterface* Load(const TCHAR* Name);
}

#include "ParcoursLook.h"

#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UObjectGlobals.h"

static TAutoConsoleVariable<int32> CVarParcoursLook(
	TEXT("parcours.Grafik"), 1, TEXT("1: Materialien, Himmel und Staub. 0: einfarbige Testumgebung."));

namespace ParcoursLook
{
	bool IsEnabled()
	{
		return CVarParcoursLook.GetValueOnGameThread() != 0;
	}

	UMaterialInterface* Load(const TCHAR* Name)
	{
		if (!IsEnabled())
		{
			return nullptr;
		}
		const FString Path = FString::Printf(TEXT("/Game/Parcours/%s.%s"), Name, Name);
		return LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

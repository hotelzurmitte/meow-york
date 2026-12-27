#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "ParcoursGameMode.generated.h"

/** Stellt das Testlevel bereit (falls keins in der Map liegt) und setzt den Spieler an den Start. */
UCLASS()
class PARCOURS_API AParcoursGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AParcoursGameMode();
	virtual void RestartPlayer(AController* NewPlayer) override;
};

/** Bodycam-Einblendung und Steuerungshinweise. H blendet alles aus. */
UCLASS()
class PARCOURS_API AParcoursHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	bool bVisible = true;
};

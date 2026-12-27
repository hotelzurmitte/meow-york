#include "ParcoursGameMode.h"

#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "ParcoursCharacter.h"
#include "ParcoursCourse.h"

AParcoursGameMode::AParcoursGameMode()
{
	DefaultPawnClass = AParcoursCharacter::StaticClass();
	HUDClass = AParcoursHUD::StaticClass();
}

void AParcoursGameMode::RestartPlayer(AController* NewPlayer)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(NewPlayer))
	{
		return;
	}

	AParcoursCourse* Course = nullptr;
	for (TActorIterator<AParcoursCourse> It(World); It; ++It)
	{
		Course = *It;
		break;
	}
	if (!Course)
	{
		Course = World->SpawnActor<AParcoursCourse>(AParcoursCourse::StaticClass(), FTransform::Identity);
	}
	if (!Course)
	{
		Super::RestartPlayer(NewPlayer);
		return;
	}
	const FTransform Spawn(Course->GetActorRotation(), Course->GetStart() + FVector(0.0, 0.0, 92.0));
	RestartPlayerAtTransform(NewPlayer, Spawn);
}

void AParcoursHUD::DrawHUD()
{
	Super::DrawHUD();

	const APlayerController* PC = GetOwningPlayerController();
	if (PC && PC->WasInputKeyJustPressed(EKeys::H))
	{
		bVisible = !bVisible;
	}
	const AParcoursCharacter* Player = Cast<AParcoursCharacter>(GetOwningPawn());
	if (!bVisible || !Canvas || !Player)
	{
		return;
	}

	const float Time = GetWorld()->GetTimeSeconds();
	const float S = FMath::Max(Canvas->ClipY / 1080.0f, 0.5f);
	const FLinearColor White(1.0f, 1.0f, 1.0f, 0.85f);
	if (FMath::Fmod(Time, 1.2f) < 0.7f)
	{
		DrawRect(FLinearColor(0.9f, 0.05f, 0.03f, 0.9f), 48.0f * S, 50.0f * S, 16.0f * S, 16.0f * S);
	}
	const int32 Seconds = FMath::FloorToInt32(Time);
	DrawText(FString::Printf(TEXT("REC  %02d:%02d"), Seconds / 60, Seconds % 60), White, 76.0f * S, 44.0f * S, nullptr, 1.6f * S);
	DrawText(FString::Printf(TEXT("%.1f km/h"), Player->GetSpeed() * 0.036), White, 48.0f * S, 82.0f * S, nullptr, 1.4f * S);

	// Testanzeige: Hoehe der letzten Landung
	const ParcoursCore::FMotor& Motor = Player->GetMotor();
	if (Motor.LandDrop > 60.0)
	{
		const TCHAR* Result = Motor.Limp > 0.0 ? TEXT("harte Landung") : TEXT("ok");
		DrawText(FString::Printf(TEXT("Fall %.1f m  %s"), Motor.LandDrop * 0.01, Result), White, 48.0f * S, 116.0f * S, nullptr, 1.4f * S);
	}

	if (Time < 14.0f)
	{
		const TCHAR* Lines[] = {
			TEXT("WASD laufen (Schwung baut sich auf)   Umschalt gehen"),
			TEXT("Leertaste springen   gedrueckt halten: flanken, greifen, hochziehen"),
			TEXT("Strg kurz vor der Landung: abrollen (ab 2,5 m noetig)"),
			TEXT("Haengen: W hoch   A/D hangeln   S+Leertaste abstossen   Strg loslassen"),
			TEXT("R Neustart   H Anzeige aus   Bild auf/ab Maustempo   P Spiegelung wechseln") };
		for (int32 I = 0; I < 5; ++I)
		{
			DrawText(FString(Lines[I]), White, 48.0f * S, Canvas->ClipY - (202.0f - 32.0f * I) * S, nullptr, 1.3f * S);
		}
	}
}

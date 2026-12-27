#include "ParcoursCourse.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ParcoursCore.h"
#include "UObject/ConstructorHelpers.h"

AParcoursCourse::AParcoursCourse()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(SceneRoot);
	SceneRoot->SetMobility(EComponentMobility::Movable);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sonne"));
	Sun->SetupAttachment(SceneRoot);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-50.0, -51.0, 0.0));
	Sun->Intensity = 8.0f;
	Sun->bAtmosphereSunLight = true;

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("Himmelslicht"));
	SkyLight->SetupAttachment(SceneRoot);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphaere"));
	Atmosphere->SetupAttachment(SceneRoot);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Dunst"));
	Fog->SetupAttachment(SceneRoot);
	Fog->FogDensity = 0.008f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	BaseMaterial = Material.Object;
}

FVector AParcoursCourse::GetStart() const
{
	return GetActorTransform().TransformPosition(ParcoursCore::CourseStart());
}

void AParcoursCourse::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const FLinearColor Colors[] = {
		FLinearColor(0.11f, 0.115f, 0.125f), // Boden
		FLinearColor(0.35f, 0.35f, 0.33f),   // Kaesten
		FLinearColor(0.18f, 0.20f, 0.23f),   // Treppen
		FLinearColor(0.035f, 0.12f, 0.23f),  // Zaeune
		FLinearColor(0.70f, 0.11f, 0.012f) };// Gelaender
	UMaterialInstanceDynamic* Materials[5] = {};
	for (int32 I = 0; I < 5; ++I)
	{
		Materials[I] = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		if (Materials[I])
		{
			Materials[I]->SetVectorParameterValue(TEXT("Color"), Colors[I]);
		}
	}

	TArray<ParcoursCore::FBlock> Blocks;
	ParcoursCore::BuildCourse(Blocks);
	for (const ParcoursCore::FBlock& Block : Blocks)
	{
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
		// Wird beim naechsten OnConstruction automatisch entfernt
		Component->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetupAttachment(SceneRoot);
		Component->SetStaticMesh(CubeMesh);
		Component->SetMaterial(0, Materials[static_cast<int32>(Block.Surface)]);
		Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Component->SetRelativeTransform(FTransform(FRotator(Block.Pitch, 0.0, 0.0), Block.Center, Block.Size * 0.01));
		Component->RegisterComponent();
	}
}

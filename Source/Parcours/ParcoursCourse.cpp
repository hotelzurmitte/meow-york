#include "ParcoursCourse.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ParcoursCore.h"
#include "ParcoursLook.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectGlobals.h"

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
	Sun->LightSourceAngle = 2.2f; // grosse Sonnenscheibe: weiche Schatten, je weiter weg, desto weicher
	Sun->VolumetricScatteringIntensity = 2.5f; // Lichtstrahlen im Dunst

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("Himmelslicht"));
	SkyLight->SetupAttachment(SceneRoot);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphaere"));
	Atmosphere->SetupAttachment(SceneRoot);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Dunst"));
	Fog->SetupAttachment(SceneRoot);
	Fog->FogDensity = 0.012f;
	Fog->FogHeightFalloff = 0.05f;
	Fog->FogCutoffDistance = 150000.0f; // der HDRI-Himmel bleibt klar
	Fog->bEnableVolumetricFog = true;   // volumetrisches Licht
	Fog->VolumetricFogScatteringDistribution = 0.55f;
	Fog->VolumetricFogExtinctionScale = 2.0f;
	Fog->VolumetricFogDistance = 5000.0f;

	SkyDome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HDRI_Kuppel"));
	SkyDome->SetupAttachment(SceneRoot);
	SkyDome->SetMobility(EComponentMobility::Movable);
	SkyDome->SetRelativeScale3D(FVector(4000.0, 4000.0, 4000.0));
	SkyDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyDome->SetCastShadow(false);
	SkyDome->bAffectDistanceFieldLighting = false;
	SkyDome->bAffectDynamicIndirectLighting = false;
	SkyDome->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	SkyDome->SetStaticMesh(Sphere.Object);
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

	ApplySky();

	struct FLook
	{
		const TCHAR* Material;
		FLinearColor Plain;  // ohne Material: einfarbig
		FLinearColor Tint;   // mit Material: Einfaerbung der Textur
		float Wetness;
	};
	const FLook Looks[] = {
		{ TEXT("M_Beton"), FLinearColor(0.11f, 0.115f, 0.125f), FLinearColor(0.52f, 0.52f, 0.53f), 0.0f }, // Boden
		{ TEXT("M_Beton"), FLinearColor(0.35f, 0.35f, 0.33f), FLinearColor(1.02f, 1.0f, 0.96f), 0.0f },    // Kaesten
		{ TEXT("M_Beton"), FLinearColor(0.18f, 0.20f, 0.23f), FLinearColor(0.66f, 0.68f, 0.72f), 0.0f },   // Treppen
		{ TEXT("M_Lack"), FLinearColor(0.035f, 0.12f, 0.23f), FLinearColor(0.07f, 0.19f, 0.30f), 0.0f },   // Zaeune
		{ TEXT("M_Lack"), FLinearColor(0.70f, 0.11f, 0.012f), FLinearColor(0.82f, 0.20f, 0.035f), 0.0f },  // Gelaender
		{ TEXT("M_Beton"), FLinearColor(0.05f, 0.055f, 0.06f), FLinearColor(0.50f, 0.50f, 0.50f), 1.0f } };// Nass
	constexpr int32 NumLooks = 6;
	UMaterialInstanceDynamic* Materials[NumLooks] = {};
	for (int32 I = 0; I < NumLooks; ++I)
	{
		UMaterialInterface* Art = ParcoursLook::Load(Looks[I].Material);
		Materials[I] = UMaterialInstanceDynamic::Create(Art ? Art : BaseMaterial.Get(), this);
		if (Materials[I])
		{
			Materials[I]->SetVectorParameterValue(TEXT("Color"), Art ? Looks[I].Tint : Looks[I].Plain);
			Materials[I]->SetScalarParameterValue(TEXT("Naesse"), Looks[I].Wetness);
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

void AParcoursCourse::ApplySky()
{
	UMaterialInterface* Art = ParcoursLook::Load(TEXT("M_Himmel"));
	UTextureCube* Cube = Art ? LoadObject<UTextureCube>(nullptr, TEXT("/Game/Parcours/HDRI_Himmel.HDRI_Himmel"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	const bool bHdri = Cube != nullptr;

	SkyDome->SetVisibility(bHdri);
	Atmosphere->SetVisibility(!bHdri); // ohne HDRI: Unreals berechneter Himmel
	if (!bHdri)
	{
		return;
	}
	if (UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Art, this))
	{
		const FVector ToSun = Sun->GetForwardVector() * -1.0; // Sonne im Bild sitzt immer dort, wo das Licht herkommt
		Material->SetVectorParameterValue(TEXT("Sonne"), FLinearColor(static_cast<float>(ToSun.X), static_cast<float>(ToSun.Y), static_cast<float>(ToSun.Z)));
		SkyDome->SetMaterial(0, Material);
	}
	SkyLight->bRealTimeCapture = false;
	SkyLight->SourceType = ESkyLightSourceType::SLS_SpecifiedCubemap;
	SkyLight->SetCubemap(Cube);
}

void AParcoursCourse::SetPlanarReflection(bool bEnable)
{
	if (bEnable == IsPlanarReflection())
	{
		return;
	}
	const auto SetVariable = [](const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value);
		}
	};
	if (bEnable)
	{
		// Ueber den Klassennamen, damit das Projekt auch baut, falls Epic den Header verschiebt
		UClass* PlanarClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.PlanarReflection"));
		if (!PlanarClass)
		{
			return;
		}
		const FVector Location = GetActorTransform().TransformPosition(ParcoursCore::WetCenter() + FVector(0.0, 0.0, 1.2));
		PlanarActor = GetWorld()->SpawnActor<AActor>(PlanarClass, FTransform(GetActorRotation(), Location));
		if (!PlanarActor)
		{
			return;
		}
		PlanarActor->SetActorScale3D(FVector(3.0, 2.0, 1.0));
	}
	else
	{
		PlanarActor->Destroy();
		PlanarActor = nullptr;
	}
	// UE 5.8 zeichnet Planar Reflections nur ohne Lumen. 1 = Lumen, 2 = Screen Space, 0 = aus.
	SetVariable(TEXT("r.DynamicGlobalIlluminationMethod"), bEnable ? 2 : 1);
	SetVariable(TEXT("r.ReflectionMethod"), bEnable ? 0 : 1);
}

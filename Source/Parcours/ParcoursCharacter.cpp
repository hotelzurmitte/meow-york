#include "ParcoursCharacter.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ParcoursCourse.h"
#include "ParcoursLook.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Weltabfragen des Bewegungskerns ueber Unreals Kollision
	class FUnrealQuery : public ParcoursCore::IQuery
	{
	public:
		FUnrealQuery(const UWorld* InWorld, const AActor* Self)
			: World(InWorld), Params(SCENE_QUERY_STAT(Parcours), false, Self)
		{
		}

		virtual ParcoursCore::FRayHit Ray(const FVector& A, const FVector& B) const override
		{
			ParcoursCore::FRayHit Out;
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, A, B, ECC_Pawn, Params))
			{
				Out.bHit = true;
				Out.bInside = Hit.bStartPenetrating;
				Out.Point = Hit.ImpactPoint;
				Out.Normal = Hit.ImpactNormal;
			}
			return Out;
		}

		virtual bool CapsuleFree(const FVector& Feet, double Radius, double Height) const override
		{
			const FCollisionShape Shape = FCollisionShape::MakeCapsule(static_cast<float>(Radius), static_cast<float>(Height * 0.5));
			return !World->OverlapBlockingTestByChannel(Feet + FVector(0.0, 0.0, Height * 0.5), FQuat::Identity, ECC_Pawn, Shape, Params);
		}

	private:
		const UWorld* World;
		FCollisionQueryParams Params;
	};
}

AParcoursCharacter::AParcoursCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;

	const ParcoursCore::FTuning Tune;
	GetCapsuleComponent()->InitCapsuleSize(static_cast<float>(Tune.Radius), static_cast<float>(Tune.Height * 0.5));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->GravityScale = 1.15f; // passt zu FTuning::Gravity
	Move->MaxAcceleration = 2200.0f;
	Move->BrakingDecelerationWalking = 1700.0f;
	Move->GroundFriction = 7.0f;
	Move->MaxStepHeight = 45.0f;
	Move->AirControl = 0.35f;
	Move->BrakingDecelerationFalling = 0.0f;
	Move->bOrientRotationToMovement = false;
	Move->SetWalkableFloorAngle(50.0f);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Bodycam"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->bUsePawnControlRotation = false;
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CylinderMesh = Cylinder.Object;
	SphereMesh = Sphere.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	PlaneMesh = Plane.Object;
	CubeMesh = Cube.Object;
	BaseMaterial = Material.Object;
}

void AParcoursCharacter::BeginPlay()
{
	Super::BeginPlay();

	StartFeet = GetFeet();
	StartYaw = LookYaw = GetActorRotation().Yaw;

	// ---- Bodycam-Look
	Camera->SetFieldOfView(FieldOfView);
	Camera->PostProcessBlendWeight = 1.0f;
	FPostProcessSettings& P = Camera->PostProcessSettings;
	P.bOverride_MotionBlurAmount = true;
	P.MotionBlurAmount = 0.75f;
	P.bOverride_MotionBlurMax = true;
	P.MotionBlurMax = 8.0f;
	P.bOverride_MotionBlurTargetFPS = true;
	P.MotionBlurTargetFPS = 30; // Belichtung wie bei einer Kamera mit 30 Bildern
	P.bOverride_AmbientOcclusionIntensity = true; // wirkt, wenn Lumen aus ist; mit Lumen steckt sie im Licht
	P.AmbientOcclusionIntensity = 0.8f;
	P.bOverride_AmbientOcclusionRadius = true;
	P.AmbientOcclusionRadius = 90.0f;
	P.bOverride_VignetteIntensity = true;
	P.VignetteIntensity = 0.85f;
	P.bOverride_SceneFringeIntensity = true;
	P.SceneFringeIntensity = 1.6f;
	P.bOverride_FilmGrainIntensity = true;
	P.FilmGrainIntensity = 0.35f;
	P.bOverride_BloomIntensity = true;
	P.BloomIntensity = 0.9f;
	P.bOverride_AutoExposureBias = true;
	P.AutoExposureBias = 0.4f; // leicht ueberstrahlter Himmel
	P.bOverride_AutoExposureSpeedUp = true;
	P.AutoExposureSpeedUp = 4.0f;
	P.bOverride_AutoExposureSpeedDown = true;
	P.AutoExposureSpeedDown = 2.0f;
	P.bOverride_ColorSaturation = true;
	P.ColorSaturation = FVector4(0.88, 0.88, 0.88, 1.0);
	P.bOverride_ColorContrast = true;
	P.ColorContrast = FVector4(1.08, 1.08, 1.08, 1.0);

	// Weitwinkel-Verzerrung. Der Name der Variable hat sich zwischen den UE5-Versionen geaendert.
	for (const TCHAR* Name : { TEXT("r.LensDistortion.Panini.D"), TEXT("r.Upscale.Panini.D") })
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(LensDistortion);
			break;
		}
	}
}

void AParcoursCharacter::UpdateScreenEffects()
{
	const float Pain = bPainEffects ? static_cast<float>(Rig.View.Pain) : 0.0f;
	const float Split = bPainEffects ? static_cast<float>(Rig.View.Split) : 0.0f;
	FPostProcessSettings& P = Camera->PostProcessSettings;

	const double Saturation = FMath::Lerp(0.88f, 0.0f, FMath::Min(Pain * 1.25f, 1.0f));
	P.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.0);
	P.SceneFringeIntensity = 1.6f + 14.0f * Split;
	P.VignetteIntensity = 0.85f + 0.6f * Pain;

	// Geschwindigkeitsgefuehl: mehr Bewegungsunschaerfe und etwas weiteres Bild bei Tempo und im Fall
	P.MotionBlurAmount = FMath::Lerp(MotionBlurSlow, MotionBlurFast, SpeedLook);
	Camera->SetFieldOfView(FieldOfView + SpeedFieldOfView * SpeedLook);

	// Unschaerfe ueber die Tiefenschaerfe: Fokus direkt vor der Linse, Blende oeffnet sich mit dem Schmerz.
	const float Blur = Pain * Pain;
	const bool bBlur = Blur > 0.01f;
	P.bOverride_DepthOfFieldFocalDistance = bBlur;
	P.bOverride_DepthOfFieldFstop = bBlur;
	P.bOverride_DepthOfFieldSensorWidth = bBlur;
	if (bBlur)
	{
		P.DepthOfFieldFocalDistance = 25.0f;
		P.DepthOfFieldSensorWidth = 36.0f;
		P.DepthOfFieldFstop = FMath::Lerp(16.0f, 0.9f, FMath::Sqrt(Blur));
	}
}

FVector AParcoursCharacter::GetFeet() const
{
	return GetActorLocation() - FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void AParcoursCharacter::SetFeet(const FVector& Feet)
{
	SetActorLocation(Feet + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), false, nullptr, ETeleportType::TeleportPhysics);
}

void AParcoursCharacter::ReadInput(float DeltaSeconds)
{
	InputNow = ParcoursCore::FInputState();
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		InputNow.Yaw = LookYaw;
		InputNow.Pitch = LookPitch;
		return;
	}

	// Tasten werden direkt abgefragt: das Projekt braucht dadurch keine Input-Assets.
	const auto Down = [PC](const FKey& Key) { return PC->IsInputKeyDown(Key); };
	const auto Pressed = [PC](const FKey& Key) { return PC->WasInputKeyJustPressed(Key); };
	const auto Stick = [PC](const FKey& Key)
	{
		const double Value = PC->GetInputAnalogKeyState(Key);
		return FMath::Abs(Value) > 0.18 ? Value : 0.0;
	};

	double Forward = Stick(EKeys::Gamepad_LeftY) + (Down(EKeys::W) || Down(EKeys::Up) ? 1.0 : 0.0) - (Down(EKeys::S) || Down(EKeys::Down) ? 1.0 : 0.0);
	double Right = Stick(EKeys::Gamepad_LeftX) + (Down(EKeys::D) || Down(EKeys::Right) ? 1.0 : 0.0) - (Down(EKeys::A) || Down(EKeys::Left) ? 1.0 : 0.0);
	const double Length = FMath::Sqrt(Forward * Forward + Right * Right);
	if (Length > 1.0)
	{
		Forward /= Length;
		Right /= Length;
	}

	if (Pressed(EKeys::PageUp)) { MouseSensitivity *= 1.15f; }
	if (Pressed(EKeys::PageDown)) { MouseSensitivity /= 1.15f; }
	float MouseX = 0.0f, MouseY = 0.0f;
	PC->GetInputMouseDelta(MouseX, MouseY);
	LookYaw += MouseX * MouseSensitivity + Stick(EKeys::Gamepad_RightX) * 170.0 * DeltaSeconds;
	LookPitch += MouseY * MouseSensitivity + Stick(EKeys::Gamepad_RightY) * 120.0 * DeltaSeconds;
	LookPitch = FMath::Clamp(LookPitch, -85.0, 80.0);
	PC->SetControlRotation(FRotator(LookPitch, LookYaw, 0.0));

	const FRotationMatrix Basis(FRotator(0.0, LookYaw, 0.0));
	InputNow.Forward = Forward;
	InputNow.Right = Right;
	InputNow.MoveDir = Basis.GetScaledAxis(EAxis::X) * Forward + Basis.GetScaledAxis(EAxis::Y) * Right;
	InputNow.Yaw = LookYaw;
	InputNow.Pitch = LookPitch;
	InputNow.bJumpPressed = Pressed(EKeys::SpaceBar) || Pressed(EKeys::Gamepad_FaceButton_Bottom);
	InputNow.bJumpHeld = Down(EKeys::SpaceBar) || Down(EKeys::Gamepad_FaceButton_Bottom);
	InputNow.bDropPressed = Pressed(EKeys::LeftControl) || Pressed(EKeys::C) || Pressed(EKeys::Gamepad_FaceButton_Right);
	InputNow.bWalk = Down(EKeys::LeftShift);

	if (Pressed(EKeys::P)) { TogglePlanarReflection(); }
	if (Pressed(EKeys::R) || Pressed(EKeys::Gamepad_Special_Left))
	{
		ResetToStart();
	}
}

void AParcoursCharacter::ResetToStart()
{
	bKinematic = false;
	Motor.Reset();
	Rig.Reset();
	Dust.Reset();
	LookYaw = StartYaw;
	LookPitch = 0.0;
	LastDamage = 0.0f;
	InputNow = ParcoursCore::FInputState();
	InputNow.Yaw = LookYaw;
	SetFeet(StartFeet);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
}

void AParcoursCharacter::ApplyCommand(const ParcoursCore::FOutput& Out, float DeltaSeconds)
{
	using namespace ParcoursCore;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = static_cast<float>(Out.MaxSpeed);

	switch (Out.Command)
	{
	case ECommand::Kinematic:
		// Klettern: der Bewegungskern fuehrt die Kapsel, CharacterMovement pausiert.
		if (!bKinematic)
		{
			bKinematic = true;
			Move->StopMovementImmediately();
			Move->DisableMovement();
		}
		BodyState.Velocity = (Out.Feet - GetFeet()) / FMath::Max(static_cast<double>(DeltaSeconds), 0.001);
		SetFeet(Out.Feet);
		break;

	case ECommand::Release:
		bKinematic = false;
		SetFeet(Out.Feet);
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = Out.Velocity;
		BodyState.Velocity = Out.Velocity;
		break;

	case ECommand::Jump:
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = Out.Velocity;
		BodyState.Velocity = Out.Velocity;
		break;

	case ECommand::Bump: // von der Wand abprallen
		Move->Velocity = Out.Velocity;
		BodyState.Velocity = Out.Velocity;
		break;

	case ECommand::Locomote:
		AddMovementInput(Out.Steer, 1.0f);
		break;
	}
}

void AParcoursCharacter::Tick(float DeltaSeconds)
{
	// CharacterMovement tickt vor dem Actor: die Position ist hier bereits die dieses Bildes.
	Super::Tick(DeltaSeconds);

	ReadInput(DeltaSeconds);
	if (GetFeet().Z < StartFeet.Z - 1500.0)
	{
		ResetToStart();
	}

	BodyState.Feet = GetFeet();
	if (!bKinematic)
	{
		BodyState.Velocity = GetCharacterMovement()->Velocity;
	}
	BodyState.bGrounded = !bKinematic && GetCharacterMovement()->IsMovingOnGround();

	const FUnrealQuery Query(GetWorld(), this);
	const ParcoursCore::FOutput Out = Motor.Step(DeltaSeconds, Query, InputNow, BodyState);
	ApplyCommand(Out, DeltaSeconds);
	if (Out.Damage > 0.0)
	{
		LastDamage = static_cast<float>(Out.Damage); // hier spaeter Lebenspunkte abziehen
	}
	BodyState.Feet = GetFeet();

	Rig.CameraShake = CameraShake;
	Rig.Update(DeltaSeconds, Motor, InputNow, BodyState, &Query);
	const float SpeedNow = static_cast<float>(FMath::Clamp((BodyState.Velocity.Size() - 250.0) / 550.0, 0.0, 1.0));
	SpeedLook += (SpeedNow - SpeedLook) * FMath::Clamp(DeltaSeconds * 5.0f, 0.0f, 1.0f);
	Dust.Amount = DustAmount;
	Dust.Update(DeltaSeconds, Motor, Rig, BodyState, Query);

	UpdateScreenEffects();
	DrawBody();
	DrawDust();
	Camera->SetWorldLocationAndRotation(Rig.View.Location, FRotator(Rig.View.Pitch, Rig.View.Yaw, Rig.View.Roll));
}

void AParcoursCharacter::DrawBody()
{
	using namespace ParcoursCore;

	if (PartComponents.Num() == 0)
	{
		const FLinearColor Colors[] = {
			FLinearColor(0.57f, 0.25f, 0.13f),   // Haut
			FLinearColor(0.022f, 0.025f, 0.033f), // T-Shirt
			FLinearColor(0.04f, 0.05f, 0.085f),  // Hose
			FLinearColor(0.75f, 0.75f, 0.72f) }; // Schuhe
		UMaterialInstanceDynamic* Materials[4] = {};
		for (int32 I = 0; I < 4; ++I)
		{
			UMaterialInterface* Art = ParcoursLook::Load(I == 0 ? TEXT("M_Haut") : TEXT("M_Stoff"));
			Materials[I] = UMaterialInstanceDynamic::Create(Art ? Art : BaseMaterial.Get(), this);
			if (Materials[I])
			{
				Materials[I]->SetVectorParameterValue(TEXT("Color"), Art && I == 0 ? FLinearColor(0.72f, 0.88f, 1.0f) : Colors[I]);
			}
		}
		for (const FPart& Part : Rig.Parts)
		{
			UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetupAttachment(GetCapsuleComponent());
			Component->SetUsingAbsoluteLocation(true);
			Component->SetUsingAbsoluteRotation(true);
			Component->SetUsingAbsoluteScale(true);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetStaticMesh(Part.Shape == EShape::Sphere ? SphereMesh.Get() : Part.Shape == EShape::Box ? CubeMesh.Get() : CylinderMesh.Get());
			Component->SetMaterial(0, Materials[static_cast<int32>(Part.Tint)]);
			Component->bOwnerNoSee = Part.bShadowOnly;
			Component->bCastHiddenShadow = Part.bShadowOnly;
			Component->RegisterComponent();
			PartComponents.Add(Component);
		}
	}

	for (int32 I = 0; I < PartComponents.Num() && I < Rig.Parts.Num(); ++I)
	{
		const FPart& Part = Rig.Parts[I];
		const FVector Axis = Part.B - Part.A;
		const double Length = Axis.Size();
		FQuat Rotation = FQuat::Identity;
		FVector Scale(Part.RadiusSide * 0.02, Part.RadiusUp * 0.02, Part.RadiusSide * 0.02); // Grundformen sind 100 cm gross
		if (Part.Shape != EShape::Sphere && Length > 0.01)
		{
			Rotation = FRotationMatrix::MakeFromZX(Axis, Part.Side).ToQuat();
			Scale.Z = Length * 0.01;
		}
		PartComponents[I]->SetWorldTransform(FTransform(Rotation, (Part.A + Part.B) * 0.5, Scale));
	}
}

void AParcoursCharacter::DrawDust()
{
	using namespace ParcoursCore;

	if (!bDustReady)
	{
		bDustReady = true;
		UMaterialInterface* DustArt = ParcoursLook::Load(TEXT("M_Staub"));
		UMaterialInterface* DirtArt = ParcoursLook::Load(TEXT("M_Dreck"));
		const auto Make = [this](UStaticMesh* Mesh, UMaterialInterface* Material, int32 Count) -> UInstancedStaticMeshComponent*
		{
			if (!Mesh || !Material)
			{
				return nullptr;
			}
			UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetupAttachment(GetCapsuleComponent());
			Component->SetUsingAbsoluteLocation(true);
			Component->SetUsingAbsoluteRotation(true);
			Component->SetUsingAbsoluteScale(true);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCastShadow(false);
			Component->SetStaticMesh(Mesh);
			Component->SetMaterial(0, Material);
			Component->NumCustomDataFloats = 2;
			Component->RegisterComponent();
			for (int32 I = 0; I < Count; ++I)
			{
				Component->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001, 0.0001, 0.0001)), true);
				Component->SetCustomDataValue(I, 1, static_cast<float>(I) * 0.137f, false);
			}
			return Component;
		};
		DustMesh = Make(PlaneMesh, DustArt, FDust::NumDust + FDust::NumMote);
		DirtMesh = Make(CubeMesh, DirtArt, FDust::NumDirt);
	}
	if (Dust.Grains.Num() == 0)
	{
		return;
	}

	const FVector Eye = Rig.View.Location;
	const auto Place = [&Eye](UInstancedStaticMeshComponent* Component, int32 Instance, const FGrain& Grain, bool bFacing, bool bLast)
	{
		const double Opacity = Grain.Opacity();
		FQuat Rotation = FQuat::Identity;
		FVector Scale(0.0001, 0.0001, 0.0001);
		if (Opacity > 0.003)
		{
			const double S = Grain.Size * 0.02;
			Scale = FVector(S, S, S);
			if (bFacing) // Flaeche schaut immer zur Kamera
			{
				Rotation = FRotationMatrix::MakeFromZ(Eye - Grain.Point).ToQuat();
			}
		}
		Component->SetCustomDataValue(Instance, 0, static_cast<float>(Opacity), false);
		Component->UpdateInstanceTransform(Instance, FTransform(Rotation, Grain.Point, Scale), true, bLast, true);
	};

	if (DustMesh)
	{
		constexpr int32 Total = FDust::NumDust + FDust::NumMote;
		for (int32 I = 0; I < Total; ++I)
		{
			const int32 Source = I < FDust::NumDust ? I : I + FDust::NumDirt; // Kruemel ueberspringen
			Place(DustMesh, I, Dust.Grains[Source], true, I == Total - 1);
		}
	}
	if (DirtMesh)
	{
		for (int32 I = 0; I < FDust::NumDirt; ++I)
		{
			Place(DirtMesh, I, Dust.Grains[FDust::NumDust + I], false, I == FDust::NumDirt - 1);
		}
	}
}

void AParcoursCharacter::TogglePlanarReflection()
{
	for (TActorIterator<AParcoursCourse> It(GetWorld()); It; ++It)
	{
		It->SetPlanarReflection(!It->IsPlanarReflection());
		break;
	}
}

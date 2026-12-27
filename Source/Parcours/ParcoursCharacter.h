// Spielfigur: verbindet den Bewegungskern (ParcoursCore) mit Unreals CharacterMovement,
// zeichnet den Koerper aus Grundformen und fuehrt die Bodycam.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ParcoursCore.h"
#include "ParcoursCharacter.generated.h"

class UCameraComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class PARCOURS_API AParcoursCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AParcoursCharacter();

	virtual void Tick(float DeltaSeconds) override;

	/** Drehung pro Mauseinheit. Im Spiel mit Bild auf / Bild ab aenderbar. */
	UPROPERTY(EditAnywhere, Category = "Parcours")
	float MouseSensitivity = 2.5f;

	/** Sichtfeld der Kamera in Grad. */
	UPROPERTY(EditAnywhere, Category = "Parcours")
	float FieldOfView = 112.0f;

	/** 0 = ruhiges Bild, 1 = Bodycam. */
	UPROPERTY(EditAnywhere, Category = "Parcours")
	float CameraShake = 1.0f;

	/** Staerke der Weitwinkel-Verzerrung (Panini). 0 = aus. */
	UPROPERTY(EditAnywhere, Category = "Parcours")
	float LensDistortion = 0.45f;

	/** Harte Landung: Bild wird grau und unscharf, RGB-Versatz. Humpeln und Wackeln stecken im Bewegungskern. */
	UPROPERTY(EditAnywhere, Category = "Parcours")
	bool bPainEffects = true;

	/** Schaden der letzten harten Landung (0..100). Vorbereitet, noch ohne Lebenspunkte. */
	float GetLastDamage() const { return LastDamage; }

	double GetSpeed() const { return BodyState.Velocity.Size2D(); }
	const ParcoursCore::FMotor& GetMotor() const { return Motor; }

protected:
	virtual void BeginPlay() override;

private:
	void ReadInput(float DeltaSeconds);
	void ApplyCommand(const ParcoursCore::FOutput& Out, float DeltaSeconds);
	void UpdateScreenEffects();
	void DrawBody();
	void ResetToStart();
	FVector GetFeet() const;
	void SetFeet(const FVector& Feet);

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PartComponents;

	ParcoursCore::FMotor Motor;
	ParcoursCore::FRig Rig;
	ParcoursCore::FInputState InputNow;
	ParcoursCore::FBodyState BodyState;

	FVector StartFeet = FVector::ZeroVector;
	double StartYaw = 0.0;
	double LookYaw = 0.0;
	double LookPitch = 0.0;
	bool bKinematic = false;
	float LastDamage = 0.0f;
};

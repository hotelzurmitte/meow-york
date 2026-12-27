// Testlevel "Parcours": baut sich aus Grundformen selbst auf. Kann auch im Editor in jede Map gezogen werden.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ParcoursCourse.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInterface;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class PARCOURS_API AParcoursCourse : public AActor
{
	GENERATED_BODY()

public:
	AParcoursCourse();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Startpunkt (Fuesse) in Weltkoordinaten */
	FVector GetStart() const;

	/** Wechselt die Spiegelung nasser Flaechen: Lumen (mit Lumen-Licht) oder Planar Reflection (ohne Lumen, in UE 5.8 noetig). */
	void SetPlanarReflection(bool bEnable);
	bool IsPlanarReflection() const { return PlanarActor != nullptr; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Parcours")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category = "Parcours")
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere, Category = "Parcours")
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere, Category = "Parcours")
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY(VisibleAnywhere, Category = "Parcours")
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	/** Kuppel mit dem HDRI-Himmel, nur sichtbar, wenn das Himmelsmaterial vorhanden ist */
	UPROPERTY(VisibleAnywhere, Category = "Parcours")
	TObjectPtr<UStaticMeshComponent> SkyDome;

	UPROPERTY(Transient)
	TObjectPtr<AActor> PlanarActor;

	void ApplySky();

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;
};

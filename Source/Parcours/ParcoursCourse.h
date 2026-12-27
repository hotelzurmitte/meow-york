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

UCLASS()
class PARCOURS_API AParcoursCourse : public AActor
{
	GENERATED_BODY()

public:
	AParcoursCourse();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Startpunkt (Fuesse) in Weltkoordinaten */
	FVector GetStart() const;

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

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;
};

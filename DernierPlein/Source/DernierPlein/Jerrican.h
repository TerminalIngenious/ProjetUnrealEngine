#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Jerrican.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class URotatingMovementComponent;

/**
 * Jerrican qui tourne sur lui-meme et disparait quand la voiture du joueur passe dessus.
 * A glisser dans la map depuis Place Actors (chercher "Jerrican").
 */
UCLASS()
class DERNIERPLEIN_API AJerrican : public AActor
{
	GENERATED_BODY()

public:
	AJerrican();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	/** Zone de detection : la voiture doit entrer dedans. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Jerrican")
	TObjectPtr<USphereComponent> Detection;

	/** Visuel (un cube pour l'instant, a remplacer par un vrai jerrican). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Jerrican")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Fait tourner le jerrican sur lui-meme. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Jerrican")
	TObjectPtr<URotatingMovementComponent> Rotation;

	/** Vitesse de rotation en degres par seconde. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jerrican")
	float VitesseRotation = 90.f;

	/** Rayon de detection en cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jerrican")
	float RayonDetection = 200.f;

	/** Essence rendue au joueur (servira pour la jauge). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jerrican")
	float QuantiteEssence = 25.f;

	/** Appele juste avant que le jerrican disparaisse : a utiliser en Blueprint pour un son, un effet... */
	UFUNCTION(BlueprintImplementableEvent, Category = "Jerrican")
	void OnRamasse(AActor* Ramasseur);

	UFUNCTION()
	void OnDetectionOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

private:
	void Ramasser(AActor* Ramasseur);

	bool bRamasse = false;
};

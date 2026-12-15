#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StationService.generated.h"

class UStaticMeshComponent;

/**
 * Station-service : un disque bleu au sol + une pompe jaune.
 * Quand la voiture du joueur est arretee sur le disque, la jauge d'essence se remplit.
 * A glisser dans la map depuis Place Actors (chercher "Station Service").
 */
UCLASS()
class DERNIERPLEIN_API AStationService : public AActor
{
	GENERATED_BODY()

public:
	AStationService();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<USceneComponent> Racine;

	/** Disque au sol : la zone ou il faut s'arreter. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<UStaticMeshComponent> Zone;

	/** Pompe a essence (decor provisoire). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<UStaticMeshComponent> Pompe;

	/** Rayon de la zone de plein, en cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station", meta = (ClampMin = "100"))
	float Rayon = 400.f;

	/** Essence ajoutee par seconde, en %. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station")
	float VitesseRemplissage = 20.f;

	/** Au-dessus de cette vitesse (km/h), le plein ne se fait pas : il faut s'arreter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station")
	float VitesseMaxKmh = 10.f;

private:
	void Afficher(const FColor& Couleur, const FString& Texte) const;
};

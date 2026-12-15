#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CarrosserieTwingo.generated.h"

/**
 * Habille la voiture du joueur avec la Renault Twingo (Content/Vehicles/Twingo).
 * La voiture du template reste dessous pour la physique, mais devient invisible.
 * La Twingo est automatiquement mise a l'echelle et centree sur la voiture.
 *
 * Modele : "Renault Twingo" par GraveDiggerMonsterTruck (Sketchfab), licence CC BY.
 */
UCLASS(ClassGroup = (DernierPlein), meta = (BlueprintSpawnableComponent))
class DERNIERPLEIN_API UCarrosserieTwingo : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Rotation en plus si la Twingo roule a l'envers (mettre 180) ou de travers (90 / -90). */
	static constexpr float LacetSupplementaire = 0.f;

	/** Longueur de la Twingo par rapport a la voiture d'origine (1 = meme longueur). */
	static constexpr float Proportion = 0.92f;

	/** Pose la Twingo sur la voiture (ne fait rien si c'est deja fait). */
	void Construire();

protected:
	virtual void BeginPlay() override;

private:
	bool bConstruite = false;
};

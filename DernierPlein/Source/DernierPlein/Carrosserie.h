#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Carrosserie.generated.h"

/**
 * Habille la voiture du joueur avec un modele 3D importe (dossier Content/Vehicles/...).
 * La voiture du template reste dessous pour la physique, mais devient invisible.
 * Le modele est automatiquement mis a l'echelle et centre sur la voiture.
 *
 * Les roues sont trouvees toutes seules dans le modele (noms contenant wheel, tire, tyre, rim, roue, pneu, jante) :
 * - roues separees (une par roue) : elles tournent et braquent ;
 * - roues d'un seul bloc (les 4 pneus dans le meme objet) : remplacees par 4 roues generees qui tournent et braquent.
 */
UCLASS(ClassGroup = (DernierPlein))
class DERNIERPLEIN_API UCarrosserie : public USceneComponent
{
	GENERATED_BODY()

public:
	UCarrosserie();

	/**
	 * Pose le modele sur la voiture.
	 * @param Dossier         chemin du dossier du modele, ex. /Game/Vehicles/Lada
	 * @param RouesForcees    noms de morceaux a traiter comme des roues (si leur nom ne le dit pas, ex. Object_2)
	 * @param Proportion      longueur du modele par rapport a la voiture de base (1 = meme longueur)
	 * @param TourEnPlus      rotation en plus, en degres (180 si le modele arrive a l'envers)
	 */
	void Construire(const FString& Dossier, const TArray<FString>& RouesForcees, float Proportion = 0.92f, float TourEnPlus = 0.f);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void CreerRouesGenerees(const FBox& BoitePneus);
	void CreerRoueSeparee(const TArray<class UStaticMesh*>& Morceaux, const FBox& Boite);
	bool EstALAvant(const FVector& Centre) const;

	struct FRoue
	{
		TWeakObjectPtr<USceneComponent> Braquage;
		TWeakObjectPtr<USceneComponent> Rotation;
		bool bAvant = false;
		float Rayon = 30.f; // dans les unites du modele
	};
	TArray<FRoue> Roues;

	bool bConstruite = false;
	float Echelle = 1.f;           // echelle appliquee au modele
	float Distance = 0.f;          // distance parcourue (cm), pour faire tourner les roues
	float LacetRoues = 0.f;        // orientation "vers l'avant" dans le repere du modele
	FVector AvantModele = FVector::ForwardVector;
	FVector CentreModele = FVector::ZeroVector;
};

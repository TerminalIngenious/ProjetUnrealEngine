#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FinDeZone.generated.h"

class UStaticMeshComponent;

/**
 * Portique a traverser en voiture.
 * - Fin de zone (vert) : annonce la zone suivante et devient le nouveau point de respawn apres une panne.
 * - Arrivee (cocher "Arrivee", rouge) : termine la partie et affiche le bilan.
 * La fleche de l'acteur (axe X, rouge dans l'editeur) doit pointer dans le sens de la course.
 * A glisser dans la map depuis Place Actors (chercher "Fin De Zone").
 */
UCLASS()
class DERNIERPLEIN_API AFinDeZone : public AActor
{
	GENERATED_BODY()

public:
	AFinDeZone();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Nom affiche quand on passe le portique. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	FString NomZoneSuivante = TEXT("Zone 2 : Le lac et les collines");

	/** Coche = ligne d'arrivee (fin de la partie). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	bool bArrivee = false;

	/** Largeur du portique, en cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (ClampMin = "200"))
	float Largeur = 1600.f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<USceneComponent> Racine;

	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UStaticMeshComponent> PoteauGauche;

	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UStaticMeshComponent> PoteauDroit;

	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UStaticMeshComponent> Barre;

private:
	/** Epaisseur de la zone de detection (dans le sens de la course), en cm. */
	static constexpr float Profondeur = 600.f;
	/** Hauteur des poteaux, en cm. */
	static constexpr float HauteurPortique = 500.f;

	bool bPasse = false;
};

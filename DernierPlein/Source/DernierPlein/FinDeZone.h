#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FinDeZone.generated.h"

class UStaticMeshComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class APostProcessVolume;

/**
 * Portique a traverser en voiture.
 * - Fin de zone (vert) : annonce la zone suivante et devient le nouveau point de respawn apres une panne.
 * - Arrivee (cocher "Arrivee", rouge) : termine la partie et affiche le bilan.
 * - "Passer en nuit" coche : en passant le portique, le soleil baisse, le brouillard monte (zone 3).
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

	/** Coche = la nuit tombe quand on passe ce portique (portique d'entree de la zone 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Nuit")
	bool bPasserEnNuit = false;

	/** Lumiere du soleil gardee la nuit (0.03 = 3 % de la lumiere de jour). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Nuit", meta = (EditCondition = "bPasserEnNuit", ClampMin = "0", ClampMax = "1"))
	float LumiereSoleil = 0.03f;

	/** Lumiere du ciel gardee la nuit (0.1 = 10 %). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Nuit", meta = (EditCondition = "bPasserEnNuit", ClampMin = "0", ClampMax = "1"))
	float LumiereCiel = 0.1f;

	/** Epaisseur du brouillard la nuit (0.02 = leger, 0.2 = tres epais). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Nuit", meta = (EditCondition = "bPasserEnNuit", ClampMin = "0"))
	float DensiteBrouillard = 0.08f;

	/** Assombrit l'image (compensation d'exposition), pour que l'oeil ne "s'habitue" pas trop au noir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Nuit", meta = (EditCondition = "bPasserEnNuit"))
	float ExpositionNuit = -2.f;

	/** Duree de la tombee de la nuit, en secondes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Nuit", meta = (EditCondition = "bPasserEnNuit", ClampMin = "0.1"))
	float DureeTransition = 4.f;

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

	// --- Nuit ---
	void CommencerNuit();
	void MettreAJourNuit(float DeltaSeconds);

	float TempsNuit = -1.f;
	TArray<TPair<TWeakObjectPtr<UDirectionalLightComponent>, float>> Soleils;
	TArray<TPair<TWeakObjectPtr<USkyLightComponent>, float>> Ciels;
	TArray<TPair<TWeakObjectPtr<UExponentialHeightFogComponent>, float>> Brouillards;
	TWeakObjectPtr<APostProcessVolume> Exposition;
};

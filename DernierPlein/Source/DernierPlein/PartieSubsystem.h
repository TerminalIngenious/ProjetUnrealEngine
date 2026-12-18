#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PartieSubsystem.generated.h"

class SWidget;
class UGameViewportClient;

/**
 * Deroulement de la partie :
 * - point de respawn (debut de la zone en cours), utilise apres une panne ;
 * - zone en cours, temps, nombre de pannes, jerricans ramasses ;
 * - affichage en bas a gauche + bandeau au centre quand on change de zone ;
 * - ecran d'arrivee avec le bilan, Entree pour rejouer.
 */
UCLASS()
class DERNIERPLEIN_API UPartieSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Appele par une FinDeZone : nouvelle zone et nouveau point de respawn. */
	void ZoneAtteinte(const FString& NomZone, const FTransform& NouveauRespawn);

	/** Appele par la ligne d'arrivee. */
	void Arrivee();

	/** Apres une panne : replace la voiture au debut de la zone avec un peu d'essence. */
	void Respawn();

	/** Fixe la position de depart (et premier point de respawn) et y place la voiture. Utilise par le generateur de monde. */
	void DefinirDepart(const FString& NomZone, const FTransform& Depart);

	/** Nouvelle etape dans un autre lieu : nouveau nom, nouveau respawn, la voiture y est teleportee (sans compter de panne). */
	void ChangerDeLieu(const FString& NomZone, const FTransform& Depart);

	void JerricanRamasse() { ++NbJerricans; }

	UFUNCTION(BlueprintPure, Category = "Partie")
	bool EstTerminee() const { return bTerminee; }

	/** Vrai tant que le joueur choisit sa voiture (chrono et essence a l'arret). */
	UFUNCTION(BlueprintPure, Category = "Partie")
	bool EnSelection() const { return bSelection; }

	UFUNCTION(BlueprintPure, Category = "Partie")
	int32 GetNbPannes() const { return NbPannes; }

	UFUNCTION(BlueprintPure, Category = "Partie")
	int32 GetNbJerricans() const { return NbJerricans; }

	UFUNCTION(BlueprintPure, Category = "Partie")
	FString GetZoneActuelle() const { return ZoneActuelle; }

	/** Temps de course en secondes. */
	UFUNCTION(BlueprintPure, Category = "Partie")
	float GetTemps() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void CreerInterface(UWorld& InWorld);
	void AfficherEcranFin();
	void Banniere(const FString& Texte);
	void TeleporterVoiture(const FTransform& Destination);

	// --- Choix de la voiture ---
	void AfficherSelection();
	void ValiderSelection();
	void AppliquerVoiture();
	bool bSelection = true;
	int32 Surbrillance = 0;
	TSharedPtr<SWidget> EcranSelection;
	/** Garde le dernier choix d'une partie a l'autre. */
	static int32 DernierChoix;
	FString TempsTexte() const;

	/** Essence donnee apres une panne, en %. */
	static constexpr float EssenceRespawn = 50.f;
	/** Duree d'affichage du bandeau central, en secondes. */
	static constexpr float DureeBanniere = 3.f;

	bool bDemarre = false;
	bool bTerminee = false;
	float TempsDepart = 0.f;
	float TempsFin = 0.f;
	int32 NbPannes = 0;
	int32 NbJerricans = 0;
	int32 NbJerricansTotal = 0;
	FString ZoneActuelle = TEXT("Zone 1 : Le parc en ville");
	FTransform PointRespawn;

	FString TexteBanniere;
	float BanniereRestante = 0.f;

	/** Flou de mouvement actuel (0 a 1), lisse. */
	float Flou = 0.f;

	/** FOV de la camera a l'arret (lu au premier passage). */
	float FovBase = -1.f;

	/** Conduite arcade : acceleration, adherence, direction vive, appui, et drift (Shift gauche). */
	void ConduiteArcade(class APawn* Voiture, class UChaosVehicleMovementComponent* Mouvement, class UPrimitiveComponent* Corps, float Vitesse, float DeltaTime);
	TWeakObjectPtr<UObject> VoitureReglee;
	TArray<float> FrictionsOrigine;
	bool bDrift = false;
	bool bDriftApplique = false;

	/** Direction a la souris : volant virtuel (-1 a 1), et ce qui est vraiment applique aux roues (progressif). */
	void DirectionSouris(class APawn* Voiture, class UChaosVehicleMovementComponent* Mouvement, float DeltaTime);
	float VolantSouris = 0.f;
	float VolantApplique = 0.f;
	/** Deplacement de souris pour braquer a fond (plus petit = plus sensible). */
	static constexpr float SensibiliteSouris = 1.f / 220.f;
	static constexpr float LargeurVolant = 260.f;
	TWeakObjectPtr<UObject> CameraReglee;
	TArray<TWeakObjectPtr<UObject>> Bras;
	TArray<FRotator> RotationsBras;

	TSharedPtr<SWidget> Interface;
	TSharedPtr<SWidget> EcranFin;
	TWeakObjectPtr<UGameViewportClient> Viewport;
};

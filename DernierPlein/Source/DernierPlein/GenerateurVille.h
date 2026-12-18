#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenerateurVille.generated.h"

class SWidget;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Une grande ville facon Paris, construite au lancement de la map DernierPlein_Paris.
 *
 *  - Plan inspire de Paris (environ 6 x 5 km) : place de l'Etoile, Champs-Elysees, Concorde, Rivoli,
 *    grands boulevards, rive gauche, la Seine et ses ponts, le peripherique, La Defense.
 *  - Immeubles : les batiments complets du pack City Sample Buildings (Content/CitySampleBuildings),
 *    alignes le long des rues. Style classique en pierre au centre, tours modernes a La Defense.
 *  - Arbres le long des grandes avenues, lampadaires, parcs, monuments (Arc de Triomphe, obelisque,
 *    colonne de la Bastille, tour Eiffel), panneaux de direction aux carrefours.
 *  - Partie : une suite d'objectifs a travers la ville (~15 min), stations et jerricans dans les rues.
 */
UCLASS()
class DERNIERPLEIN_API AGenerateurVille : public AActor
{
	GENERATED_BODY()

public:
	AGenerateurVille();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Position (m, X est / Y nord) de l'objectif en cours, pour la mini-carte. Faux si la partie est finie. */
	bool PositionObjectif(FVector2D& Out) const;

	/** Limitation de vitesse (km/h) de la rue la plus proche d'une position du monde (cm). Pour la future circulation. */
	int32 LimiteVitesse(const FVector& PositionMonde) const;

private:
	// --- Construction ---
	void PreparerLumiere();
	void ConstruireSol();
	void ConstruireRoutes();
	void ConstruireSeine();
	void ConstruireParcs();
	void ConstruireMonuments();
	void ConstruireImmeubles();
	void PlanterArbresEtLampadaires();
	void PlacerPanneaux();
	void PlacerJeu();
	void CalculerItineraires();

	// --- Partie ---
	void ObjectifSuivant();
	void MettreAJourVisibilite();
	FString TexteObjectif() const;
	void CreerAffichage();
	FTransform DepartVers(int32 Noeud, int32 Vers) const;

	// --- Outils ---
	UMaterialInstanceDynamic* Materiau(const FLinearColor& Couleur);
	UInstancedStaticMeshComponent* Couche(UStaticMesh* Mesh, const FLinearColor& Couleur, bool bCollision);
	/** Ajoute un pave (dimensions en cm, centre en cm). */
	int32 Pave(UInstancedStaticMeshComponent* Ism, const FVector& Centre, const FVector& Taille, float Lacet = 0.f, float Tangage = 0.f);

	// --- Objets cassables (lampadaires, panneaux, arbres) : renverses si on les percute vite ---
	struct FCassable
	{
		FVector2D P;                                                   // position (m)
		TArray<TPair<UInstancedStaticMeshComponent*, int32>> Pieces;   // instances qui le composent
		TArray<TWeakObjectPtr<USceneComponent>> Extras;                // textes, etc. (caches quand il casse)
		bool bCasse = false;
	};
	TArray<FCassable> Cassables;
	TMap<FIntPoint, TArray<int32>> CasesCassables;
	int32 NouveauCassable(const FVector2D& P);
	void AjouterPiece(int32 Cassable, UInstancedStaticMeshComponent* Ism, int32 Instance);
	void CasserObjets(float DeltaSeconds);
	void Casser(int32 Index, const FVector& VitesseVoiture);

	// --- Limitations de vitesse ---
	void PlacerLimitations();
	bool PointLibre(const FVector2D& P, double Marge, bool bAutoriserParc = false) const;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MateriauBase;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cylindre;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Cone;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Balise;

	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Couches;

	/** Immeubles a poser : places calculees au depart, poses petit a petit (pour ne pas figer le jeu). */
	struct FAPoser
	{
		UClass* Classe = nullptr;
		FVector Position = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		FVector Centre = FVector::ZeroVector;
		float Echelle = 1.f; // les immeubles moyens sont un peu reduits pour Paris
	};
	TArray<FAPoser> APoser;
	int32 ProchainAPoser = 0;
	void PoserImmeubles();

	/** Immeubles poses (caches quand ils sont loin, pour la fluidite). */
	TArray<TWeakObjectPtr<AActor>> Immeubles;
	TArray<FVector> PositionsImmeubles;
	TArray<bool> ImmeubleVisible;
	float ProchaineVisibilite = 0.f;

	/** Itineraires : pour chaque noeud, la distance (m) jusqu'a chaque autre noeud. */
	TArray<TArray<double>> Distances;

	int32 Objectif = 0;
	bool bVoitureCreee = false;
	bool bTermine = false;
	int32 NbImmeubles = 0;
	int32 NbModeles = 0;

	TSharedPtr<SWidget> Affichage;
	TSharedPtr<SWidget> MiniCarte;
};

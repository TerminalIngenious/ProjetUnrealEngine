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

	/** Limitation de vitesse (km/h) de la rue la plus proche d'une position du monde (cm). */
	int32 LimiteVitesse(const FVector& PositionMonde) const;

	/** Positions (m, X est / Y nord) des voitures de la circulation, pour la mini-carte. */
	void PositionsCirculation(TArray<FVector2D>& Out) const;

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

	// --- Circulation : des voitures qui suivent les rues, a droite, a la vitesse limite ---
	struct FAuto
	{
		TWeakObjectPtr<AActor> Acteur;
		TArray<FVector2D> Chemin;     // trajet en cours (m) : une rue, ou la traversee d'un carrefour
		TArray<double> Cumul;         // longueur cumulee du trajet (m)
		double Avance = 0.0;          // distance parcourue sur le trajet (m)
		int32 Segment = 0;
		bool bCarrefour = false;
		int32 Rue = -1;               // rue en cours (ou d'ou l'on vient, dans un carrefour)
		int32 Sens = 1;               // +1 : de A vers B, -1 : de B vers A
		int32 ProchaineRue = -1;
		int32 ProchainSens = 1;
		double Vitesse = 0.0;         // m/s
		double Facteur = 1.0;         // chaque conducteur roule entre 85 et 100 % de la limite
		double HauteurSol = 0.0;      // cm entre l'origine de la voiture et le bas des roues
		FVector2D Ici = FVector2D::ZeroVector;
		FVector2D Cap = FVector2D(1.0, 0.0);
		float Lacet = 0.f;
	};
	TArray<FAuto> Circulation;
	FRandomStream HasardCirculation;
	void CreerCirculation();
	void MettreAJourCirculation(float DeltaSeconds);
	void TrajetRue(FAuto& Voiture, int32 IndexRue, int32 SensRue) const;
	void TrajetCarrefour(FAuto& Voiture);
	static void Echantillon(const FAuto& Voiture, double Distance, int32& Segment, FVector2D& OutP, FVector2D& OutDir);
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

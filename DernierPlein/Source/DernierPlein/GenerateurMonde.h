#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenerateurMonde.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UDirectionalLightComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class APostProcessVolume;

/** Un point de la ligne centrale d'une route (en metres). */
struct FPointRoute
{
	FVector2D Position;
	FVector2D Direction;
	float Hauteur = 0.f;
	float Distance = 0.f; // depuis le debut de la route
	int32 Route = 0;
};

/** Une route entre deux carrefours. */
struct FRouteMonde
{
	int32 Debut = 0;
	int32 Fin = 0;
	TArray<FVector2D> Passages;   // points de passage entre les deux carrefours
	FString NomDepuisDebut;       // ce qu'affiche le panneau quand on part du debut
	FString NomDepuisFin;         // ... quand on part de la fin
	TArray<float> Stations;       // positions des stations (0..1 le long de la route)
	TArray<FVector2D> Jerricans;  // (position 0..1, decalage lateral en m)
	int32 PremierPoint = 0;       // index dans le tableau des points
	int32 NbPoints = 0;
	float Longueur = 0.f;
};

/**
 * Genere tout le niveau au lancement de la partie :
 * - 6 zones : montagnes, foret (de nuit), ville / desert, prairie, lac ;
 * - un reseau de routes en boucle avec 4 carrefours et des panneaux de direction
 *   (zone, distance jusqu'a l'arrivee, stations sur le chemin) ;
 * - le decor de chaque zone, l'eau du lac, les immeubles de la ville ;
 * - le gameplay : depart dans le desert, stations, jerricans, arrivee en ville.
 *
 * Utilisation : map vide Content/Maps/DernierPlein_Route (le generateur s'ajoute tout seul au lancement).
 * Tout est construit en jeu (Play) : dans l'editeur, la map parait vide, c'est normal.
 */
UCLASS()
class DERNIERPLEIN_API AGenerateurMonde : public AActor
{
	GENERATED_BODY()

public:
	AGenerateurMonde();

	virtual void Tick(float DeltaSeconds) override;

	/** Change la disposition aleatoire du decor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monde")
	int32 Graine = 1234;

	/** A cocher seulement si le sol est invisible ou transparent vu d'en haut. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monde")
	bool bInverserFaces = false;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Monde")
	TObjectPtr<USceneComponent> Racine;

	UPROPERTY(VisibleAnywhere, Category = "Monde")
	TObjectPtr<UProceduralMeshComponent> Terrain;

	UPROPERTY(VisibleAnywhere, Category = "Monde")
	TObjectPtr<UProceduralMeshComponent> Routes;

private:
	// --- Zones (0 Montagnes, 1 Foret, 2 Ville, 3 Desert, 4 Prairie, 5 Lac) ---
	int32 ZoneEn(float X, float Y) const;
	void PoidsZones(float X, float Y, float Poids[6]) const;
	float HauteurBase(float X, float Y) const;
	float HauteurTerrain(float X, float Y) const;
	float ProfondeurLac(float X, float Y) const;
	/** Point de route le plus proche (index), et sa distance. -1 si aucun a moins de 100 m. */
	int32 PointLePlusProche(float X, float Y, float& Distance) const;

	FVector VersMonde(const FVector2D& P, float Hauteur) const { return FVector(P.X, P.Y, Hauteur) * 100.f; }
	/** Point le long d'une route (Fraction 0..1), decale lateralement (m, > 0 = a droite). */
	FVector PointSurRoute(int32 Route, float Fraction, float Decalage, float AuDessus) const;
	FRotator OrientationSurRoute(int32 Route, float Fraction) const;

	// --- Construction ---
	void DefinirReseau();
	void TracerRoutes();
	void ConstruireTerrain();
	void ConstruireRoutes();
	void ConstruireEau();
	void Decorer();
	void PlacerPanneaux();
	void PlacerJeu();
	void CacherSolParDefaut();
	void RendreRealiste();
	void PreparerAmbiance();
	void MettreAJourAmbiance(float DeltaSeconds, bool bNuit);
	void AjouterTriangle(TArray<int32>& Triangles, const TArray<FVector>& Points, int32 A, int32 B, int32 C) const;

	UMaterialInstanceDynamic* Materiau(const FLinearColor& Couleur);
	UInstancedStaticMeshComponent* NouveauDecor(UStaticMesh* Mesh, const FLinearColor& Couleur, bool bCollision);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MateriauBase;

	TArray<FVector2D> Carrefours;
	TArray<FRouteMonde> Reseau;
	TArray<FPointRoute> Points;
	TMap<int64, TArray<int32>> Grille; // points de route ranges par case de 100 m
	int32 Depart = 0;
	int32 Arrivee = 0;

	bool bVoiturePlacee = false;
	int32 ZoneJoueur = -1;

	// --- Ambiance (nuit en foret) ---
	float Nuit = 0.f;
	TArray<TPair<TWeakObjectPtr<UDirectionalLightComponent>, float>> Soleils;
	TArray<TPair<TWeakObjectPtr<USkyLightComponent>, float>> Ciels;
	TArray<TPair<TWeakObjectPtr<UExponentialHeightFogComponent>, float>> Brouillards;
	TWeakObjectPtr<APostProcessVolume> Exposition;
};

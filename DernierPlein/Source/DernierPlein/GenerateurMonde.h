#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenerateurMonde.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;

/**
 * Genere tout le niveau au lancement de la partie :
 * - un terrain en 3 zones bien distinctes : desert (sable, dunes, cactus), montagnes (roche, cols, sapins),
 *   prairie (herbe, collines douces, arbres) ;
 * - une route continue du depart a l'arrivee, avec ligne centrale ;
 * - le decor (formes simples du moteur, en couleur) ;
 * - le gameplay : stations-service, jerricans, portiques de zone, ligne d'arrivee, position de depart.
 *
 * Utilisation : creer une map vide (File > New Level > Basic) et l'enregistrer sous Content/Maps/DernierPlein_Route.
 * Le generateur s'ajoute alors tout seul au lancement (on peut aussi le glisser a la main depuis Place Actors).
 * Tout est construit en jeu (Play) : dans l'editeur, la map parait vide, c'est normal.
 */
UCLASS()
class DERNIERPLEIN_API AGenerateurMonde : public AActor
{
	GENERATED_BODY()

public:
	AGenerateurMonde();

	virtual void Tick(float DeltaSeconds) override;

	/** Longueur de chaque zone en metres, a vol d'oiseau (la route fait un peu plus a cause des virages). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monde", meta = (ClampMin = "500"))
	float LongueurZone = 2200.f;

	/** Change la disposition aleatoire du decor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monde")
	int32 Graine = 1234;

	/** Le soir tombe en entrant dans la prairie (zone 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monde")
	bool bSoirZone3 = true;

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
	TObjectPtr<UProceduralMeshComponent> Route;

private:
	// --- Forme du monde (tout en metres) ---
	float PoidsDesert(float X) const;
	float PoidsPrairie(float X) const;
	float PoidsMontagne(float X) const;
	/** Position laterale (Y) du milieu de la route. */
	float CentreRoute(float X) const;
	/** Pente laterale de la route (dY/dX). */
	float PenteRoute(float X) const;
	/** Altitude de la route. */
	float HauteurRoute(float X) const;
	/** Altitude du terrain en un point. */
	float HauteurTerrain(float X, float Y) const;
	/** Distance d'un point au milieu de la route. */
	float DistanceRoute(float X, float Y) const;
	float Fin() const { return 3.f * LongueurZone; }

	/** Point du monde (en cm) sur la route : Decalage > 0 = a droite, Hauteur = au-dessus de la route. */
	FVector PointRoute(float X, float Decalage, float Hauteur) const;
	/** Point au sol (route ou terrain) a cote de la route, en cm. */
	FVector PointAuSol(float X, float Decalage, float Hauteur) const;
	FRotator OrientationRoute(float X) const;

	// --- Construction ---
	void ConstruireTerrain();
	void ConstruireRoute();
	void Decorer();
	void PlacerJeu();
	void CacherSolParDefaut();
	void AjouterTriangle(TArray<int32>& Triangles, const TArray<FVector>& Points, int32 A, int32 B, int32 C) const;

	UMaterialInstanceDynamic* Materiau(const FLinearColor& Couleur);
	UInstancedStaticMeshComponent* NouveauDecor(UStaticMesh* Mesh, const FLinearColor& Couleur, bool bCollision);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MateriauBase;

	bool bVoiturePlacee = false;
};

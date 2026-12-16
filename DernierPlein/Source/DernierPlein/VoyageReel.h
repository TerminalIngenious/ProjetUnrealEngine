#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VoyageReel.generated.h"

class ACesiumGeoreference;
class ACesium3DTileset;
class ACesiumSunSky;
class SWidget;
class UStaticMeshComponent;

/**
 * Le road trip dans la vraie France (plugin Cesium for Unreal + Google Photorealistic 3D Tiles).
 *
 * Chaque etape est un vrai lieu (Paris, les Alpes, la dune du Pilat, Nice).
 * On part d'un point de depart et on doit rejoindre un objectif (colonne jaune visible de loin,
 * distance et direction affichees en haut de l'ecran). Stations et jerricans sont places
 * a de vraies coordonnees GPS et poses au sol des que le terrain est charge.
 *
 * Deux rendus, a comparer avec la touche T :
 *   - "Propre" (par defaut) : relief reel + photo satellite au sol + immeubles OpenStreetMap
 *     (formes nettes, bonnes hauteurs, plus de voitures garees ni d'arbres "fondus")
 *   - "Photo" : Google Photorealistic 3D Tiles (beau de loin, fondu de pres)
 *
 * Touches : T         = change de rendu
 *           G         = releve la position GPS de la voiture (ecran + fichier Releves.txt du projet)
 *           Page Down = passe a l'etape suivante (pour tester)
 *
 * Cree automatiquement sur la map DernierPlein_France (voir UPartieSubsystem).
 */
UCLASS()
class DERNIERPLEIN_API AVoyageReel : public AActor
{
	GENERATED_BODY()

public:
	AVoyageReel();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EEtat : uint8
	{
		Chargement,   // le monde de l'etape se charge, la voiture attend
		EnRoute,      // on roule vers l'objectif
		Transition,   // ecran noir avant l'etape suivante
		Termine
	};

	struct FObjet
	{
		double Lat = 0.0;
		double Lon = 0.0;
		bool bStation = false;
		TWeakObjectPtr<AActor> Acteur;
		bool bPose = false;    // pose au sol au moins une fois
		bool bAffine = false;  // repose une fois de pres (terrain plus precis)
	};

	void PreparerMonde();
	void CreerCouches();
	void ChangerDeRendu();
	void ReprendreApresRechargement();
	float Progression() const;
	void CommencerEtape(int32 Index);
	void PlacerVoitureAuDepart();
	void EtapeSuivante();
	void MettreAJourObjets();
	void Relever();
	void SurveillerChute(float DeltaSeconds);
	void MettreAJourAnticipation();
	void CreerAffichage();

	/** Position Unreal (approximative, sans le sol) d'un point GPS de l'etape en cours. */
	FVector VersUnreal(double Lat, double Lon) const;
	/** Cherche le sol sous une position : de Dessus cm au-dessus jusqu'a Dessous cm en dessous. */
	bool TrouverSol(const FVector& Autour, FVector& Sol, double Dessus = 200000.0, double Dessous = 200000.0) const;

	APawn* Voiture() const;
	void BloquerVoiture(bool bBloquer);

	FString TexteObjectif() const;

	TWeakObjectPtr<ACesiumGeoreference> Georeference;
	/** Les couches Cesium du rendu en cours (Google 3D, ou terrain + immeubles). */
	TArray<TWeakObjectPtr<ACesium3DTileset>> Couches;
	bool bRenduPhoto = false;
	/** Le chargement en cours est-il un depart d'etape (sinon : rechargement sur place apres changement de rendu) ? */
	bool bDepartEtape = true;
	FVector PointAttente = FVector::ZeroVector;
	TWeakObjectPtr<ACesiumSunSky> Soleil;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Balise;

	EEtat Etat = EEtat::Chargement;
	int32 Etape = 0;
	float TempsEtat = 0.f;        // temps passe dans l'etat actuel
	float SolStable = 0.f;        // depuis combien de temps le sol est trouve sous le depart
	float ProchaineMaj = 0.f;
	bool bAvertiChargement = false;
	FVector Objectif = FVector::ZeroVector;
	TArray<FObjet> Objets;

	/** Positions sures (voiture sur le sol), une toutes les 0,5 s, pour la rattraper si elle tombe. */
	TArray<FTransform> PositionsSures;
	float ProchainePositionSure = 0.f;
	float TempsSansSol = 0.f;

	/** Camera invisible placee devant la voiture : Cesium y charge le decor en avance. */
	int32 CameraAnticipation = -1;
	/** Direction de depart de l'etape (vers le point "Regard"). */
	FRotator CapDepart = FRotator::ZeroRotator;

	TSharedPtr<SWidget> Affichage;
};

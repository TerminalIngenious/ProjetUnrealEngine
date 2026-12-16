#include "VoyageReel.h"

#include "FuelSubsystem.h"
#include "Jerrican.h"
#include "PartieSubsystem.h"
#include "StationService.h"
#include "Cesium3DTileset.h"
#include "CesiumIonRasterOverlay.h"
#include "CesiumCamera.h"
#include "CesiumCameraManager.h"
#include "CesiumGeoreference.h"
#include "CesiumSunSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

// =============================================================================================
// Les etapes du road trip. Coordonnees GPS en degres (latitude, longitude).
// Pour corriger un point : rouler a l'endroit voulu, appuyer sur G, et recopier les coordonnees ici.
// =============================================================================================

namespace
{
	struct FPointGps
	{
		double Lat;
		double Lon;
	};

	struct FEtape
	{
		const TCHAR* Nom;          // affiche dans le bandeau et en bas a gauche
		const TCHAR* Objectif;     // ce qu'il faut rejoindre
		FPointGps Depart;
		FPointGps Regard;          // la voiture part tournee vers ce point
		FPointGps Arrivee;
		double Hauteur;            // altitude approximative du depart, au-dessus de l'ellipsoide (m)
		float Consommation;        // multiplicateur de consommation pour cette etape
		TArray<FPointGps> Jerricans;
		TArray<FPointGps> Stations;
	};

	const TArray<FEtape>& Etapes()
	{
		static const TArray<FEtape> Liste = {
			{ TEXT("Etape 1 : Paris"), TEXT("la tour Eiffel (pont d'Iena)"),
				{ 48.86720, 2.31620 }, { 48.86844, 2.31234 }, { 48.86010, 2.29190 },
				80.0, 0.6f,
				{ { 48.86844, 2.31234 }, { 48.87285, 2.29710 } },
				{ { 48.87147, 2.30260 } } },

			{ TEXT("Etape 2 : Les Alpes"), TEXT("le sommet du col du Galibier"),
				{ 45.03470, 6.40530 }, { 45.06420, 6.40780 }, { 45.06420, 6.40780 },
				2110.0, 0.3f,
				{},
				{} },

			{ TEXT("Etape 3 : La dune du Pilat"), TEXT("le sommet de la dune"),
				{ 44.57900, -1.21600 }, { 44.58940, -1.21310 }, { 44.58940, -1.21310 },
				90.0, 1.f,
				{ { 44.58400, -1.21480 } },
				{} },

			{ TEXT("Etape 4 : Nice"), TEXT("le bout de la promenade des Anglais"),
				{ 43.68930, 7.24200 }, { 43.69200, 7.25000 }, { 43.69430, 7.28030 },
				55.0, 0.6f,
				{ { 43.69200, 7.25000 }, { 43.69460, 7.26800 } },
				{ { 43.69460, 7.25750 } } },
		};
		return Liste;
	}

	/** Assets Cesium ion : Google Photorealistic 3D Tiles, Cesium World Terrain, Bing Maps Aerial, Cesium OSM Buildings. */
	constexpr int64 AssetGoogle = 2275207;
	constexpr int64 AssetTerrain = 1;
	constexpr int64 AssetSatellite = 2;
	constexpr int64 AssetImmeubles = 96188;
	/** Dernier rendu choisi (garde quand on rejoue). */
	bool GRenduPhoto = false;
	/** Distance a laquelle l'objectif est atteint (cm). */
	constexpr double RayonObjectif = 6000.0;
	/** Hauteur de la voiture au-dessus du sol au depart (cm). */
	constexpr double AuDessusDuSol = 120.0;
	/** La balise (cylindre de 300 m centre sur sa position) est remontee pour poser sa base au sol. */
	constexpr double MiHauteurBalise = 15000.0;
	/** Recherche du sol au depart : le monde est centre a l'altitude du depart, le sol est donc proche de Z = 0. */
	constexpr double DessusDepart = 12000.0;
	constexpr double DessousDepart = 30000.0;

	void Message(const FString& Texte, const FColor& Couleur, float Duree = 8.f)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, Duree, Couleur, Texte);
		}
	}
}

AVoyageReel::AVoyageReel()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));

	// Colonne jaune geante sur l'objectif, visible de loin
	Balise = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Balise"));
	Balise->SetupAttachment(RootComponent);
	Balise->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Balise->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylindre(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylindre.Succeeded())
	{
		Balise->SetStaticMesh(Cylindre.Object);
	}
	Balise->SetRelativeScale3D(FVector(4.0, 4.0, 300.0)); // 4 m de large, 300 m de haut
}

void AVoyageReel::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		UMaterialInstanceDynamic* Jaune = UMaterialInstanceDynamic::Create(Base, this);
		Jaune->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.75f, 0.05f));
		Balise->SetMaterial(0, Jaune);
	}

	PreparerMonde();
	CreerAffichage();
	CommencerEtape(0);
}

void AVoyageReel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Affichage.IsValid() && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Affichage.ToSharedRef());
	}
	Affichage.Reset();
	if (CameraAnticipation >= 0)
	{
		if (ACesiumCameraManager* Cameras = ACesiumCameraManager::GetDefaultCameraManager(this))
		{
			Cameras->RemoveCamera(CameraAnticipation);
		}
		CameraAnticipation = -1;
	}
	Super::EndPlay(EndPlayReason);
}

// =============================================================================================
// Mise en place : globe, tuiles 3D de Google, soleil et ciel de Cesium
// =============================================================================================

void AVoyageReel::PreparerMonde()
{
	UWorld* Monde = GetWorld();

	// Les lumieres, le ciel et le sol d'une map "Basic" feraient double emploi avec ceux de Cesium
	for (TActorIterator<AActor> It(Monde); It; ++It)
	{
		AActor* Acteur = *It;
		if (Acteur == this || Acteur->IsA<ACesiumSunSky>() || Acteur->IsA<APawn>() || Acteur->IsA<APlayerController>())
		{
			continue;
		}
		const bool bLumiere = Acteur->FindComponentByClass<UDirectionalLightComponent>() || Acteur->FindComponentByClass<USkyLightComponent>()
			|| Acteur->FindComponentByClass<USkyAtmosphereComponent>() || Acteur->FindComponentByClass<UExponentialHeightFogComponent>();
		bool bSol = false;
		if (const AStaticMeshActor* Mesh = Cast<AStaticMeshActor>(Acteur))
		{
			const UStaticMesh* Forme = Mesh->GetStaticMeshComponent() ? Mesh->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
			bSol = Forme && (Forme->GetName().Contains(TEXT("Floor")) || Forme->GetName().Contains(TEXT("SkySphere")));
		}
		if (bLumiere || bSol)
		{
			Acteur->SetActorHiddenInGame(true);
			Acteur->SetActorEnableCollision(false);
			TArray<UActorComponent*> Composants;
			Acteur->GetComponents(Composants);
			for (UActorComponent* Composant : Composants)
			{
				if (USceneComponent* Scene = Cast<USceneComponent>(Composant))
				{
					Scene->SetVisibility(false, true);
				}
			}
		}
	}

	// Le globe (cree s'il n'existe pas)
	Georeference = ACesiumGeoreference::GetDefaultGeoreferenceForActor(this);

	// Les couches du monde reel (celles deja posees dans la map sont retirees : le code gere tout)
	for (TActorIterator<ACesium3DTileset> It(Monde); It; ++It)
	{
		It->Destroy();
	}
	bRenduPhoto = GRenduPhoto;
	CreerCouches();

	// Soleil, ciel et atmosphere a l'echelle de la Terre
	for (TActorIterator<ACesiumSunSky> It(Monde); It; ++It)
	{
		Soleil = *It;
		break;
	}
	if (!Soleil.IsValid())
	{
		Soleil = Monde->SpawnActor<ACesiumSunSky>(FVector::ZeroVector, FRotator::ZeroRotator);
	}
	if (APostProcessVolume* Rendu = Monde->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		// Les tuiles Google sont des photos : la lumiere y est deja. Lumen ne sert a rien et alourdit le PC.
		Rendu->bUnbound = true;
		FPostProcessSettings& R = Rendu->Settings;
		R.bOverride_DynamicGlobalIlluminationMethod = true;
		R.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		R.bOverride_ReflectionMethod = true;
		R.ReflectionMethod = EReflectionMethod::ScreenSpace;
		R.bOverride_MotionBlurAmount = true;
		R.MotionBlurAmount = 0.25f;
	}

	if (Soleil.IsValid())
	{
		Soleil->TimeZone = 1.0;     // heure de Paris
		Soleil->SolarTime = 16.5;   // fin d'apres-midi : lumiere chaude, ombres longues
		Soleil->Day = 21;
		Soleil->Month = 6;
		Soleil->Year = 2026;
	}
}

void AVoyageReel::CreerCouches()
{
	for (const TWeakObjectPtr<ACesium3DTileset>& Couche : Couches)
	{
		if (Couche.IsValid())
		{
			Couche->Destroy();
		}
	}
	Couches.Reset();

	UWorld* Monde = GetWorld();
	auto Ajouter = [this, Monde](int64 Asset, double Detail) -> ACesium3DTileset*
	{
		ACesium3DTileset* Couche = Monde->SpawnActor<ACesium3DTileset>(FVector::ZeroVector, FRotator::ZeroRotator);
		if (!Couche)
		{
			return nullptr;
		}
		Couche->SetTilesetSource(ETilesetSource::FromCesiumIon);
		Couche->SetIonAssetID(Asset);
		Couche->SetCreatePhysicsMeshes(true); // pour rouler dessus (et ne pas traverser les immeubles)
		// Plus net de pres (16 par defaut : plus le chiffre est bas, plus c'est detaille)
		Couche->SetMaximumScreenSpaceError(Detail);
		Couche->MaximumSimultaneousTileLoads = 48;
		Couche->LoadingDescendantLimit = 40;
		Couche->MaximumCachedBytes = 768ll * 1024 * 1024;
		// Jamais de trou : on garde l'ancienne tuile tant que la nouvelle n'est pas chargee
		Couche->ForbidHoles = true;
		// On garde le sol hors du champ de la camera (derriere, sous la voiture) : sinon il disparait
		// et la voiture tombe dans le vide en marche arriere. Hors champ, il reste en basse definition.
		Couche->EnableFrustumCulling = false;
		Couche->EnableFogCulling = false;
		Couche->EnforceCulledScreenSpaceError = true;
		Couche->CulledScreenSpaceError = 32.0;
		Couches.Add(Couche);
		return Couche;
	};

	if (bRenduPhoto)
	{
		Ajouter(AssetGoogle, 6.0);
	}
	else
	{
		// Relief reel, habille de la photo satellite (routes, parcs, places...)
		if (ACesium3DTileset* Terrain = Ajouter(AssetTerrain, 8.0))
		{
			UCesiumIonRasterOverlay* Satellite = NewObject<UCesiumIonRasterOverlay>(Terrain, TEXT("Satellite"));
			Satellite->MaterialLayerKey = TEXT("Overlay0");
			Satellite->IonAssetID = AssetSatellite;
			Terrain->AddInstanceComponent(Satellite);
			Satellite->RegisterComponent();
		}
		// Immeubles OpenStreetMap : formes nettes, a la bonne hauteur
		Ajouter(AssetImmeubles, 8.0);
	}
}

float AVoyageReel::Progression() const
{
	float Minimum = 100.f;
	bool bAuMoinsUne = false;
	for (const TWeakObjectPtr<ACesium3DTileset>& Couche : Couches)
	{
		if (Couche.IsValid())
		{
			Minimum = FMath::Min(Minimum, Couche->GetLoadProgress());
			bAuMoinsUne = true;
		}
	}
	return bAuMoinsUne ? Minimum : 0.f;
}

void AVoyageReel::ChangerDeRendu()
{
	const APawn* V = Voiture();
	if (!V || Etat != EEtat::EnRoute)
	{
		return;
	}
	bRenduPhoto = !bRenduPhoto;
	GRenduPhoto = bRenduPhoto;
	CreerCouches();

	// La voiture attend sur place que le nouveau sol soit charge
	PointAttente = V->GetActorLocation();
	CapDepart = FRotator(0.f, V->GetActorRotation().Yaw, 0.f);
	bDepartEtape = false;
	for (FObjet& O : Objets)
	{
		O.bAffine = false; // a reposer sur le nouveau sol
	}
	Etat = EEtat::Chargement;
	TempsEtat = 0.f;
	SolStable = 0.f;
	BloquerVoiture(true);
	if (UFuelSubsystem* Essence = GetWorld()->GetSubsystem<UFuelSubsystem>())
	{
		Essence->DefinirFacteurMonde(0.f);
	}
	Message(bRenduPhoto ? TEXT("Rendu : photo (Google 3D)") : TEXT("Rendu : propre (relief + satellite + immeubles)"), FColor::Cyan, 4.f);
}

void AVoyageReel::ReprendreApresRechargement()
{
	FVector Sol;
	if (!TrouverSol(PointAttente, Sol, DessusDepart, DessousDepart))
	{
		return;
	}
	BloquerVoiture(false);
	if (APawn* V = Voiture())
	{
		V->SetActorLocationAndRotation(Sol + FVector(0.0, 0.0, AuDessusDuSol), CapDepart, false, nullptr, ETeleportType::TeleportPhysics);
		if (UPrimitiveComponent* Corps = Cast<UPrimitiveComponent>(V->GetRootComponent()))
		{
			Corps->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Corps->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}
	if (UFuelSubsystem* Essence = GetWorld()->GetSubsystem<UFuelSubsystem>())
	{
		Essence->DefinirFacteurMonde(Etapes()[Etape].Consommation);
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.7f, FLinearColor::Black, false, false);
		}
	}
	Etat = EEtat::EnRoute;
	TempsEtat = 0.f;
	PositionsSures.Reset();
	PositionsSures.Add(FTransform(CapDepart, Sol + FVector(0.0, 0.0, AuDessusDuSol)));
	TempsSansSol = 0.f;
}

// =============================================================================================
// Etapes
// =============================================================================================

void AVoyageReel::CommencerEtape(int32 Index)
{
	const TArray<FEtape>& Liste = Etapes();
	Etape = FMath::Clamp(Index, 0, Liste.Num() - 1);
	const FEtape& E = Liste[Etape];

	// Le monde est recentre sur le depart de l'etape
	if (Georeference.IsValid())
	{
		Georeference->SetOriginLongitudeLatitudeHeight(FVector(E.Depart.Lon, E.Depart.Lat, E.Hauteur));
	}
	if (Soleil.IsValid())
	{
		Soleil->SetActorLocation(FVector::ZeroVector);
		Soleil->UpdateSun();
	}

	// Anciens objets supprimes, nouveaux en attente du sol
	for (FObjet& O : Objets)
	{
		if (O.Acteur.IsValid())
		{
			O.Acteur->Destroy();
		}
	}
	Objets.Reset();
	for (const FPointGps& P : E.Jerricans)
	{
		FObjet O;
		O.Lat = P.Lat;
		O.Lon = P.Lon;
		Objets.Add(O);
	}
	for (const FPointGps& P : E.Stations)
	{
		FObjet O;
		O.Lat = P.Lat;
		O.Lon = P.Lon;
		O.bStation = true;
		Objets.Add(O);
	}

	CapDepart = VersUnreal(E.Regard.Lat, E.Regard.Lon).GetSafeNormal2D().Rotation();
	CapDepart.Pitch = 0.f;
	CapDepart.Roll = 0.f;

	Objectif = VersUnreal(E.Arrivee.Lat, E.Arrivee.Lon);
	Balise->SetVisibility(true);
	Balise->SetWorldLocation(Objectif + FVector(0.0, 0.0, MiHauteurBalise));

	Etat = EEtat::Chargement;
	bDepartEtape = true;
	PointAttente = FVector::ZeroVector;
	TempsEtat = 0.f;
	SolStable = 0.f;
	bAvertiChargement = false;
	BloquerVoiture(true);

	// Pas de consommation pendant que le monde se charge
	if (UFuelSubsystem* Essence = GetWorld()->GetSubsystem<UFuelSubsystem>())
	{
		Essence->DefinirFacteurMonde(0.f);
	}
}

void AVoyageReel::PlacerVoitureAuDepart()
{
	const FEtape& E = Etapes()[Etape];
	FVector Sol;
	if (!TrouverSol(FVector::ZeroVector, Sol, DessusDepart, DessousDepart))
	{
		return;
	}
	const FVector Regard = VersUnreal(E.Regard.Lat, E.Regard.Lon);
	FRotator Direction = (Regard - Sol).GetSafeNormal2D().Rotation();
	Direction.Pitch = 0.f;
	Direction.Roll = 0.f;
	const FTransform Depart(Direction, Sol + FVector(0.0, 0.0, AuDessusDuSol));

	BloquerVoiture(false);
	if (UPartieSubsystem* Partie = GetWorld()->GetSubsystem<UPartieSubsystem>())
	{
		if (Etape == 0)
		{
			Partie->DefinirDepart(E.Nom, Depart);
		}
		else
		{
			Partie->ChangerDeLieu(E.Nom, Depart);
		}
	}
	if (UFuelSubsystem* Essence = GetWorld()->GetSubsystem<UFuelSubsystem>())
	{
		Essence->DefinirFacteurMonde(E.Consommation);
		if (Etape > 0)
		{
			Essence->Reprendre(100.f); // le plein est offert a chaque nouvelle etape
		}
	}

	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 1.f, FLinearColor::Black, false, false);
		}
	}
	Message(FString::Printf(TEXT("%s - objectif : %s"), E.Nom, E.Objectif), FColor::Cyan);

	Etat = EEtat::EnRoute;
	TempsEtat = 0.f;
	PositionsSures.Reset();
	PositionsSures.Add(Depart);
	TempsSansSol = 0.f;
}

void AVoyageReel::SurveillerChute(float DeltaSeconds)
{
	APawn* V = Voiture();
	UPrimitiveComponent* Corps = V ? Cast<UPrimitiveComponent>(V->GetRootComponent()) : nullptr;
	if (!Corps)
	{
		return;
	}
	const FVector Position = V->GetActorLocation();

	// Y a-t-il du sol juste sous la voiture ?
	FCollisionQueryParams Parametres(TEXT("SousLaVoiture"), false, V);
	FHitResult Impact;
	const bool bSol = GetWorld()->LineTraceSingleByChannel(Impact, Position + FVector(0.0, 0.0, 200.0),
		Position - FVector(0.0, 0.0, 600.0), ECC_Visibility, Parametres);

	if (bSol)
	{
		TempsSansSol = 0.f;
		const float Maintenant = GetWorld()->GetTimeSeconds();
		if (Maintenant >= ProchainePositionSure)
		{
			ProchainePositionSure = Maintenant + 0.5f;
			FRotator Cap = V->GetActorRotation();
			Cap.Pitch = 0.f;
			Cap.Roll = 0.f;
			PositionsSures.Add(FTransform(Cap, Impact.ImpactPoint + FVector(0.0, 0.0, AuDessusDuSol)));
			if (PositionsSures.Num() > 10)
			{
				PositionsSures.RemoveAt(0);
			}
		}
		return;
	}

	// Plus de sol : si la voiture tombe depuis un moment, on la remet ou elle etait 2 s plus tot
	TempsSansSol += DeltaSeconds;
	const bool bTombe = Corps->GetPhysicsLinearVelocity().Z < -800.0;
	const bool bTropBas = PositionsSures.Num() > 0 && Position.Z < PositionsSures.Last().GetLocation().Z - 3000.0;
	if ((TempsSansSol > 1.2f && bTombe) || bTropBas)
	{
		const int32 Index = FMath::Max(0, PositionsSures.Num() - 5);
		FTransform Retour = PositionsSures.IsValidIndex(Index) ? PositionsSures[Index] : FTransform(FVector(0.0, 0.0, 300.0));
		PositionsSures.SetNum(Index + 1);
		// On repose la voiture sur le sol trouve sous ce point (au cas ou il etait en l'air)
		FVector SolRetour;
		if (TrouverSol(Retour.GetLocation(), SolRetour, 5000.0, 200000.0)
			|| TrouverSol(FVector::ZeroVector, SolRetour, DessusDepart, DessousDepart))
		{
			Retour.SetLocation(SolRetour + FVector(0.0, 0.0, AuDessusDuSol));
			PositionsSures.Last() = Retour;
		}
		V->SetActorTransform(Retour, false, nullptr, ETeleportType::TeleportPhysics);
		Corps->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Corps->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		TempsSansSol = 0.f;
		Message(TEXT("Oups ! Retour sur la route"), FColor::Orange, 3.f);
	}
}

void AVoyageReel::EtapeSuivante()
{
	if (Etape + 1 >= Etapes().Num())
	{
		Etat = EEtat::Termine;
		Balise->SetVisibility(false);
		if (UPartieSubsystem* Partie = GetWorld()->GetSubsystem<UPartieSubsystem>())
		{
			Partie->Arrivee();
		}
		return;
	}

	// Ecran noir, puis changement de lieu
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.8f, FLinearColor::Black, false, true);
		}
	}
	Message(FString::Printf(TEXT("Direction : %s"), Etapes()[Etape + 1].Nom), FColor::Cyan, 4.f);
	Etat = EEtat::Transition;
	TempsEtat = 0.f;
}

void AVoyageReel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TempsEtat += DeltaSeconds;

	// Pas de voiture dans une map vide (pas de Player Start) : on en cree une
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (PC && !PC->GetPawn())
	{
		if (UClass* Classe = LoadClass<APawn>(nullptr,
			TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/BP_VehicleAdvSportsCar.BP_VehicleAdvSportsCar_C")))
		{
			FActorSpawnParameters Parametres;
			Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (APawn* Nouvelle = GetWorld()->SpawnActor<APawn>(Classe, FVector(0.0, 0.0, 500.0), FRotator::ZeroRotator, Parametres))
			{
				PC->Possess(Nouvelle);
				BloquerVoiture(Etat == EEtat::Chargement);
			}
		}
	}

	if (PC)
	{
		if (PC->WasInputKeyJustPressed(EKeys::T))
		{
			ChangerDeRendu();
		}
		if (PC->WasInputKeyJustPressed(EKeys::G))
		{
			Relever();
		}
		if (PC->WasInputKeyJustPressed(EKeys::PageDown) && Etat == EEtat::EnRoute)
		{
			EtapeSuivante();
		}
	}

	switch (Etat)
	{
	case EEtat::Chargement:
	{
		// La voiture attend au-dessus du depart (elle peut avoir ete remplacee par l'ecran de choix)
		BloquerVoiture(true);
		FVector Sol;
		if (TrouverSol(PointAttente, Sol, DessusDepart, DessousDepart))
		{
			SolStable += DeltaSeconds;
		}
		else
		{
			SolStable = 0.f;
		}
		// Ecran noir tant que le decor n'est pas pret
		if (PC && PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
		}
		// On attend que tout ce qui est autour du depart soit charge en haute qualite
		// (avec une limite de temps si le PC ou la connexion sont lents)
		const float Avancement = Progression();
		if (SolStable > 2.f && (Avancement >= 99.5f || (Avancement >= 97.f && SolStable > 10.f) || SolStable > 45.f))
		{
			if (bDepartEtape)
			{
				PlacerVoitureAuDepart();
			}
			else
			{
				ReprendreApresRechargement();
			}
		}
		else if (TempsEtat > 25.f && Avancement < 1.f && !bAvertiChargement) // rien du tout : probleme de connexion, pas juste de la lenteur
		{
			bAvertiChargement = true;
			Message(TEXT("Le monde reel ne se charge pas : verifie Internet et la connexion a Cesium ion (panneau Cesium > Connect, puis Token)."),
				FColor::Red, 30.f);
		}
		break;
	}
	case EEtat::Transition:
		if (TempsEtat > 1.f)
		{
			CommencerEtape(Etape + 1);
		}
		break;
	case EEtat::EnRoute:
	{
		SurveillerChute(DeltaSeconds);
		APawn* V = Voiture();
		if (V && FVector::Dist2D(V->GetActorLocation(), Objectif) < RayonObjectif)
		{
			EtapeSuivante();
		}
		break;
	}
	default:
		break;
	}

	MettreAJourObjets();
	MettreAJourAnticipation();
}

void AVoyageReel::MettreAJourAnticipation()
{
	ACesiumCameraManager* Cameras = ACesiumCameraManager::GetDefaultCameraManager(this);
	const APawn* V = Voiture();
	if (!Cameras || !V)
	{
		return;
	}

	// 250 m devant la voiture (dans le sens ou elle roule, ou vers la route au depart), a hauteur d'yeux
	FRotator Cap = CapDepart;
	if (Etat == EEtat::EnRoute)
	{
		const FVector Vitesse = V->GetVelocity();
		Cap = Vitesse.Size2D() > 300.0 ? Vitesse.GetSafeNormal2D().Rotation() : V->GetActorRotation();
		Cap.Pitch = 0.f;
		Cap.Roll = 0.f;
	}
	const FVector Position = V->GetActorLocation() + Cap.Vector() * 25000.0 + FVector(0.0, 0.0, 300.0);
	const FCesiumCamera Camera(FVector2D(1280.0, 720.0), Position, FRotator(-5.f, Cap.Yaw, 0.f), 90.0);
	if (CameraAnticipation < 0)
	{
		CameraAnticipation = Cameras->AddCamera(Camera);
	}
	else
	{
		Cameras->UpdateCamera(CameraAnticipation, Camera);
	}
}

// =============================================================================================
// Stations, jerricans et balise : poses au sol des que le terrain est la
// =============================================================================================

void AVoyageReel::MettreAJourObjets()
{
	const float Maintenant = GetWorld()->GetTimeSeconds();
	if (Maintenant < ProchaineMaj || Etat == EEtat::Transition)
	{
		return;
	}
	ProchaineMaj = Maintenant + 0.5f;

	const APawn* V = Voiture();
	const FVector PositionVoiture = V ? V->GetActorLocation() : FVector::ZeroVector;

	// La balise de l'objectif suit le sol
	FVector Sol;
	if (TrouverSol(Objectif, Sol))
	{
		Objectif = Sol;
		Balise->SetWorldLocation(Sol + FVector(0.0, 0.0, MiHauteurBalise));
	}

	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (FObjet& O : Objets)
	{
		if (O.bPose && (O.bAffine || !O.Acteur.IsValid()))
		{
			continue; // deja en place, ou jerrican deja ramasse
		}
		const FVector Approx = O.Acteur.IsValid() ? O.Acteur->GetActorLocation() : VersUnreal(O.Lat, O.Lon);
		const bool bProche = FVector::Dist2D(Approx, PositionVoiture) < 30000.0; // 300 m : terrain precis
		if (O.bPose && !bProche)
		{
			continue;
		}
		if (!TrouverSol(Approx, Sol))
		{
			continue;
		}
		const FVector Position = Sol + FVector(0.0, 0.0, O.bStation ? 0.0 : 80.0);
		if (!O.Acteur.IsValid())
		{
			if (O.bStation)
			{
				O.Acteur = GetWorld()->SpawnActor<AStationService>(AStationService::StaticClass(), Position, FRotator::ZeroRotator, Parametres);
			}
			else
			{
				O.Acteur = GetWorld()->SpawnActor<AJerrican>(AJerrican::StaticClass(), Position, FRotator::ZeroRotator, Parametres);
			}
		}
		else
		{
			O.Acteur->SetActorLocation(Position);
		}
		O.bPose = true;
		O.bAffine = bProche;
	}
}

// =============================================================================================
// Outils
// =============================================================================================

FVector AVoyageReel::VersUnreal(double Lat, double Lon) const
{
	if (!Georeference.IsValid())
	{
		return FVector::ZeroVector;
	}
	return Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Lon, Lat, Etapes()[Etape].Hauteur));
}

bool AVoyageReel::TrouverSol(const FVector& Autour, FVector& Sol, double Dessus, double Dessous) const
{
	FCollisionQueryParams Parametres(TEXT("SolReel"), false, this);
	if (const APawn* V = Voiture())
	{
		Parametres.AddIgnoredActor(V);
	}
	for (const FObjet& O : Objets)
	{
		if (O.Acteur.IsValid())
		{
			Parametres.AddIgnoredActor(O.Acteur.Get());
		}
	}
	const FVector Haut(Autour.X, Autour.Y, Autour.Z + Dessus);
	const FVector Bas(Autour.X, Autour.Y, Autour.Z - Dessous);
	FHitResult Impact;
	if (GetWorld()->LineTraceSingleByChannel(Impact, Haut, Bas, ECC_Visibility, Parametres)
		|| GetWorld()->LineTraceSingleByChannel(Impact, Haut, Bas, ECC_WorldStatic, Parametres))
	{
		Sol = Impact.ImpactPoint;
		return true;
	}
	return false;
}

APawn* AVoyageReel::Voiture() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

void AVoyageReel::BloquerVoiture(bool bBloquer)
{
	APawn* V = Voiture();
	UPrimitiveComponent* Corps = V ? Cast<UPrimitiveComponent>(V->GetRootComponent()) : nullptr;
	if (!Corps)
	{
		return;
	}
	if (bBloquer)
	{
		if (Corps->IsSimulatingPhysics())
		{
			Corps->SetSimulatePhysics(false);
		}
		// La camera reste au-dessus du depart, tournee vers la route : le decor s'y charge en premier
		V->SetActorLocationAndRotation(PointAttente + FVector(0.0, 0.0, 300.0), CapDepart);
	}
	else if (!Corps->IsSimulatingPhysics())
	{
		Corps->SetSimulatePhysics(true);
	}
}

void AVoyageReel::Relever()
{
	const APawn* V = Voiture();
	if (!V || !Georeference.IsValid())
	{
		return;
	}
	const FVector Gps = Georeference->TransformUnrealPositionToLongitudeLatitudeHeight(V->GetActorLocation());
	const FString Ligne = FString::Printf(TEXT("%s : { %.5f, %.5f }  (altitude %.0f m)"), Etapes()[Etape].Nom, Gps.Y, Gps.X, Gps.Z);
	Message(TEXT("Releve -> ") + Ligne, FColor::Yellow, 20.f);
	FFileHelper::SaveStringToFile(Ligne + LINE_TERMINATOR, *(FPaths::ProjectDir() / TEXT("Releves.txt")),
		FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
}

FString AVoyageReel::TexteObjectif() const
{
	const FEtape& E = Etapes()[Etape];
	switch (Etat)
	{
	case EEtat::Chargement:
		return FString::Printf(TEXT("%s\nChargement du monde reel (rendu %s)... %.0f %%"), E.Nom,
			bRenduPhoto ? TEXT("photo") : TEXT("propre"), Progression());
	case EEtat::Transition:
		return TEXT("En route vers l'etape suivante...");
	case EEtat::Termine:
		return FString();
	default:
		break;
	}

	const APawn* V = Voiture();
	if (!V)
	{
		return FString();
	}
	const FVector VersObjectif = Objectif - V->GetActorLocation();
	const double Km = VersObjectif.Size2D() / 100000.0;

	// Direction de l'objectif par rapport a l'avant de la voiture
	const FVector Local = V->GetActorTransform().InverseTransformVectorNoScale(VersObjectif.GetSafeNormal2D());
	const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)); // > 0 : a droite
	const TCHAR* Direction = TEXT("tout droit");
	if (FMath::Abs(Angle) > 135.0)       { Direction = TEXT("derriere toi"); }
	else if (Angle > 60.0)               { Direction = TEXT("a droite"); }
	else if (Angle > 20.0)               { Direction = TEXT("legerement a droite"); }
	else if (Angle < -60.0)              { Direction = TEXT("a gauche"); }
	else if (Angle < -20.0)              { Direction = TEXT("legerement a gauche"); }

	return FString::Printf(TEXT("%s\nObjectif : %s\n%.1f km  -  %s\n(T : changer de rendu)"), E.Nom, E.Objectif, Km, Direction);
}

void AVoyageReel::CreerAffichage()
{
	UGameViewportClient* Client = GetWorld()->GetGameViewport();
	if (!Client)
	{
		return;
	}
	TWeakObjectPtr<AVoyageReel> Self(this);
	Affichage = SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 24.f, 0.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
			.Padding(FMargin(18.f, 10.f))
			.Visibility_Lambda([Self]() { return Self.IsValid() && !Self->TexteObjectif().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
				.ColorAndOpacity(FLinearColor::White)
				.Justification(ETextJustify::Center)
				.Text_Lambda([Self]() { return Self.IsValid() ? FText::FromString(Self->TexteObjectif()) : FText::GetEmpty(); })
			]
		];
	Client->AddViewportWidgetContent(Affichage.ToSharedRef(), 5);
}

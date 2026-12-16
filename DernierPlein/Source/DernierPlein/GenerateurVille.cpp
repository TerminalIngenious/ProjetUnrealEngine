#include "GenerateurVille.h"

#include "FuelSubsystem.h"
#include "Jerrican.h"
#include "PartieSubsystem.h"
#include "StationService.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

// =============================================================================================
// Le plan de la ville (en metres). X vers l'est, Y vers le nord.
// =============================================================================================

namespace
{
	enum ENoeud : int32
	{
		Etoile, Concorde, Louvre, HotelDeVille, Bastille, Opera, Republique, Trocadero, TourEiffel,
		Invalides, SaintGermain, SaintMichel, Austerlitz, Montparnasse, PlaceItalie, LaDefense,
		P1, P2, P3, P4, P5, P6, P7, P8,
		NbNoeuds
	};

	struct FNoeud
	{
		const TCHAR* Nom;        // nom affiche sur les panneaux (nullptr = simple carrefour)
		FVector2D P;             // position en metres
		double RayonIle;         // > 0 : rond-point avec un ilot central de ce rayon (m)
	};

	const FNoeud Noeuds[NbNoeuds] = {
		{ TEXT("Arc de Triomphe"), { -1600.0,   900.0 }, 38.0 },
		{ TEXT("Concorde"),        {  -300.0,   600.0 }, 22.0 },
		{ TEXT("Louvre"),          {   500.0,   550.0 },  0.0 },
		{ TEXT("Hotel de Ville"),  {  1300.0,   500.0 },  0.0 },
		{ TEXT("Bastille"),        {  2100.0,   600.0 }, 20.0 },
		{ TEXT("Opera"),           {   100.0,  1200.0 },  0.0 },
		{ TEXT("Republique"),      {  1500.0,  1300.0 }, 18.0 },
		{ TEXT("Trocadero"),       { -1750.0,   350.0 }, 18.0 },
		{ TEXT("Tour Eiffel"),     { -1500.0,  -250.0 },  0.0 },
		{ TEXT("Invalides"),       {  -700.0,  -200.0 },  0.0 },
		{ TEXT("Saint-Germain"),   {   300.0,  -250.0 },  0.0 },
		{ TEXT("Notre-Dame"),      {   900.0,  -150.0 },  0.0 },
		{ TEXT("Austerlitz"),      {  1800.0,  -400.0 },  0.0 },
		{ TEXT("Montparnasse"),    {  -500.0, -1100.0 }, 18.0 },
		{ TEXT("Place d'Italie"),  {  1100.0, -1200.0 }, 20.0 },
		{ TEXT("La Defense"),      { -3300.0,  1700.0 }, 25.0 },
		{ nullptr,                 { -2600.0,  1370.0 },  0.0 }, // portes du peripherique
		{ nullptr,                 {  -300.0,  2400.0 },  0.0 },
		{ nullptr,                 {  2200.0,  2200.0 },  0.0 },
		{ nullptr,                 {  3200.0,   700.0 },  0.0 },
		{ nullptr,                 {  3000.0, -1200.0 },  0.0 },
		{ nullptr,                 {  1000.0, -2100.0 },  0.0 },
		{ nullptr,                 { -1500.0, -1900.0 },  0.0 },
		{ nullptr,                 { -2900.0,  -400.0 },  0.0 },
	};

	struct FRue
	{
		int32 A;
		int32 B;
		double Largeur; // m
	};

	const TArray<FRue>& Rues()
	{
		static const TArray<FRue> Liste = {
			// Rive droite
			{ Etoile, Concorde, 26.0 },          // Champs-Elysees
			{ Concorde, Louvre, 18.0 },          // Rivoli
			{ Louvre, HotelDeVille, 18.0 },
			{ HotelDeVille, Bastille, 18.0 },    // Saint-Antoine
			{ Etoile, Opera, 18.0 },             // boulevard Haussmann
			{ Opera, Concorde, 16.0 },           // rue Royale
			{ Opera, Republique, 20.0 },         // grands boulevards
			{ Republique, Bastille, 18.0 },
			{ Etoile, Trocadero, 18.0 },         // avenue Kleber
			{ Opera, P2, 16.0 },
			{ Republique, P3, 16.0 },
			{ Bastille, P4, 16.0 },
			// Ponts
			{ Trocadero, TourEiffel, 18.0 },     // pont d'Iena
			{ Invalides, Concorde, 18.0 },       // pont de la Concorde
			{ SaintGermain, Louvre, 14.0 },      // pont des Arts
			{ SaintMichel, HotelDeVille, 16.0 }, // pont d'Arcole
			{ Austerlitz, Bastille, 18.0 },      // pont d'Austerlitz
			{ Trocadero, P8, 16.0 },
			// Rive gauche
			{ TourEiffel, Invalides, 18.0 },
			{ Invalides, SaintGermain, 18.0 },   // boulevard Saint-Germain
			{ SaintGermain, SaintMichel, 18.0 },
			{ SaintMichel, Austerlitz, 16.0 },
			{ Invalides, Montparnasse, 16.0 },
			{ TourEiffel, Montparnasse, 16.0 },
			{ Montparnasse, PlaceItalie, 18.0 },
			{ SaintMichel, PlaceItalie, 16.0 },  // boulevard Saint-Michel
			{ PlaceItalie, Austerlitz, 16.0 },
			{ Austerlitz, P5, 16.0 },
			{ PlaceItalie, P6, 16.0 },
			{ Montparnasse, P7, 16.0 },
			{ TourEiffel, P7, 16.0 },
			// Vers La Defense (avenue de la Grande Armee)
			{ Etoile, P1, 22.0 },
			{ P1, LaDefense, 22.0 },
			// Le peripherique
			{ P1, P2, 24.0 }, { P2, P3, 24.0 }, { P3, P4, 24.0 }, { P4, P5, 24.0 },
			{ P5, P6, 24.0 }, { P6, P7, 24.0 }, { P7, P8, 24.0 }, { P8, P1, 24.0 },
		};
		return Liste;
	}

	/** La Seine. */
	const TArray<FVector2D>& Seine()
	{
		static const TArray<FVector2D> Points = {
			{ -3800.0,  700.0 }, { -2600.0,  300.0 }, { -2000.0,   50.0 }, { -1500.0,    0.0 },
			{  -900.0,  150.0 }, {  -300.0,  250.0 }, {   400.0,  200.0 }, {  1200.0,  100.0 },
			{  1900.0, -100.0 }, {  2800.0, -300.0 }, {  3800.0, -300.0 },
		};
		return Points;
	}
	constexpr double LargeurSeine = 110.0;

	/** Parcs : centre, taille (m). */
	struct FParc
	{
		FVector2D Centre;
		FVector2D Taille;
	};
	const FParc Parcs[] = {
		{ { -1700.0, -420.0 }, { 260.0, 160.0 } },  // Champ-de-Mars (au pied de la tour Eiffel)
		{ {   100.0,  420.0 }, { 560.0, 170.0 } },  // Tuileries
		{ {   550.0, -700.0 }, { 320.0, 260.0 } },  // Luxembourg
		{ {  -650.0, 1450.0 }, { 240.0, 200.0 } },  // parc Monceau
	};

	/** Le parcours : suite d'objectifs (le dernier est l'arrivee). */
	const int32 Parcours[] = { Louvre, Bastille, SaintMichel, PlaceItalie, Montparnasse, LaDefense, TourEiffel };
	constexpr int32 NbObjectifs = UE_ARRAY_COUNT(Parcours);

	/** Stations (rue, fraction) et jerricans. */
	const FVector2D StationsRues[] = { { 0, 0.55 }, { 3, 0.5 }, { 25, 0.5 }, { 29, 0.6 }, { 40, 0.5 }, { 32, 0.5 }, { 18, 0.5 }, { 6, 0.5 } };
	const FVector2D JerricansRues[] = {
		{ 1, 0.4 }, { 2, 0.6 }, { 7, 0.5 }, { 16, 0.3 }, { 21, 0.5 }, { 24, 0.4 }, { 26, 0.6 }, { 28, 0.5 },
		{ 34, 0.3 }, { 36, 0.6 }, { 38, 0.4 }, { 39, 0.7 }, { 41, 0.5 }, { 8, 0.6 }, { 12, 0.5 },
	};

	/** Immeubles du pack City Sample Buildings. */
	const TCHAR* const ImmeublesClassiques[] = {
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHA_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHB_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHC_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHD_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHE_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHF_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHH_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHI_Ref_A1_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_CHA_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_CHC_BlockThreeBuilding_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_CHH_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_CHG_Long_A01_N1"),
	};
	const TCHAR* const ImmeublesModernes[] = {
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHC_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHC_CHD_Modern_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHE_B01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHJ_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHJ_B01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_SFJ_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_NYG_Modern_Square_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_NYG_Modern_A01_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYG_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYH_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_SFJ_Ref_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_SFD_RoundSplitTower_N1"),
	};

	constexpr double M = 100.0;                // 1 m en cm
	constexpr double Trottoir = 5.0;           // largeur des trottoirs (m)
	constexpr double DistanceVisible = 1100.0; // les immeubles plus loin sont caches (m)
	constexpr double RayonObjectif = 45.0;     // m
	constexpr float FacteurConsommation = 0.45f;

	FVector2D Pos(int32 N) { return Noeuds[N].P; }

	/** Rayon de la zone de carrefour (m) : l'anneau du rond-point, ou la plus large rue qui arrive. */
	double RayonCarrefour(int32 N)
	{
		double Large = 0.0;
		for (const FRue& R : Rues())
		{
			if (R.A == N || R.B == N)
			{
				Large = FMath::Max(Large, R.Largeur);
			}
		}
		return Noeuds[N].RayonIle > 0.0 ? Noeuds[N].RayonIle + Large : Large * 0.5 + 3.0;
	}

	double DistanceSegment(const FVector2D& P, const FVector2D& A, const FVector2D& B, double* OutT = nullptr)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.SizeSquared();
		double T = L2 > 0.0 ? FVector2D::DotProduct(P - A, AB) / L2 : 0.0;
		T = FMath::Clamp(T, 0.0, 1.0);
		if (OutT)
		{
			*OutT = T;
		}
		return FVector2D::Distance(P, A + AB * T);
	}

	double DistanceSeine(const FVector2D& P)
	{
		const TArray<FVector2D>& S = Seine();
		double Min = TNumericLimits<double>::Max();
		for (int32 i = 0; i + 1 < S.Num(); ++i)
		{
			Min = FMath::Min(Min, DistanceSegment(P, S[i], S[i + 1]));
		}
		return Min;
	}

	/** Distance a la rue la plus proche, moins sa demi-largeur (< 0 : sur la chaussee). Ignore la rue Exclue. */
	double DistanceAuxRues(const FVector2D& P, int32 Exclue = -1)
	{
		double Min = TNumericLimits<double>::Max();
		const TArray<FRue>& Liste = Rues();
		for (int32 i = 0; i < Liste.Num(); ++i)
		{
			if (i == Exclue)
			{
				continue;
			}
			Min = FMath::Min(Min, DistanceSegment(P, Pos(Liste[i].A), Pos(Liste[i].B)) - Liste[i].Largeur * 0.5);
		}
		return Min;
	}

	double DistanceAuxCarrefours(const FVector2D& P)
	{
		double Min = TNumericLimits<double>::Max();
		for (int32 N = 0; N < NbNoeuds; ++N)
		{
			Min = FMath::Min(Min, FVector2D::Distance(P, Pos(N)) - RayonCarrefour(N));
		}
		return Min;
	}

	bool DansUnParc(const FVector2D& P, double Marge = 0.0)
	{
		for (const FParc& Parc : Parcs)
		{
			if (FMath::Abs(P.X - Parc.Centre.X) < Parc.Taille.X * 0.5 + Marge && FMath::Abs(P.Y - Parc.Centre.Y) < Parc.Taille.Y * 0.5 + Marge)
			{
				return true;
			}
		}
		return false;
	}

	/** A l'interieur du peripherique ? */
	bool DansLaVille(const FVector2D& P)
	{
		const int32 Anneau[] = { P1, P2, P3, P4, P5, P6, P7, P8 };
		bool bDedans = false;
		for (int32 i = 0, j = 7; i < 8; j = i++)
		{
			const FVector2D A = Pos(Anneau[i]), B = Pos(Anneau[j]);
			if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bDedans = !bDedans;
			}
		}
		return bDedans;
	}

	/** Zones reservees aux monuments (centre, rayon en m). */
	/** La tour Eiffel, dans l'angle libre a l'ouest du carrefour "Tour Eiffel". */
	FVector2D PiedTourEiffel() { return Pos(TourEiffel) + FVector2D(-110.0, -40.0); }

	bool PresDUnMonument(const FVector2D& P)
	{
		return FVector2D::Distance(P, PiedTourEiffel()) < 75.0;
	}

	FVector Monde(const FVector2D& P, double Z = 0.0)
	{
		return FVector(P.X * M, -P.Y * M, Z); // Y "nord" = -Y Unreal (vue de dessus a l'endroit)
	}

	/** Rectangle oriente (m) pour tester les chevauchements d'immeubles. */
	struct FRect
	{
		FVector2D Centre;
		FVector2D Axe;   // direction de la largeur (unitaire)
		double DemiL;    // demi-largeur (le long de Axe)
		double DemiP;    // demi-profondeur

		FVector2D Normale() const { return FVector2D(-Axe.Y, Axe.X); }

		bool Chevauche(const FRect& O) const
		{
			const FVector2D Axes[4] = { Axe, Normale(), O.Axe, O.Normale() };
			const FVector2D D = O.Centre - Centre;
			for (const FVector2D& A : Axes)
			{
				const double R1 = DemiL * FMath::Abs(FVector2D::DotProduct(Axe, A)) + DemiP * FMath::Abs(FVector2D::DotProduct(Normale(), A));
				const double R2 = O.DemiL * FMath::Abs(FVector2D::DotProduct(O.Axe, A)) + O.DemiP * FMath::Abs(FVector2D::DotProduct(O.Normale(), A));
				if (FMath::Abs(FVector2D::DotProduct(D, A)) > R1 + R2)
				{
					return false;
				}
			}
			return true;
		}
	};

	void Message(const FString& Texte, const FColor& Couleur, float Duree = 8.f)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, Duree, Couleur, Texte);
		}
	}
}

// =============================================================================================

AGenerateurVille::AGenerateurVille()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MeshCube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MeshCylindre(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MeshSphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MeshCone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	MateriauBase = Mat.Object;
	Cube = MeshCube.Object;
	Cylindre = MeshCylindre.Object;
	Sphere = MeshSphere.Object;
	Cone = MeshCone.Object;

	Balise = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Balise"));
	Balise->SetupAttachment(RootComponent);
	Balise->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Balise->SetCastShadow(false);
	Balise->SetStaticMesh(Cylindre);
	Balise->SetRelativeScale3D(FVector(4.0, 4.0, 250.0)); // colonne de 4 m x 250 m
}

void AGenerateurVille::BeginPlay()
{
	Super::BeginPlay();

	if (MateriauBase)
	{
		Balise->SetMaterial(0, Materiau(FLinearColor(1.f, 0.75f, 0.05f)));
	}

	PreparerLumiere();
	ConstruireSol();
	ConstruireSeine();
	ConstruireRoutes();
	ConstruireParcs();
	ConstruireMonuments();
	ConstruireImmeubles();
	PlanterArbresEtLampadaires();
	CalculerItineraires();
	PlacerPanneaux();
	PlacerJeu();
	CreerAffichage();

	Message(FString::Printf(TEXT("Ville : %d immeubles a poser (%d modeles du pack trouves)"), APoser.Num(), NbModeles),
		NbModeles > 0 ? FColor::Green : FColor::Red, 15.f);
	if (NbModeles == 0)
	{
		Message(TEXT("Aucun immeuble du pack City Sample Buildings n'a ete trouve dans Content/CitySampleBuildings."), FColor::Red, 30.f);
	}
}

void AGenerateurVille::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Affichage.IsValid() && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Affichage.ToSharedRef());
	}
	Affichage.Reset();
	Super::EndPlay(EndPlayReason);
}

// =============================================================================================
// Outils
// =============================================================================================

UMaterialInstanceDynamic* AGenerateurVille::Materiau(const FLinearColor& Couleur)
{
	UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(MateriauBase, this);
	if (Mat)
	{
		Mat->SetVectorParameterValue(TEXT("Color"), Couleur);
	}
	return Mat;
}

UInstancedStaticMeshComponent* AGenerateurVille::Couche(UStaticMesh* Mesh, const FLinearColor& Couleur, bool bCollision)
{
	const FString Cle = FString::Printf(TEXT("%s_%s_%d"), *GetNameSafe(Mesh), *Couleur.ToString(), bCollision ? 1 : 0);
	if (TObjectPtr<UInstancedStaticMeshComponent>* Existante = Couches.Find(Cle))
	{
		return *Existante;
	}
	UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this);
	Ism->SetStaticMesh(Mesh);
	Ism->SetMaterial(0, Materiau(Couleur));
	Ism->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bCollision)
	{
		Ism->SetCollisionProfileName(TEXT("BlockAll"));
	}
	Ism->SetupAttachment(RootComponent);
	Ism->RegisterComponent();
	AddInstanceComponent(Ism);
	Couches.Add(Cle, Ism);
	return Ism;
}

void AGenerateurVille::Pave(UInstancedStaticMeshComponent* Ism, const FVector& Centre, const FVector& Taille, float Lacet, float Tangage)
{
	// Les formes de base font 100 cm de cote
	Ism->AddInstance(FTransform(FRotator(Tangage, Lacet, 0.f), Centre, Taille / 100.0), true);
}

bool AGenerateurVille::PointLibre(const FVector2D& P, double Marge, bool bAutoriserParc) const
{
	if (DistanceAuxRues(P) < Trottoir + Marge)
	{
		return false;
	}
	if (DistanceAuxCarrefours(P) < Trottoir + Marge)
	{
		return false;
	}
	if (DistanceSeine(P) < LargeurSeine * 0.5 + 12.0 + Marge)
	{
		return false;
	}
	if (!bAutoriserParc && DansUnParc(P, Marge))
	{
		return false;
	}
	return !PresDUnMonument(P);
}

// =============================================================================================
// Lumiere : soleil, ciel, nuages, brume (la map est vide au depart)
// =============================================================================================

void AGenerateurVille::PreparerLumiere()
{
	UWorld* W = GetWorld();

	if (IConsoleVariable* OmbresVirtuelles = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable")))
	{
		OmbresVirtuelles->Set(0, ECVF_SetByCode); // ombres classiques : plus leger
	}

	bool bSoleil = false, bCiel = false, bAtmosphere = false, bBrume = false;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		bSoleil |= It->FindComponentByClass<UDirectionalLightComponent>() != nullptr;
		bCiel |= It->FindComponentByClass<USkyLightComponent>() != nullptr;
		bAtmosphere |= It->FindComponentByClass<USkyAtmosphereComponent>() != nullptr;
		bBrume |= It->FindComponentByClass<UExponentialHeightFogComponent>() != nullptr;
		// Le sol d'une map "Basic" est cache : la ville a le sien
		if (const AStaticMeshActor* Mesh = Cast<AStaticMeshActor>(*It))
		{
			const UStaticMesh* Forme = Mesh->GetStaticMeshComponent() ? Mesh->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
			if (Forme && Forme->GetName().Contains(TEXT("Floor")))
			{
				It->SetActorHiddenInGame(true);
				It->SetActorEnableCollision(false);
			}
		}
	}

	if (!bSoleil)
	{
		if (ADirectionalLight* Soleil = W->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-35.f, 60.f, 0.f)))
		{
			UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Soleil->GetLightComponent());
			L->SetMobility(EComponentMobility::Movable);
			L->SetIntensity(9.f);
			L->SetLightColor(FLinearColor(1.f, 0.94f, 0.86f));
			L->SetAtmosphereSunLight(true);
			L->SetDynamicShadowDistanceMovableLight(20000.f);
			L->SetDynamicShadowCascades(4);
			L->bCastCloudShadows = true;
			L->MarkRenderStateDirty();
		}
	}
	if (!bAtmosphere)
	{
		W->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
	}
	if (!bCiel)
	{
		if (ASkyLight* Ciel = W->SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator))
		{
			USkyLightComponent* C = Ciel->GetLightComponent();
			C->SetMobility(EComponentMobility::Movable);
			C->SourceType = ESkyLightSourceType::SLS_CapturedScene;
			C->bRealTimeCapture = true;
			C->MarkRenderStateDirty();
			C->RecaptureSky();
		}
	}
	if (!bBrume)
	{
		if (AExponentialHeightFog* Brume = W->SpawnActor<AExponentialHeightFog>(FVector::ZeroVector, FRotator::ZeroRotator))
		{
			UExponentialHeightFogComponent* F = Brume->GetComponent();
			F->SetFogDensity(0.008f);
			F->SetFogHeightFalloff(0.05f);
			F->SetStartDistance(4000.f);
		}
	}
	if (AVolumetricCloud* Nuages = W->SpawnActor<AVolumetricCloud>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		if (UVolumetricCloudComponent* Composant = Nuages->FindComponentByClass<UVolumetricCloudComponent>())
		{
			if (UMaterialInterface* MatNuages = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
			{
				Composant->SetMaterial(MatNuages);
			}
		}
	}
	if (APostProcessVolume* Rendu = W->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		Rendu->bUnbound = true;
		FPostProcessSettings& R = Rendu->Settings;
		R.bOverride_DynamicGlobalIlluminationMethod = true;
		R.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
		R.bOverride_ReflectionMethod = true;
		R.ReflectionMethod = EReflectionMethod::Lumen;
		R.bOverride_BloomIntensity = true;
		R.BloomIntensity = 0.5f;
		R.bOverride_VignetteIntensity = true;
		R.VignetteIntensity = 0.3f;
		R.bOverride_MotionBlurAmount = true;
		R.MotionBlurAmount = 0.3f;
		R.bOverride_AmbientOcclusionIntensity = true;
		R.AmbientOcclusionIntensity = 0.6f;
	}
}

// =============================================================================================
// Sol, Seine, routes
// =============================================================================================

void AGenerateurVille::ConstruireSol()
{
	// Un grand sol de paves clairs (le dessus est a Z = 0)
	UInstancedStaticMeshComponent* Sol = Couche(Cube, FLinearColor(0.28f, 0.26f, 0.23f), true);
	Pave(Sol, FVector(0.0, 0.0, -50.0), FVector(9000.0 * M, 7000.0 * M, 100.0));
}

void AGenerateurVille::ConstruireSeine()
{
	UInstancedStaticMeshComponent* Eau = Couche(Cube, FLinearColor(0.04f, 0.10f, 0.13f), true);
	UInstancedStaticMeshComponent* Quai = Couche(Cube, FLinearColor(0.55f, 0.50f, 0.42f), true);
	const TArray<FVector2D>& S = Seine();
	for (int32 i = 0; i + 1 < S.Num(); ++i)
	{
		const FVector2D A = S[i], B = S[i + 1];
		const FVector2D Dir = (B - A).GetSafeNormal();
		const FVector2D Gauche(-Dir.Y, Dir.X);
		const double L = FVector2D::Distance(A, B);
		const float Lacet = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)));

		// L'eau (un peu plus longue pour boucher les jointures)
		Pave(Eau, Monde((A + B) * 0.5, -9.0), FVector((L + LargeurSeine * 0.5) * M, LargeurSeine * M, 20.0), Lacet);

		// Murets des quais, interrompus la ou passent les ponts
		for (double s = 0.0; s < L; s += 10.0)
		{
			for (int32 Cote = -1; Cote <= 1; Cote += 2)
			{
				const FVector2D P = A + Dir * (s + 5.0) + Gauche * (Cote * (LargeurSeine * 0.5 + 0.5));
				if (DistanceAuxRues(P) < 3.0)
				{
					continue;
				}
				Pave(Quai, Monde(P, 60.0), FVector(10.2 * M, 0.6 * M, 120.0), Lacet);
			}
		}
	}
}

void AGenerateurVille::ConstruireRoutes()
{
	UInstancedStaticMeshComponent* Bitume = Couche(Cube, FLinearColor(0.035f, 0.035f, 0.038f), true);
	UInstancedStaticMeshComponent* BitumeRond = Couche(Cylindre, FLinearColor(0.035f, 0.035f, 0.038f), true);
	UInstancedStaticMeshComponent* Trott = Couche(Cube, FLinearColor(0.42f, 0.40f, 0.37f), true);
	UInstancedStaticMeshComponent* Ligne = Couche(Cube, FLinearColor(0.85f, 0.85f, 0.82f), false);
	UInstancedStaticMeshComponent* Parapet = Couche(Cube, FLinearColor(0.55f, 0.50f, 0.42f), true);
	UInstancedStaticMeshComponent* Gazon = Couche(Cylindre, FLinearColor(0.10f, 0.24f, 0.06f), true);
	UInstancedStaticMeshComponent* Bordure = Couche(Cylindre, FLinearColor(0.42f, 0.40f, 0.37f), true);

	const TArray<FRue>& Liste = Rues();
	for (int32 Index = 0; Index < Liste.Num(); ++Index)
	{
		const FRue& R = Liste[Index];
		const FVector2D A = Pos(R.A), B = Pos(R.B);
		const FVector2D Dir = (B - A).GetSafeNormal();
		const FVector2D Gauche(-Dir.Y, Dir.X);
		const double L = FVector2D::Distance(A, B);
		const float Lacet = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)));
		const double DemiL = R.Largeur * 0.5;

		// La chaussee (dessus a +3 cm)
		Pave(Bitume, Monde((A + B) * 0.5, -7.0), FVector(L * M, R.Largeur * M, 20.0), Lacet);

		const double Debut = RayonCarrefour(R.A) + 2.0;
		const double Fin = L - RayonCarrefour(R.B) - 2.0;

		// Trottoirs (par morceaux, interrompus aux croisements et sur les ponts) + parapets des ponts
		for (double s = Debut; s < Fin; s += 8.0)
		{
			const double Morceau = FMath::Min(8.0, Fin - s);
			for (int32 Cote = -1; Cote <= 1; Cote += 2)
			{
				const FVector2D P = A + Dir * (s + Morceau * 0.5) + Gauche * (Cote * (DemiL + Trottoir * 0.5));
				if (DistanceAuxRues(P, Index) < 0.5 || DistanceAuxCarrefours(P) < 0.0)
				{
					continue;
				}
				if (DistanceSeine(P) < LargeurSeine * 0.5 + 2.0)
				{
					// Sur un pont : un parapet au bord de la chaussee
					const FVector2D Bord = A + Dir * (s + Morceau * 0.5) + Gauche * (Cote * (DemiL + 0.4));
					Pave(Parapet, Monde(Bord, 55.0), FVector(Morceau * M, 0.6 * M, 110.0), Lacet);
					continue;
				}
				Pave(Trott, Monde(P, -5.0), FVector(Morceau * M, Trottoir * M, 40.0), Lacet);
			}
		}

		// Ligne centrale en pointilles (double ligne continue sur les grandes avenues)
		for (double s = Debut; s < Fin - 3.0; s += 9.0)
		{
			const FVector2D P = A + Dir * (s + 1.5);
			if (DistanceAuxRues(P, Index) < 0.0)
			{
				continue;
			}
			Pave(Ligne, Monde(P, 4.0), FVector(3.0 * M, 0.15 * M, 2.0), Lacet);
		}
	}

	// Carrefours et ronds-points
	for (int32 N = 0; N < NbNoeuds; ++N)
	{
		const double Rayon = RayonCarrefour(N);
		Pave(BitumeRond, Monde(Pos(N), -6.0), FVector(Rayon * 2.0 * M, Rayon * 2.0 * M, 20.0));
		if (Noeuds[N].RayonIle > 0.0)
		{
			// Ilot central : bordure + gazon
			Pave(Bordure, Monde(Pos(N), 0.0), FVector(Noeuds[N].RayonIle * 2.0 * M, Noeuds[N].RayonIle * 2.0 * M, 30.0));
			Pave(Gazon, Monde(Pos(N), 5.0), FVector((Noeuds[N].RayonIle - 1.5) * 2.0 * M, (Noeuds[N].RayonIle - 1.5) * 2.0 * M, 30.0));
		}
	}
}

// =============================================================================================
// Parcs et monuments
// =============================================================================================

void AGenerateurVille::ConstruireParcs()
{
	UInstancedStaticMeshComponent* Herbe = Couche(Cube, FLinearColor(0.09f, 0.22f, 0.05f), true);
	UInstancedStaticMeshComponent* Allee = Couche(Cube, FLinearColor(0.55f, 0.48f, 0.36f), true);
	UInstancedStaticMeshComponent* Tronc = Couche(Cylindre, FLinearColor(0.12f, 0.08f, 0.05f), true);
	UInstancedStaticMeshComponent* Feuillage = Couche(Sphere, FLinearColor(0.08f, 0.20f, 0.05f), false);

	FRandomStream Hasard(1789);
	for (const FParc& Parc : Parcs)
	{
		Pave(Herbe, Monde(Parc.Centre, 2.0), FVector(Parc.Taille.X * M, Parc.Taille.Y * M, 4.0));
		// Allees en croix
		Pave(Allee, Monde(Parc.Centre, 3.0), FVector(Parc.Taille.X * M, 8.0 * M, 4.0));
		Pave(Allee, Monde(Parc.Centre, 3.0), FVector(8.0 * M, Parc.Taille.Y * M, 4.0));

		// Arbres en rangees, hors des allees
		for (double x = -Parc.Taille.X * 0.5 + 10.0; x < Parc.Taille.X * 0.5 - 8.0; x += 16.0)
		{
			for (double y = -Parc.Taille.Y * 0.5 + 10.0; y < Parc.Taille.Y * 0.5 - 8.0; y += 16.0)
			{
				if (FMath::Abs(x) < 10.0 || FMath::Abs(y) < 10.0)
				{
					continue;
				}
				const FVector2D P = Parc.Centre + FVector2D(x + Hasard.FRandRange(-3.0, 3.0), y + Hasard.FRandRange(-3.0, 3.0));
				if (PresDUnMonument(P))
				{
					continue;
				}
				const double H = Hasard.FRandRange(7.0, 11.0);
				Pave(Tronc, Monde(P, H * 0.4 * M), FVector(0.5 * M, 0.5 * M, H * 0.8 * M));
				Pave(Feuillage, Monde(P, H * M), FVector(H * 0.7 * M, H * 0.7 * M, H * 0.6 * M));
			}
		}
	}
}

void AGenerateurVille::ConstruireMonuments()
{
	const FLinearColor Pierre(0.62f, 0.56f, 0.45f);
	UInstancedStaticMeshComponent* PierreCube = Couche(Cube, Pierre, true);
	UInstancedStaticMeshComponent* PierreCyl = Couche(Cylindre, Pierre, true);
	UInstancedStaticMeshComponent* Bronze = Couche(Cylindre, FLinearColor(0.20f, 0.16f, 0.08f), true);
	UInstancedStaticMeshComponent* Or = Couche(Cone, FLinearColor(0.75f, 0.55f, 0.15f), false);
	UInstancedStaticMeshComponent* Fer = Couche(Cube, FLinearColor(0.16f, 0.11f, 0.07f), true);

	// Arc de Triomphe (au centre de l'Etoile) : deux piliers et l'attique
	{
		const FVector2D C = Pos(Etoile);
		const double Larg = 30.0, Prof = 15.0, Haut = 34.0;
		for (int32 Cote = -1; Cote <= 1; Cote += 2)
		{
			Pave(PierreCube, Monde(C + FVector2D(Cote * Larg * 0.33, 0.0), Haut * 0.35 * M), FVector(Larg * 0.34 * M, Prof * M, Haut * 0.7 * M));
		}
		Pave(PierreCube, Monde(C, Haut * 0.85 * M), FVector(Larg * M, Prof * M, Haut * 0.3 * M));
	}

	// Obelisque de la Concorde
	{
		const FVector2D C = Pos(Concorde);
		Pave(PierreCube, Monde(C, 2.0 * M), FVector(5.0 * M, 5.0 * M, 4.0 * M));
		Pave(PierreCube, Monde(C, 15.0 * M), FVector(2.4 * M, 2.4 * M, 23.0 * M));
		Pave(Or, Monde(C, 27.5 * M), FVector(2.4 * M, 2.4 * M, 2.0 * M));
	}

	// Colonne de Juillet (Bastille)
	{
		const FVector2D C = Pos(Bastille);
		Pave(PierreCube, Monde(C, 3.0 * M), FVector(9.0 * M, 9.0 * M, 6.0 * M));
		Pave(Bronze, Monde(C, 26.0 * M), FVector(4.0 * M, 4.0 * M, 40.0 * M));
		Pave(Or, Monde(C, 48.0 * M), FVector(3.0 * M, 3.0 * M, 4.0 * M));
	}

	// Tour Eiffel (silhouette : 4 piliers inclines, 2 plateformes, le fut et l'antenne), ~200 m
	{
		const FVector2D C = PiedTourEiffel();
		const double Base = 50.0;   // demi-ecart des piliers au sol
		const double H1 = 45.0;     // premier etage
		const double Haut1 = 22.0;  // demi-ecart au premier etage
		for (int32 i = 0; i < 4; ++i)
		{
			const double Angle = FMath::DegreesToRadians(45.0 + 90.0 * i);
			const FVector2D Coin(FMath::Cos(Angle), FMath::Sin(Angle));
			// Pilier : du pied (au sol) jusqu'au premier etage, penche vers le centre
			const FVector Pied = Monde(C + Coin * Base, 0.0);
			const FVector Tete = Monde(C + Coin * Haut1, H1 * M);
			const FVector Axe = (Tete - Pied).GetSafeNormal();
			const double Longueur = FVector::Distance(Pied, Tete);
			Fer->AddInstance(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Axe), (Pied + Tete) * 0.5,
				FVector(12.0, 12.0, Longueur / 100.0)), true);
		}
		Pave(Fer, Monde(C, H1 * M), FVector(Haut1 * 2.4 * M, Haut1 * 2.4 * M, 5.0 * M));
		// Du premier au deuxieme etage
		Pave(Fer, Monde(C, (H1 + 30.0) * M), FVector(26.0 * M, 26.0 * M, 60.0 * M));
		Pave(Fer, Monde(C, (H1 + 58.0) * M), FVector(34.0 * M, 34.0 * M, 4.0 * M));
		// Le fut qui s'affine
		double Z = H1 + 60.0;
		double Cote = 18.0;
		while (Cote > 4.0)
		{
			Pave(Fer, Monde(C, (Z + 10.0) * M), FVector(Cote * M, Cote * M, 20.0 * M));
			Z += 20.0;
			Cote *= 0.78;
		}
		Pave(Fer, Monde(C, (Z + 2.0) * M), FVector(9.0 * M, 9.0 * M, 4.0 * M));
		Pave(PierreCyl, Monde(C, (Z + 14.0) * M), FVector(1.0 * M, 1.0 * M, 22.0 * M));
	}
}

// =============================================================================================
// Immeubles du pack City Sample Buildings
// =============================================================================================

void AGenerateurVille::ConstruireImmeubles()
{
	struct FModele
	{
		UClass* Classe = nullptr;
		FVector Centre = FVector::ZeroVector; // centre de la boite par rapport a l'origine de l'acteur
		FVector Taille = FVector::ZeroVector; // en m
		double Bas = 0.0;                     // bas de la boite par rapport a l'origine (cm)
	};
	TArray<FModele> Classiques, Modernes;

	UWorld* W = GetWorld();
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Mesure de chaque modele (pose une fois loin sous la carte, puis supprime)
	auto Mesurer = [&](const TCHAR* Chemin, TArray<FModele>& Liste)
	{
		const FString Nom = FPaths::GetBaseFilename(Chemin);
		const FString Complet = FString::Printf(TEXT("/Game/CitySampleBuildings/Building/Library/%s.%s_C"), Chemin, *Nom);
		UClass* Classe = LoadClass<AActor>(nullptr, *Complet);
		if (!Classe)
		{
			return;
		}
		AActor* Essai = W->SpawnActor<AActor>(Classe, FVector(0.0, 0.0, -200000.0), FRotator::ZeroRotator, Parametres);
		if (!Essai)
		{
			return;
		}
		FVector Origine, Etendue;
		Essai->GetActorBounds(false, Origine, Etendue, true);
		const FVector Racine = Essai->GetActorLocation();
		Essai->Destroy();
		if (Etendue.X < 300.0 || Etendue.Y < 300.0 || Etendue.Z < 300.0)
		{
			return; // vide ou trop petit
		}
		FModele Modele;
		Modele.Classe = Classe;
		Modele.Centre = Origine - Racine;
		Modele.Taille = Etendue * 2.0 / M;
		Modele.Bas = Origine.Z - Etendue.Z - Racine.Z;
		Liste.Add(Modele);
	};
	for (const TCHAR* Chemin : ImmeublesClassiques)
	{
		Mesurer(Chemin, Classiques);
	}
	for (const TCHAR* Chemin : ImmeublesModernes)
	{
		Mesurer(Chemin, Modernes);
	}
	NbModeles = Classiques.Num() + Modernes.Num();

	// Au centre, des immeubles bas comme a Paris (on garde les moins hauts)
	TArray<FModele> Bas = Classiques.FilterByPredicate([](const FModele& Mo) { return Mo.Taille.Z <= 60.0; });
	if (Bas.Num() < 3)
	{
		Bas = Classiques;
		Bas.Sort([](const FModele& X, const FModele& Y) { return X.Taille.Z < Y.Taille.Z; });
		Bas.SetNum(FMath::Min(Bas.Num(), 5));
	}
	if (Bas.Num() == 0)
	{
		Bas = Modernes;
	}
	if (Modernes.Num() == 0)
	{
		Modernes = Classiques;
	}
	if (Bas.Num() == 0)
	{
		return;
	}

	FRandomStream Hasard(1871);
	TArray<FRect> Poses;
	const TArray<FRue>& Liste = Rues();

	for (int32 Index = 0; Index < Liste.Num(); ++Index)
	{
		const FRue& R = Liste[Index];
		const FVector2D A = Pos(R.A), B = Pos(R.B);
		const FVector2D Dir = (B - A).GetSafeNormal();
		const FVector2D Gauche(-Dir.Y, Dir.X);
		const double L = FVector2D::Distance(A, B);
		const double Debut = RayonCarrefour(R.A) + Trottoir + 4.0;
		const double Fin = L - RayonCarrefour(R.B) - Trottoir - 4.0;

		for (int32 Cote = -1; Cote <= 1; Cote += 2)
		{
			double s = Debut;
			while (s < Fin)
			{
				const FVector2D Ici = A + Dir * s;
				const bool bDefense = Ici.X < -2350.0 && Ici.Y > 900.0;
				// Des immeubles dans Paris (a l'interieur du peripherique) et a La Defense, pas au-dela
				if (!bDefense && !DansLaVille(Ici + Gauche * (Cote * (R.Largeur * 0.5 + 20.0))))
				{
					s += 10.0;
					continue;
				}
				const TArray<FModele>& Choix = bDefense ? Modernes : Bas;
				const FModele& Mo = Choix[Hasard.RandRange(0, Choix.Num() - 1)];

				// Orientation : la facade la plus longue cote rue
				const bool bTourner = Mo.Taille.Y > Mo.Taille.X;
				const double Largeur = bTourner ? Mo.Taille.Y : Mo.Taille.X;
				const double Profondeur = bTourner ? Mo.Taille.X : Mo.Taille.Y;
				if (s + Largeur > Fin)
				{
					break;
				}

				FRect Rect;
				Rect.Axe = Dir;
				Rect.DemiL = Largeur * 0.5;
				Rect.DemiP = Profondeur * 0.5;
				Rect.Centre = A + Dir * (s + Largeur * 0.5) + Gauche * (Cote * (R.Largeur * 0.5 + Trottoir + 1.0 + Profondeur * 0.5));

				// Tout le rectangle doit etre libre (echantillonne en grille)
				bool bLibre = true;
				for (int32 i = 0; i <= 4 && bLibre; ++i)
				{
					for (int32 j = 0; j <= 4 && bLibre; ++j)
					{
						const FVector2D P = Rect.Centre + Rect.Axe * (Rect.DemiL * (i / 2.0 - 1.0)) + Rect.Normale() * (Rect.DemiP * (j / 2.0 - 1.0));
						bLibre = PointLibre(P, 0.5);
					}
				}
				for (const FRect& Autre : Poses)
				{
					if (!bLibre)
					{
						break;
					}
					bLibre = !Rect.Chevauche(Autre);
				}
				if (!bLibre)
				{
					s += 6.0;
					continue;
				}

				// Pose : la boite du modele est centree sur le rectangle, le bas au sol
				const float Lacet = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X))) + (bTourner ? 90.f : 0.f)
					+ (Cote > 0 ? 180.f : 0.f);
				const FRotator Rotation(0.f, Lacet, 0.f);
				const FVector Decalage = Rotation.RotateVector(FVector(Mo.Centre.X, Mo.Centre.Y, 0.0));
				const FVector Position = Monde(Rect.Centre, -Mo.Bas) - Decalage;
				FAPoser Place;
				Place.Classe = Mo.Classe;
				Place.Position = Position;
				Place.Rotation = Rotation;
				Place.Centre = Monde(Rect.Centre);
				APoser.Add(Place);
				Poses.Add(Rect);
				s += Largeur + Hasard.FRandRange(0.5, 2.5);
			}
		}
	}

	// Les plus proches du depart d'abord
	const FVector Depart = Monde(Pos(Etoile));
	APoser.Sort([Depart](const FAPoser& X, const FAPoser& Y)
	{
		return FVector::DistSquared2D(X.Centre, Depart) < FVector::DistSquared2D(Y.Centre, Depart);
	});
}

void AGenerateurVille::PoserImmeubles()
{
	if (ProchainAPoser >= APoser.Num())
	{
		return;
	}
	// Quelques immeubles par image, dans un budget de temps : le jeu reste fluide pendant la construction
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const double Debut = FPlatformTime::Seconds();
	while (ProchainAPoser < APoser.Num() && FPlatformTime::Seconds() - Debut < 0.006)
	{
		const FAPoser& Place = APoser[ProchainAPoser++];
		if (AActor* Immeuble = GetWorld()->SpawnActor<AActor>(Place.Classe, Place.Position, Place.Rotation, Parametres))
		{
			Immeubles.Add(Immeuble);
			PositionsImmeubles.Add(Place.Centre);
			ImmeubleVisible.Add(true);
			++NbImmeubles;
		}
	}
	if (ProchainAPoser >= APoser.Num())
	{
		Message(FString::Printf(TEXT("Ville terminee : %d immeubles"), NbImmeubles), FColor::Green, 6.f);
	}
}

void AGenerateurVille::PlanterArbresEtLampadaires()
{
	UInstancedStaticMeshComponent* Tronc = Couche(Cylindre, FLinearColor(0.14f, 0.11f, 0.08f), true);
	UInstancedStaticMeshComponent* Feuillage = Couche(Sphere, FLinearColor(0.10f, 0.22f, 0.05f), false);
	UInstancedStaticMeshComponent* Mat = Couche(Cylindre, FLinearColor(0.03f, 0.05f, 0.04f), true);
	UInstancedStaticMeshComponent* Lanterne = Couche(Sphere, FLinearColor(0.95f, 0.85f, 0.60f), false);

	FRandomStream Hasard(1889);
	const TArray<FRue>& Liste = Rues();
	for (int32 Index = 0; Index < Liste.Num(); ++Index)
	{
		const FRue& R = Liste[Index];
		const FVector2D A = Pos(R.A), B = Pos(R.B);
		const FVector2D Dir = (B - A).GetSafeNormal();
		const FVector2D Gauche(-Dir.Y, Dir.X);
		const double L = FVector2D::Distance(A, B);
		const double Debut = RayonCarrefour(R.A) + 8.0;
		const double Fin = L - RayonCarrefour(R.B) - 8.0;
		const bool bAvenue = R.Largeur >= 18.0 && R.Largeur < 24.0;   // platanes sur les avenues (pas sur le peripherique)
		const bool bChampsElysees = Index == 0;

		for (int32 Cote = -1; Cote <= 1; Cote += 2)
		{
			// Platanes
			if (bAvenue || bChampsElysees)
			{
				for (double s = Debut; s < Fin; s += 13.0)
				{
					const FVector2D P = A + Dir * s + Gauche * (Cote * (R.Largeur * 0.5 + Trottoir * 0.6));
					if (DistanceAuxRues(P, Index) < 2.0 || DistanceAuxCarrefours(P) < 2.0 || DistanceSeine(P) < LargeurSeine * 0.5 + 3.0)
					{
						continue;
					}
					const double H = Hasard.FRandRange(9.0, 12.0);
					Pave(Tronc, Monde(P, H * 0.4 * M), FVector(0.45 * M, 0.45 * M, H * 0.8 * M));
					Pave(Feuillage, Monde(P, H * M), FVector(H * 0.6 * M, H * 0.6 * M, H * 0.55 * M));
				}
			}
			// Lampadaires (decales par rapport aux arbres)
			for (double s = Debut + 6.0; s < Fin; s += 32.0)
			{
				const FVector2D P = A + Dir * s + Gauche * (Cote * (R.Largeur * 0.5 + 0.8));
				if (DistanceAuxRues(P, Index) < 1.0 || DistanceAuxCarrefours(P) < 1.0)
				{
					continue;
				}
				Pave(Mat, Monde(P, 2.5 * M), FVector(0.18 * M, 0.18 * M, 5.0 * M));
				Pave(Lanterne, Monde(P, 5.2 * M), FVector(0.55 * M, 0.55 * M, 0.7 * M));
			}
		}
	}
}

// =============================================================================================
// Itineraires (pour les panneaux) et panneaux de direction
// =============================================================================================

void AGenerateurVille::CalculerItineraires()
{
	const TArray<FRue>& Liste = Rues();
	Distances.SetNum(NbNoeuds);
	for (int32 Source = 0; Source < NbNoeuds; ++Source)
	{
		TArray<double>& D = Distances[Source];
		D.Init(TNumericLimits<double>::Max(), NbNoeuds);
		TArray<bool> Fait;
		Fait.Init(false, NbNoeuds);
		D[Source] = 0.0;
		for (int32 Tour = 0; Tour < NbNoeuds; ++Tour)
		{
			int32 U = -1;
			for (int32 i = 0; i < NbNoeuds; ++i)
			{
				if (!Fait[i] && (U < 0 || D[i] < D[U]))
				{
					U = i;
				}
			}
			if (U < 0 || D[U] == TNumericLimits<double>::Max())
			{
				break;
			}
			Fait[U] = true;
			for (const FRue& R : Liste)
			{
				const int32 V = R.A == U ? R.B : (R.B == U ? R.A : -1);
				if (V >= 0)
				{
					D[V] = FMath::Min(D[V], D[U] + FVector2D::Distance(Pos(U), Pos(V)));
				}
			}
		}
	}
}

void AGenerateurVille::PlacerPanneaux()
{
	UInstancedStaticMeshComponent* Poteau = Couche(Cylindre, FLinearColor(0.25f, 0.25f, 0.25f), true);
	UInstancedStaticMeshComponent* Plaque = Couche(Cube, FLinearColor(0.02f, 0.12f, 0.35f), false); // panneaux bleus, a la francaise

	const TArray<FRue>& Liste = Rues();
	for (int32 U = 0; U < NbNoeuds; ++U)
	{
		for (const FRue& R : Liste)
		{
			const int32 V = R.A == U ? R.B : (R.B == U ? R.A : -1);
			if (V < 0)
			{
				continue;
			}
			// Les lieux pour lesquels cette rue est le plus court chemin depuis ce carrefour
			TArray<TPair<double, int32>> Lieux;
			const double Longueur = FVector2D::Distance(Pos(U), Pos(V));
			for (int32 T = 0; T < NbNoeuds; ++T)
			{
				if (T == U || !Noeuds[T].Nom)
				{
					continue;
				}
				bool bMeilleure = true;
				const double ParIci = Longueur + Distances[T][V];
				for (const FRue& Autre : Liste)
				{
					const int32 W2 = Autre.A == U ? Autre.B : (Autre.B == U ? Autre.A : -1);
					if (W2 >= 0 && W2 != V && FVector2D::Distance(Pos(U), Pos(W2)) + Distances[T][W2] < ParIci - 1.0)
					{
						bMeilleure = false;
						break;
					}
				}
				if (bMeilleure)
				{
					Lieux.Add(TPair<double, int32>(Distances[U][T], T));
				}
			}
			if (Lieux.Num() == 0)
			{
				continue;
			}
			Lieux.Sort([](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key < Y.Key; });

			FString Texte;
			for (int32 i = 0; i < FMath::Min(2, Lieux.Num()); ++i)
			{
				Texte += FString::Printf(TEXT("%s%s  %.1f km"), i > 0 ? TEXT("\n") : TEXT(""), Noeuds[Lieux[i].Value].Nom, Lieux[i].Key / 1000.0);
			}

			// Le panneau, a droite de la rue juste a la sortie du carrefour, tourne vers le carrefour
			const FVector2D Dir = (Pos(V) - Pos(U)).GetSafeNormal();
			const FVector2D Droite(Dir.Y, -Dir.X);
			const FVector2D P = Pos(U) + Dir * (RayonCarrefour(U) + 6.0) + Droite * (R.Largeur * 0.5 + 1.5);
			if (DistanceSeine(P) < LargeurSeine * 0.5 + 2.0)
			{
				continue;
			}
			const float Lacet = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)));
			Pave(Poteau, Monde(P, 1.6 * M), FVector(0.12 * M, 0.12 * M, 3.2 * M));
			Pave(Plaque, Monde(P, 3.6 * M), FVector(0.1 * M, 4.2 * M, 1.4 * M), Lacet);

			for (int32 Face = 0; Face < 2; ++Face)
			{
				UTextRenderComponent* Ecrit = NewObject<UTextRenderComponent>(this);
				Ecrit->SetupAttachment(RootComponent);
				Ecrit->RegisterComponent();
				AddInstanceComponent(Ecrit);
				Ecrit->SetText(FText::FromString(Texte));
				Ecrit->SetTextRenderColor(FColor::White);
				Ecrit->SetHorizontalAlignment(EHTA_Center);
				Ecrit->SetVerticalAlignment(EVRTA_TextCenter);
				Ecrit->SetWorldSize(38.f);
				const float Sens = Face == 0 ? 180.f : 0.f; // face vers le carrefour, puis l'autre face
				const FVector2D Devant = P + Dir * (Face == 0 ? -0.07 : 0.07);
				Ecrit->SetWorldLocationAndRotation(Monde(Devant, 3.6 * M), FRotator(0.f, Lacet + Sens, 0.f));
			}
		}
	}
}

// =============================================================================================
// Partie
// =============================================================================================

FTransform AGenerateurVille::DepartVers(int32 Noeud, int32 Vers) const
{
	// Sur la rue qui part du noeud vers le prochain objectif (premier pas du plus court chemin)
	int32 Meilleur = -1;
	double MeilleureDistance = TNumericLimits<double>::Max();
	int32 IndexRue = -1;
	const TArray<FRue>& Liste = Rues();
	for (int32 i = 0; i < Liste.Num(); ++i)
	{
		const FRue& R = Liste[i];
		const int32 V = R.A == Noeud ? R.B : (R.B == Noeud ? R.A : -1);
		if (V < 0)
		{
			continue;
		}
		const double D = FVector2D::Distance(Pos(Noeud), Pos(V)) + (Distances.IsValidIndex(Vers) ? Distances[Vers][V] : 0.0);
		if (D < MeilleureDistance)
		{
			MeilleureDistance = D;
			Meilleur = V;
			IndexRue = i;
		}
	}
	if (Meilleur < 0)
	{
		return FTransform(Monde(Pos(Noeud), 80.0));
	}
	const FVector2D Dir = (Pos(Meilleur) - Pos(Noeud)).GetSafeNormal();
	const FVector2D Droite(Dir.Y, -Dir.X);
	const FVector2D P = Pos(Noeud) + Dir * (RayonCarrefour(Noeud) + 15.0) + Droite * (Liste[IndexRue].Largeur * 0.25);
	const float Lacet = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)));
	return FTransform(FRotator(0.f, Lacet, 0.f), Monde(P, 80.0));
}

void AGenerateurVille::PlacerJeu()
{
	UWorld* W = GetWorld();
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const TArray<FRue>& Liste = Rues();

	for (const FVector2D& S : StationsRues)
	{
		const int32 Index = static_cast<int32>(S.X);
		if (!Liste.IsValidIndex(Index))
		{
			continue;
		}
		const FRue& R = Liste[Index];
		const FVector2D Dir = (Pos(R.B) - Pos(R.A)).GetSafeNormal();
		const FVector2D Droite(Dir.Y, -Dir.X);
		const FVector2D P = Pos(R.A) + (Pos(R.B) - Pos(R.A)) * S.Y + Droite * (R.Largeur * 0.5 - 3.0);
		const float Lacet = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)));
		W->SpawnActor<AStationService>(AStationService::StaticClass(), Monde(P, 3.0), FRotator(0.f, Lacet, 0.f), Parametres);
	}
	for (const FVector2D& J : JerricansRues)
	{
		const int32 Index = static_cast<int32>(J.X);
		if (!Liste.IsValidIndex(Index))
		{
			continue;
		}
		const FRue& R = Liste[Index];
		const FVector2D P = Pos(R.A) + (Pos(R.B) - Pos(R.A)) * J.Y;
		W->SpawnActor<AJerrican>(AJerrican::StaticClass(), Monde(P, 80.0), FRotator::ZeroRotator, Parametres);
	}

	// Depart : place de l'Etoile, en direction du premier objectif
	Objectif = 0;
	Balise->SetWorldLocation(Monde(Pos(Parcours[0]), 125.0 * M));
	if (UPartieSubsystem* Partie = W->GetSubsystem<UPartieSubsystem>())
	{
		Partie->DefinirDepart(TEXT("Paris - Arc de Triomphe"), DepartVers(Etoile, Parcours[0]));
	}
	if (UFuelSubsystem* Essence = W->GetSubsystem<UFuelSubsystem>())
	{
		Essence->DefinirFacteurMonde(FacteurConsommation);
	}
}

void AGenerateurVille::ObjectifSuivant()
{
	const int32 Atteint = Parcours[Objectif];
	UPartieSubsystem* Partie = GetWorld()->GetSubsystem<UPartieSubsystem>();
	if (Objectif + 1 >= NbObjectifs)
	{
		bTermine = true;
		Balise->SetVisibility(false);
		if (Partie)
		{
			Partie->Arrivee();
		}
		return;
	}
	++Objectif;
	Balise->SetWorldLocation(Monde(Pos(Parcours[Objectif]), 125.0 * M));
	if (Partie)
	{
		Partie->ZoneAtteinte(FString::Printf(TEXT("%s ! Cap sur : %s"), Noeuds[Atteint].Nom, Noeuds[Parcours[Objectif]].Nom),
			DepartVers(Atteint, Parcours[Objectif]));
	}
}

void AGenerateurVille::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Pas de Player Start dans une map vide : on cree la voiture nous-memes
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (PC && !PC->GetPawn())
	{
		if (UClass* Classe = LoadClass<APawn>(nullptr,
			TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/BP_VehicleAdvSportsCar.BP_VehicleAdvSportsCar_C")))
		{
			FActorSpawnParameters Parametres;
			Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FTransform Depart = DepartVers(Etoile, Parcours[0]);
			if (APawn* Nouvelle = GetWorld()->SpawnActor<APawn>(Classe, Depart.GetLocation(), Depart.Rotator(), Parametres))
			{
				PC->Possess(Nouvelle);
			}
		}
	}

	if (!bTermine)
	{
		if (const APawn* V = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			if (FVector::Dist2D(V->GetActorLocation(), Monde(Pos(Parcours[Objectif]))) < RayonObjectif * M)
			{
				ObjectifSuivant();
			}
		}
	}

	PoserImmeubles();
	MettreAJourVisibilite();
}

void AGenerateurVille::MettreAJourVisibilite()
{
	const float Maintenant = GetWorld()->GetTimeSeconds();
	if (Maintenant < ProchaineVisibilite)
	{
		return;
	}
	ProchaineVisibilite = Maintenant + 0.5f;

	const APawn* V = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!V)
	{
		return;
	}
	// Les immeubles loin de la voiture sont caches : la ville entiere serait trop lourde a afficher
	const FVector Ici = V->GetActorLocation();
	const double Limite = DistanceVisible * M;
	for (int32 i = 0; i < Immeubles.Num(); ++i)
	{
		const bool bVisible = FVector::Dist2D(Ici, PositionsImmeubles[i]) < Limite;
		if (bVisible != ImmeubleVisible[i] && Immeubles[i].IsValid())
		{
			Immeubles[i]->SetActorHiddenInGame(!bVisible);
			ImmeubleVisible[i] = bVisible;
		}
	}
}

FString AGenerateurVille::TexteObjectif() const
{
	if (bTermine)
	{
		return FString();
	}
	const APawn* V = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!V)
	{
		return FString();
	}
	const FVector Cible = Monde(Pos(Parcours[Objectif]));
	const FVector VersCible = Cible - V->GetActorLocation();
	const double Km = VersCible.Size2D() / 100000.0;
	const FVector Local = V->GetActorTransform().InverseTransformVectorNoScale(VersCible.GetSafeNormal2D());
	const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	const TCHAR* Direction = TEXT("tout droit");
	if (FMath::Abs(Angle) > 135.0)       { Direction = TEXT("derriere toi"); }
	else if (Angle > 60.0)               { Direction = TEXT("a droite"); }
	else if (Angle > 20.0)               { Direction = TEXT("legerement a droite"); }
	else if (Angle < -60.0)              { Direction = TEXT("a gauche"); }
	else if (Angle < -20.0)              { Direction = TEXT("legerement a gauche"); }

	return FString::Printf(TEXT("Objectif %d/%d : %s\n%.1f km a vol d'oiseau  -  %s\nSuis les panneaux bleus"),
		Objectif + 1, NbObjectifs, Noeuds[Parcours[Objectif]].Nom, Km, Direction);
}

void AGenerateurVille::CreerAffichage()
{
	UGameViewportClient* Client = GetWorld()->GetGameViewport();
	if (!Client)
	{
		return;
	}
	TWeakObjectPtr<AGenerateurVille> Self(this);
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

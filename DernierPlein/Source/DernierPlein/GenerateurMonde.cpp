#include "GenerateurMonde.h"

#include "FinDeZone.h"
#include "Jerrican.h"
#include "PartieSubsystem.h"
#include "StationService.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	// Reglages generaux (en metres)
	constexpr float DemiLargeurRoute = 6.f;     // route de 12 m
	constexpr float BordRoute = 9.f;            // terrain aplati jusqu'ici
	constexpr float LargeurVallee = 250.f;      // au-dela : talus qui empeche de sortir du monde
	constexpr float EtendueY = 380.f;           // taille du terrain de chaque cote
	constexpr float PasGrille = 10.f;           // precision du terrain
	constexpr float PasRoute = 4.f;             // precision de la route
	constexpr float Transition = 150.f;         // largeur du melange entre deux zones
	constexpr float Pi = 3.14159265359f;
	constexpr float DeuxPi = 6.28318530718f;

	float Onde(float X, float Periode, float Phase = 0.f)
	{
		return FMath::Sin(DeuxPi * X / Periode + Phase);
	}

	// Couleurs
	const FLinearColor Sable(0.76f, 0.58f, 0.32f);
	const FLinearColor Roche(0.33f, 0.31f, 0.30f);
	const FLinearColor Herbe(0.22f, 0.45f, 0.13f);
	const FLinearColor Bitume(0.05f, 0.05f, 0.055f);
	const FLinearColor Ligne(0.9f, 0.85f, 0.6f);
}

AGenerateurMonde::AGenerateurMonde()
{
	PrimaryActorTick.bCanEverTick = true;

	Racine = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	RootComponent = Racine;

	Terrain = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Terrain"));
	Terrain->SetupAttachment(Racine);
	Terrain->bUseAsyncCooking = false; // collision prete tout de suite, sinon la voiture tombe a travers

	Route = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Route"));
	Route->SetupAttachment(Racine);
	Route->bUseAsyncCooking = false;
}

// ---------------------------------------------------------------------------------------------
// Forme du monde
// ---------------------------------------------------------------------------------------------

float AGenerateurMonde::PoidsDesert(float X) const
{
	return 1.f - FMath::SmoothStep(LongueurZone - Transition, LongueurZone + Transition, X);
}

float AGenerateurMonde::PoidsPrairie(float X) const
{
	return FMath::SmoothStep(2.f * LongueurZone - Transition, 2.f * LongueurZone + Transition, X);
}

float AGenerateurMonde::PoidsMontagne(float X) const
{
	return FMath::Max(0.f, 1.f - PoidsDesert(X) - PoidsPrairie(X));
}

float AGenerateurMonde::CentreRoute(float X) const
{
	// Desert : grandes courbes. Montagnes : lacets serres. Prairie : virages moyens.
	const float Desert = 60.f * Onde(X, 2000.f);
	const float Montagne = 80.f * Onde(X, 1200.f) + 30.f * Onde(X, 450.f, 1.f);
	const float Prairie = 70.f * Onde(X, 1600.f, 2.f) + 20.f * Onde(X, 700.f);
	const float Courbes = PoidsDesert(X) * Desert + PoidsMontagne(X) * Montagne + PoidsPrairie(X) * Prairie;
	// Ligne droite au depart
	return Courbes * FMath::SmoothStep(0.f, 300.f, X);
}

float AGenerateurMonde::PenteRoute(float X) const
{
	return CentreRoute(X + 0.5f) - CentreRoute(X - 0.5f);
}

float AGenerateurMonde::HauteurRoute(float X) const
{
	const float Desert = 2.f * Onde(X, 600.f);
	// Montagnes : un col (montee puis descente) + petites bosses
	const float Col = FMath::Square(FMath::Sin(Pi * (X - LongueurZone) / LongueurZone));
	const float Montagne = 45.f * Col + 6.f * Onde(X, 500.f);
	const float Prairie = 4.f * Onde(X, 800.f);
	return PoidsDesert(X) * Desert + PoidsMontagne(X) * Montagne + PoidsPrairie(X) * Prairie;
}

float AGenerateurMonde::DistanceRoute(float X, float Y) const
{
	const float Pente = PenteRoute(X);
	return FMath::Abs(Y - CentreRoute(X)) / FMath::Sqrt(1.f + Pente * Pente);
}

float AGenerateurMonde::HauteurTerrain(float X, float Y) const
{
	const float Base = HauteurRoute(X) - 0.05f;
	const float Distance = DistanceRoute(X, Y);

	// Talus aux bords du monde (cotes, avant le depart, apres l'arrivee)
	const float Talus = 45.f * FMath::SmoothStep(LargeurVallee - 60.f, LargeurVallee, Distance)
		+ 45.f * (1.f - FMath::SmoothStep(-80.f, 20.f, X))
		+ 45.f * FMath::SmoothStep(Fin() + 40.f, Fin() + 140.f, X);

	if (Distance < BordRoute)
	{
		return Base + Talus;
	}

	// Relief propre a chaque zone, qui monte doucement en s'eloignant de la route
	const float Dunes = 7.f * (0.5f + 0.5f * FMath::Sin(X / 38.f + Y / 61.f)) * (0.5f + 0.5f * FMath::Cos(Y / 47.f - X / 90.f));
	const float Sommets = 25.f + 90.f * (0.5f + 0.5f * FMath::Sin(X / 160.f + Y / 95.f)) * (0.5f + 0.5f * FMath::Sin(Y / 120.f - X / 230.f));
	const float Collines = 5.f + 5.f * FMath::Sin(X / 75.f) * FMath::Sin(Y / 63.f);

	const float Doux = FMath::SmoothStep(BordRoute + 3.f, 90.f, Distance);
	const float Raide = FMath::SmoothStep(BordRoute + 3.f, 60.f, Distance);
	const float Relief = PoidsDesert(X) * Doux * Dunes + PoidsMontagne(X) * Raide * Sommets + PoidsPrairie(X) * Doux * Collines;

	return Base + Relief + Talus;
}

FVector AGenerateurMonde::PointRoute(float X, float Decalage, float Hauteur) const
{
	const float Pente = PenteRoute(X);
	// Direction vers la droite de la route
	const float Longueur = FMath::Sqrt(1.f + Pente * Pente);
	const float CoteX = -Pente / Longueur;
	const float CoteY = 1.f / Longueur;
	const float PX = X + CoteX * Decalage;
	const float PY = CentreRoute(X) + CoteY * Decalage;
	return FVector(PX, PY, HauteurRoute(X) + Hauteur) * 100.f;
}

FVector AGenerateurMonde::PointAuSol(float X, float Decalage, float Hauteur) const
{
	if (FMath::Abs(Decalage) <= DemiLargeurRoute)
	{
		return PointRoute(X, Decalage, 0.12f + Hauteur);
	}
	FVector Point = PointRoute(X, Decalage, 0.f);
	const float PX = static_cast<float>(Point.X) / 100.f;
	const float PY = static_cast<float>(Point.Y) / 100.f;
	Point.Z = (HauteurTerrain(PX, PY) + Hauteur) * 100.f;
	return Point;
}

FRotator AGenerateurMonde::OrientationRoute(float X) const
{
	return FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(PenteRoute(X), 1.f)), 0.f);
}

// ---------------------------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------------------------

void AGenerateurMonde::BeginPlay()
{
	Super::BeginPlay();

	// Tout est calcule par rapport a l'origine du monde
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

	MateriauBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	CacherSolParDefaut();
	ConstruireTerrain();
	ConstruireRoute();
	Decorer();
	PlacerJeu();
}

void AGenerateurMonde::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bVoiturePlacee)
	{
		return;
	}

	// Des que la voiture existe, on la pose au depart de la route
	APawn* Voiture = UGameplayStatics::GetPlayerPawn(this, 0);
	UPartieSubsystem* Partie = GetWorld()->GetSubsystem<UPartieSubsystem>();
	if (!Voiture || !Partie)
	{
		return;
	}

	const float XDepart = 25.f;
	const FTransform Depart(OrientationRoute(XDepart), PointRoute(XDepart, 0.f, 1.2f));
	Partie->DefinirDepart(TEXT("Zone 1 : Le desert"), Depart);

	bVoiturePlacee = true;
	SetActorTickEnabled(false);
}

void AGenerateurMonde::CacherSolParDefaut()
{
	// La map "Basic" contient un sol carre au centre : on le cache, il genait la route
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* Composant = It->GetStaticMeshComponent();
		const UStaticMesh* Mesh = Composant ? Composant->GetStaticMesh() : nullptr;
		if (Mesh && Mesh->GetName().Contains(TEXT("Floor")))
		{
			It->SetActorHiddenInGame(true);
			It->SetActorEnableCollision(false);
		}
	}
}

void AGenerateurMonde::AjouterTriangle(TArray<int32>& Triangles, const TArray<FVector>& Points, int32 A, int32 B, int32 C) const
{
	// On oriente chaque triangle pour qu'il soit visible d'en haut
	// (convention du moteur : face visible quand ce produit vectoriel pointe vers le bas)
	const FVector Normale = FVector::CrossProduct(Points[B] - Points[A], Points[C] - Points[A]);
	const bool bInverser = (Normale.Z > 0.f) != bInverserFaces;
	Triangles.Add(A);
	Triangles.Add(bInverser ? C : B);
	Triangles.Add(bInverser ? B : C);
}

UMaterialInstanceDynamic* AGenerateurMonde::Materiau(const FLinearColor& Couleur)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(MateriauBase, this);
	if (M)
	{
		M->SetVectorParameterValue(TEXT("Color"), Couleur);
	}
	return M;
}

void AGenerateurMonde::ConstruireTerrain()
{
	const float XMin = -150.f;
	const float XMax = Fin() + 150.f;
	const int32 NbY = FMath::CeilToInt(2.f * EtendueY / PasGrille) + 1;

	// Une section par zone, avec sa couleur (elles partagent la ligne de jonction)
	const float Limites[4] = { XMin, LongueurZone, 2.f * LongueurZone, XMax };
	const FLinearColor Couleurs[3] = { Sable, Roche, Herbe };

	for (int32 Zone = 0; Zone < 3; ++Zone)
	{
		const int32 I0 = FMath::FloorToInt((Limites[Zone] - XMin) / PasGrille);
		const int32 I1 = FMath::CeilToInt((Limites[Zone + 1] - XMin) / PasGrille);
		const int32 NbX = I1 - I0 + 1;

		TArray<FVector> Points;
		TArray<FVector> Normales;
		TArray<FVector2D> UV;
		TArray<int32> Triangles;
		Points.Reserve(NbX * NbY);
		Normales.Reserve(NbX * NbY);
		UV.Reserve(NbX * NbY);

		for (int32 I = 0; I < NbX; ++I)
		{
			const float X = XMin + (I0 + I) * PasGrille;
			for (int32 J = 0; J < NbY; ++J)
			{
				const float Y = -EtendueY + J * PasGrille;
				Points.Add(FVector(X, Y, HauteurTerrain(X, Y)) * 100.f);

				const float DX = HauteurTerrain(X + 1.f, Y) - HauteurTerrain(X - 1.f, Y);
				const float DY = HauteurTerrain(X, Y + 1.f) - HauteurTerrain(X, Y - 1.f);
				Normales.Add(FVector(-DX * 0.5f, -DY * 0.5f, 1.f).GetSafeNormal());
				UV.Add(FVector2D(X / 20.f, Y / 20.f));
			}
		}

		for (int32 I = 0; I < NbX - 1; ++I)
		{
			for (int32 J = 0; J < NbY - 1; ++J)
			{
				const int32 V00 = I * NbY + J;
				const int32 V10 = (I + 1) * NbY + J;
				const int32 V01 = I * NbY + J + 1;
				const int32 V11 = (I + 1) * NbY + J + 1;
				AjouterTriangle(Triangles, Points, V00, V10, V11);
				AjouterTriangle(Triangles, Points, V00, V11, V01);
			}
		}

		Terrain->CreateMeshSection_LinearColor(Zone, Points, Triangles, Normales, UV, TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), true);
		Terrain->SetMaterial(Zone, Materiau(Couleurs[Zone]));
	}
}

void AGenerateurMonde::ConstruireRoute()
{
	// Section 0 : le bitume (avec collision)
	{
		TArray<FVector> Points;
		TArray<FVector> Normales;
		TArray<FVector2D> UV;
		TArray<int32> Triangles;

		const int32 NbPas = FMath::CeilToInt(Fin() / PasRoute);
		for (int32 K = 0; K <= NbPas; ++K)
		{
			const float X = K * PasRoute;
			Points.Add(PointRoute(X, -DemiLargeurRoute, 0.12f));
			Points.Add(PointRoute(X, DemiLargeurRoute, 0.12f));
			Normales.Add(FVector::UpVector);
			Normales.Add(FVector::UpVector);
			UV.Add(FVector2D(X / 10.f, 0.f));
			UV.Add(FVector2D(X / 10.f, 1.f));
			if (K > 0)
			{
				const int32 G0 = 2 * (K - 1), D0 = G0 + 1, G1 = 2 * K, D1 = G1 + 1;
				AjouterTriangle(Triangles, Points, G0, G1, D1);
				AjouterTriangle(Triangles, Points, G0, D1, D0);
			}
		}
		Route->CreateMeshSection_LinearColor(0, Points, Triangles, Normales, UV, TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), true);
		Route->SetMaterial(0, Materiau(Bitume));
	}

	// Section 1 : la ligne centrale en pointilles (sans collision)
	{
		TArray<FVector> Points;
		TArray<FVector> Normales;
		TArray<FVector2D> UV;
		TArray<int32> Triangles;

		for (float X = 10.f; X < Fin(); X += 12.f)
		{
			const int32 Base = Points.Num();
			const float X1 = X + 5.f;
			Points.Add(PointRoute(X, -0.15f, 0.14f));
			Points.Add(PointRoute(X, 0.15f, 0.14f));
			Points.Add(PointRoute(X1, -0.15f, 0.14f));
			Points.Add(PointRoute(X1, 0.15f, 0.14f));
			for (int32 N = 0; N < 4; ++N)
			{
				Normales.Add(FVector::UpVector);
				UV.Add(FVector2D::ZeroVector);
			}
			AjouterTriangle(Triangles, Points, Base, Base + 2, Base + 3);
			AjouterTriangle(Triangles, Points, Base, Base + 3, Base + 1);
		}
		Route->CreateMeshSection_LinearColor(1, Points, Triangles, Normales, UV, TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), false);
		Route->SetMaterial(1, Materiau(Ligne));
	}
}

UInstancedStaticMeshComponent* AGenerateurMonde::NouveauDecor(UStaticMesh* Mesh, const FLinearColor& Couleur, bool bCollision)
{
	UInstancedStaticMeshComponent* Decor = NewObject<UInstancedStaticMeshComponent>(this);
	Decor->SetupAttachment(Racine);
	Decor->SetStaticMesh(Mesh);
	Decor->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	Decor->RegisterComponent();
	Decor->SetMaterial(0, Materiau(Couleur));
	return Decor;
}

void AGenerateurMonde::Decorer()
{
	UStaticMesh* Cylindre = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (!Cylindre || !Sphere || !Cone)
	{
		return;
	}

	FRandomStream Hasard(Graine);

	// Tire un point au hasard dans une zone, pas trop pres de la route. Renvoie false si rate.
	auto TirerPoint = [&](int32 Zone, float DistanceMin, float& X, float& Y) -> bool
	{
		X = Hasard.FRandRange(Zone * LongueurZone + 60.f, (Zone + 1) * LongueurZone - 60.f);
		Y = CentreRoute(X) + Hasard.FRandRange(-LargeurVallee + 20.f, LargeurVallee - 20.f);
		return DistanceRoute(X, Y) >= DistanceMin;
	};
	auto Sol = [&](float X, float Y) { return HauteurTerrain(X, Y) * 100.f; };

	float X = 0.f, Y = 0.f;

	// --- Desert : cactus et rochers ocre ---
	UInstancedStaticMeshComponent* Cactus = NouveauDecor(Cylindre, FLinearColor(0.15f, 0.35f, 0.12f), true);
	UInstancedStaticMeshComponent* BrasCactus = NouveauDecor(Cylindre, FLinearColor(0.15f, 0.35f, 0.12f), false);
	UInstancedStaticMeshComponent* RochersDesert = NouveauDecor(Sphere, FLinearColor(0.55f, 0.33f, 0.18f), true);
	for (int32 N = 0; N < 260; ++N)
	{
		if (!TirerPoint(0, 16.f, X, Y)) { continue; }
		const float Haut = Hasard.FRandRange(2.f, 4.5f);
		const FVector Pied(X * 100.f, Y * 100.f, Sol(X, Y));
		Cactus->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, Haut * 50.f), FVector(0.5f, 0.5f, Haut)));
		if (Hasard.FRand() < 0.6f)
		{
			BrasCactus->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(45.f, 0, Haut * 65.f), FVector(0.3f, 0.3f, Haut * 0.35f)));
		}
	}
	for (int32 N = 0; N < 200; ++N)
	{
		if (!TirerPoint(0, 14.f, X, Y)) { continue; }
		const FVector Echelle(Hasard.FRandRange(1.f, 4.f), Hasard.FRandRange(1.f, 4.f), Hasard.FRandRange(0.6f, 2.f));
		RochersDesert->AddInstance(FTransform(FRotator(0, Hasard.FRandRange(0.f, 360.f), 0),
			FVector(X * 100.f, Y * 100.f, Sol(X, Y) + Echelle.Z * 15.f), Echelle));
	}

	// --- Montagnes : gros rochers gris et sapins ---
	UInstancedStaticMeshComponent* RochersMontagne = NouveauDecor(Sphere, FLinearColor(0.42f, 0.41f, 0.40f), true);
	UInstancedStaticMeshComponent* Troncs = NouveauDecor(Cylindre, FLinearColor(0.25f, 0.15f, 0.08f), true);
	UInstancedStaticMeshComponent* Sapins = NouveauDecor(Cone, FLinearColor(0.06f, 0.22f, 0.1f), false);
	for (int32 N = 0; N < 350; ++N)
	{
		if (!TirerPoint(1, 15.f, X, Y)) { continue; }
		const float Taille = Hasard.FRandRange(3.f, 12.f);
		RochersMontagne->AddInstance(FTransform(FRotator(Hasard.FRandRange(0.f, 30.f), Hasard.FRandRange(0.f, 360.f), 0),
			FVector(X * 100.f, Y * 100.f, Sol(X, Y) + Taille * 20.f), FVector(Taille, Taille * 0.8f, Taille * 0.7f)));
	}
	for (int32 N = 0; N < 450; ++N)
	{
		if (!TirerPoint(1, 14.f, X, Y)) { continue; }
		const float Taille = Hasard.FRandRange(3.f, 5.f);
		const FVector Pied(X * 100.f, Y * 100.f, Sol(X, Y));
		Troncs->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 100.f), FVector(0.5f, 0.5f, 2.f)));
		Sapins->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 200.f + Taille * 100.f), FVector(Taille, Taille, Taille * 2.f)));
	}

	// --- Prairie : arbres ronds, buissons et fleurs ---
	UInstancedStaticMeshComponent* TroncsPrairie = NouveauDecor(Cylindre, FLinearColor(0.3f, 0.18f, 0.1f), true);
	UInstancedStaticMeshComponent* Feuillages = NouveauDecor(Sphere, FLinearColor(0.18f, 0.42f, 0.12f), false);
	UInstancedStaticMeshComponent* Buissons = NouveauDecor(Sphere, FLinearColor(0.25f, 0.5f, 0.15f), false);
	UInstancedStaticMeshComponent* Fleurs = NouveauDecor(Sphere, FLinearColor(0.95f, 0.8f, 0.15f), false);
	for (int32 N = 0; N < 320; ++N)
	{
		if (!TirerPoint(2, 15.f, X, Y)) { continue; }
		const float Taille = Hasard.FRandRange(4.f, 7.f);
		const FVector Pied(X * 100.f, Y * 100.f, Sol(X, Y));
		TroncsPrairie->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 150.f), FVector(0.6f, 0.6f, 3.f)));
		Feuillages->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 300.f + Taille * 40.f), FVector(Taille)));
	}
	for (int32 N = 0; N < 500; ++N)
	{
		if (!TirerPoint(2, 11.f, X, Y)) { continue; }
		const float Taille = Hasard.FRandRange(1.f, 2.2f);
		Buissons->AddInstance(FTransform(FRotator::ZeroRotator, FVector(X * 100.f, Y * 100.f, Sol(X, Y) + Taille * 30.f),
			FVector(Taille, Taille, Taille * 0.7f)));
	}
	for (int32 N = 0; N < 900; ++N)
	{
		if (!TirerPoint(2, 10.f, X, Y)) { continue; }
		Fleurs->AddInstance(FTransform(FRotator::ZeroRotator, FVector(X * 100.f, Y * 100.f, Sol(X, Y) + 15.f), FVector(0.3f)));
	}
}

void AGenerateurMonde::PlacerJeu()
{
	UWorld* Monde = GetWorld();
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	auto Jerrican = [&](float X, float Decalage)
	{
		Monde->SpawnActor<AJerrican>(AJerrican::StaticClass(), PointAuSol(X, Decalage, 0.8f), FRotator::ZeroRotator, Parametres);
	};

	auto Portique = [&](float X, const FString& Nom, bool bArrivee, bool bNuit)
	{
		const FTransform Position(OrientationRoute(X), PointRoute(X, 0.f, 0.12f));
		AFinDeZone* Porte = Monde->SpawnActorDeferred<AFinDeZone>(AFinDeZone::StaticClass(), Position, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Porte)
		{
			return;
		}
		Porte->NomZoneSuivante = Nom;
		Porte->bArrivee = bArrivee;
		Porte->Largeur = 2600.f;
		if (bNuit)
		{
			// Le soir tombe (plus doux que la nuit noire, pour garder la prairie lisible)
			Porte->bPasserEnNuit = true;
			Porte->LumiereSoleil = 0.12f;
			Porte->LumiereCiel = 0.3f;
			Porte->DensiteBrouillard = 0.03f;
			Porte->ExpositionNuit = -1.f;
			Porte->DureeTransition = 6.f;
		}
		Porte->FinishSpawning(Position);
	};

	for (int32 Zone = 0; Zone < 3; ++Zone)
	{
		const float Debut = Zone * LongueurZone;

		// Une station au milieu de chaque zone, decalee pour que la pompe soit au bord de la route
		const float XStation = Debut + 0.5f * LongueurZone;
		Monde->SpawnActor<AStationService>(AStationService::StaticClass(), PointRoute(XStation, 2.5f, 0.15f),
			OrientationRoute(XStation), Parametres);

		// Des jerricans : sur la route, ou a l'ecart (il faut faire un detour)
		Jerrican(Debut + 0.22f * LongueurZone, 0.f);
		Jerrican(Debut + 0.35f * LongueurZone, 16.f);
		Jerrican(Debut + 0.70f * LongueurZone, -18.f);
		Jerrican(Debut + 0.85f * LongueurZone, 0.f);
	}

	Portique(LongueurZone, TEXT("Zone 2 : Les montagnes"), false, false);
	Portique(2.f * LongueurZone, TEXT("Zone 3 : La prairie"), false, bSoirZone3);
	Portique(Fin() - 40.f, FString(), true, false);
}

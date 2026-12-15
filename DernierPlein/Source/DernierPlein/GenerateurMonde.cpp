#include "GenerateurMonde.h"

#include "FinDeZone.h"
#include "Jerrican.h"
#include "PartieSubsystem.h"
#include "StationService.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UObjectIterator.h"

namespace
{
	// Tout est en metres
	constexpr float TailleZone = 1600.f;       // chaque zone est un carre de 1,6 km
	constexpr float MondeMinX = -300.f, MondeMaxX = 5100.f;
	constexpr float MondeMinY = -300.f, MondeMaxY = 3500.f;
	constexpr float Transition = 150.f;        // melange entre deux zones
	constexpr float PasGrille = 15.f;          // precision du terrain
	constexpr float PasRoute = 4.f;            // precision des routes
	constexpr float DemiLargeurRoute = 6.f;    // routes de 12 m
	constexpr float BordRoute = 9.f;           // terrain aplati jusqu'ici
	constexpr float CaseGrille = 100.f;        // rangement des points de route
	constexpr float RayonCarrefour = 16.f;

	// Lac
	constexpr float LacX = 3900.f, LacY = 2850.f, LacRX = 380.f, LacRY = 230.f;

	const TCHAR* NomsZones[6] = {
		TEXT("Les montagnes"), TEXT("La foret"), TEXT("La ville"),
		TEXT("Le desert"), TEXT("La prairie"), TEXT("Le lac") };

	const FLinearColor CouleursSol[6] = {
		FLinearColor(0.33f, 0.31f, 0.30f),  // montagnes : roche
		FLinearColor(0.10f, 0.22f, 0.07f),  // foret : sous-bois
		FLinearColor(0.38f, 0.38f, 0.36f),  // ville : beton
		FLinearColor(0.76f, 0.58f, 0.32f),  // desert : sable
		FLinearColor(0.22f, 0.45f, 0.13f),  // prairie : herbe
		FLinearColor(0.42f, 0.47f, 0.28f) };// lac : berges

	const FLinearColor Bitume(0.05f, 0.05f, 0.055f);
	const FLinearColor CouleurLigne(0.9f, 0.85f, 0.6f);

	int64 Cle(int32 CX, int32 CY)
	{
		return (static_cast<int64>(CX) << 32) ^ static_cast<int64>(static_cast<uint32>(CY));
	}

	FVector2D CatmullRom(const FVector2D& P0, const FVector2D& P1, const FVector2D& P2, const FVector2D& P3, double T)
	{
		const double T2 = T * T, T3 = T2 * T;
		const FVector2D A = P1 * 2.0;
		const FVector2D B = (P2 - P0) * T;
		const FVector2D C = (P0 * 2.0 - P1 * 5.0 + P2 * 4.0 - P3) * T2;
		const FVector2D D = (P1 * 3.0 - P0 - P2 * 3.0 + P3) * T3;
		return (A + B + C + D) * 0.5;
	}

	float Lisse(float A, float B, float X)
	{
		return FMath::SmoothStep(A, B, X);
	}
}

AGenerateurMonde::AGenerateurMonde()
{
	PrimaryActorTick.bCanEverTick = true;

	Racine = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	RootComponent = Racine;

	Terrain = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Terrain"));
	Terrain->SetupAttachment(Racine);
	Terrain->bUseAsyncCooking = false; // collision prete tout de suite

	Routes = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Routes"));
	Routes->SetupAttachment(Racine);
	Routes->bUseAsyncCooking = false;
}

// =============================================================================================
// Forme du monde
// =============================================================================================

int32 AGenerateurMonde::ZoneEn(float X, float Y) const
{
	const int32 Colonne = FMath::Clamp(FMath::FloorToInt(X / TailleZone), 0, 2);
	const int32 Ligne = FMath::Clamp(FMath::FloorToInt(Y / TailleZone), 0, 1);
	return Ligne * 3 + Colonne;
}

void AGenerateurMonde::PoidsZones(float X, float Y, float Poids[6]) const
{
	float Total = 0.f;
	for (int32 Z = 0; Z < 6; ++Z)
	{
		const int32 Colonne = Z % 3;
		const int32 Ligne = Z / 3;
		float PX = 1.f, PY = 1.f;
		if (Colonne > 0) { PX *= Lisse(-Transition, Transition, X - Colonne * TailleZone); }
		if (Colonne < 2) { PX *= Lisse(-Transition, Transition, (Colonne + 1) * TailleZone - X); }
		if (Ligne > 0) { PY *= Lisse(-Transition, Transition, Y - Ligne * TailleZone); }
		if (Ligne < 1) { PY *= Lisse(-Transition, Transition, (Ligne + 1) * TailleZone - Y); }
		Poids[Z] = PX * PY;
		Total += Poids[Z];
	}
	for (int32 Z = 0; Z < 6; ++Z)
	{
		Poids[Z] = Total > 0.f ? Poids[Z] / Total : (Z == 3 ? 1.f : 0.f);
	}
}

float AGenerateurMonde::HauteurBase(float X, float Y) const
{
	// Altitude "de fond" de chaque zone : c'est elle que suivent les routes (pentes douces)
	float Poids[6];
	PoidsZones(X, Y, Poids);
	const float Altitudes[6] = {
		25.f + 18.f * FMath::Sin(X / 240.f) * FMath::Cos(Y / 300.f),   // montagnes : cols
		8.f + 3.f * FMath::Sin(X / 200.f + 1.f) * FMath::Sin(Y / 170.f), // foret
		2.f,                                                            // ville
		2.f * FMath::Sin(X / 300.f),                                    // desert
		4.f + 3.f * FMath::Sin(X / 260.f) * FMath::Cos(Y / 230.f),       // prairie
		0.f };                                                          // lac
	float Hauteur = 0.f;
	for (int32 Z = 0; Z < 6; ++Z)
	{
		Hauteur += Poids[Z] * Altitudes[Z];
	}
	return Hauteur;
}

float AGenerateurMonde::ProfondeurLac(float X, float Y) const
{
	const float E = FMath::Square((X - LacX) / LacRX) + FMath::Square((Y - LacY) / LacRY);
	return 4.f * (1.f - Lisse(0.5f, 1.f, E));
}

int32 AGenerateurMonde::PointLePlusProche(float X, float Y, float& Distance) const
{
	const int32 CX = FMath::FloorToInt(X / CaseGrille);
	const int32 CY = FMath::FloorToInt(Y / CaseGrille);
	int32 Meilleur = -1;
	float MeilleureDistance2 = TNumericLimits<float>::Max();
	for (int32 I = -1; I <= 1; ++I)
	{
		for (int32 J = -1; J <= 1; ++J)
		{
			const TArray<int32>* Case = Grille.Find(Cle(CX + I, CY + J));
			if (!Case)
			{
				continue;
			}
			for (const int32 Index : *Case)
			{
				const FVector2D& P = Points[Index].Position;
				const float D2 = FMath::Square(static_cast<float>(P.X) - X) + FMath::Square(static_cast<float>(P.Y) - Y);
				if (D2 < MeilleureDistance2)
				{
					MeilleureDistance2 = D2;
					Meilleur = Index;
				}
			}
		}
	}
	Distance = Meilleur >= 0 ? FMath::Sqrt(MeilleureDistance2) : 1000.f;
	return Meilleur;
}

float AGenerateurMonde::HauteurTerrain(float X, float Y) const
{
	// Murs aux bords du monde
	const float VersBord = FMath::Min(FMath::Min(X - MondeMinX, MondeMaxX - X), FMath::Min(Y - MondeMinY, MondeMaxY - Y));
	const float Mur = 60.f * (1.f - Lisse(0.f, 200.f, VersBord));

	float Distance = 1000.f;
	const int32 Proche = PointLePlusProche(X, Y, Distance);
	if (Proche >= 0 && Distance < BordRoute)
	{
		return Points[Proche].Hauteur - 0.05f + Mur;
	}

	// Relief propre a chaque zone, qui grandit en s'eloignant des routes
	const float Doux = Lisse(BordRoute + 3.f, 90.f, Distance);
	const float Raide = Lisse(BordRoute + 3.f, 60.f, Distance);
	const float Reliefs[6] = {
		Raide * (20.f + 80.f * (0.5f + 0.5f * FMath::Sin(X / 160.f + Y / 95.f)) * (0.5f + 0.5f * FMath::Sin(Y / 120.f - X / 230.f))),
		Doux * (4.f + 4.f * FMath::Sin(X / 50.f) * FMath::Sin(Y / 45.f)),
		0.f,
		Doux * 7.f * (0.5f + 0.5f * FMath::Sin(X / 38.f + Y / 61.f)) * (0.5f + 0.5f * FMath::Cos(Y / 47.f - X / 90.f)),
		Doux * (5.f + 5.f * FMath::Sin(X / 75.f) * FMath::Sin(Y / 63.f)),
		Doux * 2.f };

	float Poids[6];
	PoidsZones(X, Y, Poids);
	float Relief = 0.f;
	for (int32 Z = 0; Z < 6; ++Z)
	{
		Relief += Poids[Z] * Reliefs[Z];
	}
	return HauteurBase(X, Y) + Relief - ProfondeurLac(X, Y) + Mur - 0.05f;
}

FVector AGenerateurMonde::PointSurRoute(int32 Route, float Fraction, float Decalage, float AuDessus) const
{
	const FRouteMonde& R = Reseau[Route];
	const int32 Index = R.PremierPoint + FMath::Clamp(FMath::RoundToInt(Fraction * (R.NbPoints - 1)), 0, R.NbPoints - 1);
	const FPointRoute& P = Points[Index];
	const FVector2D Droite(-P.Direction.Y, P.Direction.X);
	const FVector2D Position = P.Position + Droite * Decalage;
	if (FMath::Abs(Decalage) <= DemiLargeurRoute)
	{
		return VersMonde(Position, P.Hauteur + 0.12f + AuDessus);
	}
	return VersMonde(Position, HauteurTerrain(static_cast<float>(Position.X), static_cast<float>(Position.Y)) + AuDessus);
}

FRotator AGenerateurMonde::OrientationSurRoute(int32 Route, float Fraction) const
{
	const FRouteMonde& R = Reseau[Route];
	const int32 Index = R.PremierPoint + FMath::Clamp(FMath::RoundToInt(Fraction * (R.NbPoints - 1)), 0, R.NbPoints - 1);
	const FVector2D& D = Points[Index].Direction;
	return FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.f);
}

// =============================================================================================
// Reseau de routes
// =============================================================================================

void AGenerateurMonde::DefinirReseau()
{
	// Carrefours (en m). Voir le schema : desert en bas a gauche, ville en haut a droite.
	Carrefours = {
		FVector2D(480.f, 2360.f),   // 0 : depart (desert)
		FVector2D(1200.f, 2020.f),  // 1 : carrefour du desert
		FVector2D(2440.f, 1010.f),  // 2 : carrefour de la foret
		FVector2D(4240.f, 1010.f),  // 3 : arrivee (ville)
		FVector2D(2440.f, 2190.f),  // 4 : carrefour de la prairie
		FVector2D(4080.f, 2190.f) };// 5 : carrefour du lac
	Depart = 0;
	Arrivee = 3;

	auto Ajouter = [this](int32 A, int32 B, TArray<FVector2D> Passages, const TCHAR* NomA, const TCHAR* NomB,
		TArray<float> Stations, TArray<FVector2D> Jerricans)
	{
		FRouteMonde R;
		R.Debut = A;
		R.Fin = B;
		R.Passages = MoveTemp(Passages);
		R.NomDepuisDebut = NomA;
		R.NomDepuisFin = NomB;
		R.Stations = MoveTemp(Stations);
		R.Jerricans = MoveTemp(Jerricans);
		Reseau.Add(R);
	};

	// Jerricans : (position 0..1 le long de la route, decalage lateral en m ; 0 = sur la route)
	Ajouter(0, 1, { FVector2D(850.f, 2250.f) }, TEXT("Desert"), TEXT("Depart"),
		{}, { FVector2D(0.5f, 0.f) });
	Ajouter(1, 2, { FVector2D(1000.f, 1650.f), FVector2D(850.f, 1300.f), FVector2D(1100.f, 1000.f), FVector2D(1600.f, 950.f), FVector2D(2000.f, 1100.f) },
		TEXT("Montagnes"), TEXT("Montagnes"), { 0.45f }, { FVector2D(0.2f, 0.f), FVector2D(0.7f, -14.f), FVector2D(0.85f, 0.f) });
	Ajouter(1, 4, { FVector2D(1500.f, 2300.f), FVector2D(1900.f, 2050.f), FVector2D(2200.f, 2350.f) },
		TEXT("Prairie"), TEXT("Desert"), { 0.5f }, { FVector2D(0.25f, 12.f), FVector2D(0.8f, 0.f) });
	Ajouter(4, 2, { FVector2D(2350.f, 1850.f), FVector2D(2550.f, 1500.f) },
		TEXT("Foret"), TEXT("Prairie"), {}, { FVector2D(0.3f, -20.f), FVector2D(0.55f, 18.f), FVector2D(0.8f, -16.f) });
	Ajouter(2, 3, { FVector2D(2800.f, 800.f), FVector2D(3200.f, 1100.f), FVector2D(3600.f, 850.f), FVector2D(3900.f, 1050.f) },
		TEXT("Ville"), TEXT("Foret"), { 0.4f }, { FVector2D(0.15f, 0.f), FVector2D(0.7f, 0.f) });
	Ajouter(4, 5, { FVector2D(2900.f, 2400.f), FVector2D(3400.f, 2600.f), FVector2D(3700.f, 2350.f) },
		TEXT("Lac"), TEXT("Prairie"), { 0.5f }, { FVector2D(0.3f, 0.f) });
	Ajouter(5, 3, { FVector2D(4400.f, 1900.f), FVector2D(4300.f, 1500.f) },
		TEXT("Ville"), TEXT("Lac"), { 0.5f }, {});
}

void AGenerateurMonde::TracerRoutes()
{
	Points.Reset();
	for (int32 RouteIndex = 0; RouteIndex < Reseau.Num(); ++RouteIndex)
	{
		FRouteMonde& R = Reseau[RouteIndex];
		TArray<FVector2D> Controle;
		Controle.Add(Carrefours[R.Debut]);
		Controle.Append(R.Passages);
		Controle.Add(Carrefours[R.Fin]);

		TArray<FVector2D> Positions;
		const int32 Dernier = Controle.Num() - 1;
		for (int32 S = 0; S < Dernier; ++S)
		{
			const FVector2D& P0 = Controle[FMath::Max(S - 1, 0)];
			const FVector2D& P1 = Controle[S];
			const FVector2D& P2 = Controle[S + 1];
			const FVector2D& P3 = Controle[FMath::Min(S + 2, Dernier)];
			const int32 Pas = FMath::Max(2, FMath::CeilToInt(static_cast<float>(FVector2D::Distance(P1, P2)) / PasRoute));
			for (int32 K = 0; K < Pas; ++K)
			{
				Positions.Add(CatmullRom(P0, P1, P2, P3, static_cast<double>(K) / Pas));
			}
		}
		Positions.Add(Controle[Dernier]);

		R.PremierPoint = Points.Num();
		R.NbPoints = Positions.Num();
		float Distance = 0.f;
		for (int32 K = 0; K < Positions.Num(); ++K)
		{
			if (K > 0)
			{
				Distance += static_cast<float>(FVector2D::Distance(Positions[K - 1], Positions[K]));
			}
			const FVector2D Avant = Positions[FMath::Min(K + 1, Positions.Num() - 1)];
			const FVector2D Arriere = Positions[FMath::Max(K - 1, 0)];

			FPointRoute P;
			P.Position = Positions[K];
			P.Direction = (Avant - Arriere).GetSafeNormal();
			P.Hauteur = HauteurBase(static_cast<float>(P.Position.X), static_cast<float>(P.Position.Y));
			P.Distance = Distance;
			P.Route = RouteIndex;
			Points.Add(P);
		}
		R.Longueur = Distance;
	}

	// Rangement par cases pour retrouver vite la route la plus proche
	Grille.Reset();
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const FVector2D& P = Points[Index].Position;
		Grille.FindOrAdd(Cle(FMath::FloorToInt(static_cast<float>(P.X) / CaseGrille), FMath::FloorToInt(static_cast<float>(P.Y) / CaseGrille))).Add(Index);
	}
}

// =============================================================================================
// Construction
// =============================================================================================

void AGenerateurMonde::BeginPlay()
{
	Super::BeginPlay();

	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	MateriauBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	CacherSolParDefaut();
	DefinirReseau();
	TracerRoutes();
	ConstruireTerrain();
	ConstruireRoutes();
	ConstruireEau();
	Decorer();
	PlacerPanneaux();
	PlacerJeu();
	RendreRealiste();
	PreparerAmbiance();
}

void AGenerateurMonde::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APawn* Voiture = UGameplayStatics::GetPlayerPawn(this, 0);
	UPartieSubsystem* Partie = GetWorld()->GetSubsystem<UPartieSubsystem>();
	if (!Voiture || !Partie)
	{
		return;
	}

	// Au premier passage : la voiture est posee au depart, dans le desert
	if (!bVoiturePlacee)
	{
		const float Fraction = 12.f / FMath::Max(Reseau[0].Longueur, 1.f);
		const FTransform PointDepart(OrientationSurRoute(0, Fraction), PointSurRoute(0, Fraction, 0.f, 1.2f));
		const FVector2D& D = Carrefours[Depart];
		ZoneJoueur = ZoneEn(static_cast<float>(D.X), static_cast<float>(D.Y));
		Partie->DefinirDepart(NomsZones[ZoneJoueur], PointDepart);
		bVoiturePlacee = true;
		return;
	}

	// Changement de zone : bandeau + nouveau point de respawn sur la route la plus proche
	const FVector Position = Voiture->GetActorLocation() / 100.f;
	const float X = static_cast<float>(Position.X);
	const float Y = static_cast<float>(Position.Y);
	const int32 Zone = ZoneEn(X, Y);
	if (Zone != ZoneJoueur)
	{
		ZoneJoueur = Zone;
		float Distance = 0.f;
		const int32 Proche = PointLePlusProche(X, Y, Distance);
		FTransform Respawn = Voiture->GetActorTransform();
		Respawn.AddToTranslation(FVector(0.f, 0.f, 120.f));
		if (Proche >= 0 && Distance < 60.f)
		{
			const FPointRoute& P = Points[Proche];
			FVector2D Sens = P.Direction;
			const FVector Avant = Voiture->GetActorForwardVector();
			if (Sens.X * Avant.X + Sens.Y * Avant.Y < 0.f)
			{
				Sens = -Sens;
			}
			Respawn = FTransform(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Sens.Y, Sens.X)), 0.f),
				VersMonde(P.Position, P.Hauteur + 1.2f));
		}
		Partie->ZoneAtteinte(NomsZones[Zone], Respawn);
	}

	// La foret est plongee dans la nuit
	MettreAJourAmbiance(DeltaSeconds, ZoneJoueur == 1);
}

void AGenerateurMonde::CacherSolParDefaut()
{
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

void AGenerateurMonde::AjouterTriangle(TArray<int32>& Triangles, const TArray<FVector>& Sommets, int32 A, int32 B, int32 C) const
{
	// Chaque triangle est oriente pour etre visible d'en haut
	// (convention du moteur : face visible quand ce produit vectoriel pointe vers le bas)
	const FVector Normale = FVector::CrossProduct(Sommets[B] - Sommets[A], Sommets[C] - Sommets[A]);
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
	// Hauteurs de toute la grille, calculees une seule fois
	const int32 NbX = FMath::CeilToInt((MondeMaxX - MondeMinX) / PasGrille) + 1;
	const int32 NbY = FMath::CeilToInt((MondeMaxY - MondeMinY) / PasGrille) + 1;
	TArray<float> Hauteurs;
	Hauteurs.SetNumUninitialized(NbX * NbY);
	for (int32 I = 0; I < NbX; ++I)
	{
		for (int32 J = 0; J < NbY; ++J)
		{
			Hauteurs[I * NbY + J] = HauteurTerrain(MondeMinX + I * PasGrille, MondeMinY + J * PasGrille);
		}
	}
	auto H = [&](int32 I, int32 J) { return Hauteurs[FMath::Clamp(I, 0, NbX - 1) * NbY + FMath::Clamp(J, 0, NbY - 1)]; };

	// Une section par zone (couleur differente), les sections partagent leurs bords
	const float BordsX[4] = { MondeMinX, TailleZone, 2.f * TailleZone, MondeMaxX };
	const float BordsY[3] = { MondeMinY, TailleZone, MondeMaxY };
	for (int32 Zone = 0; Zone < 6; ++Zone)
	{
		const int32 Colonne = Zone % 3;
		const int32 Ligne = Zone / 3;
		const int32 I0 = FMath::FloorToInt((BordsX[Colonne] - MondeMinX) / PasGrille);
		const int32 I1 = FMath::Min(NbX - 1, FMath::CeilToInt((BordsX[Colonne + 1] - MondeMinX) / PasGrille));
		const int32 J0 = FMath::FloorToInt((BordsY[Ligne] - MondeMinY) / PasGrille);
		const int32 J1 = FMath::Min(NbY - 1, FMath::CeilToInt((BordsY[Ligne + 1] - MondeMinY) / PasGrille));
		const int32 LX = I1 - I0 + 1;
		const int32 LY = J1 - J0 + 1;

		TArray<FVector> Sommets;
		TArray<FVector> Normales;
		TArray<FVector2D> UV;
		TArray<int32> Triangles;
		Sommets.Reserve(LX * LY);
		Normales.Reserve(LX * LY);
		UV.Reserve(LX * LY);

		for (int32 I = I0; I <= I1; ++I)
		{
			for (int32 J = J0; J <= J1; ++J)
			{
				const float X = MondeMinX + I * PasGrille;
				const float Y = MondeMinY + J * PasGrille;
				Sommets.Add(FVector(X, Y, H(I, J)) * 100.f);
				const float DX = (H(I + 1, J) - H(I - 1, J)) / (2.f * PasGrille);
				const float DY = (H(I, J + 1) - H(I, J - 1)) / (2.f * PasGrille);
				Normales.Add(FVector(-DX, -DY, 1.f).GetSafeNormal());
				UV.Add(FVector2D(X / 20.f, Y / 20.f));
			}
		}
		for (int32 I = 0; I < LX - 1; ++I)
		{
			for (int32 J = 0; J < LY - 1; ++J)
			{
				const int32 V00 = I * LY + J;
				const int32 V10 = (I + 1) * LY + J;
				const int32 V01 = I * LY + J + 1;
				const int32 V11 = (I + 1) * LY + J + 1;
				AjouterTriangle(Triangles, Sommets, V00, V10, V11);
				AjouterTriangle(Triangles, Sommets, V00, V11, V01);
			}
		}
		Terrain->CreateMeshSection_LinearColor(Zone, Sommets, Triangles, Normales, UV, TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), true);
		Terrain->SetMaterial(Zone, Materiau(CouleursSol[Zone]));
	}
}

void AGenerateurMonde::ConstruireRoutes()
{
	int32 Section = 0;

	// Le bitume de chaque route (avec collision)
	for (int32 RouteIndex = 0; RouteIndex < Reseau.Num(); ++RouteIndex)
	{
		const FRouteMonde& R = Reseau[RouteIndex];
		TArray<FVector> Sommets;
		TArray<FVector> Normales;
		TArray<FVector2D> UV;
		TArray<int32> Triangles;
		const float Surelevation = 0.12f + 0.003f * RouteIndex; // evite le scintillement aux croisements

		for (int32 K = 0; K < R.NbPoints; ++K)
		{
			const FPointRoute& P = Points[R.PremierPoint + K];
			const FVector2D Droite(-P.Direction.Y, P.Direction.X);
			Sommets.Add(VersMonde(P.Position - Droite * DemiLargeurRoute, P.Hauteur + Surelevation));
			Sommets.Add(VersMonde(P.Position + Droite * DemiLargeurRoute, P.Hauteur + Surelevation));
			Normales.Add(FVector::UpVector);
			Normales.Add(FVector::UpVector);
			UV.Add(FVector2D(P.Distance / 10.f, 0.f));
			UV.Add(FVector2D(P.Distance / 10.f, 1.f));
			if (K > 0)
			{
				const int32 G0 = 2 * (K - 1), D0 = G0 + 1, G1 = 2 * K, D1 = G1 + 1;
				AjouterTriangle(Triangles, Sommets, G0, G1, D1);
				AjouterTriangle(Triangles, Sommets, G0, D1, D0);
			}
		}
		Routes->CreateMeshSection_LinearColor(Section, Sommets, Triangles, Normales, UV, TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), true);
		Routes->SetMaterial(Section, Materiau(Bitume));
		++Section;
	}

	// Les carrefours : un disque de bitume qui recouvre les jonctions
	{
		TArray<FVector> Sommets;
		TArray<FVector> Normales;
		TArray<FVector2D> UV;
		TArray<int32> Triangles;
		for (int32 C = 0; C < Carrefours.Num(); ++C)
		{
			if (C == Depart)
			{
				continue;
			}
			const FVector2D& Centre = Carrefours[C];
			const float Hauteur = HauteurBase(static_cast<float>(Centre.X), static_cast<float>(Centre.Y)) + 0.15f;
			const int32 Base = Sommets.Num();
			Sommets.Add(VersMonde(Centre, Hauteur));
			Normales.Add(FVector::UpVector);
			UV.Add(FVector2D::ZeroVector);
			constexpr int32 Segments = 32;
			for (int32 S = 0; S < Segments; ++S)
			{
				const float Angle = 6.2831853f * S / Segments;
				Sommets.Add(VersMonde(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * RayonCarrefour, Hauteur));
				Normales.Add(FVector::UpVector);
				UV.Add(FVector2D::ZeroVector);
			}
			for (int32 S = 0; S < Segments; ++S)
			{
				AjouterTriangle(Triangles, Sommets, Base, Base + 1 + S, Base + 1 + (S + 1) % Segments);
			}
		}
		Routes->CreateMeshSection_LinearColor(Section, Sommets, Triangles, Normales, UV, TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), true);
		Routes->SetMaterial(Section, Materiau(Bitume));
		++Section;
	}

	// Les lignes centrales en pointilles (sans collision)
	{
		TArray<FVector> Sommets;
		TArray<FVector> Normales;
		TArray<FVector2D> UV;
		TArray<int32> Triangles;
		for (int32 RouteIndex = 0; RouteIndex < Reseau.Num(); ++RouteIndex)
		{
			const FRouteMonde& R = Reseau[RouteIndex];
			for (float D = RayonCarrefour + 4.f; D < R.Longueur - RayonCarrefour - 9.f; D += 12.f)
			{
				const FVector A1 = PointSurRoute(RouteIndex, D / R.Longueur, -0.15f, 0.03f);
				const FVector A2 = PointSurRoute(RouteIndex, D / R.Longueur, 0.15f, 0.03f);
				const FVector B1 = PointSurRoute(RouteIndex, (D + 5.f) / R.Longueur, -0.15f, 0.03f);
				const FVector B2 = PointSurRoute(RouteIndex, (D + 5.f) / R.Longueur, 0.15f, 0.03f);
				const int32 Base = Sommets.Num();
				Sommets.Append({ A1, A2, B1, B2 });
				for (int32 N = 0; N < 4; ++N)
				{
					Normales.Add(FVector::UpVector);
					UV.Add(FVector2D::ZeroVector);
				}
				AjouterTriangle(Triangles, Sommets, Base, Base + 2, Base + 3);
				AjouterTriangle(Triangles, Sommets, Base, Base + 3, Base + 1);
			}
		}
		Routes->CreateMeshSection_LinearColor(Section, Sommets, Triangles, Normales, UV, TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), false);
		Routes->SetMaterial(Section, Materiau(CouleurLigne));
	}
}

void AGenerateurMonde::ConstruireEau()
{
	UStaticMesh* Plan = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (!Plan)
	{
		return;
	}
	UStaticMeshComponent* Eau = NewObject<UStaticMeshComponent>(this);
	Eau->SetupAttachment(Racine);
	Eau->SetStaticMesh(Plan);
	Eau->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Eau->RegisterComponent();
	// Le plan du moteur fait 1 m : on l'etire a la taille du lac
	Eau->SetWorldLocation(FVector(LacX, LacY, -1.f) * 100.f);
	Eau->SetWorldScale3D(FVector(2.f * LacRX, 2.f * LacRY, 1.f));
	Eau->SetMaterial(0, Materiau(FLinearColor(0.04f, 0.2f, 0.4f)));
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
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cylindre || !Sphere || !Cone || !Cube)
	{
		return;
	}

	FRandomStream Hasard(Graine);

	// Tire un point au hasard dans une zone, loin des routes et hors de l'eau
	auto Tirer = [&](int32 Zone, float DistanceMin, float& X, float& Y) -> bool
	{
		const int32 Colonne = Zone % 3;
		const int32 Ligne = Zone / 3;
		X = Hasard.FRandRange(Colonne * TailleZone + 30.f, (Colonne + 1) * TailleZone - 30.f);
		Y = Hasard.FRandRange(Ligne * TailleZone + 30.f, (Ligne + 1) * TailleZone - 30.f);
		float Distance = 0.f;
		PointLePlusProche(X, Y, Distance);
		return Distance >= DistanceMin && ProfondeurLac(X, Y) < 0.2f;
	};
	auto Sol = [&](float X, float Y) { return FVector(X * 100.f, Y * 100.f, HauteurTerrain(X, Y) * 100.f); };

	// Arbres : tronc + feuillage (cone = sapin, sphere = feuillu)
	auto Arbre = [&](UInstancedStaticMeshComponent* Troncs, UInstancedStaticMeshComponent* Feuilles, bool bSapin, const FVector& Pied, float Taille)
	{
		Troncs->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 150.f), FVector(0.5f, 0.5f, 3.f)));
		if (bSapin)
		{
			Feuilles->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 200.f + Taille * 100.f), FVector(Taille, Taille, Taille * 2.f)));
		}
		else
		{
			Feuilles->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 300.f + Taille * 40.f), FVector(Taille)));
		}
	};

	float X = 0.f, Y = 0.f;
	UInstancedStaticMeshComponent* Troncs = NouveauDecor(Cylindre, FLinearColor(0.25f, 0.15f, 0.08f), true);
	UInstancedStaticMeshComponent* Sapins = NouveauDecor(Cone, FLinearColor(0.05f, 0.2f, 0.09f), false);
	UInstancedStaticMeshComponent* Feuillus = NouveauDecor(Sphere, FLinearColor(0.18f, 0.42f, 0.12f), false);

	// --- Desert (3) : cactus et rochers ocre ---
	UInstancedStaticMeshComponent* Cactus = NouveauDecor(Cylindre, FLinearColor(0.15f, 0.35f, 0.12f), true);
	UInstancedStaticMeshComponent* RochersOcre = NouveauDecor(Sphere, FLinearColor(0.55f, 0.33f, 0.18f), true);
	for (int32 N = 0; N < 400; ++N)
	{
		if (!Tirer(3, 15.f, X, Y)) { continue; }
		const float Haut = Hasard.FRandRange(2.f, 4.5f);
		const FVector Pied = Sol(X, Y);
		Cactus->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, Haut * 50.f), FVector(0.5f, 0.5f, Haut)));
		if (Hasard.FRand() < 0.6f)
		{
			Cactus->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(45.f, 0, Haut * 65.f), FVector(0.3f, 0.3f, Haut * 0.35f)));
		}
	}
	for (int32 N = 0; N < 300; ++N)
	{
		if (!Tirer(3, 14.f, X, Y)) { continue; }
		const FVector Echelle(Hasard.FRandRange(1.f, 4.f), Hasard.FRandRange(1.f, 4.f), Hasard.FRandRange(0.6f, 2.f));
		RochersOcre->AddInstance(FTransform(FRotator(0, Hasard.FRandRange(0.f, 360.f), 0), Sol(X, Y) + FVector(0, 0, Echelle.Z * 15.f), Echelle));
	}

	// --- Montagnes (0) : gros rochers et sapins ---
	UInstancedStaticMeshComponent* Rochers = NouveauDecor(Sphere, FLinearColor(0.42f, 0.41f, 0.40f), true);
	for (int32 N = 0; N < 500; ++N)
	{
		if (!Tirer(0, 15.f, X, Y)) { continue; }
		const float Taille = Hasard.FRandRange(3.f, 12.f);
		Rochers->AddInstance(FTransform(FRotator(Hasard.FRandRange(0.f, 30.f), Hasard.FRandRange(0.f, 360.f), 0),
			Sol(X, Y) + FVector(0, 0, Taille * 20.f), FVector(Taille, Taille * 0.8f, Taille * 0.7f)));
	}
	for (int32 N = 0; N < 700; ++N)
	{
		if (!Tirer(0, 13.f, X, Y)) { continue; }
		Arbre(Troncs, Sapins, true, Sol(X, Y), Hasard.FRandRange(3.f, 5.f));
	}

	// --- Foret (1) : tres dense, sapins et feuillus ---
	for (int32 N = 0; N < 2400; ++N)
	{
		if (!Tirer(1, 11.f, X, Y)) { continue; }
		const bool bSapin = Hasard.FRand() < 0.6f;
		Arbre(Troncs, bSapin ? Sapins : Feuillus, bSapin, Sol(X, Y), Hasard.FRandRange(3.5f, 6.f));
	}

	// --- Prairie (4) : arbres isoles, buissons, fleurs ---
	UInstancedStaticMeshComponent* Buissons = NouveauDecor(Sphere, FLinearColor(0.25f, 0.5f, 0.15f), false);
	UInstancedStaticMeshComponent* Fleurs = NouveauDecor(Sphere, FLinearColor(0.95f, 0.8f, 0.15f), false);
	for (int32 N = 0; N < 350; ++N)
	{
		if (!Tirer(4, 15.f, X, Y)) { continue; }
		Arbre(Troncs, Feuillus, false, Sol(X, Y), Hasard.FRandRange(4.f, 7.f));
	}
	for (int32 N = 0; N < 700; ++N)
	{
		if (!Tirer(4, 10.f, X, Y)) { continue; }
		const float Taille = Hasard.FRandRange(1.f, 2.2f);
		Buissons->AddInstance(FTransform(FRotator::ZeroRotator, Sol(X, Y) + FVector(0, 0, Taille * 30.f), FVector(Taille, Taille, Taille * 0.7f)));
	}
	for (int32 N = 0; N < 1500; ++N)
	{
		if (!Tirer(4, 9.f, X, Y)) { continue; }
		Fleurs->AddInstance(FTransform(FRotator::ZeroRotator, Sol(X, Y) + FVector(0, 0, 15.f), FVector(0.3f)));
	}

	// --- Lac (5) : arbres et rochers sur les berges ---
	for (int32 N = 0; N < 250; ++N)
	{
		if (!Tirer(5, 14.f, X, Y)) { continue; }
		Arbre(Troncs, Feuillus, false, Sol(X, Y), Hasard.FRandRange(3.5f, 6.f));
	}
	for (int32 N = 0; N < 200; ++N)
	{
		if (!Tirer(5, 14.f, X, Y)) { continue; }
		const float Taille = Hasard.FRandRange(1.f, 3.f);
		Rochers->AddInstance(FTransform(FRotator::ZeroRotator, Sol(X, Y) + FVector(0, 0, Taille * 20.f), FVector(Taille, Taille, Taille * 0.6f)));
	}

	// --- Ville (2) : immeubles en blocs, rangees le long d'une grille ---
	UInstancedStaticMeshComponent* Immeubles[3] = {
		NouveauDecor(Cube, FLinearColor(0.55f, 0.55f, 0.58f), true),
		NouveauDecor(Cube, FLinearColor(0.7f, 0.62f, 0.5f), true),
		NouveauDecor(Cube, FLinearColor(0.5f, 0.25f, 0.2f), true) };
	const FVector2D& PlaceArrivee = Carrefours[Arrivee];
	for (float GX = 2.f * TailleZone + 50.f; GX < 3.f * TailleZone - 50.f; GX += 60.f)
	{
		for (float GY = 50.f; GY < TailleZone - 50.f; GY += 60.f)
		{
			if (Hasard.FRand() < 0.2f) { continue; } // quelques places vides
			const float Largeur = Hasard.FRandRange(18.f, 40.f);
			const float Profondeur = Hasard.FRandRange(18.f, 40.f);
			const float Haut = Hasard.FRandRange(8.f, 60.f);
			const float BX = GX + Hasard.FRandRange(-6.f, 6.f);
			const float BY = GY + Hasard.FRandRange(-6.f, 6.f);
			float Distance = 0.f;
			PointLePlusProche(BX, BY, Distance);
			const float Marge = 12.f + 0.75f * FMath::Max(Largeur, Profondeur);
			if (Distance < Marge || FVector2D::Distance(FVector2D(BX, BY), PlaceArrivee) < 70.f)
			{
				continue;
			}
			Immeubles[Hasard.RandRange(0, 2)]->AddInstance(FTransform(FRotator::ZeroRotator,
				Sol(BX, BY) + FVector(0, 0, Haut * 50.f - 50.f), FVector(Largeur, Profondeur, Haut)));
		}
	}
}

void AGenerateurMonde::PlacerPanneaux()
{
	UStaticMesh* Cylindre = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cylindre || !Cube)
	{
		return;
	}
	UInstancedStaticMeshComponent* Poteaux = NouveauDecor(Cylindre, FLinearColor(0.6f, 0.6f, 0.6f), true);
	UInstancedStaticMeshComponent* Panneaux = NouveauDecor(Cube, FLinearColor(0.03f, 0.3f, 0.12f), true);

	// Distance la plus courte de chaque carrefour jusqu'a l'arrivee (Dijkstra)
	TArray<float> VersArrivee;
	VersArrivee.Init(TNumericLimits<float>::Max(), Carrefours.Num());
	VersArrivee[Arrivee] = 0.f;
	TArray<bool> Fait;
	Fait.Init(false, Carrefours.Num());
	for (int32 Tour = 0; Tour < Carrefours.Num(); ++Tour)
	{
		int32 C = -1;
		for (int32 K = 0; K < Carrefours.Num(); ++K)
		{
			if (!Fait[K] && (C < 0 || VersArrivee[K] < VersArrivee[C])) { C = K; }
		}
		if (C < 0 || VersArrivee[C] == TNumericLimits<float>::Max()) { break; }
		Fait[C] = true;
		for (const FRouteMonde& R : Reseau)
		{
			const int32 Autre = R.Debut == C ? R.Fin : (R.Fin == C ? R.Debut : -1);
			if (Autre >= 0 && VersArrivee[C] + R.Longueur < VersArrivee[Autre])
			{
				VersArrivee[Autre] = VersArrivee[C] + R.Longueur;
			}
		}
	}

	auto Texte = [this](const FVector& Position, float Lacet, const FString& Contenu)
	{
		UTextRenderComponent* T = NewObject<UTextRenderComponent>(this);
		T->SetupAttachment(Racine);
		T->RegisterComponent();
		T->SetWorldLocationAndRotation(Position, FRotator(0.f, Lacet, 0.f));
		T->SetText(FText::FromString(Contenu));
		T->SetHorizontalAlignment(EHTA_Center);
		T->SetVerticalAlignment(EVRTA_TextCenter);
		T->SetWorldSize(42.f);
		T->SetTextRenderColor(FColor::White);
	};

	// Un panneau au depart de chaque route, a chaque carrefour (sauf depart et arrivee)
	for (int32 C = 0; C < Carrefours.Num(); ++C)
	{
		if (C == Depart || C == Arrivee)
		{
			continue;
		}
		for (int32 RouteIndex = 0; RouteIndex < Reseau.Num(); ++RouteIndex)
		{
			const FRouteMonde& R = Reseau[RouteIndex];
			if (R.Debut != C && R.Fin != C)
			{
				continue;
			}
			const bool bDansLeSens = R.Debut == C;
			const int32 Autre = bDansLeSens ? R.Fin : R.Debut;
			const float Recul = 26.f / FMath::Max(R.Longueur, 1.f);
			const float Fraction = bDansLeSens ? Recul : 1.f - Recul;

			// Position : sur le bas-cote droit en quittant le carrefour
			const FVector Pied = PointSurRoute(RouteIndex, Fraction, bDansLeSens ? 10.f : -10.f, 0.f);
			FRotator Sens = OrientationSurRoute(RouteIndex, Fraction);
			if (!bDansLeSens)
			{
				Sens.Yaw += 180.f;
			}
			const FVector Avant = Sens.Vector();

			Poteaux->AddInstance(FTransform(FRotator::ZeroRotator, Pied + FVector(0, 0, 200.f), FVector(0.25f, 0.25f, 4.f)));
			Panneaux->AddInstance(FTransform(Sens, Pied + FVector(0, 0, 330.f), FVector(0.15f, 4.6f, 2.1f)));

			// Contenu : destination, distance jusqu'a l'arrivee, stations sur cette route
			const FString Nom = (bDansLeSens ? R.NomDepuisDebut : R.NomDepuisFin).ToUpper();
			FString Distance;
			if (Autre == Depart)
			{
				Distance = TEXT("Retour au depart");
			}
			else
			{
				const float Km = (R.Longueur + VersArrivee[Autre]) / 1000.f;
				Distance = FString::Printf(TEXT("Arrivee %.1f km"), Km).Replace(TEXT("."), TEXT(","));
			}
			const int32 NbStations = R.Stations.Num();
			const FString Stations = NbStations == 0 ? FString(TEXT("Pas de station"))
				: (NbStations == 1 ? FString(TEXT("1 station")) : FString::Printf(TEXT("%d stations"), NbStations));
			const FString Contenu = Nom + TEXT("\n") + Distance + TEXT("\n") + Stations;

			// Texte sur les deux faces (lisible depuis le carrefour)
			Texte(Pied + FVector(0, 0, 330.f) - Avant * 9.f, Sens.Yaw + 180.f, Contenu);
			Texte(Pied + FVector(0, 0, 330.f) + Avant * 9.f, Sens.Yaw, Contenu);
		}
	}
}

void AGenerateurMonde::PlacerJeu()
{
	UWorld* Monde = GetWorld();
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	for (int32 RouteIndex = 0; RouteIndex < Reseau.Num(); ++RouteIndex)
	{
		const FRouteMonde& R = Reseau[RouteIndex];
		for (const float Fraction : R.Stations)
		{
			// Decalee pour que la pompe soit au bord de la route
			Monde->SpawnActor<AStationService>(AStationService::StaticClass(), PointSurRoute(RouteIndex, Fraction, 2.5f, 0.03f),
				OrientationSurRoute(RouteIndex, Fraction), Parametres);
		}
		for (const FVector2D& J : R.Jerricans)
		{
			Monde->SpawnActor<AJerrican>(AJerrican::StaticClass(),
				PointSurRoute(RouteIndex, static_cast<float>(J.X), static_cast<float>(J.Y), 0.8f), FRotator::ZeroRotator, Parametres);
		}
	}

	// La ligne d'arrivee, au centre-ville
	const FVector2D& A = Carrefours[Arrivee];
	const FTransform Position(OrientationSurRoute(4, 1.f),
		VersMonde(A, HauteurBase(static_cast<float>(A.X), static_cast<float>(A.Y)) + 0.15f));
	if (AFinDeZone* Ligne = Monde->SpawnActorDeferred<AFinDeZone>(AFinDeZone::StaticClass(), Position, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Ligne->bArrivee = true;
		Ligne->Largeur = 3200.f;
		Ligne->FinishSpawning(Position);
	}
}

// =============================================================================================
// Rendu realiste : soleil, ciel, nuages volumetriques, brume et reglages "camera"
// (tout vient du moteur, rien a telecharger)
// =============================================================================================

void AGenerateurMonde::RendreRealiste()
{
	UWorld* Monde = GetWorld();

	// Ombres classiques au lieu des ombres virtuelles : plus leger pour le PC,
	// et plus de message jaune "Non-Nanite Marking Job Queue overflow" (le decor n'est pas en Nanite)
	if (IConsoleVariable* OmbresVirtuelles = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable")))
	{
		OmbresVirtuelles->Set(0, ECVF_SetByCode);
	}

	// L'ancienne sphere de ciel (image fixe) est cachee : le ciel est calcule par l'atmosphere
	bool bAtmosphere = false;
	for (TActorIterator<AActor> It(Monde); It; ++It)
	{
		if (It->FindComponentByClass<USkyAtmosphereComponent>())
		{
			bAtmosphere = true;
			continue;
		}
		bool bSphereDeCiel = It->GetName().Contains(TEXT("SkySphere"));
		TArray<UStaticMeshComponent*> Meshes;
		It->GetComponents(Meshes);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			if (Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetName().Contains(TEXT("SkySphere")))
			{
				bSphereDeCiel = true;
			}
		}
		if (bSphereDeCiel)
		{
			It->SetActorHiddenInGame(true);
		}
	}
	if (!bAtmosphere)
	{
		Monde->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
	}

	// Soleil : bas sur l'horizon (ombres longues, lumiere chaude de fin d'apres-midi)
	bool bSoleil = false;
	for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
	{
		UDirectionalLightComponent* Soleil = *It;
		if (Soleil->GetWorld() != Monde)
		{
			continue;
		}
		if (bSoleil)
		{
			Soleil->SetVisibility(false); // un seul soleil
			continue;
		}
		bSoleil = true;
		Soleil->SetMobility(EComponentMobility::Movable);
		Soleil->SetWorldRotation(FRotator(-32.f, 55.f, 0.f));
		Soleil->SetIntensity(10.f);
		Soleil->SetLightColor(FLinearColor(1.f, 0.93f, 0.84f));
		Soleil->SetAtmosphereSunLight(true);
		Soleil->SetLightSourceAngle(0.6f);
		Soleil->SetDynamicShadowDistanceMovableLight(25000.f);
		Soleil->SetDynamicShadowCascades(4);
		Soleil->SetCascadeDistributionExponent(2.5f);
		Soleil->SetEnableLightShaftBloom(true);
		Soleil->bCastCloudShadows = true;
		Soleil->MarkRenderStateDirty();
	}

	// Lumiere du ciel : recalculee en continu a partir de l'atmosphere et des nuages
	for (TObjectIterator<USkyLightComponent> It; It; ++It)
	{
		USkyLightComponent* Ciel = *It;
		if (Ciel->GetWorld() != Monde)
		{
			continue;
		}
		Ciel->SetMobility(EComponentMobility::Movable);
		Ciel->SourceType = ESkyLightSourceType::SLS_CapturedScene;
		Ciel->bRealTimeCapture = true;
		Ciel->SetIntensity(1.f);
		Ciel->MarkRenderStateDirty();
		Ciel->RecaptureSky();
	}

	// Vrais nuages en volume (materiau fourni avec le moteur)
	if (AVolumetricCloud* Nuages = Monde->SpawnActor<AVolumetricCloud>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		if (UVolumetricCloudComponent* Composant = Nuages->FindComponentByClass<UVolumetricCloudComponent>())
		{
			if (UMaterialInterface* MateriauNuages = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
			{
				Composant->SetMaterial(MateriauNuages);
			}
		}
	}

	// Brume legere qui donne de la profondeur au loin
	for (TObjectIterator<UExponentialHeightFogComponent> It; It; ++It)
	{
		UExponentialHeightFogComponent* Brume = *It;
		if (Brume->GetWorld() != Monde)
		{
			continue;
		}
		Brume->SetFogDensity(0.012f);
		Brume->SetFogHeightFalloff(0.08f);
		Brume->SetStartDistance(3000.f);
		Brume->SetFogMaxOpacity(0.85f);
	}

	// Reglages "camera" sur toute la map
	if (APostProcessVolume* Rendu = Monde->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		Rendu->bUnbound = true;
		Rendu->Priority = 500.f; // sous le volume de la nuit, qui ne touche qu'a l'exposition
		FPostProcessSettings& R = Rendu->Settings;

		R.bOverride_DynamicGlobalIlluminationMethod = true;
		R.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
		R.bOverride_ReflectionMethod = true;
		R.ReflectionMethod = EReflectionMethod::Lumen;

		R.bOverride_BloomIntensity = true;
		R.BloomIntensity = 0.5f;
		R.bOverride_LensFlareIntensity = true;
		R.LensFlareIntensity = 0.25f;
		R.bOverride_VignetteIntensity = true;
		R.VignetteIntensity = 0.35f;

		R.bOverride_ColorSaturation = true;
		R.ColorSaturation = FVector4(1.08, 1.08, 1.08, 1.0);
		R.bOverride_ColorContrast = true;
		R.ColorContrast = FVector4(1.06, 1.06, 1.06, 1.0);
		R.bOverride_WhiteTemp = true;
		R.WhiteTemp = 6200.f; // tres legerement chaud

		R.bOverride_AmbientOcclusionIntensity = true;
		R.AmbientOcclusionIntensity = 0.6f;

		R.bOverride_MotionBlurAmount = true;
		R.MotionBlurAmount = 0.35f; // sensation de vitesse
		R.bOverride_MotionBlurMax = true;
		R.MotionBlurMax = 3.f;
	}
}

// =============================================================================================
// Ambiance : nuit dans la foret
// =============================================================================================

void AGenerateurMonde::PreparerAmbiance()
{
	UWorld* Monde = GetWorld();
	for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
	{
		if (It->GetWorld() == Monde) { Soleils.Emplace(*It, It->Intensity); }
	}
	for (TObjectIterator<USkyLightComponent> It; It; ++It)
	{
		if (It->GetWorld() == Monde) { Ciels.Emplace(*It, It->Intensity); }
	}
	for (TObjectIterator<UExponentialHeightFogComponent> It; It; ++It)
	{
		if (It->GetWorld() == Monde) { Brouillards.Emplace(*It, It->FogDensity); }
	}
	if (Brouillards.Num() == 0)
	{
		if (AExponentialHeightFog* Brouillard = Monde->SpawnActor<AExponentialHeightFog>(FVector::ZeroVector, FRotator::ZeroRotator))
		{
			if (UExponentialHeightFogComponent* Composant = Brouillard->FindComponentByClass<UExponentialHeightFogComponent>())
			{
				Composant->SetFogDensity(0.f);
				Brouillards.Emplace(Composant, 0.f);
			}
		}
	}
	if (APostProcessVolume* Volume = Monde->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		Volume->bUnbound = true;
		Volume->Priority = 1000.f;
		Volume->Settings.bOverride_AutoExposureBias = true;
		Volume->Settings.AutoExposureBias = 0.f;
		Exposition = Volume;
	}
}

void AGenerateurMonde::MettreAJourAmbiance(float DeltaSeconds, bool bNuit)
{
	const float Avant = Nuit;
	Nuit = FMath::FInterpConstantTo(Nuit, bNuit ? 1.f : 0.f, DeltaSeconds, 0.25f); // 4 s de transition
	if (FMath::IsNearlyEqual(Avant, Nuit))
	{
		return;
	}
	const float Alpha = FMath::SmoothStep(0.f, 1.f, Nuit);
	for (const auto& Soleil : Soleils)
	{
		if (Soleil.Key.IsValid()) { Soleil.Key->SetIntensity(Soleil.Value * FMath::Lerp(1.f, 0.03f, Alpha)); }
	}
	for (const auto& Ciel : Ciels)
	{
		if (Ciel.Key.IsValid()) { Ciel.Key->SetIntensity(Ciel.Value * FMath::Lerp(1.f, 0.1f, Alpha)); }
	}
	for (const auto& Brouillard : Brouillards)
	{
		if (Brouillard.Key.IsValid()) { Brouillard.Key->SetFogDensity(FMath::Lerp(Brouillard.Value, 0.06f, Alpha)); }
	}
	if (Exposition.IsValid())
	{
		Exposition->Settings.AutoExposureBias = FMath::Lerp(0.f, -2.f, Alpha);
	}
}

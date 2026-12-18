#include "GenerateurVille.h"

#include "FuelSubsystem.h"
#include "Jerrican.h"
#include "PartieSubsystem.h"
#include "Carrosserie.h"
#include "ChaosVehicleMovementComponent.h"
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
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "ProceduralMeshComponent.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SCompoundWidget.h"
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
		double K1 = 0.0; // courbure : decalage des points de controle (fraction de la longueur)
		double K2 = 0.0;
	};

	const TArray<FRue>& Rues()
	{
		static const TArray<FRue> Liste = {
			// Rive droite
			{ Etoile, Concorde, 26.0, 0.000, 0.000 },          // Champs-Elysees
			{ Concorde, Louvre, 18.0, 0.191, 0.236 },          // Rivoli
			{ Louvre, HotelDeVille, 18.0, 0.195, 0.221 },
			{ HotelDeVille, Bastille, 18.0, 0.194, -0.176 },    // Saint-Antoine
			{ Etoile, Opera, 18.0, 0.166, 0.185 },             // boulevard Haussmann
			{ Opera, Concorde, 16.0, 0.198, -0.212 },           // rue Royale
			{ Opera, Republique, 20.0, -0.194, -0.239 },         // grands boulevards
			{ Republique, Bastille, 18.0, -0.199, 0.215 },
			{ Etoile, Trocadero, 18.0, -0.200, -0.240 },         // avenue Kleber
			{ Opera, P2, 16.0, -0.171, -0.209 },
			{ Republique, P3, 16.0, -0.189, -0.235 },
			{ Bastille, P4, 16.0, 0.191, -0.226 },
			// Ponts
			{ Trocadero, TourEiffel, 18.0, 0.197, 0.236 },     // pont d'Iena
			{ Invalides, Concorde, 18.0, 0.199, -0.182 },       // pont de la Concorde
			{ SaintGermain, Louvre, 14.0, 0.196, -0.216 },      // pont des Arts
			{ SaintMichel, HotelDeVille, 16.0, 0.194, 0.240 }, // pont d'Arcole
			{ Austerlitz, Bastille, 18.0, -0.187, -0.214 },      // pont d'Austerlitz
			{ Trocadero, P8, 16.0, 0.192, 0.230 },
			// Rive gauche
			{ TourEiffel, Invalides, 18.0, 0.199, 0.197 },
			{ Invalides, SaintGermain, 18.0, 0.200, -0.206 },   // boulevard Saint-Germain
			{ SaintGermain, SaintMichel, 18.0, -0.192, -0.224 },
			{ SaintMichel, Austerlitz, 16.0, 0.190, 0.206 },
			{ Invalides, Montparnasse, 16.0, 0.173, 0.213 },
			{ TourEiffel, Montparnasse, 16.0, 0.166, 0.182 },
			{ Montparnasse, PlaceItalie, 18.0, 0.175, -0.191 },
			{ SaintMichel, PlaceItalie, 16.0, 0.162, -0.182 },  // boulevard Saint-Michel
			{ PlaceItalie, Austerlitz, 16.0, -0.194, -0.208 },
			{ Austerlitz, P5, 16.0, 0.168, 0.211 },
			{ PlaceItalie, P6, 16.0, 0.193, 0.184 },
			{ Montparnasse, P7, 16.0, -0.186, 0.148 },
			{ TourEiffel, P7, 16.0, 0.182, 0.166 },
			// Vers La Defense (avenue de la Grande Armee)
			{ Etoile, P1, 22.0, 0.194, 0.223 },
			{ P1, LaDefense, 22.0, -0.196, -0.234 },
			// Le peripherique
			{ P1, P2, 24.0, 0.162, 0.174 }, { P2, P3, 24.0, 0.165, 0.181 }, { P3, P4, 24.0, 0.189, 0.163 }, { P4, P5, 24.0, 0.178, 0.154 },
			{ P5, P6, 24.0, 0.162, 0.169 }, { P6, P7, 24.0, 0.174, 0.186 }, { P7, P8, 24.0, 0.187, 0.162 }, { P8, P1, 24.0, 0.174, 0.148 },
		};
		return Liste;
	}

	/** Le trace de chaque rue : une courbe (Bezier cubique) echantillonnee tous les ~10 m. */
	struct FTrace
	{
		TArray<FVector2D> Points;
		TArray<double> Cumul;   // longueur parcourue jusqu'a chaque point (m)
		double Longueur = 0.0;
		FVector2D Min, Max;     // boite englobante
	};

	const TArray<FTrace>& Traces()
	{
		static TArray<FTrace> Liste;
		if (Liste.Num() > 0)
		{
			return Liste;
		}
		for (const FRue& R : Rues())
		{
			FTrace T;
			const FVector2D A = Noeuds[R.A].P, B = Noeuds[R.B].P;
			const FVector2D D = B - A;
			const double L = D.Size();
			const FVector2D U = D / L;
			const FVector2D N(-U.Y, U.X);
			const FVector2D C1 = A + D / 3.0 + N * (R.K1 * L);
			const FVector2D C2 = A + D * (2.0 / 3.0) + N * (R.K2 * L);
			const int32 Nb = FMath::Max(4, static_cast<int32>(L / 10.0));
			T.Min = FVector2D(TNumericLimits<double>::Max(), TNumericLimits<double>::Max());
			T.Max = -T.Min;
			for (int32 i = 0; i <= Nb; ++i)
			{
				const double t = static_cast<double>(i) / Nb;
				const double m = 1.0 - t;
				const FVector2D P = A * (m * m * m) + C1 * (3.0 * m * m * t) + C2 * (3.0 * m * t * t) + B * (t * t * t);
				T.Cumul.Add(T.Points.Num() > 0 ? T.Cumul.Last() + FVector2D::Distance(T.Points.Last(), P) : 0.0);
				T.Points.Add(P);
				T.Min = FVector2D(FMath::Min(T.Min.X, P.X), FMath::Min(T.Min.Y, P.Y));
				T.Max = FVector2D(FMath::Max(T.Max.X, P.X), FMath::Max(T.Max.Y, P.Y));
			}
			T.Longueur = T.Cumul.Last();
			Liste.Add(T);
		}
		return Liste;
	}

	double LongueurRue(int32 Rue) { return Traces()[Rue].Longueur; }

	int32 LimiteRue(int32 Index)
	{
		const FRue& R = Rues()[Index];
		if (R.A >= P1 && R.B >= P1)
		{
			return 70; // peripherique
		}
		return R.Largeur >= 18.0 ? 50 : 30;
	}

	/** Point et direction de la rue a une distance s (m) de son debut. */
	void Echantillonner(int32 Rue, double s, FVector2D& P, FVector2D& Dir)
	{
		const FTrace& T = Traces()[Rue];
		s = FMath::Clamp(s, 0.0, T.Longueur);
		int32 i = 0;
		while (i + 2 < T.Points.Num() && T.Cumul[i + 1] < s)
		{
			++i;
		}
		const double Troncon = FMath::Max(T.Cumul[i + 1] - T.Cumul[i], 0.001);
		const double a = (s - T.Cumul[i]) / Troncon;
		P = T.Points[i] + (T.Points[i + 1] - T.Points[i]) * a;
		Dir = (T.Points[i + 1] - T.Points[i]).GetSafeNormal();
	}

	/** Point a une distance donnee d'un noeud, sur une rue qui en part, et direction en s'eloignant du noeud. */
	void Sortie(int32 Rue, int32 Noeud, double Distance, FVector2D& P, FVector2D& Dir)
	{
		if (Rues()[Rue].A == Noeud)
		{
			Echantillonner(Rue, Distance, P, Dir);
		}
		else
		{
			Echantillonner(Rue, LongueurRue(Rue) - Distance, P, Dir);
			Dir = -Dir;
		}
	}

	/** Ruelles : petits raccourcis entre deux rues (pas dans les itineraires, pas sur les panneaux). */
	struct FRuelle
	{
		int32 RueA;
		double SA;   // position sur la rue A (m depuis son debut)
		int32 RueB;
		double SB;
	};
	const FRuelle Ruelles[] = {
		{ 2, 412.0, 6, 833.0 },
		{ 2, 172.0, 6, 593.0 },
		{ 2, 652.0, 6, 1073.0 },
		{ 22, 112.0, 23, 652.0 },
		{ 1, 688.0, 6, 353.0 },
		{ 29, 556.0, 30, 1072.0 },
		{ 22, 352.0, 23, 892.0 },
		{ 29, 796.0, 30, 1312.0 },
		{ 22, 712.0, 23, 1132.0 },
		{ 1, 388.0, 5, 293.0 },
		{ 18, 532.0, 23, 412.0 },
		{ 29, 1096.0, 30, 1552.0 },
		{ 18, 172.0, 23, 172.0 },
		{ 3, 232.0, 7, 318.0 },
		{ 1, 148.0, 5, 533.0 },
		{ 16, 172.0, 27, 172.0 },
		{ 13, 352.0, 19, 232.0 },
		{ 3, 472.0, 7, 558.0 },
	};
	constexpr int32 NbRuelles = UE_ARRAY_COUNT(Ruelles);
	constexpr double LargeurRuelle = 7.0;
	/** Les ruelles comptent comme des "rues" d'indice 1000 + k dans DistanceAuxRues. */
	constexpr int32 IndexRuelle = 1000;

	void BoutsRuelle(int32 k, FVector2D& A, FVector2D& B)
	{
		FVector2D Dir;
		Echantillonner(Ruelles[k].RueA, Ruelles[k].SA, A, Dir);
		Echantillonner(Ruelles[k].RueB, Ruelles[k].SB, B, Dir);
	}

	/**
	 * Limitations de vitesse (km/h), comme a Paris : 70 sur le peripherique, 50 sur les grands axes
	 * (18 m et plus), 30 dans les rues plus etroites et les ruelles.
	 */
	int32 LimiteRue(int32 Index);
	constexpr int32 LimiteRuelles = 30;

	float LacetDe(const FVector2D& Dir)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)));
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

	/** Tous les batiments complets du pack City Sample Buildings (les tours vont a La Defense). */
	const TCHAR* const ModelesImmeubles[] = {
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHA_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHB_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHC_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHD_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHE_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHF_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHH_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_CHI_Ref_A1_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYAA_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYAB_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYAC_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYAD_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYAE_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYAF_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYG_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_NYH_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_SFA_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_SFB_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_SFC_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_SFD_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_SFE_Ref_N1"),
		TEXT("Kit_Ref_Bldg/LevelInstance/BPP_SFJ_Ref_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_CHA_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_CHC_BlockThreeBuilding_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_CHH_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_CHG_Long_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Low_SFD_Long_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_SFA_Triangle_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_SFC_Triangle_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_SFE_C01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_SFB_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_NYG_Modern_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Mid_NYG_Triangle_B01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_NYG_Modern_Square_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHC_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHC_CHD_Modern_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHE_B01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHJ_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_CHJ_B01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Bldg_Hero_Tower_SFJ_A01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_Hero_SFJ_C01_N1"),
		TEXT("Kit_Hero_Bldg/LevelInstance/BPP_SFD_RoundSplitTower_N1"),
	};
	/** Hauteur maximale des immeubles dans Paris (m) : au-dela, ils vont a La Defense. */
	constexpr double HauteurParis = 45.0;

	constexpr double M = 100.0;                // 1 m en cm
	constexpr double Trottoir = 5.0;           // largeur des trottoirs (m)
	constexpr double DistanceVisible = 1100.0; // les immeubles plus loin sont caches (m)
	constexpr double RayonObjectif = 45.0;     // m
	constexpr float FacteurConsommation = 0.45f;
	constexpr double SeuilCasse = 1500.0;       // cm/s (~55 km/h) : au-dessus, on renverse lampadaires et panneaux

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
		const TArray<FTrace>& Tr = Traces();
		for (int32 i = 0; i < Liste.Num(); ++i)
		{
			if (i == Exclue)
			{
				continue;
			}
			const FTrace& T = Tr[i];
			const double DemiL = Liste[i].Largeur * 0.5;
			// Rapide : si la boite de la rue est deja plus loin que le minimum trouve, on passe
			const double DX = FMath::Max3(T.Min.X - P.X, 0.0, P.X - T.Max.X);
			const double DY = FMath::Max3(T.Min.Y - P.Y, 0.0, P.Y - T.Max.Y);
			if (FMath::Sqrt(DX * DX + DY * DY) - DemiL >= Min)
			{
				continue;
			}
			for (int32 k = 0; k + 1 < T.Points.Num(); ++k)
			{
				Min = FMath::Min(Min, DistanceSegment(P, T.Points[k], T.Points[k + 1]) - DemiL);
			}
		}
		for (int32 k = 0; k < NbRuelles; ++k)
		{
			if (IndexRuelle + k == Exclue)
			{
				continue;
			}
			FVector2D A, B;
			BoutsRuelle(k, A, B);
			Min = FMath::Min(Min, DistanceSegment(P, A, B) - LargeurRuelle * 0.5);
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

	/** La Grande Arche, au bout de l'axe historique, juste apres le rond-point de La Defense. */
	FVector2D CentreGrandeArche()
	{
		FVector2D P, Dir;
		Sortie(32, LaDefense, 0.0, P, Dir); // rue P1 - La Defense, direction en s'eloignant de La Defense
		return Pos(LaDefense) - Dir * (RayonCarrefour(LaDefense) + 80.0);
	}

	/** Emprise rectangulaire d'un monument (m) ; Cap = direction du grand cote, en degres (0 = est, 90 = nord). */
	struct FZone
	{
		FVector2D Centre;
		double Long;
		double Larg;
		double Cap;

		FVector2D Axe() const { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Cap)), FMath::Sin(FMath::DegreesToRadians(Cap))); }
		bool Contient(const FVector2D& P, double Marge) const
		{
			const FVector2D D = P - Centre;
			const FVector2D A = Axe();
			return FMath::Abs(FVector2D::DotProduct(D, A)) < Long * 0.5 + Marge
				&& FMath::Abs(FVector2D::DotProduct(D, FVector2D(-A.Y, A.X))) < Larg * 0.5 + Marge;
		}
	};
	// Places calculees pour ne toucher ni rue, ni ruelle, ni Seine, ni parc
	const FZone ZoneNotreDame = { { 846.4, -105.0 }, 128.0, 48.0, 70.0 };   // pres de Saint-Michel, au bord de la Seine
	const FZone ZoneLouvre = { { 744.3, 461.1 }, 420.0, 170.0, 0.0 };       // entre la rue de Rivoli et la Seine

	bool PresDUnMonument(const FVector2D& P)
	{
		return FVector2D::Distance(P, PiedTourEiffel()) < 75.0 || FVector2D::Distance(P, CentreGrandeArche()) < 95.0
			|| ZoneNotreDame.Contient(P, 6.0) || ZoneLouvre.Contient(P, 6.0);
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

	/**
	 * Pose tous les static meshes d'un dossier (un modele importe, en un ou plusieurs morceaux) comme un seul monument :
	 * mis a la hauteur voulue, pose au sol, centre sur Centre. Si AxeLongPerpendiculaire est vrai, le cote le plus long
	 * du modele est mis en travers de la direction Lacet (pour un arc : on passe dessous dans l'axe de l'avenue).
	 * Renvoie faux si le dossier est vide ou absent.
	 */
	bool PoserModele(AActor* Proprio, const FString& Dossier, const FVector& Centre, double Hauteur, float Lacet, bool bAxeLongPerpendiculaire,
		double MaxLong = 1.0e9, double MaxLarg = 1.0e9)
	{
		FAssetRegistryModule& Registre = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		FARFilter Filtre;
		Filtre.PackagePaths.Add(FName(*Dossier));
		Filtre.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
		Filtre.bRecursivePaths = true;
		TArray<FAssetData> Trouves;
		Registre.Get().GetAssets(Filtre, Trouves);

		TArray<UStaticMesh*> Tous;
		FBox BoiteTotale(ForceInit);
		for (const FAssetData& Donnee : Trouves)
		{
			if (UStaticMesh* Mesh = Cast<UStaticMesh>(Donnee.GetAsset()))
			{
				Tous.Add(Mesh);
				BoiteTotale += Mesh->GetBoundingBox();
			}
		}
		if (Tous.Num() == 0 || !BoiteTotale.IsValid)
		{
			return false;
		}
		// On ecarte les grandes plaques plates (sol, socle ou terrain livres avec certains modeles) :
		// elles recouvriraient la route et bloqueraient la voiture
		TArray<UStaticMesh*> Morceaux;
		FBox Boite(ForceInit);
		int32 Ecartes = 0;
		const double GrandeTaille = FMath::Max(BoiteTotale.GetSize().X, BoiteTotale.GetSize().Y);
		for (UStaticMesh* Mesh : Tous)
		{
			const FVector T = Mesh->GetBoundingBox().GetSize();
			const double Horizontal = FMath::Max(T.X, T.Y);
			if (Tous.Num() > 1 && T.Z < Horizontal * 0.05 && Horizontal > GrandeTaille * 0.5)
			{
				++Ecartes;
				continue;
			}
			Morceaux.Add(Mesh);
			Boite += Mesh->GetBoundingBox();
		}
		if (Morceaux.Num() == 0 || !Boite.IsValid || Boite.GetSize().Z <= 1.0)
		{
			return false;
		}

		const FVector Taille = Boite.GetSize();
		// A la hauteur voulue, mais sans deborder de l'emprise prevue (MaxLong x MaxLarg, en m)
		const double Echelle = FMath::Min3(Hauteur * 100.0 / Taille.Z,
			MaxLong * 100.0 / FMath::Max(FMath::Max(Taille.X, Taille.Y), 1.0),
			MaxLarg * 100.0 / FMath::Max(FMath::Min(Taille.X, Taille.Y), 1.0));
		const bool bLongEnX = Taille.X >= Taille.Y;
		// On veut le cote long en travers de la direction : il doit etre sur l'axe Y local apres rotation
		const float Rotation = Lacet + ((bAxeLongPerpendiculaire == bLongEnX) ? 90.f : 0.f);
		const FRotator Rot(0.f, Rotation, 0.f);
		const FVector Bas(Boite.GetCenter().X, Boite.GetCenter().Y, Boite.Min.Z);
		const FVector Position = Centre - Rot.RotateVector(Bas * Echelle);

		for (UStaticMesh* Mesh : Morceaux)
		{
			UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Proprio);
			Piece->SetStaticMesh(Mesh);
			Piece->SetMobility(EComponentMobility::Movable);
			Piece->SetupAttachment(Proprio->GetRootComponent());
			Piece->RegisterComponent();
			Proprio->AddInstanceComponent(Piece);
			Piece->SetWorldLocationAndRotation(Position, Rot);
			Piece->SetWorldScale3D(FVector(Echelle));
			// Pas de collision : les collisions des modeles importes sont imprevisibles (la voiture pourrait s'y coincer)
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		const FVector Final = Taille * Echelle / 100.0;
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 20.f, FColor::Green, FString::Printf(TEXT("%s : %d morceaux (%d plaques ecartees), %.0f x %.0f x %.0f m"),
				*FPaths::GetBaseFilename(Dossier), Morceaux.Num(), Ecartes, Final.X, Final.Y, Final.Z));
		}
		return true;
	}

	/**
	 * Pour les modeles "captures" (un seul objet qui contient aussi le sol ou le quartier autour du monument) :
	 * on ne garde que le monument. On repere sa partie haute (au-dessus de 60 % de la hauteur), on decoupe autour
	 * (+15 %), on enleve le sol plat, puis on reconstruit ces triangles dans un mesh procedural, avec les materiaux
	 * d'origine. Le monument est mis a la hauteur voulue et pose au sol, centre sur Centre.
	 * Renvoie faux si le dossier est vide (ou hors editeur).
	 */
	bool PoserModeleDecoupe(AActor* Proprio, const FString& Dossier, const FVector& Centre, double Hauteur, float Lacet, bool bAxeLongPerpendiculaire)
	{
#if WITH_EDITOR
		FAssetRegistryModule& Registre = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		FARFilter Filtre;
		Filtre.PackagePaths.Add(FName(*Dossier));
		Filtre.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
		Filtre.bRecursivePaths = true;
		TArray<FAssetData> Trouves;
		Registre.Get().GetAssets(Filtre, Trouves);

		struct FTri
		{
			FVector P[3];
			FVector N[3];
			FVector2D UV[3];
			UMaterialInterface* Materiau = nullptr;
		};
		TArray<FTri> Tris;
		for (const FAssetData& Donnee : Trouves)
		{
			UStaticMesh* Mesh = Cast<UStaticMesh>(Donnee.GetAsset());
			if (!Mesh || Mesh->GetNumSourceModels() == 0)
			{
				continue;
			}
			const FMeshDescription* MD = Mesh->GetMeshDescription(0);
			if (!MD)
			{
				continue;
			}
			const FVector Echelle3D = Mesh->GetSourceModel(0).BuildSettings.BuildScale3D;
			FStaticMeshConstAttributes Attributs(*MD);
			TVertexAttributesConstRef<FVector3f> Positions = Attributs.GetVertexPositions();
			TVertexInstanceAttributesConstRef<FVector3f> Normales = Attributs.GetVertexInstanceNormals();
			TVertexInstanceAttributesConstRef<FVector2f> UVs = Attributs.GetVertexInstanceUVs();
			TPolygonGroupAttributesConstRef<FName> NomsMateriaux = Attributs.GetPolygonGroupMaterialSlotNames();
			const TArray<FStaticMaterial>& Materiaux = Mesh->GetStaticMaterials();
			const bool bUVs = UVs.IsValid() && UVs.GetNumChannels() > 0;
			for (const FTriangleID T : MD->Triangles().GetElementIDs())
			{
				TArrayView<const FVertexInstanceID> Sommets = MD->GetTriangleVertexInstances(T);
				if (Sommets.Num() != 3)
				{
					continue;
				}
				FTri Tri;
				for (int32 k = 0; k < 3; ++k)
				{
					const FVertexID V = MD->GetVertexInstanceVertex(Sommets[k]);
					Tri.P[k] = FVector(Positions[V]) * Echelle3D;
					Tri.N[k] = Normales.IsValid() ? FVector(Normales[Sommets[k]]) : FVector::ZeroVector;
					Tri.UV[k] = bUVs ? FVector2D(UVs.Get(Sommets[k], 0)) : FVector2D::ZeroVector;
				}
				const FPolygonGroupID Groupe = MD->GetTrianglePolygonGroup(T);
				int32 Slot = Groupe.GetValue();
				if (NomsMateriaux.IsValid())
				{
					const FName Nom = NomsMateriaux[Groupe];
					const int32 Trouve = Materiaux.IndexOfByPredicate([&Nom](const FStaticMaterial& S)
						{ return S.ImportedMaterialSlotName == Nom || S.MaterialSlotName == Nom; });
					if (Trouve != INDEX_NONE)
					{
						Slot = Trouve;
					}
				}
				Tri.Materiau = Mesh->GetMaterial(FMath::Clamp(Slot, 0, FMath::Max(Materiaux.Num() - 1, 0)));
				Tris.Add(Tri);
			}
		}
		if (Tris.Num() == 0)
		{
			return false;
		}

		// 1. Hauteurs extremes
		double ZMin = TNumericLimits<double>::Max(), ZMax = -TNumericLimits<double>::Max();
		for (const FTri& T : Tris)
		{
			for (int32 k = 0; k < 3; ++k)
			{
				ZMin = FMath::Min(ZMin, T.P[k].Z);
				ZMax = FMath::Max(ZMax, T.P[k].Z);
			}
		}
		const double HTotale = FMath::Max(ZMax - ZMin, 1.0);
		// 2. Emprise de la partie haute = le monument (le quartier autour est plus bas)
		FBox2D Haut(ForceInit);
		for (const FTri& T : Tris)
		{
			for (int32 k = 0; k < 3; ++k)
			{
				if (T.P[k].Z > ZMin + 0.6 * HTotale)
				{
					Haut += FVector2D(T.P[k].X, T.P[k].Y);
				}
			}
		}
		if (!Haut.bIsValid)
		{
			return false;
		}
		const FVector2D Marge = FVector2D(FMath::Max(Haut.GetSize().X, Haut.GetSize().Y) * 0.15 + HTotale * 0.02);
		const FBox2D Decoupe(Haut.Min - Marge, Haut.Max + Marge);
		// 3. Niveau du sol : la hauteur mediane de ce qui est autour (s'il y a quelque chose autour)
		TArray<double> Autour;
		for (const FTri& T : Tris)
		{
			const FVector C = (T.P[0] + T.P[1] + T.P[2]) / 3.0;
			if (!Decoupe.IsInside(FVector2D(C.X, C.Y)))
			{
				Autour.Add(C.Z);
			}
		}
		double ZSol = ZMin;
		if (Autour.Num() >= 10)
		{
			Autour.Sort();
			ZSol = FMath::Clamp(Autour[Autour.Num() / 2], ZMin, ZMin + 0.3 * HTotale);
		}
		const double HMonument = FMath::Max(ZMax - ZSol, 1.0);
		// 4. On garde les triangles du monument : dans la decoupe et pas a plat au niveau du sol
		TMap<UMaterialInterface*, int32> Sections;
		TArray<TArray<FVector>> SV, SN;
		TArray<TArray<FVector2D>> SUV;
		TArray<TArray<int32>> SI;
		TArray<UMaterialInterface*> SMat;
		FBox Garde(ForceInit);
		int32 NbGardes = 0;
		for (const FTri& T : Tris)
		{
			const FVector C = (T.P[0] + T.P[1] + T.P[2]) / 3.0;
			if (!Decoupe.IsInside(FVector2D(C.X, C.Y)))
			{
				continue;
			}
			const double ZHaut = FMath::Max3(T.P[0].Z, T.P[1].Z, T.P[2].Z);
			if (ZHaut < ZSol + 0.015 * HMonument)
			{
				continue; // sol
			}
			int32* Existant = Sections.Find(T.Materiau);
			const int32 S = Existant ? *Existant : Sections.Add(T.Materiau, SV.Num());
			if (!Existant)
			{
				SV.AddDefaulted();
				SN.AddDefaulted();
				SUV.AddDefaulted();
				SI.AddDefaulted();
				SMat.Add(T.Materiau);
			}
			const FVector Face = FVector::CrossProduct(T.P[2] - T.P[0], T.P[1] - T.P[0]).GetSafeNormal();
			for (int32 k = 0; k < 3; ++k)
			{
				SI[S].Add(SV[S].Num());
				SV[S].Add(T.P[k]);
				SN[S].Add(T.N[k].IsNearlyZero() ? Face : T.N[k]);
				SUV[S].Add(T.UV[k]);
				Garde += T.P[k];
			}
			++NbGardes;
		}
		if (NbGardes == 0 || !Garde.IsValid)
		{
			return false;
		}

		const FVector Taille = Garde.GetSize();
		const double Echelle = Hauteur * 100.0 / HMonument;
		const bool bLongEnX = Taille.X >= Taille.Y;
		const float Rotation = Lacet + ((bAxeLongPerpendiculaire == bLongEnX) ? 90.f : 0.f);
		const FRotator Rot(0.f, Rotation, 0.f);
		const FVector Bas(Garde.GetCenter().X, Garde.GetCenter().Y, ZSol);
		const FVector Position = Centre - Rot.RotateVector(Bas * Echelle);

		UProceduralMeshComponent* Piece = NewObject<UProceduralMeshComponent>(Proprio);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetupAttachment(Proprio->GetRootComponent());
		Piece->RegisterComponent();
		Proprio->AddInstanceComponent(Piece);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		for (int32 S = 0; S < SV.Num(); ++S)
		{
			Piece->CreateMeshSection_LinearColor(S, SV[S], SI[S], SN[S], SUV[S], TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			Piece->SetMaterial(S, SMat[S]);
		}
		Piece->SetWorldLocationAndRotation(Position, Rot);
		Piece->SetWorldScale3D(FVector(Echelle));

		const FVector Final = FVector(Taille.X, Taille.Y, HMonument) * Echelle / 100.0;
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 20.f, FColor::Green, FString::Printf(TEXT("%s : %d triangles gardes sur %d (decoupe), %.0f x %.0f x %.0f m"),
				*FPaths::GetBaseFilename(Dossier), NbGardes, Tris.Num(), Final.X, Final.Y, Final.Z));
		}
		return true;
#else
		return false;
#endif
	}

	void Message(const FString& Texte, const FColor& Couleur, float Duree = 8.f)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, Duree, Couleur, Texte);
		}
	}
}

// =============================================================================================
// Mini-carte (en haut a gauche) : la carte tourne autour de la voiture, la fleche bleue reste au centre
// et pointe toujours vers le haut (comme Google Maps ou Waze en navigation).
// =============================================================================================

namespace
{
	constexpr float TailleCarte = 250.f;          // diametre a l'ecran (px)
	constexpr float MetresParPixel = 3.4f;        // ~425 m visibles autour de la voiture

	enum class EIcone : uint8 { Arc, TourEiffel, NotreDame, Louvre, GrandeArche, Obelisque, Colonne, Station };

	struct FDonneesCarte
	{
		struct FLigne
		{
			TArray<FVector2D> Points;
			double Largeur = 0.0;
		};
		struct FIcone
		{
			FVector2D P;
			EIcone Type;
		};
		TArray<FLigne> Rues;
		TArray<FLigne> Ruelles;
		TArray<FVector4> RondsPoints; // X, Y, rayon de l'ilot, largeur de l'anneau
		TArray<FVector2D> Seine;
		TArray<FBox2D> Parcs;
		TArray<FIcone> Icones;
	};

	class SMiniCarte : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMiniCarte) {}
			SLATE_ARGUMENT(TWeakObjectPtr<AGenerateurVille>, Ville)
			SLATE_ARGUMENT(FDonneesCarte, Donnees)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Ville = InArgs._Ville;
			Donnees = InArgs._Donnees;
			const float R = TailleCarte * 0.5f;
			Disque = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, R);
			Pastille = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, 11.f);
			Point = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, 7.f);
			Petit = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, 4.f);
			Limitation = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, 18.f);
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const float R = TailleCarte * 0.5f;
			const FVector2f C(R, R);

			// Fond
			Boite(Out, Layer, Geo, C, R, Disque.Get(), FLinearColor(0.93f, 0.93f, 0.92f, 0.92f));

			// Position et cap de la voiture (en m, X est / Y nord)
			const AGenerateurVille* V = Ville.Get();
			const APawn* Voiture = V ? UGameplayStatics::GetPlayerPawn(V, 0) : nullptr;
			if (Voiture)
			{
				const FVector L = Voiture->GetActorLocation();
				Ici = FVector2D(L.X / 100.0, -L.Y / 100.0);
				const FVector F = Voiture->GetActorForwardVector();
				const FVector2D Cap(F.X, -F.Y);
				if (!Cap.IsNearlyZero())
				{
					Avant = Cap.GetSafeNormal();
				}
			}
			const FVector2D Droite(Avant.Y, -Avant.X);
			auto Ecran = [&](const FVector2D& P) -> FVector2f
			{
				const FVector2D D = P - Ici;
				return C + FVector2f(static_cast<float>(FVector2D::DotProduct(D, Droite)), static_cast<float>(-FVector2D::DotProduct(D, Avant))) / MetresParPixel;
			};
			const double Vue = (R + 40.f) * MetresParPixel; // au-dela, on ne dessine rien
			const float Interieur = R - 2.f;

			// Seine, parcs, rues, ruelles, ronds-points
			Polyligne(Out, Layer + 1, Geo, Donnees.Seine, Ecran, Vue, Interieur, 110.f / MetresParPixel, FLinearColor(0.62f, 0.77f, 0.90f));
			for (const FBox2D& Parc : Donnees.Parcs)
			{
				const float Pas = 2.5f * MetresParPixel;
				for (double Y = Parc.Min.Y + Pas * 0.5; Y < Parc.Max.Y; Y += Pas)
				{
					const TArray<FVector2D> Bande = { FVector2D(Parc.Min.X, Y), FVector2D(Parc.Max.X, Y) };
					Polyligne(Out, Layer + 1, Geo, Bande, Ecran, Vue, Interieur, 3.2f, FLinearColor(0.74f, 0.86f, 0.70f));
				}
			}
			for (const FDonneesCarte::FLigne& L : Donnees.Ruelles)
			{
				Polyligne(Out, Layer + 2, Geo, L.Points, Ecran, Vue, Interieur, FMath::Max(1.5f, float(L.Largeur) / MetresParPixel), FLinearColor(0.66f, 0.66f, 0.66f));
			}
			for (const FDonneesCarte::FLigne& L : Donnees.Rues)
			{
				Polyligne(Out, Layer + 3, Geo, L.Points, Ecran, Vue, Interieur, FMath::Max(2.5f, float(L.Largeur) / MetresParPixel) + 2.f, FLinearColor(0.38f, 0.38f, 0.39f));
			}
			for (const FDonneesCarte::FLigne& L : Donnees.Rues)
			{
				Polyligne(Out, Layer + 4, Geo, L.Points, Ecran, Vue, Interieur, FMath::Max(2.5f, float(L.Largeur) / MetresParPixel), FLinearColor(0.56f, 0.56f, 0.57f));
			}
			for (const FVector4& RP : Donnees.RondsPoints)
			{
				TArray<FVector2D> Cercle;
				const double Rayon = RP.Z + RP.W * 0.5;
				for (int32 i = 0; i <= 32; ++i)
				{
					const double A = UE_TWO_PI * i / 32.0;
					Cercle.Add(FVector2D(RP.X + Rayon * FMath::Cos(A), RP.Y + Rayon * FMath::Sin(A)));
				}
				Polyligne(Out, Layer + 4, Geo, Cercle, Ecran, Vue, Interieur, FMath::Max(2.5f, float(RP.W) / MetresParPixel), FLinearColor(0.56f, 0.56f, 0.57f));
			}

			// Icones des monuments et des stations (seulement dans le cercle)
			for (const FDonneesCarte::FIcone& I : Donnees.Icones)
			{
				const FVector2f P = Ecran(I.P);
				if ((P - C).Size() > R - 12.f)
				{
					continue;
				}
				DessinerIcone(Out, Layer + 6, Geo, P, I.Type);
			}

			// Voitures de la circulation : petits points gris fonce
			if (V)
			{
				TArray<FVector2D> Autos;
				V->PositionsCirculation(Autos);
				for (const FVector2D& A : Autos)
				{
					const FVector2f PA = Ecran(A);
					if ((PA - C).Size() < R - 6.f)
					{
						Boite(Out, Layer + 5, Geo, PA, 4.f, Petit.Get(), FLinearColor(0.22f, 0.22f, 0.24f));
					}
				}
			}

			// Objectif : pastille jaune, ramenee sur le bord du cercle s'il est loin
			FVector2D Cible;
			if (V && V->PositionObjectif(Cible))
			{
				FVector2f P = Ecran(Cible);
				const FVector2f D = P - C;
				if (D.Size() > R - 12.f)
				{
					P = C + D.GetSafeNormal() * (R - 12.f);
				}
				Boite(Out, Layer + 7, Geo, P, 11.f, Pastille.Get(), FLinearColor(1.f, 0.78f, 0.05f));
				Cercle(Out, Layer + 8, Geo, P, 10.5f, 1.5f, FLinearColor(0.15f, 0.10f, 0.f));
				Boite(Out, Layer + 8, Geo, P, 4.f, Petit.Get(), FLinearColor(0.15f, 0.10f, 0.f));
			}

			// Bord du cercle et "N" qui tourne avec la carte
			Cercle(Out, Layer + 9, Geo, C, R + 1.f, 4.f, FLinearColor(0.30f, 0.30f, 0.32f));
			{
				const FVector2f DirNord(static_cast<float>(FVector2D::DotProduct(FVector2D(0.0, 1.0), Droite)),
					static_cast<float>(-FVector2D::DotProduct(FVector2D(0.0, 1.0), Avant)));
				const FVector2f PN = C + DirNord.GetSafeNormal() * (R + 2.f);
				Boite(Out, Layer + 10, Geo, PN, 11.f, Pastille.Get(), FLinearColor(0.07f, 0.08f, 0.10f));
				const FSlateFontInfo Police = FCoreStyle::GetDefaultFontStyle("Bold", 10);
				FSlateDrawElement::MakeText(Out, Layer + 11, Geo.ToPaintGeometry(FVector2f(14.f, 16.f), FSlateLayoutTransform(PN - FVector2f(4.5f, 8.f))),
					FString(TEXT("N")), Police, ESlateDrawEffect::None, FLinearColor::White);
			}

			// Limitation de vitesse de la rue ou on roule (panneau rond en bas a droite de la carte)
			if (V && Voiture)
			{
				const FVector2f PL = C + FVector2f(R * 0.74f, R * 0.74f);
				Boite(Out, Layer + 10, Geo, PL, 18.f, Limitation.Get(), FLinearColor(0.97f, 0.97f, 0.97f));
				Cercle(Out, Layer + 11, Geo, PL, 15.5f, 4.5f, FLinearColor(0.80f, 0.04f, 0.04f));
				const int32 Limite = V->LimiteVitesse(Voiture->GetActorLocation());
				const FSlateFontInfo Police = FCoreStyle::GetDefaultFontStyle("Bold", 11);
				const FString Texte = FString::FromInt(Limite);
				FSlateDrawElement::MakeText(Out, Layer + 12, Geo.ToPaintGeometry(FVector2f(24.f, 18.f), FSlateLayoutTransform(PL - FVector2f(8.5f, 9.f))),
					Texte, Police, ESlateDrawEffect::None, FLinearColor::Black);
			}

			// La fleche bleue, toujours vers le haut
			{
				const TArray<FVector2f> Fleche = { { 0.f, -13.f }, { 10.f, 11.f }, { 0.f, 5.f }, { -10.f, 11.f } };
				TArray<FVector2f> Grande;
				for (const FVector2f& P : Fleche)
				{
					Grande.Add(FVector2f(P.X * 1.35f, P.Y * 1.35f + 0.5f));
				}
				Remplir(Out, Layer + 13, Geo, C, Grande, FLinearColor::White);
				Remplir(Out, Layer + 14, Geo, C, Fleche, FLinearColor(0.10f, 0.45f, 1.0f));
			}
			return Layer + 14;
		}

	private:
		TWeakObjectPtr<AGenerateurVille> Ville;
		FDonneesCarte Donnees;
		TUniquePtr<FSlateRoundedBoxBrush> Disque, Pastille, Point, Petit, Limitation;
		mutable FVector2D Ici = FVector2D::ZeroVector;
		mutable FVector2D Avant = FVector2D(0.0, 1.0);

		/** Un disque (pinceau arrondi de meme rayon) centre sur P. */
		static void Boite(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& P, float Rayon, const FSlateBrush* Brosse,
			const FLinearColor& Couleur)
		{
			const float Cote = 2.f * Rayon;
			FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(FVector2f(Cote, Cote), FSlateLayoutTransform(P - FVector2f(Cote * 0.5f, Cote * 0.5f))),
				Brosse, ESlateDrawEffect::None, Couleur);
		}

		/** Un cercle (contour seulement) de rayon Rayon centre sur P. */
		static void Cercle(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& P, float Rayon, float Epaisseur,
			const FLinearColor& Couleur)
		{
			TArray<FVector2f> Points;
			const int32 Nb = Rayon > 30.f ? 96 : 24;
			for (int32 i = 0; i <= Nb; ++i)
			{
				const float A = 2.f * PI * i / Nb;
				Points.Add(P + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Rayon);
			}
			FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Couleur, true, Epaisseur);
		}

		/** Coupe le segment [A,B] au disque de centre C et rayon R. Faux s'il est entierement dehors. */
		static bool Couper(const FVector2f& C, float R, FVector2f& A, FVector2f& B)
		{
			const FVector2f D = B - A;
			const FVector2f F = A - C;
			const float a = D.SizeSquared();
			const float b = 2.f * FVector2f::DotProduct(F, D);
			const float c = F.SizeSquared() - R * R;
			if (a < 1e-6f)
			{
				return c <= 0.f;
			}
			const float Delta = b * b - 4.f * a * c;
			if (Delta <= 0.f)
			{
				return false;
			}
			const float Racine = FMath::Sqrt(Delta);
			const float T0 = FMath::Max((-b - Racine) / (2.f * a), 0.f);
			const float T1 = FMath::Min((-b + Racine) / (2.f * a), 1.f);
			if (T0 >= T1)
			{
				return false;
			}
			const FVector2f A0 = A;
			A = A0 + D * T0;
			B = A0 + D * T1;
			return true;
		}

		/** Trace une ligne (en m) dans le cercle, en morceaux continus. */
		template<typename FVersEcran>
		void Polyligne(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const TArray<FVector2D>& Points, const FVersEcran& Ecran,
			double Vue, float Rayon, float Epaisseur, const FLinearColor& Couleur) const
		{
			const FVector2f C(TailleCarte * 0.5f, TailleCarte * 0.5f);
			TArray<FVector2f> Morceau;
			auto Finir = [&]()
			{
				if (Morceau.Num() >= 2)
				{
					FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Morceau, ESlateDrawEffect::None, Couleur, true, Epaisseur);
				}
				Morceau.Reset();
			};
			for (int32 i = 0; i + 1 < Points.Num(); ++i)
			{
				if (DistanceSegment(Ici, Points[i], Points[i + 1]) > Vue)
				{
					Finir();
					continue;
				}
				FVector2f A = Ecran(Points[i]);
				FVector2f B = Ecran(Points[i + 1]);
				const FVector2f A0 = A, B0 = B;
				if (!Couper(C, Rayon - Epaisseur * 0.5f, A, B))
				{
					Finir();
					continue;
				}
				if (Morceau.Num() == 0 || !A.Equals(A0, 0.01f))
				{
					Finir();
					Morceau.Add(A);
				}
				Morceau.Add(B);
				if (!B.Equals(B0, 0.01f))
				{
					Finir();
				}
			}
			Finir();
		}

		/** Remplit un polygone (coordonnees autour de Centre) par lignes horizontales. */
		static void Remplir(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Centre, const TArray<FVector2f>& Poly,
			const FLinearColor& Couleur)
		{
			float YMin = TNumericLimits<float>::Max(), YMax = -TNumericLimits<float>::Max();
			for (const FVector2f& P : Poly)
			{
				YMin = FMath::Min(YMin, P.Y);
				YMax = FMath::Max(YMax, P.Y);
			}
			for (float Y = YMin + 0.25f; Y < YMax; Y += 0.5f)
			{
				TArray<float> Xs;
				for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
				{
					const FVector2f& A = Poly[i];
					const FVector2f& B = Poly[j];
					if ((A.Y > Y) != (B.Y > Y))
					{
						Xs.Add(A.X + (Y - A.Y) * (B.X - A.X) / (B.Y - A.Y));
					}
				}
				Xs.Sort();
				for (int32 k = 0; k + 1 < Xs.Num(); k += 2)
				{
					const TArray<FVector2f> Trait = { Centre + FVector2f(Xs[k], Y), Centre + FVector2f(Xs[k + 1], Y) };
					FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Trait, ESlateDrawEffect::None, Couleur, true, 1.f);
				}
			}
		}

		void DessinerIcone(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& P, EIcone Type) const
		{
			if (Type == EIcone::Station)
			{
				// Petite pastille verte avec une pompe blanche
				Boite(Out, Layer, Geo, P, 7.f, Point.Get(), FLinearColor(0.15f, 0.75f, 0.10f));
				Traits(Out, Layer + 1, Geo, P, { { { -2.5f, 4.f }, { -2.5f, -3.5f }, { 1.5f, -3.5f }, { 1.5f, 4.f } }, { { 1.5f, -1.5f }, { 3.5f, -0.5f }, { 3.5f, 3.f } } }, 1.3f);
				return;
			}
			// Pastille sombre bordee de blanc, avec le dessin du monument en blanc
			Boite(Out, Layer, Geo, P, 11.f, Pastille.Get(), FLinearColor(0.36f, 0.36f, 0.38f));
			Cercle(Out, Layer + 1, Geo, P, 10.5f, 1.5f, FLinearColor::White);
			switch (Type)
			{
			case EIcone::TourEiffel:
				Traits(Out, Layer + 2, Geo, P, { { { -5.f, 7.f }, { -1.f, -3.f }, { 0.f, -8.f }, { 1.f, -3.f }, { 5.f, 7.f } }, { { -3.5f, 3.f }, { 3.5f, 3.f } }, { { -1.6f, -2.f }, { 1.6f, -2.f } } }, 1.4f);
				break;
			case EIcone::Arc:
				Traits(Out, Layer + 2, Geo, P, { { { -6.f, 6.f }, { -6.f, -5.f }, { 6.f, -5.f }, { 6.f, 6.f } }, { { -2.f, 6.f }, { -2.f, 0.f }, { 0.f, -2.f }, { 2.f, 0.f }, { 2.f, 6.f } }, { { -6.f, -2.5f }, { 6.f, -2.5f } } }, 1.4f);
				break;
			case EIcone::NotreDame:
				Traits(Out, Layer + 2, Geo, P, { { { -6.f, 6.f }, { -6.f, -5.f }, { -2.5f, -5.f }, { -2.5f, 6.f } }, { { 2.5f, 6.f }, { 2.5f, -5.f }, { 6.f, -5.f }, { 6.f, 6.f } }, { { -2.5f, -1.f }, { 2.5f, -1.f } }, { { -1.f, 6.f }, { -1.f, 2.5f }, { 0.f, 1.5f }, { 1.f, 2.5f }, { 1.f, 6.f } } }, 1.3f);
				break;
			case EIcone::Louvre:
				Traits(Out, Layer + 2, Geo, P, { { { -7.f, 5.f }, { 0.f, -6.f }, { 7.f, 5.f }, { -7.f, 5.f } }, { { -3.5f, -0.5f }, { 3.5f, -0.5f } } }, 1.4f);
				break;
			case EIcone::GrandeArche:
				Traits(Out, Layer + 2, Geo, P, { { { -6.f, 6.f }, { -6.f, -6.f }, { 6.f, -6.f }, { 6.f, 6.f }, { -6.f, 6.f } }, { { -3.f, 6.f }, { -3.f, -3.f }, { 3.f, -3.f }, { 3.f, 6.f } } }, 1.4f);
				break;
			case EIcone::Obelisque:
				Traits(Out, Layer + 2, Geo, P, { { { -2.f, 6.f }, { -1.5f, -4.f }, { 0.f, -7.f }, { 1.5f, -4.f }, { 2.f, 6.f } }, { { -4.f, 6.f }, { 4.f, 6.f } } }, 1.4f);
				break;
			case EIcone::Colonne:
				Traits(Out, Layer + 2, Geo, P, { { { 0.f, 6.f }, { 0.f, -5.f } }, { { -3.f, 6.f }, { 3.f, 6.f } }, { { -2.f, -5.f }, { 2.f, -5.f } }, { { 0.f, -5.f }, { 0.f, -8.f } } }, 1.6f);
				break;
			default:
				break;
			}
		}

		static void Traits(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& P, const TArray<TArray<FVector2f>>& Lignes, float Epaisseur)
		{
			for (const TArray<FVector2f>& Ligne : Lignes)
			{
				TArray<FVector2f> Points;
				for (const FVector2f& Q : Ligne)
				{
					Points.Add(P + Q);
				}
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, FLinearColor::White, true, Epaisseur);
			}
		}
	};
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
	PlacerLimitations();
	PlacerJeu();
	CreerCirculation();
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
	if (MiniCarte.IsValid() && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(MiniCarte.ToSharedRef());
	}
	Affichage.Reset();
	MiniCarte.Reset();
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

int32 AGenerateurVille::Pave(UInstancedStaticMeshComponent* Ism, const FVector& Centre, const FVector& Taille, float Lacet, float Tangage)
{
	// Les formes de base font 100 cm de cote
	return Ism->AddInstance(FTransform(FRotator(Tangage, Lacet, 0.f), Centre, Taille / 100.0), true);
}

int32 AGenerateurVille::NouveauCassable(const FVector2D& P)
{
	FCassable C;
	C.P = P;
	const int32 Index = Cassables.Add(C);
	CasesCassables.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / 20.0), FMath::FloorToInt(P.Y / 20.0))).Add(Index);
	return Index;
}

void AGenerateurVille::AjouterPiece(int32 Cassable, UInstancedStaticMeshComponent* Ism, int32 Instance)
{
	if (Cassables.IsValidIndex(Cassable) && Ism && Instance != INDEX_NONE)
	{
		Cassables[Cassable].Pieces.Add(TPair<UInstancedStaticMeshComponent*, int32>(Ism, Instance));
	}
}

void AGenerateurVille::CasserObjets(float DeltaSeconds)
{
	APawn* V = UGameplayStatics::GetPlayerPawn(this, 0);
	UPrimitiveComponent* Corps = V ? Cast<UPrimitiveComponent>(V->GetRootComponent()) : nullptr;
	if (!Corps || !Corps->IsSimulatingPhysics())
	{
		return;
	}
	const FVector Vitesse = Corps->GetPhysicsLinearVelocity();
	const double V2D = Vitesse.Size2D();
	if (V2D < SeuilCasse)
	{
		return; // trop lent : on cogne, on ne casse pas
	}
	const FVector Ici = V->GetActorLocation();
	const FVector Avant = V->GetActorForwardVector().GetSafeNormal2D();
	const FVector Droite(-Avant.Y, Avant.X, 0.0);
	const FVector2D IciM(Ici.X / M, -Ici.Y / M);
	const FIntPoint Case(FMath::FloorToInt(IciM.X / 20.0), FMath::FloorToInt(IciM.Y / 20.0));
	const double Devant = 240.0 + V2D * DeltaSeconds * 2.0; // on anticipe un peu, pour ne pas se faire stopper net
	for (int32 dx = -1; dx <= 1; ++dx)
	{
		for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* Liste = CasesCassables.Find(Case + FIntPoint(dx, dy));
			if (!Liste)
			{
				continue;
			}
			for (int32 i : *Liste)
			{
				if (Cassables[i].bCasse)
				{
					continue;
				}
				const FVector D = Monde(Cassables[i].P, Ici.Z) - Ici;
				const double X = FVector::DotProduct(D, Avant);
				const double Y = FVector::DotProduct(D, Droite);
				if (X > -230.0 && X < Devant && FMath::Abs(Y) < 125.0)
				{
					Casser(i, Vitesse);
					Corps->SetPhysicsLinearVelocity(Corps->GetPhysicsLinearVelocity() * 0.94f); // petit choc
				}
			}
		}
	}
}

void AGenerateurVille::Casser(int32 Index, const FVector& VitesseVoiture)
{
	FCassable& C = Cassables[Index];
	C.bCasse = true;
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const TPair<UInstancedStaticMeshComponent*, int32>& Piece : C.Pieces)
	{
		UInstancedStaticMeshComponent* Ism = Piece.Key;
		FTransform T;
		if (!Ism || !Ism->GetInstanceTransform(Piece.Value, T, true))
		{
			continue;
		}
		// Un debris qui vole (physique), a la place de l'instance
		if (AStaticMeshActor* Debris = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), T.GetLocation(), T.Rotator(), Parametres))
		{
			UStaticMeshComponent* Forme = Debris->GetStaticMeshComponent();
			Forme->SetMobility(EComponentMobility::Movable);
			Forme->SetStaticMesh(Ism->GetStaticMesh());
			Forme->SetMaterial(0, Ism->GetMaterial(0));
			Debris->SetActorScale3D(T.GetScale3D());
			Forme->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
			Forme->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore); // la voiture passe a travers les debris
			Forme->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Forme->SetSimulatePhysics(true);
			Forme->SetMassOverrideInKg(NAME_None, 60.f, true);
			const FVector Pousse = VitesseVoiture * FMath::FRandRange(0.55f, 0.85f) + FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(250.f, 500.f));
			Forme->AddImpulse(Pousse, NAME_None, true);
			Forme->AddAngularImpulseInDegrees(FVector(FMath::FRandRange(-400.f, 400.f), FMath::FRandRange(-400.f, 400.f), FMath::FRandRange(-200.f, 200.f)), NAME_None, true);
			Debris->SetLifeSpan(15.f);
		}
		// L'instance d'origine part sous terre (sans changer les numeros des autres)
		T.SetLocation(T.GetLocation() - FVector(0.0, 0.0, 100000.0));
		Ism->UpdateInstanceTransform(Piece.Value, T, true, true, true);
	}
	for (const TWeakObjectPtr<USceneComponent>& Extra : C.Extras)
	{
		if (Extra.IsValid())
		{
			Extra->SetVisibility(false, true);
		}
	}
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
	const FLinearColor Noir(0.035f, 0.035f, 0.038f);
	UInstancedStaticMeshComponent* Bitume = Couche(Cube, Noir, true);
	UInstancedStaticMeshComponent* BitumeRond = Couche(Cylindre, Noir, true);
	UInstancedStaticMeshComponent* Trott = Couche(Cube, FLinearColor(0.42f, 0.40f, 0.37f), true);
	UInstancedStaticMeshComponent* Ligne = Couche(Cube, FLinearColor(0.85f, 0.85f, 0.82f), false);
	UInstancedStaticMeshComponent* Parapet = Couche(Cube, FLinearColor(0.55f, 0.50f, 0.42f), true);
	UInstancedStaticMeshComponent* Gazon = Couche(Cylindre, FLinearColor(0.10f, 0.24f, 0.06f), true);
	UInstancedStaticMeshComponent* Bordure = Couche(Cylindre, FLinearColor(0.42f, 0.40f, 0.37f), true);

	const TArray<FRue>& Liste = Rues();
	for (int32 Index = 0; Index < Liste.Num(); ++Index)
	{
		const FRue& R = Liste[Index];
		const FTrace& T = Traces()[Index];
		const double DemiL = R.Largeur * 0.5;

		// La chaussee : un pave par troncon (dessus a +3 cm), et un disque a chaque jointure pour boucher les virages
		for (int32 k = 0; k + 1 < T.Points.Num(); ++k)
		{
			const FVector2D A = T.Points[k], B = T.Points[k + 1];
			const FVector2D Dir = (B - A).GetSafeNormal();
			Pave(Bitume, Monde((A + B) * 0.5, -7.0), FVector((FVector2D::Distance(A, B) + 0.3) * M, R.Largeur * M, 20.0), LacetDe(Dir));
			if (k > 0)
			{
				Pave(BitumeRond, Monde(A, -7.5), FVector(R.Largeur * M, R.Largeur * M, 20.0));
			}
		}

		const double Debut = RayonCarrefour(R.A) + 2.0;
		const double Fin = T.Longueur - RayonCarrefour(R.B) - 2.0;

		// Trottoirs (par morceaux, interrompus aux croisements et sur les ponts) + parapets des ponts
		for (double s = Debut; s < Fin; s += 8.0)
		{
			const double Morceau = FMath::Min(8.0, Fin - s);
			FVector2D Centre, Dir;
			Echantillonner(Index, s + Morceau * 0.5, Centre, Dir);
			const FVector2D Gauche(-Dir.Y, Dir.X);
			for (int32 Cote = -1; Cote <= 1; Cote += 2)
			{
				const FVector2D P = Centre + Gauche * (Cote * (DemiL + Trottoir * 0.5));
				if (DistanceAuxRues(P, Index) < 0.5 || DistanceAuxCarrefours(P) < 0.0)
				{
					continue;
				}
				if (DistanceSeine(P) < LargeurSeine * 0.5 + 2.0)
				{
					// Sur un pont : un parapet au bord de la chaussee
					const FVector2D Bord = Centre + Gauche * (Cote * (DemiL + 0.4));
					Pave(Parapet, Monde(Bord, 55.0), FVector((Morceau + 0.4) * M, 0.6 * M, 110.0), LacetDe(Dir));
					continue;
				}
				Pave(Trott, Monde(P, -5.0), FVector((Morceau + 0.6) * M, Trottoir * M, 40.0), LacetDe(Dir));
			}
		}

		// Ligne centrale en pointilles
		for (double s = Debut; s < Fin - 3.0; s += 9.0)
		{
			FVector2D P, Dir;
			Echantillonner(Index, s + 1.5, P, Dir);
			if (DistanceAuxRues(P, Index) < 0.0)
			{
				continue;
			}
			Pave(Ligne, Monde(P, 4.0), FVector(3.0 * M, 0.15 * M, 2.0), LacetDe(Dir));
		}
	}

	// Ruelles pavees (raccourcis) : chaussee etroite, petits trottoirs
	UInstancedStaticMeshComponent* Paves = Couche(Cube, FLinearColor(0.09f, 0.08f, 0.075f), true);
	UInstancedStaticMeshComponent* PetitTrott = Couche(Cube, FLinearColor(0.38f, 0.36f, 0.33f), true);
	for (int32 k = 0; k < NbRuelles; ++k)
	{
		FVector2D A, B;
		BoutsRuelle(k, A, B);
		const FVector2D Dir = (B - A).GetSafeNormal();
		const FVector2D Gauche(-Dir.Y, Dir.X);
		const double L = FVector2D::Distance(A, B);
		Pave(Paves, Monde((A + B) * 0.5, -7.5), FVector(L * M, LargeurRuelle * M, 20.0), LacetDe(Dir));
		for (double s = 0.0; s < L; s += 6.0)
		{
			const double Morceau = FMath::Min(6.0, L - s);
			for (int32 Cote = -1; Cote <= 1; Cote += 2)
			{
				const FVector2D P = A + Dir * (s + Morceau * 0.5) + Gauche * (Cote * (LargeurRuelle * 0.5 + 1.25));
				if (DistanceAuxRues(P, IndexRuelle + k) < 0.3 || DistanceAuxCarrefours(P) < 0.0)
				{
					continue;
				}
				Pave(PetitTrott, Monde(P, -5.0), FVector((Morceau + 0.3) * M, 2.5 * M, 40.0), LacetDe(Dir));
			}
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

	// Arc de Triomphe (au centre de l'Etoile), dans l'axe des Champs-Elysees
	{
		const FVector2D C = Pos(Etoile);
		FVector2D P, Axe;
		Sortie(0, Etoile, 0.0, P, Axe);
		const float LacetAxe = LacetDe(Axe);
		// Le modele contient aussi la place autour : on decoupe l'Arc seul (50 m de haut comme le vrai)
		if (PoserModeleDecoupe(this, TEXT("/Game/Monuments/ArcDeTriomphe"), Monde(C, 30.0), 50.0, LacetAxe, true))
		{
			Message(TEXT("Monument : Arc de Triomphe (modele 3D)"), FColor::Green, 6.f);
		}
		else
		{
			// En blocs : deux piliers et l'attique, le passage dans l'axe de l'avenue
			const FVector2D Travers(-Axe.Y, Axe.X);
			const double Larg = 30.0, Prof = 15.0, Haut = 34.0;
			for (int32 Cote = -1; Cote <= 1; Cote += 2)
			{
				Pave(PierreCube, Monde(C + Travers * (Cote * Larg * 0.33), Haut * 0.35 * M), FVector(Prof * M, Larg * 0.34 * M, Haut * 0.7 * M), LacetAxe);
			}
			Pave(PierreCube, Monde(C, Haut * 0.85 * M), FVector(Prof * M, Larg * M, Haut * 0.3 * M), LacetAxe);
		}
	}

	// La Grande Arche de La Defense : un grand cube evide de marbre blanc (~110 m), dans l'axe
	{
		const FVector2D C = CentreGrandeArche();
		FVector2D P, Axe;
		Sortie(32, LaDefense, 0.0, P, Axe);
		const float LacetAxe = LacetDe(Axe);
		if (PoserModele(this, TEXT("/Game/Monuments/GrandeArche"), Monde(C), 110.0, LacetAxe, true))
		{
			Message(TEXT("Monument : Grande Arche (modele 3D)"), FColor::Green, 6.f);
		}
		else
		{
			UInstancedStaticMeshComponent* Marbre = Couche(Cube, FLinearColor(0.85f, 0.86f, 0.88f), true);
			UInstancedStaticMeshComponent* Verre = Couche(Cube, FLinearColor(0.10f, 0.16f, 0.22f), false);
			const FVector2D Travers(-Axe.Y, Axe.X);
			const double Cote = 110.0, Epaisseur = 18.0, Prof = 70.0;
			// Les deux montants
			for (int32 S = -1; S <= 1; S += 2)
			{
				const FVector2D Montant = C + Travers * (S * (Cote - Epaisseur) * 0.5);
				Pave(Marbre, Monde(Montant, Cote * 0.5 * M), FVector(Prof * M, Epaisseur * M, Cote * M), LacetAxe);
				// Facade vitree interieure
				Pave(Verre, Monde(C + Travers * (S * (Cote * 0.5 - Epaisseur - 0.3)), Cote * 0.5 * M), FVector(Prof * 0.9 * M, 0.5 * M, (Cote - 2.0 * Epaisseur) * M), LacetAxe);
			}
			// Le toit et le socle
			Pave(Marbre, Monde(C, (Cote - Epaisseur * 0.5) * M), FVector(Prof * M, Cote * M, Epaisseur * M), LacetAxe);
			Pave(Marbre, Monde(C, 3.0 * M), FVector(Prof * M, Cote * M, 6.0 * M), LacetAxe);
		}
	}

	// Notre-Dame de Paris
	{
		const FZone& Z = ZoneNotreDame;
		const float Lacet = LacetDe(Z.Axe());
		if (PoserModele(this, TEXT("/Game/Monuments/NotreDame"), Monde(Z.Centre), 69.0, Lacet, false, Z.Long, Z.Larg))
		{
			Message(TEXT("Monument : Notre-Dame (modele 3D)"), FColor::Green, 6.f);
		}
		else
		{
			// En blocs : la nef, les deux tours a l'ouest, le choeur arrondi et la fleche
			const FVector2D A = Z.Axe(), N(-A.Y, A.X);
			Pave(PierreCube, Monde(Z.Centre + A * 8.0, 17.0 * M), FVector(96.0 * M, 36.0 * M, 34.0 * M), Lacet);
			for (int32 S = -1; S <= 1; S += 2)
			{
				Pave(PierreCube, Monde(Z.Centre - A * 50.0 + N * (S * 12.0), 34.5 * M), FVector(16.0 * M, 15.0 * M, 69.0 * M), Lacet);
			}
			Pave(PierreCyl, Monde(Z.Centre + A * 56.0, 15.0 * M), FVector(36.0 * M, 36.0 * M, 30.0 * M));
			Pave(Or, Monde(Z.Centre + A * 10.0, 50.0 * M), FVector(6.0 * M, 6.0 * M, 32.0 * M));
		}
	}

	// Le Louvre
	{
		const FZone& Z = ZoneLouvre;
		const float Lacet = LacetDe(Z.Axe());
		// Le modele "The Louvre" importe est une capture du quartier (morceaux dechires, flottants) : on garde
		// la version construite, plus propre
		{
			// En blocs : palais en U ouvert vers les Tuileries, toits en zinc, et la pyramide de verre
			UInstancedStaticMeshComponent* Zinc = Couche(Cube, FLinearColor(0.33f, 0.36f, 0.40f), false);
			UInstancedStaticMeshComponent* Pyramide = Couche(Cone, FLinearColor(0.35f, 0.45f, 0.52f), true);
			const FVector2D A = Z.Axe(), N(-A.Y, A.X);
			const double Aile = 26.0, H = 24.0;
			for (int32 S = -1; S <= 1; S += 2)
			{
				const FVector2D C = Z.Centre + N * (S * (Z.Larg - Aile) * 0.5);
				Pave(PierreCube, Monde(C, H * 0.5 * M), FVector(Z.Long * M, Aile * M, H * M), Lacet);
				Pave(Zinc, Monde(C, (H + 3.0) * M), FVector((Z.Long - 2.0) * M, (Aile - 6.0) * M, 6.0 * M), Lacet);
			}
			const FVector2D Est = Z.Centre + A * ((Z.Long - Aile) * 0.5);
			Pave(PierreCube, Monde(Est, H * 0.5 * M), FVector(Aile * M, Z.Larg * M, H * M), Lacet);
			Pave(Zinc, Monde(Est, (H + 3.0) * M), FVector((Aile - 6.0) * M, (Z.Larg - 2.0) * M, 6.0 * M), Lacet);
			Pave(Pyramide, Monde(Z.Centre - A * (Z.Long * 0.25), 10.5 * M), FVector(35.0 * M, 35.0 * M, 21.0 * M), Lacet + 45.f);
		}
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
		if (PoserModele(this, TEXT("/Game/Monuments/TourEiffel"), Monde(C), 270.0, 0.f, false, 105.0, 105.0))
		{
			Message(TEXT("Monument : tour Eiffel (modele 3D)"), FColor::Green, 6.f);
			return;
		}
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
		FString Nom;
		UClass* Classe = nullptr;
		FVector Centre = FVector::ZeroVector; // centre de la boite par rapport a l'origine de l'acteur
		FVector Taille = FVector::ZeroVector; // en m
		double Bas = 0.0;                     // bas de la boite par rapport a l'origine (cm)
		double BasBoite = 0.0;                // bas de la boite entiere (pour la fiche)
		double Echelle = 1.0;                 // reduction appliquee (immeubles moyens ramenes a la hauteur parisienne)
	};
	TArray<FModele> Tous;
	FString Fiche = TEXT("Modeles City Sample Buildings (largeur x profondeur x hauteur, en m)\n");

	UWorld* W = GetWorld();
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Mesure de chaque modele : pose une fois a l'origine, boite des seuls morceaux de batiment (meshes),
	// en ignorant ce qui est loin du batiment (aides d'edition), puis supprime.
	for (const TCHAR* Chemin : ModelesImmeubles)
	{
		const FString Nom = FPaths::GetBaseFilename(Chemin);
		const FString Complet = FString::Printf(TEXT("/Game/CitySampleBuildings/Building/Library/%s.%s_C"), Chemin, *Nom);
		UClass* Classe = LoadClass<AActor>(nullptr, *Complet);
		if (!Classe)
		{
			Fiche += FString::Printf(TEXT("%-52s introuvable\n"), *Nom);
			continue;
		}
		AActor* Essai = W->SpawnActor<AActor>(Classe, FVector::ZeroVector, FRotator::ZeroRotator, Parametres);
		if (!Essai)
		{
			Fiche += FString::Printf(TEXT("%-52s impossible a poser\n"), *Nom);
			continue;
		}
		FBox Boite(ForceInit);
		int32 NbMorceaux = 0;
		TMap<int32, FVector2D> Bas; // par tranche de 50 cm : (poids des morceaux qui commencent la, plus bas Z)
		// Les morceaux du batiment, y compris ceux des acteurs enfants (rez-de-chaussee, devantures...)
		TArray<UStaticMeshComponent*> Meshes;
		Essai->GetComponents(Meshes);
		TArray<AActor*> Enfants;
		Essai->GetAttachedActors(Enfants, true, true);
		for (AActor* Enfant : Enfants)
		{
			TArray<UStaticMeshComponent*> MeshesEnfant;
			Enfant->GetComponents(MeshesEnfant);
			Meshes.Append(MeshesEnfant);
		}
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			// Pas les aides invisibles (volumes, occulteurs, morceaux d'edition) : elles descendent parfois
			// sous le trottoir et faisaient flotter l'immeuble
			if (!Mesh->GetStaticMesh() || !Mesh->IsVisible() || Mesh->IsEditorOnly())
			{
				continue;
			}
			if (const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(Mesh))
			{
				if (Ism->GetInstanceCount() == 0)
				{
					continue;
				}
			}
			Mesh->UpdateBounds();
			const FBox B = Mesh->Bounds.GetBox();
			if (!B.IsValid || B.GetCenter().Size() > 30000.0 || B.GetSize().GetMax() > 40000.0)
			{
				continue; // loin ou demesure : pas un morceau du batiment
			}
			Boite += B;
			++NbMorceaux;
			// Le bas de chaque morceau (chaque instance pour les meshes instancies), pese par sa largeur
			const FBox Forme = Mesh->GetStaticMesh()->GetBounds().GetBox();
			auto Noter = [&Bas](const FBox& P)
			{
				const double Poids = FMath::Min(FMath::Max(P.GetSize().X, P.GetSize().Y), 3000.0);
				const int32 Case = FMath::FloorToInt(P.Min.Z / 50.0);
				FVector2D& Entree = Bas.FindOrAdd(Case, FVector2D(0.0, P.Min.Z));
				Entree.X += Poids;
				Entree.Y = FMath::Min(Entree.Y, P.Min.Z);
			};
			if (const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(Mesh))
			{
				for (int32 i = 0; i < Ism->GetInstanceCount(); ++i)
				{
					FTransform T;
					if (Ism->GetInstanceTransform(i, T, true))
					{
						// (boite transformee a la main : FBox::TransformBy entre en conflit avec notre constante M)
						FBox Instance(ForceInit);
						for (int32 Coin = 0; Coin < 8; ++Coin)
						{
							const FVector Local((Coin & 1) ? Forme.Max.X : Forme.Min.X, (Coin & 2) ? Forme.Max.Y : Forme.Min.Y, (Coin & 4) ? Forme.Max.Z : Forme.Min.Z);
							Instance += T.TransformPosition(Local);
						}
						Noter(Instance);
					}
				}
			}
			else
			{
				Noter(B);
			}
		}
		// Le vrai pied de l'immeuble : la plus basse "rangee" de morceaux qui pese au moins 30 % de la rangee
		// la plus fournie. Les quelques morceaux isoles plus bas (tuyaux, aides, socles d'un autre kit) sont
		// ignores : c'etaient eux qui faisaient flotter les tours de La Defense de plusieurs metres.
		double Pied = Boite.Min.Z;
		{
			double Max = 0.0;
			for (const TPair<int32, FVector2D>& Case : Bas)
			{
				Max = FMath::Max(Max, Case.Value.X);
			}
			TArray<int32> Cases;
			Bas.GetKeys(Cases);
			Cases.Sort();
			for (int32 Case : Cases)
			{
				if (Bas[Case].X >= 0.3 * Max)
				{
					Pied = Bas[Case].Y;
					break;
				}
			}
		}
		for (AActor* Enfant : Enfants)
		{
			Enfant->Destroy();
		}
		Essai->Destroy();
		if (!Boite.IsValid || Boite.GetSize().X < 300.0 || Boite.GetSize().Y < 300.0 || Boite.GetSize().Z < 300.0)
		{
			Fiche += FString::Printf(TEXT("%-52s vide ou trop petit (%d morceaux)\n"), *Nom, NbMorceaux);
			continue;
		}
		FModele Modele;
		Modele.Nom = Nom;
		Modele.Classe = Classe;
		Modele.Centre = Boite.GetCenter();
		Modele.Taille = Boite.GetSize() / M;
		Modele.Bas = Pied;
		Modele.BasBoite = Boite.Min.Z;
		Tous.Add(Modele);
	}
	NbModeles = Tous.Num();

	// Paris : les immeubles pas trop hauts et pas trop massifs, tels quels. Les immeubles moyens (jusqu'a ~62 m,
	// pas les tours) vont aussi dans Paris, reduits pour retomber a une hauteur haussmannienne (24-36 m) :
	// sinon Paris n'aurait que les 6 petits immeubles NYA et ce serait repetitif.
	// La Defense : les tours et tous les immeubles hauts ou moyens, a taille reelle.
	TArray<FModele> Paris, Defense;
	FString Reduits;
	for (const FModele& Mo : Tous)
	{
		const bool bTour = Mo.Nom.Contains(TEXT("Tower"));
		const double Emprise = FMath::Max(Mo.Taille.X, Mo.Taille.Y);
		if (!bTour && Mo.Taille.Z <= HauteurParis && Emprise < 90.0)
		{
			Paris.Add(Mo);
			continue;
		}
		Defense.Add(Mo);
		if (!bTour && Mo.Taille.Z <= 62.0 && Emprise <= 120.0 && Mo.Taille.Z >= 15.0)
		{
			FModele Petit = Mo;
			Petit.Echelle = FMath::Clamp(34.0 / Mo.Taille.Z, 0.6, 1.0);
			Petit.Taille *= Petit.Echelle;
			Petit.Centre *= Petit.Echelle;
			Petit.Bas *= Petit.Echelle;
			Paris.Add(Petit);
			Reduits += FString::Printf(TEXT("%-52s reduit a %.0f %% pour Paris : %5.0f x %5.0f x %5.0f\n"), *Mo.Nom, Petit.Echelle * 100.0,
				Petit.Taille.X, Petit.Taille.Y, Petit.Taille.Z);
		}
	}
	if (Paris.Num() < 6)
	{
		// Pas assez d'immeubles bas : on prend les 8 moins hauts
		Paris = Tous;
		Paris.Sort([](const FModele& X, const FModele& Y) { return X.Taille.Z < Y.Taille.Z; });
		Paris.SetNum(FMath::Min(Paris.Num(), 8));
	}
	if (Defense.Num() == 0)
	{
		Defense = Tous;
	}

	// Fiche des modeles, dans le dossier du projet (ModelesVille.txt)
	for (const FModele& Mo : Tous)
	{
		Fiche += FString::Printf(TEXT("%-52s %5.0f x %5.0f x %5.0f   pied %6.0f cm (boite %6.0f)   %s\n"), *Mo.Nom, Mo.Taille.X, Mo.Taille.Y, Mo.Taille.Z, Mo.Bas, Mo.BasBoite,
			Paris.ContainsByPredicate([&Mo](const FModele& X) { return X.Nom == Mo.Nom && X.Echelle == 1.0; }) ? TEXT("Paris") : TEXT("La Defense"));
	}
	Fiche += TEXT("\n") + Reduits;
	FFileHelper::SaveStringToFile(Fiche, *(FPaths::ProjectDir() / TEXT("ModelesVille.txt")));

	// Tirage "en sac" : tous les modeles passent avant qu'un meme modele revienne, jamais deux fois de suite
	FRandomStream Hasard(1871);
	auto Tirer = [&Hasard](const TArray<FModele>& Liste, TArray<int32>& Sac, int32& Dernier) -> const FModele&
	{
		if (Sac.Num() == 0)
		{
			for (int32 i = 0; i < Liste.Num(); ++i)
			{
				Sac.Add(i);
			}
			for (int32 i = Sac.Num() - 1; i > 0; --i)
			{
				Sac.Swap(i, Hasard.RandRange(0, i));
			}
		}
		int32 Choix = Sac.Pop();
		if (Choix == Dernier && Sac.Num() > 0)
		{
			const int32 Autre = Sac.Pop();
			Sac.Add(Choix);
			Choix = Autre;
		}
		Dernier = Choix;
		return Liste[Choix];
	};
	TArray<int32> SacParis, SacDefense;
	int32 DernierParis = -1, DernierDefense = -1;

	// Rectangles deja occupes, ranges par cases de 100 m pour aller vite
	TArray<FRect> Poses;
	TMap<FIntPoint, TArray<int32>> Cases;
	auto CaseDe = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt(P.X / 100.0), FMath::FloorToInt(P.Y / 100.0)); };
	auto Chevauche = [&](const FRect& R) -> bool
	{
		const FIntPoint C = CaseDe(R.Centre);
		for (int32 dx = -1; dx <= 1; ++dx)
		{
			for (int32 dy = -1; dy <= 1; ++dy)
			{
				if (const TArray<int32>* Liste = Cases.Find(C + FIntPoint(dx, dy)))
				{
					for (int32 i : *Liste)
					{
						if (R.Chevauche(Poses[i]))
						{
							return true;
						}
					}
				}
			}
		}
		return false;
	};
	auto Ajouter = [&](const FRect& R)
	{
		Cases.FindOrAdd(CaseDe(R.Centre)).Add(Poses.Add(R));
	};
	auto RectLibre = [&](const FRect& R, double Marge, int32 Precision = 4) -> bool
	{
		for (int32 i = 0; i <= Precision; ++i)
		{
			for (int32 j = 0; j <= Precision; ++j)
			{
				const FVector2D P = R.Centre + R.Axe * (R.DemiL * (2.0 * i / Precision - 1.0)) + R.Normale() * (R.DemiP * (2.0 * j / Precision - 1.0));
				if (!PointLibre(P, Marge))
				{
					return false;
				}
			}
		}
		return !Chevauche(R);
	};

	// --- 1. Facades des immeubles du pack, le long des rues et des ruelles ---
	struct FVoie
	{
		int32 Rue = -1;        // rue principale (ou -1 pour une ruelle)
		int32 Ruelle = -1;
		double Largeur = 0.0;
		double Longueur = 0.0;
		double Debut = 0.0;
		double Fin = 0.0;
	};
	TArray<FVoie> Voies;
	const TArray<FRue>& Liste = Rues();
	for (int32 Index = 0; Index < Liste.Num(); ++Index)
	{
		FVoie Voie;
		Voie.Rue = Index;
		Voie.Largeur = Liste[Index].Largeur;
		Voie.Longueur = LongueurRue(Index);
		Voie.Debut = RayonCarrefour(Liste[Index].A) + Trottoir + 4.0;
		Voie.Fin = Voie.Longueur - RayonCarrefour(Liste[Index].B) - Trottoir - 4.0;
		Voies.Add(Voie);
	}
	for (int32 k = 0; k < NbRuelles; ++k)
	{
		FVector2D A, B;
		BoutsRuelle(k, A, B);
		FVoie Voie;
		Voie.Ruelle = k;
		Voie.Largeur = LargeurRuelle - 2.5; // petits trottoirs : les immeubles sont plus pres
		Voie.Longueur = FVector2D::Distance(A, B);
		Voie.Debut = Liste[Ruelles[k].RueA].Largeur * 0.5 + Trottoir + 3.0;
		Voie.Fin = Voie.Longueur - Liste[Ruelles[k].RueB].Largeur * 0.5 - Trottoir - 3.0;
		Voies.Add(Voie);
	}
	auto Suivre = [](const FVoie& Voie, double s, FVector2D& P, FVector2D& Dir)
	{
		if (Voie.Rue >= 0)
		{
			Echantillonner(Voie.Rue, s, P, Dir);
			return;
		}
		FVector2D A, B;
		BoutsRuelle(Voie.Ruelle, A, B);
		Dir = (B - A).GetSafeNormal();
		P = A + Dir * s;
	};

	// Socle sous chaque immeuble : les modeles du pack (surtout les immeubles new-yorkais) s'arretent un peu
	// au-dessus du niveau de la rue, on voyait le jour dessous. Un socle de pierre en retrait bouche cet espace.
	UInstancedStaticMeshComponent* Socle = Couche(Cube, FLinearColor(0.30f, 0.29f, 0.27f), true);

	if (Paris.Num() > 0)
	{
		for (const FVoie& Voie : Voies)
		{
			for (int32 Cote = -1; Cote <= 1; Cote += 2)
			{
				double s = Voie.Debut;
				while (s < Voie.Fin)
				{
					FVector2D Ici, DirIci;
					Suivre(Voie, s, Ici, DirIci);
					const FVector2D GaucheIci(-DirIci.Y, DirIci.X);
					const bool bDefense = Ici.X < -2350.0 && Ici.Y > 900.0;
					// Des immeubles dans Paris (a l'interieur du peripherique) et a La Defense, pas au-dela
					if (!bDefense && !DansLaVille(Ici + GaucheIci * (Cote * (Voie.Largeur * 0.5 + 20.0))))
					{
						s += 10.0;
						continue;
					}

					// Jusqu'a 4 modeles essayes a cet endroit avant d'avancer
					bool bPose = false;
					for (int32 Essai = 0; Essai < 4 && !bPose; ++Essai)
					{
						const FModele& Mo = bDefense ? Tirer(Defense, SacDefense, DernierDefense) : Tirer(Paris, SacParis, DernierParis);
						const bool bTourner = Mo.Taille.Y > Mo.Taille.X; // la facade la plus longue cote rue
						const double Largeur = bTourner ? Mo.Taille.Y : Mo.Taille.X;
						const double Profondeur = bTourner ? Mo.Taille.X : Mo.Taille.Y;
						if (s + Largeur > Voie.Fin)
						{
							continue;
						}
						FVector2D Milieu, Dir;
						Suivre(Voie, s + Largeur * 0.5, Milieu, Dir);
						const FVector2D Gauche(-Dir.Y, Dir.X);
						FRect Rect;
						Rect.Axe = Dir;
						Rect.DemiL = Largeur * 0.5;
						Rect.DemiP = Profondeur * 0.5;
						Rect.Centre = Milieu + Gauche * (Cote * (Voie.Largeur * 0.5 + Trottoir + 0.5 + Profondeur * 0.5));
						if (!RectLibre(Rect, 0.3))
						{
							continue;
						}

						// Pose : la boite du modele est centree sur le rectangle, le bas au niveau de la rue (enfonce de 30 cm)
						const float Lacet = LacetDe(Dir) + (bTourner ? 90.f : 0.f) + (Cote > 0 ? 180.f : 0.f);
						const FRotator Rotation(0.f, Lacet, 0.f);
						const FVector Decalage = Rotation.RotateVector(FVector(Mo.Centre.X, Mo.Centre.Y, 0.0));
						FAPoser Place;
						Place.Classe = Mo.Classe;
						Place.Position = Monde(Rect.Centre, -Mo.Bas - 45.0) - Decalage; // enfonce de 45 cm : le pied est sous le trottoir (+15 cm)
						Place.Rotation = Rotation;
						Place.Centre = Monde(Rect.Centre);
						Place.Echelle = static_cast<float>(Mo.Echelle);
						APoser.Add(Place);
						Ajouter(Rect);
						// Socle de -20 cm a +3,2 m, 40 cm en retrait des facades (cache derriere elles plus haut)
						Pave(Socle, Monde(Rect.Centre, 150.0), FVector(FMath::Max(Largeur - 0.8, 1.0) * M, FMath::Max(Profondeur - 0.8, 1.0) * M, 340.0), LacetDe(Dir));
						s += Largeur + Hasard.FRandRange(0.3, 1.2);
						bPose = true;
					}
					if (!bPose)
					{
						s += 4.0;
					}
				}
			}
		}
	}

	// --- 2. Remplissage : des blocs d'immeubles simples partout ou il reste de la place (arriere des facades,
	//        coeurs d'ilots, banlieue au-dela du peripherique), pour qu'il n'y ait plus de terrain vide ---
	const FLinearColor Pierres[] = {
		FLinearColor(0.58f, 0.52f, 0.42f), FLinearColor(0.64f, 0.58f, 0.47f), FLinearColor(0.52f, 0.47f, 0.39f),
		FLinearColor(0.70f, 0.66f, 0.57f), FLinearColor(0.47f, 0.43f, 0.37f),
	};
	const FLinearColor Banlieue[] = {
		FLinearColor(0.62f, 0.60f, 0.56f), FLinearColor(0.45f, 0.30f, 0.24f), FLinearColor(0.70f, 0.68f, 0.62f),
		FLinearColor(0.38f, 0.38f, 0.40f),
	};
	const FLinearColor Zinc(0.33f, 0.36f, 0.40f);   // toits en zinc parisiens
	const FLinearColor Vitre(0.18f, 0.24f, 0.30f);  // tours de La Defense
	int32 NbBlocs = 0;
	const double Pas = 40.0;
	for (double X = -4400.0; X <= 4400.0; X += Pas)
	{
		for (double Y = -3400.0; Y <= 3400.0; Y += Pas)
		{
			const FVector2D Centre(X + Hasard.FRandRange(-6.0, 6.0), Y + Hasard.FRandRange(-6.0, 6.0));
			const double DistRue = DistanceAuxRues(Centre);
			if (DistRue < 22.0)
			{
				continue; // trop pres d'une rue : rien, ou deja une facade
			}
			const bool bDedans = DansLaVille(Centre);
			const bool bDefense = Centre.X < -2350.0 && Centre.Y > 900.0 && !bDedans;

			// Aligne sur la rue la plus proche (approximation : direction de la rue au point le plus proche)
			FVector2D Axe(1.0, 0.0);
			{
				double Meilleur = TNumericLimits<double>::Max();
				for (int32 i = 0; i < Liste.Num(); ++i)
				{
					const FTrace& T = Traces()[i];
					for (int32 k = 0; k + 1 < T.Points.Num(); k += 3)
					{
						const double D = FVector2D::DistSquared(Centre, T.Points[k]);
						if (D < Meilleur)
						{
							Meilleur = D;
							Axe = (T.Points[k + 1] - T.Points[k]).GetSafeNormal();
						}
					}
				}
			}

			FRect Rect;
			Rect.Centre = Centre;
			Rect.Axe = Axe;
			Rect.DemiL = Hasard.FRandRange(15.0, 19.0);
			Rect.DemiP = Hasard.FRandRange(15.0, 19.0);
			if (!RectLibre(Rect, 4.0, 2))
			{
				continue;
			}
			Ajouter(Rect);
			++NbBlocs;

			double Hauteur;
			FLinearColor Couleur;
			FLinearColor Toit = Zinc;
			if (bDefense)
			{
				Hauteur = Hasard.FRandRange(50.0, 140.0);
				Couleur = Vitre;
				Toit = FLinearColor(0.25f, 0.27f, 0.30f);
			}
			else if (bDedans)
			{
				Hauteur = Hasard.FRandRange(18.0, 27.0);
				Couleur = Pierres[Hasard.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Pierres)) - 1)];
			}
			else
			{
				Hauteur = Hasard.FRandRange(9.0, 24.0);
				Couleur = Banlieue[Hasard.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Banlieue)) - 1)];
				Toit = FLinearColor(0.30f, 0.22f, 0.18f);
			}
			// Collision seulement la ou la voiture peut arriver (pres des rues)
			const bool bCollision = DistRue < 80.0;
			const float Lacet = LacetDe(Axe);
			Pave(Couche(Cube, Couleur, bCollision), Monde(Centre, Hauteur * 0.5 * M - 20.0), FVector(Rect.DemiL * 2.0 * M, Rect.DemiP * 2.0 * M, Hauteur * M), Lacet);
			Pave(Couche(Cube, Toit, false), Monde(Centre, Hauteur * M + 60.0), FVector((Rect.DemiL * 2.0 - 2.0) * M, (Rect.DemiP * 2.0 - 2.0) * M, 160.0), Lacet);
		}
	}
	Message(FString::Printf(TEXT("Ville : %d blocs de remplissage"), NbBlocs), FColor::Green, 10.f);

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
		if (AActor* Immeuble = GetWorld()->SpawnActor<AActor>(Place.Classe, FTransform(Place.Rotation, Place.Position, FVector(Place.Echelle)), Parametres))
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
		const double Debut = RayonCarrefour(R.A) + 8.0;
		const double Fin = LongueurRue(Index) - RayonCarrefour(R.B) - 8.0;
		const bool bAvenue = R.Largeur >= 18.0 && R.Largeur < 24.0;   // platanes sur les avenues (pas sur le peripherique)
		const bool bChampsElysees = Index == 0;

		for (int32 Cote = -1; Cote <= 1; Cote += 2)
		{
			// Platanes
			if (bAvenue || bChampsElysees)
			{
				for (double s = Debut; s < Fin; s += 13.0)
				{
					FVector2D Centre, Dir;
					Echantillonner(Index, s, Centre, Dir);
					const FVector2D P = Centre + FVector2D(-Dir.Y, Dir.X) * (Cote * (R.Largeur * 0.5 + Trottoir * 0.6));
					if (DistanceAuxRues(P, Index) < 2.0 || DistanceAuxCarrefours(P) < 2.0 || DistanceSeine(P) < LargeurSeine * 0.5 + 3.0)
					{
						continue;
					}
					const double H = Hasard.FRandRange(9.0, 12.0);
					const int32 Arbre = NouveauCassable(P);
					AjouterPiece(Arbre, Tronc, Pave(Tronc, Monde(P, H * 0.4 * M), FVector(0.45 * M, 0.45 * M, H * 0.8 * M)));
					AjouterPiece(Arbre, Feuillage, Pave(Feuillage, Monde(P, H * M), FVector(H * 0.6 * M, H * 0.6 * M, H * 0.55 * M)));
				}
			}
			// Lampadaires (decales par rapport aux arbres)
			for (double s = Debut + 6.0; s < Fin; s += 32.0)
			{
				FVector2D Centre, Dir;
				Echantillonner(Index, s, Centre, Dir);
				const FVector2D P = Centre + FVector2D(-Dir.Y, Dir.X) * (Cote * (R.Largeur * 0.5 + 0.8));
				if (DistanceAuxRues(P, Index) < 1.0 || DistanceAuxCarrefours(P) < 1.0)
				{
					continue;
				}
				const int32 Lampe = NouveauCassable(P);
				AjouterPiece(Lampe, Mat, Pave(Mat, Monde(P, 2.5 * M), FVector(0.18 * M, 0.18 * M, 5.0 * M)));
				AjouterPiece(Lampe, Lanterne, Pave(Lanterne, Monde(P, 5.2 * M), FVector(0.55 * M, 0.55 * M, 0.7 * M)));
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
			for (int32 i = 0; i < Liste.Num(); ++i)
			{
				const FRue& R = Liste[i];
				const int32 V = R.A == U ? R.B : (R.B == U ? R.A : -1);
				if (V >= 0)
				{
					D[V] = FMath::Min(D[V], D[U] + LongueurRue(i));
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
		for (int32 IndexRue = 0; IndexRue < Liste.Num(); ++IndexRue)
		{
			const FRue& R = Liste[IndexRue];
			const int32 V = R.A == U ? R.B : (R.B == U ? R.A : -1);
			if (V < 0)
			{
				continue;
			}
			// Les lieux pour lesquels cette rue est le plus court chemin depuis ce carrefour
			TArray<TPair<double, int32>> Lieux;
			const double Longueur = LongueurRue(IndexRue);
			for (int32 T = 0; T < NbNoeuds; ++T)
			{
				if (T == U || !Noeuds[T].Nom)
				{
					continue;
				}
				bool bMeilleure = true;
				const double ParIci = Longueur + Distances[T][V];
				for (int32 j = 0; j < Liste.Num(); ++j)
				{
					const FRue& Autre = Liste[j];
					const int32 W2 = Autre.A == U ? Autre.B : (Autre.B == U ? Autre.A : -1);
					if (W2 >= 0 && j != IndexRue && LongueurRue(j) + Distances[T][W2] < ParIci - 1.0)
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
			FVector2D Axe, Dir;
			Sortie(IndexRue, U, RayonCarrefour(U) + 6.0, Axe, Dir);
			const FVector2D Droite(Dir.Y, -Dir.X);
			const FVector2D P = Axe + Droite * (R.Largeur * 0.5 + 1.5);
			if (DistanceSeine(P) < LargeurSeine * 0.5 + 2.0)
			{
				continue;
			}
			const float Lacet = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)));
			const int32 Panneau = NouveauCassable(P);
			AjouterPiece(Panneau, Poteau, Pave(Poteau, Monde(P, 1.6 * M), FVector(0.12 * M, 0.12 * M, 3.2 * M)));
			AjouterPiece(Panneau, Plaque, Pave(Plaque, Monde(P, 3.6 * M), FVector(0.1 * M, 4.2 * M, 1.4 * M), Lacet));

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
				Cassables[Panneau].Extras.Add(Ecrit);
			}
		}
	}
}

void AGenerateurVille::PlacerLimitations()
{
	// Panneaux ronds a la francaise : poteau gris, disque blanc cercle de rouge, chiffre noir.
	// Un a chaque entree de rue (a droite, tourne vers les voitures qui arrivent du carrefour).
	UInstancedStaticMeshComponent* Poteau = Couche(Cylindre, FLinearColor(0.45f, 0.45f, 0.45f), true);
	UInstancedStaticMeshComponent* Rouge = Couche(Cylindre, FLinearColor(0.75f, 0.03f, 0.03f), false);
	UInstancedStaticMeshComponent* Blanc = Couche(Cylindre, FLinearColor(0.92f, 0.92f, 0.92f), false);

	auto Poser = [&](const FVector2D& P, const FVector2D& Dir, int32 Limite)
	{
		if (DistanceSeine(P) < LargeurSeine * 0.5 + 2.0 || DistanceAuxCarrefours(P) < 1.0)
		{
			return;
		}
		const float Lacet = LacetDe(Dir);
		const double Haut = 2.4;
		const int32 Panneau = NouveauCassable(P);
		AjouterPiece(Panneau, Poteau, Pave(Poteau, Monde(P, Haut * 0.5 * M), FVector(0.08 * M, 0.08 * M, Haut * M)));
		AjouterPiece(Panneau, Rouge, Pave(Rouge, Monde(P, (Haut + 0.3) * M), FVector(0.75 * M, 0.75 * M, 0.04 * M), Lacet, 90.f));
		AjouterPiece(Panneau, Blanc, Pave(Blanc, Monde(P, (Haut + 0.3) * M), FVector(0.56 * M, 0.56 * M, 0.06 * M), Lacet, 90.f));

		UTextRenderComponent* Ecrit = NewObject<UTextRenderComponent>(this);
		Ecrit->SetupAttachment(RootComponent);
		Ecrit->RegisterComponent();
		AddInstanceComponent(Ecrit);
		Ecrit->SetText(FText::AsNumber(Limite));
		Ecrit->SetTextRenderColor(FColor::Black);
		Ecrit->SetHorizontalAlignment(EHTA_Center);
		Ecrit->SetVerticalAlignment(EVRTA_TextCenter);
		Ecrit->SetWorldSize(30.f);
		Ecrit->SetCastShadow(false);
		// Face aux voitures qui arrivent (elles roulent dans le sens Dir)
		Ecrit->SetWorldLocationAndRotation(Monde(P - Dir * 0.045, (Haut + 0.3) * M), FRotator(0.f, Lacet + 180.f, 0.f));
		Cassables[Panneau].Extras.Add(Ecrit);
	};

	const TArray<FRue>& Liste = Rues();
	for (int32 Index = 0; Index < Liste.Num(); ++Index)
	{
		const FRue& R = Liste[Index];
		for (const int32 Noeud : { R.A, R.B })
		{
			FVector2D Axe, Dir;
			Sortie(Index, Noeud, RayonCarrefour(Noeud) + 22.0, Axe, Dir);
			const FVector2D Droite(Dir.Y, -Dir.X);
			Poser(Axe + Droite * (R.Largeur * 0.5 + 1.2), Dir, LimiteRue(Index));
		}
	}
	for (int32 k = 0; k < NbRuelles; ++k)
	{
		FVector2D A, B;
		BoutsRuelle(k, A, B);
		const FVector2D Dir = (B - A).GetSafeNormal();
		const double DebutA = Liste[Ruelles[k].RueA].Largeur * 0.5 + 10.0;
		const double DebutB = Liste[Ruelles[k].RueB].Largeur * 0.5 + 10.0;
		Poser(A + Dir * DebutA + FVector2D(Dir.Y, -Dir.X) * (LargeurRuelle * 0.5 + 0.8), Dir, LimiteRuelles);
		Poser(B - Dir * DebutB + FVector2D(-Dir.Y, Dir.X) * (LargeurRuelle * 0.5 + 0.8), -Dir, LimiteRuelles);
	}
}

int32 AGenerateurVille::LimiteVitesse(const FVector& PositionMonde) const
{
	const FVector2D P(PositionMonde.X / M, -PositionMonde.Y / M);
	double Meilleure = TNumericLimits<double>::Max();
	int32 Limite = 50;
	const TArray<FRue>& Liste = Rues();
	const TArray<FTrace>& Tr = Traces();
	for (int32 i = 0; i < Liste.Num(); ++i)
	{
		const FTrace& T = Tr[i];
		if (P.X < T.Min.X - 60.0 || P.X > T.Max.X + 60.0 || P.Y < T.Min.Y - 60.0 || P.Y > T.Max.Y + 60.0)
		{
			continue;
		}
		for (int32 k = 0; k + 1 < T.Points.Num(); ++k)
		{
			const double D = DistanceSegment(P, T.Points[k], T.Points[k + 1]) - Liste[i].Largeur * 0.5;
			if (D < Meilleure)
			{
				Meilleure = D;
				Limite = LimiteRue(i);
			}
		}
	}
	for (int32 k = 0; k < NbRuelles; ++k)
	{
		FVector2D A, B;
		BoutsRuelle(k, A, B);
		const double D = DistanceSegment(P, A, B) - LargeurRuelle * 0.5;
		if (D < Meilleure)
		{
			Meilleure = D;
			Limite = LimiteRuelles;
		}
	}
	return Limite;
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
		const double D = LongueurRue(i) + (Distances.IsValidIndex(Vers) ? Distances[Vers][V] : 0.0);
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
	FVector2D Axe, Dir;
	Sortie(IndexRue, Noeud, RayonCarrefour(Noeud) + 15.0, Axe, Dir);
	const FVector2D Droite(Dir.Y, -Dir.X);
	const FVector2D P = Axe + Droite * (Liste[IndexRue].Largeur * 0.25);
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
		FVector2D Axe, Dir;
		Echantillonner(Index, LongueurRue(Index) * S.Y, Axe, Dir);
		const FVector2D Droite(Dir.Y, -Dir.X);
		const FVector2D P = Axe + Droite * (R.Largeur * 0.5 - 3.0);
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
		FVector2D P, Dir;
		Echantillonner(Index, LongueurRue(Index) * J.Y, P, Dir);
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
	CasserObjets(DeltaSeconds);
	MettreAJourCirculation(DeltaSeconds);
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

	// Mini-carte "a la GTA", en haut a gauche
	FDonneesCarte Donnees;
	const TArray<FRue>& Liste = Rues();
	for (int32 i = 0; i < Liste.Num(); ++i)
	{
		FDonneesCarte::FLigne L;
		L.Points = Traces()[i].Points;
		L.Largeur = Liste[i].Largeur;
		Donnees.Rues.Add(L);
	}
	for (int32 k = 0; k < NbRuelles; ++k)
	{
		FDonneesCarte::FLigne L;
		FVector2D A, B;
		BoutsRuelle(k, A, B);
		L.Points = { A, B };
		L.Largeur = LargeurRuelle;
		Donnees.Ruelles.Add(L);
	}
	for (int32 N = 0; N < NbNoeuds; ++N)
	{
		if (Noeuds[N].RayonIle > 0.0)
		{
			Donnees.RondsPoints.Add(FVector4(Pos(N).X, Pos(N).Y, Noeuds[N].RayonIle, RayonCarrefour(N) - Noeuds[N].RayonIle));
		}
	}
	Donnees.Seine = Seine();
	for (const FParc& Parc : Parcs)
	{
		Donnees.Parcs.Add(FBox2D(Parc.Centre - Parc.Taille * 0.5, Parc.Centre + Parc.Taille * 0.5));
	}
	Donnees.Icones.Add({ Pos(Etoile), EIcone::Arc });
	Donnees.Icones.Add({ PiedTourEiffel(), EIcone::TourEiffel });
	Donnees.Icones.Add({ ZoneNotreDame.Centre, EIcone::NotreDame });
	Donnees.Icones.Add({ ZoneLouvre.Centre, EIcone::Louvre });
	Donnees.Icones.Add({ CentreGrandeArche(), EIcone::GrandeArche });
	Donnees.Icones.Add({ Pos(Concorde), EIcone::Obelisque });
	Donnees.Icones.Add({ Pos(Bastille), EIcone::Colonne });
	for (const FVector2D& S : StationsRues)
	{
		const int32 Index = static_cast<int32>(S.X);
		if (Liste.IsValidIndex(Index))
		{
			FVector2D P, Dir;
			Echantillonner(Index, LongueurRue(Index) * S.Y, P, Dir);
			Donnees.Icones.Add({ P, EIcone::Station });
		}
	}

	MiniCarte = SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(24.f, 24.f, 0.f, 0.f))
		[
			SNew(SBox)
			.WidthOverride(TailleCarte)
			.HeightOverride(TailleCarte)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SMiniCarte)
				.Ville(this)
				.Donnees(MoveTemp(Donnees))
			]
		];
	Client->AddViewportWidgetContent(MiniCarte.ToSharedRef(), 6);
}

bool AGenerateurVille::PositionObjectif(FVector2D& Out) const
{
	if (bTermine || Objectif < 0 || Objectif >= NbObjectifs)
	{
		return false;
	}
	Out = Pos(Parcours[Objectif]);
	return true;
}

// =============================================================================================
// Circulation
// =============================================================================================

namespace
{
	/** Les voitures de la circulation (pour le test : les memes que celles du joueur). */
	struct FModeleAuto
	{
		const TCHAR* Classe;
		const TCHAR* Dossier;       // modele 3D pose dessus (nullptr = voiture du template)
		const TCHAR* RouesForcees;
		float TourEnPlus;
	};
	const FModeleAuto ModelesAutos[] = {
		{ TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/BP_VehicleAdvSportsCar.BP_VehicleAdvSportsCar_C"), TEXT("/Game/Vehicles/ClioV6"), TEXT(""), 180.f },
		{ TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/BP_VehicleAdvSportsCar.BP_VehicleAdvSportsCar_C"), nullptr, TEXT(""), 0.f },
		{ TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/BP_VehicleAdvSportsCar.BP_VehicleAdvSportsCar_C"), TEXT("/Game/Vehicles/Twingo"), TEXT("Object_2,Object_3"), 0.f },
		{ TEXT("/Game/VehicleTemplate/Blueprints/OffroadCar/BP_VehicleAdvOffroadCar.BP_VehicleAdvOffroadCar_C"), nullptr, TEXT(""), 0.f },
	};
	constexpr int32 NbModelesAutos = static_cast<int32>(UE_ARRAY_COUNT(ModelesAutos));
	constexpr int32 NbAutos = 28;
	constexpr double VitesseCarrefour = 30.0; // km/h dans les carrefours et ronds-points

	void Cumuler(const TArray<FVector2D>& Points, TArray<double>& Cumul)
	{
		Cumul.Reset();
		for (int32 i = 0; i < Points.Num(); ++i)
		{
			Cumul.Add(i == 0 ? 0.0 : Cumul.Last() + FVector2D::Distance(Points[i - 1], Points[i]));
		}
	}
}

void AGenerateurVille::TrajetRue(FAuto& Voiture, int32 IndexRue, int32 SensRue) const
{
	const FRue& R = Rues()[IndexRue];
	const double Longueur = LongueurRue(IndexRue);
	const int32 De = SensRue > 0 ? R.A : R.B;
	const int32 Vers = SensRue > 0 ? R.B : R.A;
	const double Debut = FMath::Min(RayonCarrefour(De) + 2.0, Longueur * 0.45);
	const double Fin = FMath::Max(Longueur - RayonCarrefour(Vers) - 2.0, Longueur * 0.55);
	const double Voie = R.Largeur * 0.25; // milieu de la moitie droite de la chaussee

	Voiture.Chemin.Reset();
	for (double s = Debut; ; s += 10.0)
	{
		const double Ici = FMath::Min(s, Fin);
		FVector2D P, D;
		Echantillonner(IndexRue, SensRue > 0 ? Ici : Longueur - Ici, P, D);
		if (SensRue < 0)
		{
			D = -D;
		}
		Voiture.Chemin.Add(P + FVector2D(D.Y, -D.X) * Voie);
		if (Ici >= Fin)
		{
			break;
		}
	}
	if (Voiture.Chemin.Num() < 2)
	{
		Voiture.Chemin.Add(Voiture.Chemin.Last() + FVector2D(0.1, 0.0));
	}
	Cumuler(Voiture.Chemin, Voiture.Cumul);
	Voiture.Avance = 0.0;
	Voiture.Segment = 0;
	Voiture.bCarrefour = false;
	Voiture.Rue = IndexRue;
	Voiture.Sens = SensRue;
}

void AGenerateurVille::TrajetCarrefour(FAuto& Voiture)
{
	const FRue& R = Rues()[Voiture.Rue];
	const int32 Noeud = Voiture.Sens > 0 ? R.B : R.A;

	// Prochaine rue au hasard parmi celles qui partent de ce carrefour (demi-tour seulement en cul-de-sac)
	TArray<FIntPoint> Choix;
	const TArray<FRue>& Liste = Rues();
	for (int32 i = 0; i < Liste.Num(); ++i)
	{
		if (i != Voiture.Rue && (Liste[i].A == Noeud || Liste[i].B == Noeud))
		{
			Choix.Add(FIntPoint(i, Liste[i].A == Noeud ? 1 : -1));
		}
	}
	if (Choix.Num() == 0)
	{
		Choix.Add(FIntPoint(Voiture.Rue, -Voiture.Sens));
	}
	const FIntPoint Suite = Choix[HasardCirculation.RandRange(0, Choix.Num() - 1)];

	FAuto Essai;
	TrajetRue(Essai, Suite.X, Suite.Y);
	const FVector2D Q0 = Voiture.Chemin.Last();
	const FVector2D D0 = (Voiture.Chemin.Last() - Voiture.Chemin[Voiture.Chemin.Num() - 2]).GetSafeNormal();
	const FVector2D Q1 = Essai.Chemin[0];
	const FVector2D D1 = (Essai.Chemin[1] - Essai.Chemin[0]).GetSafeNormal();

	TArray<FVector2D> Traversee;
	Traversee.Add(Q0);
	if (Noeuds[Noeud].RayonIle > 0.0)
	{
		// Rond-point : on tourne autour de l'ilot, dans le sens inverse des aiguilles d'une montre
		const FVector2D Centre = Pos(Noeud);
		const double Anneau = Noeuds[Noeud].RayonIle + (RayonCarrefour(Noeud) - Noeuds[Noeud].RayonIle) * 0.45;
		const double A0 = FMath::Atan2(Q0.Y - Centre.Y, Q0.X - Centre.X);
		double A1 = FMath::Atan2(Q1.Y - Centre.Y, Q1.X - Centre.X);
		while (A1 <= A0 + 0.3)
		{
			A1 += UE_DOUBLE_TWO_PI;
		}
		for (double Angle = A0 + 0.2; Angle < A1 - 0.2; Angle += 0.1)
		{
			Traversee.Add(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Anneau);
		}
	}
	else
	{
		// Carrefour simple : une courbe douce de la sortie de rue a l'entree de la suivante
		const double Ecart = FVector2D::Distance(Q0, Q1) * 0.45;
		const FVector2D C1 = Q0 + D0 * Ecart;
		const FVector2D C2 = Q1 - D1 * Ecart;
		for (int32 i = 1; i < 10; ++i)
		{
			const double t = i / 10.0;
			const double u = 1.0 - t;
			Traversee.Add(Q0 * (u * u * u) + C1 * (3.0 * u * u * t) + C2 * (3.0 * u * t * t) + Q1 * (t * t * t));
		}
	}
	Traversee.Add(Q1);

	Voiture.Chemin = Traversee;
	Cumuler(Voiture.Chemin, Voiture.Cumul);
	Voiture.Avance = 0.0;
	Voiture.Segment = 0;
	Voiture.bCarrefour = true;
	Voiture.ProchaineRue = Suite.X;
	Voiture.ProchainSens = Suite.Y;
}

void AGenerateurVille::Echantillon(const FAuto& Voiture, double Distance, int32& Segment, FVector2D& OutP, FVector2D& OutDir)
{
	const int32 Nb = Voiture.Chemin.Num();
	Segment = FMath::Clamp(Segment, 0, Nb - 2);
	while (Segment + 2 < Nb && Voiture.Cumul[Segment + 1] < Distance)
	{
		++Segment;
	}
	const FVector2D A = Voiture.Chemin[Segment];
	const FVector2D B = Voiture.Chemin[Segment + 1];
	const double Longueur = FMath::Max(Voiture.Cumul[Segment + 1] - Voiture.Cumul[Segment], 0.001);
	const double t = FMath::Clamp((Distance - Voiture.Cumul[Segment]) / Longueur, 0.0, 1.0);
	OutP = A + (B - A) * t;
	OutDir = (B - A).GetSafeNormal();
}

void AGenerateurVille::CreerCirculation()
{
	UWorld* W = GetWorld();
	HasardCirculation.Initialize(4242);
	UClass* Classes[NbModelesAutos] = {};
	for (int32 k = 0; k < NbModelesAutos; ++k)
	{
		Classes[k] = LoadClass<AActor>(nullptr, ModelesAutos[k].Classe);
	}
	FActorSpawnParameters Parametres;
	Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const TArray<FRue>& Liste = Rues();
	int32 Essais = 0;
	while (Circulation.Num() < NbAutos && Essais++ < 500)
	{
		const int32 Type = Circulation.Num() % NbModelesAutos;
		if (!Classes[Type])
		{
			continue;
		}
		FAuto Nouvelle;
		TrajetRue(Nouvelle, HasardCirculation.RandRange(0, Liste.Num() - 1), HasardCirculation.RandBool() ? 1 : -1);
		Nouvelle.Avance = HasardCirculation.FRandRange(0.0, Nouvelle.Cumul.Last());
		FVector2D P, D;
		Echantillon(Nouvelle, Nouvelle.Avance, Nouvelle.Segment, P, D);
		// Pas trop pres d'une autre voiture, ni du depart du joueur
		bool bLibre = FVector2D::Distance(P, Pos(Etoile)) > 150.0;
		for (const FAuto& Autre : Circulation)
		{
			bLibre &= FVector2D::Distance(P, Autre.Ici) > 40.0;
		}
		if (!bLibre)
		{
			continue;
		}
		Nouvelle.Ici = P;
		Nouvelle.Cap = D;
		Nouvelle.Lacet = LacetDe(D);
		Nouvelle.Facteur = HasardCirculation.FRandRange(0.85, 1.0);
		Nouvelle.Vitesse = LimiteRue(Nouvelle.Rue) / 3.6 * Nouvelle.Facteur;

		AActor* Acteur = W->SpawnActor<AActor>(Classes[Type], Monde(P, 100.0), FRotator(0.f, Nouvelle.Lacet, 0.f), Parametres);
		if (!Acteur)
		{
			continue;
		}
		// Voiture "sur rails" : pas de physique, pas de moteur ; on la deplace nous-memes
		UPrimitiveComponent* Racine = Cast<UPrimitiveComponent>(Acteur->GetRootComponent());
		if (Racine)
		{
			Racine->SetSimulatePhysics(false);
		}
		if (UChaosVehicleMovementComponent* Moteur = Acteur->FindComponentByClass<UChaosVehicleMovementComponent>())
		{
			Moteur->SetComponentTickEnabled(false);
			Moteur->Deactivate();
		}
		const FModeleAuto& Modele = ModelesAutos[Type];
		if (Modele.Dossier && Acteur->GetRootComponent())
		{
			TArray<FString> RouesForcees;
			FString(Modele.RouesForcees).ParseIntoArray(RouesForcees, TEXT(","), true);
			UCarrosserie* Habillage = NewObject<UCarrosserie>(Acteur);
			Habillage->SetupAttachment(Acteur->GetRootComponent());
			Habillage->RegisterComponent();
			Acteur->AddInstanceComponent(Habillage);
			Habillage->Construire(Modele.Dossier, RouesForcees, 0.92f, Modele.TourEnPlus);
		}
		// Hauteur des roues : le bas de la voiture doit toucher la route
		Nouvelle.HauteurSol = 40.0;
		if (Racine)
		{
			Racine->UpdateBounds();
			const double Bas = Racine->Bounds.GetBox().Min.Z;
			Nouvelle.HauteurSol = FMath::Clamp(Acteur->GetActorLocation().Z - Bas, 0.0, 150.0);
		}
		Acteur->SetActorLocation(Monde(P, Nouvelle.HauteurSol + 3.0));
		Nouvelle.Acteur = Acteur;
		Circulation.Add(Nouvelle);
	}
	Message(FString::Printf(TEXT("Circulation : %d voitures"), Circulation.Num()), FColor::Green, 10.f);
}

void AGenerateurVille::MettreAJourCirculation(float DeltaSeconds)
{
	if (Circulation.Num() == 0 || DeltaSeconds <= 0.f)
	{
		return;
	}
	const APawn* Joueur = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bJoueur = Joueur != nullptr;
	const FVector2D PositionJoueur = bJoueur ? FVector2D(Joueur->GetActorLocation().X / M, -Joueur->GetActorLocation().Y / M) : FVector2D::ZeroVector;

	for (int32 i = 0; i < Circulation.Num(); ++i)
	{
		FAuto& Auto = Circulation[i];
		if (!Auto.Acteur.IsValid())
		{
			continue;
		}

		// 1. Vitesse voulue : la limitation (30 km/h dans les carrefours), un peu moins selon le conducteur
		double Cible = (Auto.bCarrefour ? VitesseCarrefour : static_cast<double>(LimiteRue(Auto.Rue))) / 3.6 * Auto.Facteur;
		// On ralentit en approchant du carrefour
		if (!Auto.bCarrefour)
		{
			const double Reste = Auto.Cumul.Last() - Auto.Avance;
			if (Reste < 35.0)
			{
				Cible = FMath::Min(Cible, FMath::Lerp(VitesseCarrefour / 3.6, Cible, Reste / 35.0));
			}
		}
		// 2. Distance de securite : on regarde ce qu'il y a devant (autres voitures, joueur)
		const FVector2D Droite(Auto.Cap.Y, -Auto.Cap.X);
		double Ecart = 1.0e9;
		auto Regarder = [&](const FVector2D& Autre, bool bMemeSensRequis, const FVector2D& CapAutre)
		{
			const FVector2D D = Autre - Auto.Ici;
			const double Devant = FVector2D::DotProduct(D, Auto.Cap);
			const double Cote = FMath::Abs(FVector2D::DotProduct(D, Droite));
			if (Devant > 0.5 && Devant < 50.0 && Cote < 2.8 && (!bMemeSensRequis || FVector2D::DotProduct(CapAutre, Auto.Cap) > 0.2))
			{
				Ecart = FMath::Min(Ecart, Devant);
			}
		};
		for (int32 j = 0; j < Circulation.Num(); ++j)
		{
			if (j != i && Circulation[j].Acteur.IsValid())
			{
				Regarder(Circulation[j].Ici, true, Circulation[j].Cap);
			}
		}
		if (bJoueur)
		{
			Regarder(PositionJoueur, false, FVector2D::ZeroVector);
		}
		if (Ecart < 50.0)
		{
			// S'arreter a ~7 m derriere, garder ~1,5 s d'ecart en roulant
			Cible = FMath::Min(Cible, FMath::Max(0.0, (Ecart - 7.0) / 1.5));
		}

		// 3. Acceleration douce, freinage plus franc
		if (Auto.Vitesse < Cible)
		{
			Auto.Vitesse = FMath::Min(Cible, Auto.Vitesse + 2.5 * DeltaSeconds);
		}
		else
		{
			Auto.Vitesse = FMath::Max(Cible, Auto.Vitesse - (Ecart < 15.0 ? 12.0 : 6.0) * DeltaSeconds);
		}

		// 4. Avance sur le trajet ; au bout : carrefour, puis rue suivante
		Auto.Avance += Auto.Vitesse * DeltaSeconds;
		int32 Garde = 0;
		while (Auto.Avance >= Auto.Cumul.Last() && Garde++ < 4)
		{
			const double Surplus = Auto.Avance - Auto.Cumul.Last();
			if (Auto.bCarrefour)
			{
				TrajetRue(Auto, Auto.ProchaineRue, Auto.ProchainSens);
			}
			else
			{
				TrajetCarrefour(Auto);
			}
			Auto.Avance = Surplus;
		}
		FVector2D P, D;
		Echantillon(Auto, Auto.Avance, Auto.Segment, P, D);
		Auto.Ici = P;
		if (!D.IsNearlyZero())
		{
			Auto.Cap = D;
		}
		// Le cap tourne en douceur (pas d'a-coups aux points du trajet)
		Auto.Lacet = FMath::FixedTurn(Auto.Lacet, LacetDe(Auto.Cap), 120.f * DeltaSeconds);
		Auto.Acteur->SetActorLocationAndRotation(Monde(P, Auto.HauteurSol + 3.0), FRotator(0.f, Auto.Lacet, 0.f));
	}
}

void AGenerateurVille::PositionsCirculation(TArray<FVector2D>& Out) const
{
	Out.Reset();
	for (const FAuto& Auto : Circulation)
	{
		if (Auto.Acteur.IsValid())
		{
			Out.Add(Auto.Ici);
		}
	}
}

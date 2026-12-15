#include "JerricanTestSubsystem.h"

#include "Jerrican.h"
#include "FuelSubsystem.h"
#include "StationService.h"
#include "FinDeZone.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

bool UJerricanTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Seulement en jeu (Play dans l'editeur ou jeu package), jamais dans l'editeur lui-meme
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UJerricanTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UJerricanTestSubsystem, STATGROUP_Tickables);
}

void UJerricanTestSubsystem::Tick(float DeltaTime)
{
	if (!bActif || bFait)
	{
		return;
	}

	UWorld* Monde = GetWorld();
	if (!Monde || !Monde->HasBegunPlay())
	{
		return;
	}

	// Seulement sur les maps de test du template, jamais sur nos vraies maps
	const FString NomMap = UGameplayStatics::GetCurrentLevelName(Monde, true);
	if (NomMap != TEXT("Lvl_VehicleBasic") && NomMap != TEXT("VehicleBasic") && NomMap != TEXT("Lvl_Timetrial"))
	{
		bFait = true;
		return;
	}

	// On attend que la voiture du joueur existe
	APawn* Voiture = UGameplayStatics::GetPlayerPawn(Monde, 0);
	if (!Voiture)
	{
		return;
	}
	bFait = true;

	// TEST : on part a 40 % pour voir vite l'effet des jerricans et pouvoir tester la panne
	if (UFuelSubsystem* Essence = Monde->GetSubsystem<UFuelSubsystem>())
	{
		Essence->Reprendre(40.f);
	}

	FVector Avant = Voiture->GetActorForwardVector();
	Avant.Z = 0.f;
	Avant = Avant.GetSafeNormal();
	if (Avant.IsNearlyZero())
	{
		Avant = FVector::ForwardVector;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(JerricanSol), false, Voiture);
	const FVector Depart = Voiture->GetActorLocation();

	// Renvoie le point au sol situe a Distance cm devant la voiture
	auto PointAuSol = [&](float Distance) -> FVector
	{
		FVector Position = Depart + Avant * Distance;
		FHitResult Sol;
		const FVector Haut = Position + FVector(0.f, 0.f, 2000.f);
		const FVector Bas = Position - FVector(0.f, 0.f, 5000.f);
		if (Monde->LineTraceSingleByChannel(Sol, Haut, Bas, ECC_Visibility, Params))
		{
			Position = Sol.ImpactPoint;
		}
		return Position;
	};

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	for (int32 i = 0; i < Nombre; ++i)
	{
		const FVector Position = PointAuSol(DistanceDepart + Ecart * i) + FVector(0.f, 0.f, Hauteur);
		Monde->SpawnActor<AJerrican>(AJerrican::StaticClass(), Position, FRotator::ZeroRotator, SpawnParams);
	}

	// Une station-service entre le 1er et le 2e jerrican, orientee comme la voiture (pompe sur le cote)
	const FVector PositionStation = PointAuSol(DistanceStation) + FVector(0.f, 0.f, 3.f);
	const FRotator Orientation(0.f, Avant.Rotation().Yaw, 0.f);
	Monde->SpawnActor<AStationService>(AStationService::StaticClass(), PositionStation, Orientation, SpawnParams);

	// Un portique de fin de zone entre le 2e et le 3e jerrican
	const FTransform TransformZone(Orientation, PointAuSol(DistanceFinZone));
	if (AFinDeZone* Zone = Monde->SpawnActorDeferred<AFinDeZone>(AFinDeZone::StaticClass(), TransformZone, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		// TEST : ce portique fait aussi tomber la nuit, pour essayer l'ambiance de la zone 3
		Zone->NomZoneSuivante = TEXT("Zone 3 : La foret de nuit");
		Zone->bPasserEnNuit = true;
		Zone->FinishSpawning(TransformZone);
	}

	// La ligne d'arrivee juste derriere le depart : on la passe en finissant le tour du circuit
	const FTransform TransformArrivee(Orientation, PointAuSol(DistanceArrivee));
	if (AFinDeZone* Ligne = Monde->SpawnActorDeferred<AFinDeZone>(AFinDeZone::StaticClass(), TransformArrivee, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Ligne->bArrivee = true;
		Ligne->FinishSpawning(TransformArrivee);
	}
}

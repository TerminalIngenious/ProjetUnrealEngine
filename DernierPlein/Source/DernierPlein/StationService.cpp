#include "StationService.h"

#include "FuelSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AStationService::AStationService()
{
	PrimaryActorTick.bCanEverTick = true;

	Racine = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	RootComponent = Racine;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylindre(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// Disque plat au sol, sans collision : la voiture roule dessus
	Zone = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Zone"));
	Zone->SetupAttachment(Racine);
	Zone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Cylindre.Succeeded())
	{
		Zone->SetStaticMesh(Cylindre.Object);
	}

	// Pompe sur le cote : elle a une collision, on peut rentrer dedans
	Pompe = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pompe"));
	Pompe->SetupAttachment(Racine);
	Pompe->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.8f));
	if (Cube.Succeeded())
	{
		Pompe->SetStaticMesh(Cube.Object);
	}
}

void AStationService::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Adapte le disque et la pompe au rayon choisi (le cylindre du moteur fait 100 cm)
	Zone->SetRelativeScale3D(FVector(Rayon / 50.f, Rayon / 50.f, 0.05f));
	Pompe->SetRelativeLocation(FVector(0.f, Rayon + 80.f, 90.f));
}

void AStationService::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInstanceDynamic* M = Zone->CreateAndSetMaterialInstanceDynamic(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 0.4f, 1.f));
	}
	if (UMaterialInstanceDynamic* M = Pompe->CreateAndSetMaterialInstanceDynamic(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.8f, 0.f));
	}
}

void AStationService::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APawn* Voiture = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Voiture)
	{
		return;
	}

	// La voiture est-elle sur le disque ? (distance a plat, sans la hauteur)
	FVector Ecart = Voiture->GetActorLocation() - GetActorLocation();
	Ecart.Z = 0.f;
	if (Ecart.Size() > Rayon)
	{
		return;
	}

	UFuelSubsystem* Essence = GetWorld()->GetSubsystem<UFuelSubsystem>();
	if (!Essence || Essence->EstEnPanne())
	{
		return;
	}

	const float VitesseKmh = Voiture->GetVelocity().Size() * 0.036f;
	if (VitesseKmh > VitesseMaxKmh)
	{
		Afficher(FColor::Yellow, TEXT("Station-service : arrete-toi pour faire le plein"));
		return;
	}

	if (Essence->GetPourcentage() >= 0.999f)
	{
		Afficher(FColor::Green, TEXT("Reservoir plein !"));
		return;
	}

	Essence->AjouterEssence(VitesseRemplissage * DeltaSeconds);
	Afficher(FColor::Cyan, FString::Printf(TEXT("Plein en cours... %d %%"), FMath::RoundToInt(Essence->GetEssence())));
}

void AStationService::Afficher(const FColor& Couleur, const FString& Texte) const
{
	if (GEngine)
	{
		// Meme cle a chaque image : le message se met a jour au lieu de s'empiler
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.2f, Couleur, Texte);
	}
}

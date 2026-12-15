#include "Jerrican.h"

#include "FuelSubsystem.h"
#include "PartieSubsystem.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AJerrican::AJerrican()
{
	PrimaryActorTick.bCanEverTick = true;

	// Zone de detection (racine)
	Detection = CreateDefaultSubobject<USphereComponent>(TEXT("Detection"));
	Detection->InitSphereRadius(RayonDetection);
	Detection->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Detection->SetGenerateOverlapEvents(true);
	RootComponent = Detection;

	// Visuel : cube du moteur, sans collision pour que la voiture passe a travers
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Detection);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeScale3D(FVector(0.4f, 0.2f, 0.6f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
	}

	// Rotation sur l'axe vertical
	Rotation = CreateDefaultSubobject<URotatingMovementComponent>(TEXT("Rotation"));
	Rotation->RotationRate = FRotator(0.f, VitesseRotation, 0.f);
}

void AJerrican::BeginPlay()
{
	Super::BeginPlay();

	// Reprend les valeurs reglees dans l'editeur
	Detection->SetSphereRadius(RayonDetection);
	Rotation->RotationRate = FRotator(0.f, VitesseRotation, 0.f);

	Detection->OnComponentBeginOverlap.AddDynamic(this, &AJerrican::OnDetectionOverlap);

	// Couleur rouge sur le cube (parametre "Color" du materiau de base du moteur)
	if (UMaterialInstanceDynamic* Materiau = Mesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		Materiau->SetVectorParameterValue(TEXT("Color"), FLinearColor::Red);
	}
}

void AJerrican::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Securite : detection par distance, au cas ou la voiture ne genere pas d'evenements d'overlap
	if (bRamasse)
	{
		return;
	}

	APawn* Joueur = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Joueur && FVector::Dist(Joueur->GetActorLocation(), GetActorLocation()) <= RayonDetection)
	{
		Ramasser(Joueur);
	}
}

void AJerrican::OnDetectionOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (OtherActor && OtherActor == UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Ramasser(OtherActor);
	}
}

void AJerrican::Ramasser(AActor* Ramasseur)
{
	if (bRamasse)
	{
		return;
	}
	bRamasse = true;

	// Remplit la jauge d'essence
	if (UWorld* Monde = GetWorld())
	{
		if (UFuelSubsystem* Essence = Monde->GetSubsystem<UFuelSubsystem>())
		{
			Essence->AjouterEssence(QuantiteEssence);
		}
		if (UPartieSubsystem* Partie = Monde->GetSubsystem<UPartieSubsystem>())
		{
			Partie->JerricanRamasse();
		}
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Green,
			FString::Printf(TEXT("Jerrican recupere ! +%d %% d'essence"), FMath::RoundToInt(QuantiteEssence)));
	}

	OnRamasse(Ramasseur);
	Destroy();
}

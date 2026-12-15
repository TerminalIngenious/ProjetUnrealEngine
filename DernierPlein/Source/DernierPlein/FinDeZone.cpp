#include "FinDeZone.h"

#include "PartieSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AFinDeZone::AFinDeZone()
{
	PrimaryActorTick.bCanEverTick = true;

	Racine = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	RootComponent = Racine;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylindre(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	PoteauGauche = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PoteauGauche"));
	PoteauDroit = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PoteauDroit"));
	Barre = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Barre"));

	for (UStaticMeshComponent* Piece : { PoteauGauche.Get(), PoteauDroit.Get(), Barre.Get() })
	{
		Piece->SetupAttachment(Racine);
		// Pas de collision : on passe dessous sans se cogner
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (Cylindre.Succeeded())
	{
		PoteauGauche->SetStaticMesh(Cylindre.Object);
		PoteauDroit->SetStaticMesh(Cylindre.Object);
	}
	if (Cube.Succeeded())
	{
		Barre->SetStaticMesh(Cube.Object);
	}
}

void AFinDeZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Les formes du moteur font 100 cm : on les etire a la bonne taille
	const float DemiLargeur = Largeur * 0.5f;
	const FVector EchellePoteau(0.4f, 0.4f, HauteurPortique / 100.f);
	PoteauGauche->SetRelativeScale3D(EchellePoteau);
	PoteauDroit->SetRelativeScale3D(EchellePoteau);
	PoteauGauche->SetRelativeLocation(FVector(0.f, -DemiLargeur, HauteurPortique * 0.5f));
	PoteauDroit->SetRelativeLocation(FVector(0.f, DemiLargeur, HauteurPortique * 0.5f));

	Barre->SetRelativeScale3D(FVector(0.4f, (Largeur + 40.f) / 100.f, 0.6f));
	Barre->SetRelativeLocation(FVector(0.f, 0.f, HauteurPortique));
}

void AFinDeZone::BeginPlay()
{
	Super::BeginPlay();

	// Vert pour une fin de zone, rouge pour l'arrivee
	const FLinearColor Couleur = bArrivee ? FLinearColor(0.9f, 0.1f, 0.1f) : FLinearColor(0.1f, 0.8f, 0.2f);
	for (UStaticMeshComponent* Piece : { PoteauGauche.Get(), PoteauDroit.Get(), Barre.Get() })
	{
		if (UMaterialInstanceDynamic* M = Piece->CreateAndSetMaterialInstanceDynamic(0))
		{
			M->SetVectorParameterValue(TEXT("Color"), Couleur);
		}
	}
}

void AFinDeZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bPasse)
	{
		return;
	}

	APawn* Voiture = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Voiture)
	{
		return;
	}

	// Position de la voiture vue depuis le portique : X = sens de la course, Y = largeur, Z = hauteur
	const FVector Local = GetActorTransform().InverseTransformPosition(Voiture->GetActorLocation());
	const bool bDansLePortique = FMath::Abs(Local.X) <= Profondeur * 0.5f
		&& FMath::Abs(Local.Y) <= Largeur * 0.5f
		&& Local.Z > -300.f && Local.Z < HauteurPortique + 300.f;
	if (!bDansLePortique)
	{
		return;
	}

	UPartieSubsystem* Partie = GetWorld()->GetSubsystem<UPartieSubsystem>();
	if (!Partie)
	{
		return;
	}
	bPasse = true;

	if (bArrivee)
	{
		Partie->Arrivee();
	}
	else
	{
		// Respawn juste apres le portique, un peu au-dessus du sol, dans le sens de la course
		const FVector PositionRespawn = GetActorLocation() + GetActorForwardVector() * 800.f + FVector(0.f, 0.f, 100.f);
		Partie->ZoneAtteinte(NomZoneSuivante, FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), PositionRespawn));
	}
}

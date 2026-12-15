#include "CarrosserieTwingo.h"

#include "ChaosVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

UCarrosserieTwingo::UCarrosserieTwingo()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UCarrosserieTwingo::BeginPlay()
{
	Super::BeginPlay();
	Construire();
}

namespace
{
	// Message de diagnostic a l'ecran (10 s)
	void Info(const FString& Texte, const FColor& Couleur = FColor::Cyan)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 10.f, Couleur, TEXT("Twingo : ") + Texte);
		}
	}
}

void UCarrosserieTwingo::Construire()
{
	if (bConstruite)
	{
		return;
	}
	bConstruite = true;

	USkeletalMeshComponent* Corps = GetOwner() ? Cast<USkeletalMeshComponent>(GetOwner()->GetRootComponent()) : nullptr;
	if (!Corps)
	{
		Info(FString::Printf(TEXT("la racine de la voiture n'est pas un modele squelettique (%s)"),
			GetOwner() && GetOwner()->GetRootComponent() ? *GetOwner()->GetRootComponent()->GetClass()->GetName() : TEXT("aucune")), FColor::Red);
		return;
	}

	// Les 20 morceaux de la Twingo (un par materiau).
	// Object_2 = les 4 pneus d'un bloc, Object_3 = les 4 jantes : on les remplace par de vraies roues.
	TArray<UStaticMesh*> Morceaux;
	TArray<UStaticMesh*> Affiches;
	FBox BoitePneus(ForceInit);
	for (int32 I = 2; I <= 21; ++I)
	{
		const FString Chemin = FString::Printf(TEXT("/Game/Vehicles/Twingo/renault_twingo/StaticMeshes/Object_%d.Object_%d"), I, I);
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Chemin))
		{
			Morceaux.Add(Mesh);
			if (I == 2)
			{
				BoitePneus = Mesh->GetBoundingBox();
			}
			if (I != 2 && I != 3)
			{
				Affiches.Add(Mesh);
			}
		}
	}
	if (Morceaux.Num() == 0)
	{
		Info(TEXT("modele introuvable dans Content/Vehicles/Twingo/renault_twingo/StaticMeshes"), FColor::Red);
		return; // on garde la voiture d'origine
	}

	// Taille de la Twingo (tous les morceaux ensemble)
	FBox BoiteTwingo(ForceInit);
	for (UStaticMesh* Mesh : Morceaux)
	{
		BoiteTwingo += Mesh->GetBoundingBox();
	}
	// Taille de la voiture d'origine, dans son propre repere (celle du modele 3D)
	FBox BoiteVoiture = Corps->GetSkeletalMeshAsset() ? Corps->GetSkeletalMeshAsset()->GetBounds().GetBox() : FBox(ForceInit);
	if (!BoiteVoiture.IsValid || BoiteVoiture.GetSize().X < 50.0)
	{
		// Secours : une voiture de 4,5 m de long, 1,9 m de large, posee sur l'origine
		BoiteVoiture = FBox(FVector(-225.0, -95.0, 0.0), FVector(225.0, 95.0, 140.0));
	}
	if (!BoiteTwingo.IsValid || !BoiteVoiture.IsValid)
	{
		Info(TEXT("impossible de mesurer les voitures"), FColor::Red);
		return;
	}

	// La Twingo est-elle allongee sur X ou sur Y ? On la tourne pour qu'elle soit dans l'axe de la voiture.
	const FVector TailleTwingo = BoiteTwingo.GetSize();
	const bool bTourner = TailleTwingo.Y > TailleTwingo.X;
	const double LongueurTwingo = FMath::Max(TailleTwingo.X, TailleTwingo.Y);
	const double Echelle = BoiteVoiture.GetSize().X * Proportion / FMath::Max(LongueurTwingo, 1.0);
	const FRotator Rotation(0.f, (bTourner ? 90.f : 0.f) + LacetSupplementaire, 0.f);

	// On aligne le centre (vu de dessus) et le bas des deux voitures
	const FVector BasTwingo(BoiteTwingo.GetCenter().X, BoiteTwingo.GetCenter().Y, BoiteTwingo.Min.Z);
	const FVector BasVoiture(BoiteVoiture.GetCenter().X, BoiteVoiture.GetCenter().Y, BoiteVoiture.Min.Z);
	const FVector Position = BasVoiture - Rotation.RotateVector(BasTwingo * Echelle);

	SetRelativeTransform(FTransform(Rotation, Position, FVector(Echelle)));

	for (UStaticMesh* Mesh : Affiches)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner());
		Piece->SetStaticMesh(Mesh);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetupAttachment(this);
		Piece->RegisterComponent();
	}

	EchelleRoue = static_cast<float>(Echelle);
	if (BoitePneus.IsValid)
	{
		CreerRoues(BoitePneus, Rotation);
	}

	// Tout ce qui s'affiche de la voiture d'origine devient invisible (elle sert toujours pour la physique)
	TArray<UPrimitiveComponent*> Composants;
	GetOwner()->GetComponents<UPrimitiveComponent>(Composants);
	for (UPrimitiveComponent* Composant : Composants)
	{
		if (Composant && !Composant->IsAttachedTo(this))
		{
			Composant->SetVisibility(false, false);
			Composant->SetHiddenInGame(true, false);
		}
	}

	Info(FString::Printf(TEXT("%d morceaux poses, echelle %.4f%s (Twingo %.0f x %.0f x %.0f, voiture %.0f x %.0f x %.0f)"),
		Morceaux.Num(), Echelle, bTourner ? TEXT(", tournee de 90 degres") : TEXT(""),
		TailleTwingo.X, TailleTwingo.Y, TailleTwingo.Z,
		BoiteVoiture.GetSize().X, BoiteVoiture.GetSize().Y, BoiteVoiture.GetSize().Z), FColor::Green);
}

void UCarrosserieTwingo::CreerRoues(const FBox& BoitePneus, const FRotator& Rotation)
{
	UStaticMesh* Cylindre = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Cylindre || !Cube)
	{
		return;
	}
	auto Couleur = [this, Base](const FLinearColor& C) -> UMaterialInstanceDynamic*
	{
		UMaterialInstanceDynamic* M = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		if (M)
		{
			M->SetVectorParameterValue(TEXT("Color"), C);
		}
		return M;
	};
	UMaterialInstanceDynamic* Pneu = Couleur(FLinearColor(0.02f, 0.02f, 0.02f));
	UMaterialInstanceDynamic* Jante = Couleur(FLinearColor(0.7f, 0.7f, 0.72f));
	UMaterialInstanceDynamic* Rayon = Couleur(FLinearColor(0.15f, 0.15f, 0.16f));

	// Dans le repere du modele : l'avant de la voiture, et l'axe des essieux
	const FVector Avant = Rotation.UnrotateVector(FVector::ForwardVector);
	const bool bLongueurSurX = FMath::Abs(Avant.X) > FMath::Abs(Avant.Y);
	LacetRoues = FMath::RadiansToDegrees(FMath::Atan2(Avant.Y, Avant.X));

	// La boite des 4 pneus : hauteur = diametre, coins = les 4 roues
	const FVector Taille = BoitePneus.GetSize();
	RayonRoue = static_cast<float>(Taille.Z) * 0.5f;
	const float Largeur = RayonRoue * 0.7f;
	const float MinL = static_cast<float>(bLongueurSurX ? BoitePneus.Min.X : BoitePneus.Min.Y);
	const float MaxL = static_cast<float>(bLongueurSurX ? BoitePneus.Max.X : BoitePneus.Max.Y);
	const float MinA = static_cast<float>(bLongueurSurX ? BoitePneus.Min.Y : BoitePneus.Min.X);
	const float MaxA = static_cast<float>(bLongueurSurX ? BoitePneus.Max.Y : BoitePneus.Max.X);
	const float Z = static_cast<float>(BoitePneus.Min.Z) + RayonRoue;
	const float PositionsL[2] = { MinL + RayonRoue, MaxL - RayonRoue };
	const float PositionsA[2] = { MinA + Largeur * 0.5f, MaxA - Largeur * 0.5f };
	const float SensAvant = static_cast<float>(bLongueurSurX ? Avant.X : Avant.Y); // > 0 : l'avant est du cote des L positifs

	auto Piece = [this](USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInstanceDynamic* Materiau, const FRotator& R, const FVector& Echelle)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner());
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(Parent);
		C->RegisterComponent();
		C->SetRelativeRotation(R);
		C->SetRelativeScale3D(Echelle);
		if (Materiau)
		{
			C->SetMaterial(0, Materiau);
		}
	};

	const float Diametre = 2.f * RayonRoue / 100.f; // les formes du moteur font 100 unites
	const float Epaisseur = Largeur / 100.f;
	for (const float L : PositionsL)
	{
		for (const float A : PositionsA)
		{
			const FVector Centre = bLongueurSurX ? FVector(L, A, Z) : FVector(A, L, Z);

			USceneComponent* Braquage = NewObject<USceneComponent>(GetOwner());
			Braquage->SetupAttachment(this);
			Braquage->RegisterComponent();
			Braquage->SetRelativeLocation(Centre);
			Braquage->SetRelativeRotation(FRotator(0.f, LacetRoues, 0.f));

			USceneComponent* Tourne = NewObject<USceneComponent>(GetOwner());
			Tourne->SetupAttachment(Braquage);
			Tourne->RegisterComponent();

			// Le cylindre du moteur est vertical : on le couche sur l'axe de la roue (Y)
			const FRotator Couche(0.f, 0.f, 90.f);
			Piece(Tourne, Cylindre, Pneu, Couche, FVector(Diametre, Diametre, Epaisseur));
			Piece(Tourne, Cylindre, Jante, Couche, FVector(Diametre * 0.62f, Diametre * 0.62f, Epaisseur * 1.08f));
			// Deux rayons en croix pour voir la roue tourner
			Piece(Tourne, Cube, Rayon, FRotator::ZeroRotator, FVector(Diametre * 0.6f, Epaisseur * 1.12f, Diametre * 0.09f));
			Piece(Tourne, Cube, Rayon, FRotator(90.f, 0.f, 0.f), FVector(Diametre * 0.6f, Epaisseur * 1.12f, Diametre * 0.09f));

			FRoue Roue;
			Roue.Braquage = Braquage;
			Roue.Rotation = Tourne;
			Roue.bAvant = (L > (MinL + MaxL) * 0.5f) == (SensAvant > 0.f);
			Roues.Add(Roue);
		}
	}
}

void UCarrosserieTwingo::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (Roues.Num() == 0 || !GetOwner())
	{
		return;
	}
	UChaosVehicleMovementComponent* Mouvement = GetOwner()->FindComponentByClass<UChaosVehicleMovementComponent>();
	if (!Mouvement)
	{
		return;
	}

	// Rotation : distance parcourue / rayon de la roue (rayon reel = rayon du modele x echelle)
	const float Vitesse = Mouvement->GetForwardSpeed(); // cm/s, negatif en marche arriere
	const float RayonReel = FMath::Max(RayonRoue * EchelleRoue, 1.f);
	AngleRoues = FMath::Fmod(AngleRoues + FMath::RadiansToDegrees(Vitesse * DeltaTime / RayonReel), 360.f);

	// Braquage des roues avant, d'apres le volant du joueur
	const float Braquage = Mouvement->GetSteeringInput() * 30.f;

	for (const FRoue& Roue : Roues)
	{
		if (Roue.Braquage.IsValid())
		{
			Roue.Braquage->SetRelativeRotation(FRotator(0.f, LacetRoues + (Roue.bAvant ? Braquage : 0.f), 0.f));
		}
		if (Roue.Rotation.IsValid())
		{
			Roue.Rotation->SetRelativeRotation(FRotator(-AngleRoues, 0.f, 0.f));
		}
	}
}

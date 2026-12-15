#include "CarrosserieTwingo.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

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

	// Les 20 morceaux de la Twingo (un par materiau)
	TArray<UStaticMesh*> Morceaux;
	for (int32 I = 2; I <= 21; ++I)
	{
		const FString Chemin = FString::Printf(TEXT("/Game/Vehicles/Twingo/renault_twingo/StaticMeshes/Object_%d.Object_%d"), I, I);
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Chemin))
		{
			Morceaux.Add(Mesh);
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

	for (UStaticMesh* Mesh : Morceaux)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner());
		Piece->SetStaticMesh(Mesh);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetupAttachment(this);
		Piece->RegisterComponent();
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

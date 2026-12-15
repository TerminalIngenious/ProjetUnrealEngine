#include "Carrosserie.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ChaosVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	void MessageCarrosserie(const FString& Texte, const FColor& Couleur)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 10.f, Couleur, TEXT("Carrosserie : ") + Texte);
		}
	}

	bool NomDeRoue(const FString& Nom)
	{
		const FString N = Nom.ToLower();
		if (N.Contains(TEXT("steering")) || N.Contains(TEXT("volant")))
		{
			return false; // le volant n'est pas une roue !
		}
		// On decoupe le nom en mots (wheel_low_001 -> wheel, low, 001) pour ne pas confondre "rim" et "trim"
		FString Propre;
		for (const TCHAR C : N)
		{
			Propre.AppendChar(FChar::IsAlpha(C) ? C : TEXT(' '));
		}
		TArray<FString> Mots;
		Propre.ParseIntoArrayWS(Mots);
		for (const FString& Mot : Mots)
		{
			for (const TCHAR* Debut : { TEXT("wheel"), TEXT("tire"), TEXT("tyre"), TEXT("roue"), TEXT("pneu"), TEXT("jante") })
			{
				if (Mot.StartsWith(Debut))
				{
					return true;
				}
			}
			if (Mot == TEXT("rim") || Mot == TEXT("rims"))
			{
				return true;
			}
		}
		return false;
	}

	/** Un objet qui contient plusieurs roues a la fois est bien plus long que haut. */
	bool PlusieursRoues(const FBox& Boite)
	{
		const FVector T = Boite.GetSize();
		return FMath::Max(T.X, T.Y) > 1.8 * T.Z;
	}
}

UCarrosserie::UCarrosserie()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UCarrosserie::Construire(const FString& Dossier, const TArray<FString>& RouesForcees, float Proportion, float TourEnPlus)
{
	if (bConstruite)
	{
		return;
	}
	bConstruite = true;

	USkeletalMeshComponent* Corps = GetOwner() ? Cast<USkeletalMeshComponent>(GetOwner()->GetRootComponent()) : nullptr;
	if (!Corps)
	{
		MessageCarrosserie(TEXT("la voiture de base n'a pas de modele squelettique"), FColor::Red);
		return;
	}

	// Tous les modeles 3D du dossier
	TArray<FAssetData> Trouves;
	FAssetRegistryModule& Registre = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	FARFilter Filtre;
	Filtre.PackagePaths.Add(FName(*Dossier));
	Filtre.bRecursivePaths = true;
	Filtre.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	Registre.Get().GetAssets(Filtre, Trouves);

	TArray<UStaticMesh*> Carrosserie;
	TArray<UStaticMesh*> PartiesDeRoues;
	FBox BoiteTotale(ForceInit);
	for (const FAssetData& Asset : Trouves)
	{
		UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		if (!Mesh)
		{
			continue;
		}
		BoiteTotale += Mesh->GetBoundingBox();
		const FString Nom = Mesh->GetName();
		if (RouesForcees.Contains(Nom) || NomDeRoue(Nom))
		{
			PartiesDeRoues.Add(Mesh);
		}
		else
		{
			Carrosserie.Add(Mesh);
		}
	}
	if (Carrosserie.Num() == 0)
	{
		MessageCarrosserie(FString::Printf(TEXT("aucun modele dans %s"), *Dossier), FColor::Red);
		return;
	}

	// Taille de la voiture de base, dans son propre repere
	FBox BoiteVoiture = Corps->GetSkeletalMeshAsset() ? Corps->GetSkeletalMeshAsset()->GetBounds().GetBox() : FBox(ForceInit);
	if (!BoiteVoiture.IsValid || BoiteVoiture.GetSize().X < 50.0)
	{
		BoiteVoiture = FBox(FVector(-225.0, -95.0, 0.0), FVector(225.0, 95.0, 140.0));
	}

	// Mise a l'echelle, rotation (si le modele est allonge sur Y) et placement (centre et bas alignes)
	const FVector TailleModele = BoiteTotale.GetSize();
	const bool bTourner = TailleModele.Y > TailleModele.X;
	const double Longueur = FMath::Max(TailleModele.X, TailleModele.Y);
	Echelle = static_cast<float>(BoiteVoiture.GetSize().X * Proportion / FMath::Max(Longueur, 1.0));
	const FRotator Rotation(0.f, (bTourner ? 90.f : 0.f) + TourEnPlus, 0.f);
	const FVector BasModele(BoiteTotale.GetCenter().X, BoiteTotale.GetCenter().Y, BoiteTotale.Min.Z);
	const FVector BasVoiture(BoiteVoiture.GetCenter().X, BoiteVoiture.GetCenter().Y, BoiteVoiture.Min.Z);
	SetRelativeTransform(FTransform(Rotation, BasVoiture - Rotation.RotateVector(BasModele * Echelle), FVector(Echelle)));

	// L'avant de la voiture, vu dans le repere du modele
	AvantModele = Rotation.UnrotateVector(FVector::ForwardVector);
	LacetRoues = FMath::RadiansToDegrees(FMath::Atan2(AvantModele.Y, AvantModele.X));
	CentreModele = BoiteTotale.GetCenter();

	// La carrosserie
	for (UStaticMesh* Mesh : Carrosserie)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner());
		Piece->SetStaticMesh(Mesh);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetupAttachment(this);
		Piece->RegisterComponent();
	}

	// Les roues : en bloc (remplacees par des roues generees) ou separees (regroupees roue par roue)
	FBox BoitePneus(ForceInit);
	TArray<TPair<FBox, TArray<UStaticMesh*>>> Groupes;
	for (UStaticMesh* Mesh : PartiesDeRoues)
	{
		const FBox Boite = Mesh->GetBoundingBox();
		if (PlusieursRoues(Boite))
		{
			BoitePneus += Boite;
			continue;
		}
		// Regroupe le pneu, la jante, etc. d'une meme roue
		bool bRange = false;
		for (TPair<FBox, TArray<UStaticMesh*>>& Groupe : Groupes)
		{
			const double Seuil = 0.5 * FMath::Max(Groupe.Key.GetSize().Z, Boite.GetSize().Z);
			if (FVector::Dist(Groupe.Key.GetCenter(), Boite.GetCenter()) < Seuil)
			{
				Groupe.Key += Boite;
				Groupe.Value.Add(Mesh);
				bRange = true;
				break;
			}
		}
		if (!bRange)
		{
			TArray<UStaticMesh*> Liste;
			Liste.Add(Mesh);
			Groupes.Emplace(Boite, Liste);
		}
	}
	for (const TPair<FBox, TArray<UStaticMesh*>>& Groupe : Groupes)
	{
		CreerRoueSeparee(Groupe.Value, Groupe.Key);
	}
	if (BoitePneus.IsValid && Groupes.Num() == 0)
	{
		CreerRouesGenerees(BoitePneus);
	}

	// Tout ce qui s'affiche de la voiture de base devient invisible (elle sert toujours pour la physique)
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

	MessageCarrosserie(FString::Printf(TEXT("%d morceaux, %d roues %s, echelle %.4f"), Carrosserie.Num(), Roues.Num(),
		Groupes.Num() > 0 ? TEXT("du modele") : TEXT("generees"), Echelle), FColor::Green);
}

bool UCarrosserie::EstALAvant(const FVector& Centre) const
{
	return FVector::DotProduct(Centre - CentreModele, AvantModele) > 0.0;
}

void UCarrosserie::CreerRoueSeparee(const TArray<UStaticMesh*>& Morceaux, const FBox& Boite)
{
	const FVector Centre = Boite.GetCenter();

	// Pivot qui braque (au centre de la roue, oriente vers l'avant), puis pivot qui tourne
	USceneComponent* Braquage = NewObject<USceneComponent>(GetOwner());
	Braquage->SetupAttachment(this);
	Braquage->RegisterComponent();
	Braquage->SetRelativeLocation(Centre);
	Braquage->SetRelativeRotation(FRotator(0.f, LacetRoues, 0.f));

	USceneComponent* Tourne = NewObject<USceneComponent>(GetOwner());
	Tourne->SetupAttachment(Braquage);
	Tourne->RegisterComponent();

	// Les morceaux gardent exactement leur place dans le modele
	const FRotator Inverse(0.f, -LacetRoues, 0.f);
	for (UStaticMesh* Mesh : Morceaux)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner());
		Piece->SetStaticMesh(Mesh);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetupAttachment(Tourne);
		Piece->RegisterComponent();
		Piece->SetRelativeRotation(Inverse);
		Piece->SetRelativeLocation(Inverse.RotateVector(-Centre));
	}

	FRoue Roue;
	Roue.Braquage = Braquage;
	Roue.Rotation = Tourne;
	Roue.bAvant = EstALAvant(Centre);
	Roue.Rayon = static_cast<float>(Boite.GetSize().Z) * 0.5f;
	Roues.Add(Roue);
}

void UCarrosserie::CreerRouesGenerees(const FBox& BoitePneus)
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
	UMaterialInstanceDynamic* Rayons = Couleur(FLinearColor(0.15f, 0.15f, 0.16f));

	// La boite des 4 pneus : hauteur = diametre, coins = les 4 roues
	const bool bLongueurSurX = FMath::Abs(AvantModele.X) > FMath::Abs(AvantModele.Y);
	const float RayonRoue = static_cast<float>(BoitePneus.GetSize().Z) * 0.5f;
	const float Largeur = RayonRoue * 0.7f;
	const float MinL = static_cast<float>(bLongueurSurX ? BoitePneus.Min.X : BoitePneus.Min.Y);
	const float MaxL = static_cast<float>(bLongueurSurX ? BoitePneus.Max.X : BoitePneus.Max.Y);
	const float MinA = static_cast<float>(bLongueurSurX ? BoitePneus.Min.Y : BoitePneus.Min.X);
	const float MaxA = static_cast<float>(bLongueurSurX ? BoitePneus.Max.Y : BoitePneus.Max.X);
	const float Z = static_cast<float>(BoitePneus.Min.Z) + RayonRoue;
	const float PositionsL[2] = { MinL + RayonRoue, MaxL - RayonRoue };
	const float PositionsA[2] = { MinA + Largeur * 0.5f, MaxA - Largeur * 0.5f };

	auto Ajouter = [this](USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInstanceDynamic* Materiau, const FRotator& R, const FVector& E)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner());
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(Parent);
		C->RegisterComponent();
		C->SetRelativeRotation(R);
		C->SetRelativeScale3D(E);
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

			const FRotator Couche(0.f, 0.f, 90.f); // cylindre couche sur l'axe de la roue
			Ajouter(Tourne, Cylindre, Pneu, Couche, FVector(Diametre, Diametre, Epaisseur));
			Ajouter(Tourne, Cylindre, Jante, Couche, FVector(Diametre * 0.62f, Diametre * 0.62f, Epaisseur * 1.08f));
			Ajouter(Tourne, Cube, Rayons, FRotator::ZeroRotator, FVector(Diametre * 0.6f, Epaisseur * 1.12f, Diametre * 0.09f));
			Ajouter(Tourne, Cube, Rayons, FRotator(90.f, 0.f, 0.f), FVector(Diametre * 0.6f, Epaisseur * 1.12f, Diametre * 0.09f));

			FRoue Roue;
			Roue.Braquage = Braquage;
			Roue.Rotation = Tourne;
			Roue.bAvant = EstALAvant(Centre);
			Roue.Rayon = RayonRoue;
			Roues.Add(Roue);
		}
	}
}

void UCarrosserie::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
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

	Distance += Mouvement->GetForwardSpeed() * DeltaTime; // cm, negatif en marche arriere
	const float Braquage = Mouvement->GetSteeringInput() * 30.f;

	for (const FRoue& Roue : Roues)
	{
		const float RayonReel = FMath::Max(Roue.Rayon * Echelle, 1.f);
		const float Angle = FMath::Fmod(FMath::RadiansToDegrees(Distance / RayonReel), 360.f);
		if (Roue.Braquage.IsValid())
		{
			Roue.Braquage->SetRelativeRotation(FRotator(0.f, LacetRoues + (Roue.bAvant ? Braquage : 0.f), 0.f));
		}
		if (Roue.Rotation.IsValid())
		{
			Roue.Rotation->SetRelativeRotation(FRotator(-Angle, 0.f, 0.f));
		}
	}
}

#include "PartieSubsystem.h"

#include "AssetRegistry/AssetRegistryModule.h"

#include "Carrosserie.h"
#include "FuelSubsystem.h"
#include "GenerateurMonde.h"
#include "Jerrican.h"
#include "VoyageReel.h"
#include "GenerateurVille.h"
#include "ChaosVehicleMovementComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "ChaosVehicleWheel.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** Les voitures proposees au debut de la partie. Pour en ajouter une : une ligne de plus ici. */
	struct FChoixVoiture
	{
		const TCHAR* Nom;
		const TCHAR* Description;
		const TCHAR* Classe;        // voiture du template qui sert pour la physique
		const TCHAR* Dossier;       // modele 3D a poser dessus (nullptr = voiture du template telle quelle)
		const TCHAR* RouesForcees;  // morceaux a traiter comme des roues, separes par des virgules (si leur nom ne le dit pas)
		float Consommation;         // 1 = normale
		float TourEnPlus;           // 180 si le modele arrive a l'envers
		const TCHAR* Credit;        // auteur du modele (licences Creative Commons)
	};

	const TCHAR* const Sportive = TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/BP_VehicleAdvSportsCar.BP_VehicleAdvSportsCar_C");
	const TCHAR* const ToutTerrain = TEXT("/Game/VehicleTemplate/Blueprints/OffroadCar/BP_VehicleAdvOffroadCar.BP_VehicleAdvOffroadCar_C");

	const FChoixVoiture Voitures[] = {
		{ TEXT("Twingo"), TEXT("Petite et economique\nConsomme 25 % de moins"), Sportive,
			TEXT("/Game/Vehicles/Twingo"), TEXT("Object_2,Object_3"), 0.75f, 0.f,
			TEXT("\"Renault Twingo\" par GraveDiggerMonsterTruck (Sketchfab), CC BY") },
		{ TEXT("Clio V6"), TEXT("Nerveuse et rapide\nConsomme 10 % de plus"), Sportive,
			TEXT("/Game/Vehicles/ClioV6"), TEXT(""), 1.1f, 180.f,
			TEXT("\"2003 Renault Clio V6 Renault Sport\" par OUTPISTON (Sketchfab), CC BY-NC-SA") },
		{ TEXT("Lada Niva"), TEXT("4x4 increvable\nParfaite hors de la route"), ToutTerrain,
			TEXT("/Game/Vehicles/Lada"), TEXT(""), 0.95f, 0.f,
			TEXT("\"Lada Niva\" par Greg McKechnie (Sketchfab), CC BY") },
		{ TEXT("La sportive"), TEXT("Rapide mais gourmande\nConsomme 25 % de plus"), Sportive,
			nullptr, TEXT(""), 1.25f, 0.f, nullptr },
		{ TEXT("Le tout-terrain"), TEXT("Robuste\nConsommation normale"), ToutTerrain,
			nullptr, TEXT(""), 1.f, 0.f, nullptr },
	};
	constexpr int32 NbVoitures = UE_ARRAY_COUNT(Voitures);

	/** Modeles des monuments (credites seulement s'ils sont importes dans le projet). */
	struct FCreditMonument
	{
		const TCHAR* Dossier;
		const TCHAR* Credit;
	};
	const FCreditMonument CreditsMonuments[] = {
		{ TEXT("/Game/Monuments/TourEiffel"), TEXT("\"FREE La Tour Eiffel\" par SDC PERFORMANCE (Sketchfab), CC BY 4.0") },
		{ TEXT("/Game/Monuments/NotreDame"), TEXT("\"Notre Dame de Paris\" par Chigirinsky, publie par Luis Alberto Galdames Marquez (Sketchfab), CC BY 4.0") },
		{ TEXT("/Game/Monuments/ArcDeTriomphe"), TEXT("\"Arc de Triomphe\" (Sketchfab)") },
		{ TEXT("/Game/Monuments/GrandeArche"), TEXT("\"Grande Arche\" (modele importe)") },
	};

	FString Credits()
	{
		FString Texte = TEXT("Modeles 3D :");
		for (const FChoixVoiture& V : Voitures)
		{
			if (V.Credit)
			{
				Texte += TEXT("\n");
				Texte += V.Credit;
			}
		}
		FAssetRegistryModule& Registre = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		for (const FCreditMonument& C : CreditsMonuments)
		{
			if (Registre.Get().HasAssets(FName(C.Dossier), true))
			{
				Texte += TEXT("\n");
				Texte += C.Credit;
			}
		}
		return Texte;
	}
}

int32 UPartieSubsystem::DernierChoix = 0;

bool UPartieSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPartieSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPartieSubsystem, STATGROUP_Tickables);
}

void UPartieSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	CreerInterface(InWorld);

	// Sur la map DernierPlein_Paris : la grande ville facon Paris (pack City Sample Buildings)
	if (UGameplayStatics::GetCurrentLevelName(&InWorld, true) == TEXT("DernierPlein_Paris"))
	{
		bool bDejaPresente = false;
		for (TActorIterator<AGenerateurVille> It(&InWorld); It; ++It)
		{
			bDejaPresente = true;
		}
		if (!bDejaPresente)
		{
			InWorld.SpawnActor<AGenerateurVille>(AGenerateurVille::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
		}
	}

	// Sur la map DernierPlein_France : le road trip dans la vraie France (Cesium)
	if (UGameplayStatics::GetCurrentLevelName(&InWorld, true) == TEXT("DernierPlein_France"))
	{
		bool bDejaPresent = false;
		for (TActorIterator<AVoyageReel> It(&InWorld); It; ++It)
		{
			bDejaPresent = true;
		}
		if (!bDejaPresent)
		{
			InWorld.SpawnActor<AVoyageReel>(AVoyageReel::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
		}
	}

	// Sur la map DernierPlein_Route, le monde est genere automatiquement
	if (UGameplayStatics::GetCurrentLevelName(&InWorld, true) == TEXT("DernierPlein_Route"))
	{
		bool bDejaPresent = false;
		for (TActorIterator<AGenerateurMonde> It(&InWorld); It; ++It)
		{
			bDejaPresent = true;
		}
		if (!bDejaPresent)
		{
			InWorld.SpawnActor<AGenerateurMonde>(AGenerateurMonde::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
		}
	}
}

void UPartieSubsystem::Deinitialize()
{
	if (Viewport.IsValid())
	{
		if (Interface.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Interface.ToSharedRef());
		}
		if (EcranFin.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(EcranFin.ToSharedRef());
		}
		if (EcranSelection.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(EcranSelection.ToSharedRef());
		}
	}
	Interface.Reset();
	EcranFin.Reset();
	EcranSelection.Reset();
	Super::Deinitialize();
}

float UPartieSubsystem::GetTemps() const
{
	if (!bDemarre)
	{
		return 0.f;
	}
	const float Fin = bTerminee ? TempsFin : GetWorld()->GetTimeSeconds();
	return Fin - TempsDepart;
}

FString UPartieSubsystem::TempsTexte() const
{
	const int32 Total = FMath::FloorToInt(GetTemps());
	return FString::Printf(TEXT("%02d:%02d"), Total / 60, Total % 60);
}

void UPartieSubsystem::Tick(float DeltaTime)
{
	UWorld* Monde = GetWorld();
	if (!Monde || !Monde->HasBegunPlay())
	{
		return;
	}

	BanniereRestante = FMath::Max(0.f, BanniereRestante - DeltaTime);

	// Debut de partie : la position de depart de la voiture sert de premier point de respawn
	if (!bDemarre)
	{
		APawn* Voiture = UGameplayStatics::GetPlayerPawn(Monde, 0);
		if (!Voiture)
		{
			return;
		}
		PointRespawn = Voiture->GetActorTransform();
		TempsDepart = Monde->GetTimeSeconds();
		bDemarre = true;
		Surbrillance = DernierChoix;
		AfficherSelection();
		return;
	}

	// Ecran de choix de la voiture : fleches (ou Q / D) pour choisir, Entree pour partir
	if (bSelection)
	{
		if (UFuelSubsystem* Essence = Monde->GetSubsystem<UFuelSubsystem>())
		{
			Essence->BloquerVoiture();
		}
		APlayerController* PC = UGameplayStatics::GetPlayerController(Monde, 0);
		if (PC)
		{
			if (PC->GetPawn())
			{
				PC->GetPawn()->DisableInput(PC);
			}
			if (PC->WasInputKeyJustPressed(EKeys::Left) || PC->WasInputKeyJustPressed(EKeys::Q) || PC->WasInputKeyJustPressed(EKeys::A))
			{
				Surbrillance = (Surbrillance + NbVoitures - 1) % NbVoitures;
			}
			if (PC->WasInputKeyJustPressed(EKeys::Right) || PC->WasInputKeyJustPressed(EKeys::D))
			{
				Surbrillance = (Surbrillance + 1) % NbVoitures;
			}
			if (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::SpaceBar))
			{
				ValiderSelection();
			}
		}
		return;
	}

	// Freinage renforce : les voitures du template freinent mollement. Quand on freine, on ajoute
	// une deceleration (environ 0,9 g de plus) dans le sens oppose au mouvement.
	if (!bTerminee)
	{
		if (APawn* Voiture = UGameplayStatics::GetPlayerPawn(Monde, 0))
		{
			UChaosVehicleMovementComponent* Mouvement = Voiture->FindComponentByClass<UChaosVehicleMovementComponent>();
			UPrimitiveComponent* Corps = Cast<UPrimitiveComponent>(Voiture->GetRootComponent());
			if (Mouvement && Corps && Corps->IsSimulatingPhysics())
			{
				const float Vitesse = Mouvement->GetForwardSpeed(); // cm/s, positif en marche avant
				const float Frein = Mouvement->GetBrakeInput();
				if (Frein > 0.05f && FMath::Abs(Vitesse) > 150.f)
				{
					Corps->AddForce(-Voiture->GetActorForwardVector() * FMath::Sign(Vitesse) * 900.f * Frein, NAME_None, true);
				}

				// --- Direction a la souris (remplace Q / D) ---
				DirectionSouris(Voiture, Mouvement, DeltaTime);

				// --- Conduite arcade ---
				ConduiteArcade(Voiture, Mouvement, Corps, Vitesse, DeltaTime);

				// Flou de mouvement : rien en ville a petite vitesse, puis de plus en plus fort (courbe qui s'accelere)
				// jusqu'a ~180 km/h. Applique sur la camera de la voiture (passe devant les reglages de la map).
				const float Kmh = FMath::Abs(Vitesse) * 0.036f;
				const float T = FMath::Clamp((Kmh - 25.f) / 155.f, 0.f, 1.f);
				Flou = FMath::FInterpTo(Flou, FMath::Pow(T, 1.6f), DeltaTime, 4.f);
				TArray<UCameraComponent*> Cameras;
				Voiture->GetComponents(Cameras);
				for (UCameraComponent* Camera : Cameras)
				{
					FPostProcessSettings& Reglages = Camera->PostProcessSettings;
					Reglages.bOverride_MotionBlurAmount = true;
					Reglages.MotionBlurAmount = Flou;
					Reglages.bOverride_MotionBlurMax = true;
					Reglages.MotionBlurMax = 0.5f + 9.5f * Flou; // en % de l'ecran
					Reglages.bOverride_MotionBlurTargetFPS = true;
					Reglages.MotionBlurTargetFPS = 30;
					Camera->PostProcessBlendWeight = 1.f;

					// FOV qui s'elargit avec la vitesse : +18 degres a 200 km/h
					if (FovBase < 0.f)
					{
						FovBase = Camera->FieldOfView;
					}
					const float V = FMath::Clamp(Kmh / 200.f, 0.f, 1.f);
					const float CibleFov = FovBase + 18.f * V * V * (3.f - 2.f * V);
					Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, CibleFov, DeltaTime, 3.f));
				}
			}
		}
	}

	// Ecran d'arrivee : voiture bloquee, Entree (ou Espace) pour rejouer
	if (bTerminee)
	{
		if (UFuelSubsystem* Essence = Monde->GetSubsystem<UFuelSubsystem>())
		{
			Essence->BloquerVoiture();
		}
		APlayerController* PC = UGameplayStatics::GetPlayerController(Monde, 0);
		if (PC && (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::SpaceBar)))
		{
			const FString NomMap = UGameplayStatics::GetCurrentLevelName(this, true);
			UGameplayStatics::OpenLevel(this, FName(*NomMap));
		}
	}
}

void UPartieSubsystem::ZoneAtteinte(const FString& NomZone, const FTransform& NouveauRespawn)
{
	if (bTerminee)
	{
		return;
	}
	ZoneActuelle = NomZone;
	PointRespawn = NouveauRespawn;
	Banniere(NomZone);
}

void UPartieSubsystem::Respawn()
{
	UWorld* Monde = GetWorld();
	++NbPannes;

	TeleporterVoiture(PointRespawn);

	if (UFuelSubsystem* Essence = Monde->GetSubsystem<UFuelSubsystem>())
	{
		Essence->Reprendre(EssenceRespawn);
	}

	Banniere(FString::Printf(TEXT("Panne ! Retour au debut : %s"), *ZoneActuelle));
}

void UPartieSubsystem::TeleporterVoiture(const FTransform& Destination)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	APawn* Voiture = PC ? PC->GetPawn() : nullptr;
	if (Voiture)
	{
		// Teleporte la voiture et coupe tout son elan
		Voiture->SetActorLocationAndRotation(Destination.GetLocation(), Destination.GetRotation(), false, nullptr,
			ETeleportType::TeleportPhysics);
		if (UPrimitiveComponent* Corps = Cast<UPrimitiveComponent>(Voiture->GetRootComponent()))
		{
			Corps->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Corps->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
		if (UChaosVehicleMovementComponent* Mouvement = Voiture->FindComponentByClass<UChaosVehicleMovementComponent>())
		{
			Mouvement->SetThrottleInput(0.f);
			Mouvement->SetBrakeInput(0.f);
			Mouvement->SetHandbrakeInput(false);
		}
		Voiture->EnableInput(PC);
	}
	if (PC)
	{
		PC->EnableInput(PC);
	}
}

void UPartieSubsystem::DefinirDepart(const FString& NomZone, const FTransform& Depart)
{
	ZoneActuelle = NomZone;
	PointRespawn = Depart;
	TeleporterVoiture(Depart);
	if (bDemarre)
	{
		TempsDepart = GetWorld()->GetTimeSeconds();
	}
	Banniere(NomZone);
}

void UPartieSubsystem::ChangerDeLieu(const FString& NomZone, const FTransform& Depart)
{
	if (bTerminee)
	{
		return;
	}
	ZoneActuelle = NomZone;
	PointRespawn = Depart;
	TeleporterVoiture(Depart);
	Banniere(NomZone);
}

void UPartieSubsystem::Arrivee()
{
	if (bTerminee || !bDemarre)
	{
		return;
	}
	bTerminee = true;
	TempsFin = GetWorld()->GetTimeSeconds();

	// Total = ramasses + ceux encore dans la map
	int32 Restants = 0;
	for (TActorIterator<AJerrican> It(GetWorld()); It; ++It)
	{
		++Restants;
	}
	NbJerricansTotal = NbJerricans + Restants;

	// On coupe les commandes de la voiture (pas celles du joueur : il faut pouvoir appuyer sur Entree)
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (PC && PC->GetPawn())
	{
		PC->GetPawn()->DisableInput(PC);
	}

	BanniereRestante = 0.f;
	AfficherEcranFin();
}

void UPartieSubsystem::Banniere(const FString& Texte)
{
	TexteBanniere = Texte;
	BanniereRestante = bSelection ? 0.f : DureeBanniere;
}

void UPartieSubsystem::ValiderSelection()
{
	bSelection = false;
	DernierChoix = Surbrillance;
	if (Viewport.IsValid() && EcranSelection.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(EcranSelection.ToSharedRef());
	}
	EcranSelection.Reset();

	AppliquerVoiture();

	// La course commence maintenant
	TempsDepart = GetWorld()->GetTimeSeconds();
	Banniere(ZoneActuelle);
}

void UPartieSubsystem::AppliquerVoiture()
{
	UWorld* Monde = GetWorld();
	const FChoixVoiture& Choix = Voitures[FMath::Clamp(Surbrillance, 0, NbVoitures - 1)];
	APlayerController* PC = UGameplayStatics::GetPlayerController(Monde, 0);
	if (!PC)
	{
		return;
	}

	auto Message = [](const FString& Texte, const FColor& Couleur)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 10.f, Couleur, TEXT("Voiture : ") + Texte);
		}
	};

	// Change de voiture si besoin : on remplace l'ancienne par la nouvelle, au point de depart
	APawn* Ancienne = PC->GetPawn();
	UClass* Classe = LoadClass<APawn>(nullptr, Choix.Classe);
	if (!Classe)
	{
		Message(FString::Printf(TEXT("modele introuvable : %s"), Choix.Classe), FColor::Red);
	}
	else if (Ancienne && !Ancienne->IsA(Classe))
	{
		const FString NomAncienne = Ancienne->GetClass()->GetName();
		PC->UnPossess();
		Ancienne->Destroy();
		FActorSpawnParameters Parametres;
		Parametres.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (APawn* Nouvelle = Monde->SpawnActor<APawn>(Classe, PointRespawn, Parametres))
		{
			PC->Possess(Nouvelle);
			Message(FString::Printf(TEXT("%s remplacee par %s"), *NomAncienne, *Classe->GetName()), FColor::Green);
		}
		else
		{
			Message(TEXT("impossible de creer la nouvelle voiture"), FColor::Red);
		}
	}
	else
	{
		Message(FString::Printf(TEXT("%s (deja la bonne voiture)"), Ancienne ? *Ancienne->GetClass()->GetName() : TEXT("aucune")), FColor::Green);
	}

	APawn* Voiture = PC->GetPawn();
	if (!Voiture)
	{
		return;
	}
	TeleporterVoiture(PointRespawn); // remet aussi les commandes en marche

	// Habillage avec le modele 3D choisi
	if (Choix.Dossier && Voiture->GetRootComponent() && !Voiture->FindComponentByClass<UCarrosserie>())
	{
		TArray<FString> RouesForcees;
		FString(Choix.RouesForcees).ParseIntoArray(RouesForcees, TEXT(","), true);
		UCarrosserie* Habillage = NewObject<UCarrosserie>(Voiture);
		Habillage->SetupAttachment(Voiture->GetRootComponent());
		Habillage->RegisterComponent();
		Voiture->AddInstanceComponent(Habillage);
		Habillage->Construire(Choix.Dossier, RouesForcees, 0.92f, Choix.TourEnPlus);
	}

	if (UFuelSubsystem* Essence = Monde->GetSubsystem<UFuelSubsystem>())
	{
		Essence->DefinirConsommation(Choix.Consommation);
	}
}

void UPartieSubsystem::AfficherSelection()
{
	if (!Viewport.IsValid())
	{
		return;
	}
	TWeakObjectPtr<UPartieSubsystem> Self(this);

	TSharedRef<SHorizontalBox> Cartes = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < NbVoitures; ++Index)
	{
		Cartes->AddSlot()
		.AutoWidth()
		.Padding(10.f, 0.f)
		[
			SNew(SBox)
			.WidthOverride(240.f)
			.HeightOverride(170.f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor_Lambda([Self, Index]() -> FSlateColor
				{
					const bool bChoisie = Self.IsValid() && Self->Surbrillance == Index;
					return FSlateColor(bChoisie ? FLinearColor(1.f, 0.65f, 0.f, 0.95f) : FLinearColor(0.15f, 0.15f, 0.15f, 0.85f));
				})
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.Padding(16.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
						.ColorAndOpacity(FLinearColor::White)
						.Text(FText::FromString(Voitures[Index].Nom))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
						.ColorAndOpacity(FLinearColor(0.95f, 0.95f, 0.95f))
						.Justification(ETextJustify::Center)
						.Text(FText::FromString(Voitures[Index].Description))
					]
				]
			]
		];
	}

	EcranSelection = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.6f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 44))
				.ColorAndOpacity(FLinearColor(1.f, 0.8f, 0.f))
				.Text(FText::FromString(TEXT("DERNIER PLEIN")))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 40.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 20))
				.ColorAndOpacity(FLinearColor::White)
				.Text(FText::FromString(TEXT("Choisis ta voiture")))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				Cartes
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 40.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Italic", 16))
				.ColorAndOpacity(FLinearColor(0.85f, 0.85f, 0.85f))
				.Text(FText::FromString(TEXT("Fleches gauche / droite pour choisir, Entree pour partir")))
			]
		];

	Viewport->AddViewportWidgetContent(EcranSelection.ToSharedRef(), 60);
}

void UPartieSubsystem::CreerInterface(UWorld& InWorld)
{
	UGameViewportClient* Client = InWorld.GetGameViewport();
	if (!Client)
	{
		return;
	}
	Viewport = Client;
	TWeakObjectPtr<UPartieSubsystem> Self(this);

	Interface = SNew(SOverlay)
		// Infos en bas a gauche, au-dessus de la jauge d'essence
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(40.f, 0.f, 0.f, 110.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
				.ColorAndOpacity(FLinearColor::White)
				.ShadowOffset(FVector2D(1.f, 1.f))
				.Text_Lambda([Self]() -> FText
				{
					return Self.IsValid() ? FText::FromString(Self->ZoneActuelle) : FText::GetEmpty();
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
				.ColorAndOpacity(FLinearColor(0.9f, 0.9f, 0.9f))
				.ShadowOffset(FVector2D(1.f, 1.f))
				.Text_Lambda([Self]() -> FText
				{
					if (!Self.IsValid())
					{
						return FText::GetEmpty();
					}
					return FText::FromString(FString::Printf(TEXT("Temps %s    Pannes %d    Jerricans %d"),
						*Self->TempsTexte(), Self->NbPannes, Self->NbJerricans));
				})
			]
		]
		// En bas au centre : "DRIFT" et la position du volant (souris)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 26.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
				.ColorAndOpacity(FLinearColor(1.f, 0.55f, 0.05f))
				.ShadowOffset(FVector2D(2.f, 2.f))
				.Text(FText::FromString(TEXT("DRIFT")))
				.Visibility_Lambda([Self]() { return Self.IsValid() && Self->bDrift ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.WidthOverride(LargeurVolant)
				.HeightOverride(10.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.45f))
					]
					+ SOverlay::Slot()
					.HAlign(HAlign_Center)
					[
						SNew(SBox)
						.WidthOverride(2.f)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(FLinearColor(1.f, 1.f, 1.f, 0.6f))
						]
					]
					+ SOverlay::Slot()
					.HAlign(HAlign_Left)
					[
						SNew(SBox)
						.Padding_Lambda([Self]() -> FMargin
						{
							const float V = Self.IsValid() ? Self->VolantApplique : 0.f;
							return FMargin((LargeurVolant - 12.f) * 0.5f * (1.f + V), 0.f, 0.f, 0.f);
						})
						[
							SNew(SBox)
							.WidthOverride(12.f)
							[
								SNew(SBorder)
								.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
								.BorderBackgroundColor(FLinearColor(0.10f, 0.45f, 1.f, 1.f))
							]
						]
					]
				]
			]
		]
		// Bandeau au centre (changement de zone, panne)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 140.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 32))
			.ColorAndOpacity(FLinearColor::White)
			.ShadowOffset(FVector2D(2.f, 2.f))
			.Visibility_Lambda([Self]() -> EVisibility
			{
				return (Self.IsValid() && Self->BanniereRestante > 0.f) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			.Text_Lambda([Self]() -> FText
			{
				return Self.IsValid() ? FText::FromString(Self->TexteBanniere.ToUpper()) : FText::GetEmpty();
			})
		];

	Client->AddViewportWidgetContent(Interface.ToSharedRef(), 20);
}

void UPartieSubsystem::AfficherEcranFin()
{
	if (!Viewport.IsValid())
	{
		return;
	}

	const FString Bilan = FString::Printf(TEXT("Temps : %s\nPannes : %d\nJerricans : %d / %d"),
		*TempsTexte(), NbPannes, NbJerricans, NbJerricansTotal);

	EcranFin = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.75f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 30.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 56))
				.ColorAndOpacity(FLinearColor(1.f, 0.8f, 0.f))
				.Text(FText::FromString(TEXT("ARRIVEE !")))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 0.f, 0.f, 40.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 26))
				.ColorAndOpacity(FLinearColor::White)
				.Justification(ETextJustify::Center)
				.Text(FText::FromString(Bilan))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Italic", 18))
				.ColorAndOpacity(FLinearColor(0.8f, 0.8f, 0.8f))
				.Text(FText::FromString(TEXT("Appuie sur Entree pour rejouer")))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 40.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
				.ColorAndOpacity(FLinearColor(0.6f, 0.6f, 0.6f))
				.Justification(ETextJustify::Center)
				.Text(FText::FromString(Credits()))
			]
		];

	Viewport->AddViewportWidgetContent(EcranFin.ToSharedRef(), 50);
}

void UPartieSubsystem::ConduiteArcade(APawn* Voiture, UChaosVehicleMovementComponent* Mouvement, UPrimitiveComponent* Corps, float Vitesse, float DeltaTime)
{
	UWorld* Monde = GetWorld();
	const UFuelSubsystem* Essence = Monde ? Monde->GetSubsystem<UFuelSubsystem>() : nullptr;
	const bool bPanne = Essence && Essence->EstEnPanne();
	UChaosWheeledVehicleMovementComponent* Roues = Cast<UChaosWheeledVehicleMovementComponent>(Mouvement);

	// Une fois par voiture : moteur bien plus puissant, et on retient l'adherence d'origine des roues
	if (VoitureReglee.Get() != Voiture)
	{
		VoitureReglee = Voiture;
		FrictionsOrigine.Reset();
		bDriftApplique = false;
		if (Roues)
		{
			Roues->SetMaxEngineTorque(Roues->EngineSetup.MaxTorque * 1.8f);
			for (int32 i = 0; i < Roues->Wheels.Num(); ++i)
			{
				FrictionsOrigine.Add(Roues->Wheels[i] ? Roues->Wheels[i]->FrictionForceMultiplier : 1.f);
			}
		}
	}

	// Au sol ? (au moins 2 roues qui touchent)
	bool bAuSol = true;
	if (Roues && Roues->Wheels.Num() > 0)
	{
		int32 Contacts = 0;
		for (int32 i = 0; i < Roues->Wheels.Num(); ++i)
		{
			if (Roues->GetWheelState(i).bInContact)
			{
				++Contacts;
			}
		}
		bAuSol = Contacts >= 2;
	}

	const FVector Avant = Voiture->GetActorForwardVector();
	const FVector Droite = Voiture->GetActorRightVector();
	const FVector Haut = Voiture->GetActorUpVector();
	const FVector V = Corps->GetPhysicsLinearVelocity();
	const float Lateral = FVector::DotProduct(V, Droite);
	const float Gaz = Mouvement->GetThrottleInput();
	const float Volant = VolantApplique;

	// Touche de drift : Espace, a partir de ~30 km/h. Le frein a main du template (aussi sur Espace) est
	// coupe pendant le drift, sinon il bloquerait les roues et arreterait la voiture.
	APlayerController* PC = UGameplayStatics::GetPlayerController(Monde, 0);
	const bool bTouche = PC && PC->IsInputKeyDown(EKeys::SpaceBar);
	bDrift = bTouche && bAuSol && !bPanne && Vitesse > 850.f;
	if (bDrift)
	{
		Mouvement->SetHandbrakeInput(false);
	}

	if (bAuSol && !bPanne)
	{
		// 1. Acceleration bien plus vive, jusqu'a ~230 km/h
		const float VMax = 6400.f;
		if (Gaz > 0.05f && Vitesse > -200.f && Vitesse < VMax)
		{
			Corps->AddForce(Avant * (700.f * Gaz * (1.f - FMath::Max(Vitesse, 0.f) / VMax)), NAME_None, true);
		}

		// 2. Adherence : on efface la glisse laterale (beaucoup moins en drift, pour que l'arriere decroche)
		const float Adherence = bDrift ? 0.6f : 3.5f;
		Corps->AddForce(-Droite * (Lateral * Adherence), NAME_None, true);

		// 3. Appui aerodynamique : la voiture reste collee a la route a haute vitesse
		Corps->AddForce(-Haut * FMath::Min(Vitesse * Vitesse * 1.2e-5f, 1200.f), NAME_None, true);

		// 4. Direction vive : on vise une vitesse de rotation selon le volant (limitee a haute vitesse
		//    pour ne pas partir en toupie). En drift, la voiture pivote bien plus.
		const float VitesseMs = FMath::Abs(Vitesse) / 100.f;
		const float Reactivite = FMath::Clamp(VitesseMs / 12.f, 0.f, 1.f);
		const float RotationMax = bDrift ? FMath::Min(2.2f, 26.f / FMath::Max(VitesseMs, 1.f)) : FMath::Min(1.4f, 13.f / FMath::Max(VitesseMs, 1.f));
		const float Cible = Volant * RotationMax * Reactivite * (Vitesse >= 0.f ? 1.f : -1.f);
		const float Actuelle = FVector::DotProduct(Corps->GetPhysicsAngularVelocityInRadians(), Haut);
		Corps->AddTorqueInRadians(Haut * ((Cible - Actuelle) * 5.f * Reactivite), NAME_None, true);

		// 5. En drift, on garde de la vitesse si on accelere
		if (bDrift && Gaz > 0.05f)
		{
			Corps->AddForce(Avant * (350.f * Gaz), NAME_None, true);
		}
	}

	// Roues arriere qui glissent pendant le drift
	if (Roues && FrictionsOrigine.Num() == Roues->Wheels.Num() && bDrift != bDriftApplique)
	{
		for (int32 i = 0; i < Roues->Wheels.Num(); ++i)
		{
			const bool bArriere = i >= Roues->Wheels.Num() / 2;
			Roues->SetWheelFrictionMultiplier(i, FrictionsOrigine[i] * ((bDrift && bArriere) ? 0.4f : 1.f));
		}
		bDriftApplique = bDrift;
	}
}

void UPartieSubsystem::DirectionSouris(APawn* Voiture, UChaosVehicleMovementComponent* Mouvement, float DeltaTime)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!PC)
	{
		return;
	}
	// La souris deplace un "volant virtuel" (de -1 a +1) ; il reste ou on le laisse, avec un leger
	// retour au centre quand la souris ne bouge pas
	float DX = 0.f, DY = 0.f;
	PC->GetInputMouseDelta(DX, DY);
	VolantSouris = FMath::Clamp(VolantSouris + DX * SensibiliteSouris, -1.f, 1.f);
	if (FMath::Abs(DX) < 0.01f)
	{
		VolantSouris = FMath::FInterpConstantTo(VolantSouris, 0.f, DeltaTime, 0.35f);
	}
	// Les roues suivent progressivement (de tout droit a braquees a fond en ~0,4 s) : pas d'a-coups
	VolantApplique = FMath::FInterpConstantTo(VolantApplique, VolantSouris, DeltaTime, 2.5f);
	Mouvement->SetSteeringInput(VolantApplique);

	// La souris ne doit plus faire tourner la camera : on la garde derriere la voiture
	if (CameraReglee.Get() != Voiture)
	{
		CameraReglee = Voiture;
		Bras.Reset();
		RotationsBras.Reset();
		TArray<USpringArmComponent*> Trouves;
		Voiture->GetComponents(Trouves);
		for (USpringArmComponent* B : Trouves)
		{
			Bras.Add(B);
			RotationsBras.Add(B->GetRelativeRotation());
		}
	}
	for (int32 i = 0; i < Bras.Num(); ++i)
	{
		if (USpringArmComponent* B = Cast<USpringArmComponent>(Bras[i].Get()))
		{
			B->SetRelativeRotation(RotationsBras[i]);
		}
	}
}

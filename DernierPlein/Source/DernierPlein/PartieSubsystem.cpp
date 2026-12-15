#include "PartieSubsystem.h"

#include "CarrosserieTwingo.h"
#include "FuelSubsystem.h"
#include "GenerateurMonde.h"
#include "Jerrican.h"
#include "ChaosVehicleMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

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
	}
	Interface.Reset();
	EcranFin.Reset();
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

	// Habille la voiture du joueur en Twingo (une seule fois par voiture)
	if (UCarrosserieTwingo::bActive)
	{
		APawn* VoitureJoueur = UGameplayStatics::GetPlayerPawn(Monde, 0);
		if (VoitureJoueur && VoitureJoueur->GetRootComponent() && !VoitureJoueur->FindComponentByClass<UCarrosserieTwingo>())
		{
			UCarrosserieTwingo* Carrosserie = NewObject<UCarrosserieTwingo>(VoitureJoueur);
			Carrosserie->SetupAttachment(VoitureJoueur->GetRootComponent());
			Carrosserie->RegisterComponent();
		}
	}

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
		Banniere(ZoneActuelle);
		return;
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
	BanniereRestante = DureeBanniere;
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
				.Text(FText::FromString(TEXT("Voiture : \"Renault Twingo\" par GraveDiggerMonsterTruck (Sketchfab), licence CC BY")))
			]
		];

	Viewport->AddViewportWidgetContent(EcranFin.ToSharedRef(), 50);
}

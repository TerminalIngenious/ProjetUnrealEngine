#include "FuelSubsystem.h"

#include "PartieSubsystem.h"
#include "ChaosVehicleMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

bool UFuelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Seulement en jeu (Play dans l'editeur ou jeu package)
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFuelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFuelSubsystem, STATGROUP_Tickables);
}

void UFuelSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	CreerJauge(InWorld);
}

void UFuelSubsystem::Deinitialize()
{
	if (Viewport.IsValid() && Jauge.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Jauge.ToSharedRef());
	}
	Jauge.Reset();
	Super::Deinitialize();
}

void UFuelSubsystem::Tick(float DeltaTime)
{
	UWorld* Monde = GetWorld();
	if (!Monde || !Monde->HasBegunPlay())
	{
		return;
	}

	if (bPanne)
	{
		// Tant qu'on est en panne, la voiture reste bloquee
		BloquerVoiture();
		return;
	}

	// Partie terminee ou choix de la voiture en cours : on ne consomme pas
	const UPartieSubsystem* Partie = Monde->GetSubsystem<UPartieSubsystem>();
	if (Partie && (Partie->EstTerminee() || Partie->EnSelection()))
	{
		return;
	}

	APawn* Voiture = UGameplayStatics::GetPlayerPawn(Monde, 0);
	if (!Voiture)
	{
		return;
	}

	// Vitesse en km/h (Unreal travaille en cm/s)
	const float VitesseKmh = Voiture->GetVelocity().Size() * 0.036f;
	const float Conso = (ConsoRalenti + ConsoParKmh * VitesseKmh) * Consommation * FacteurMonde;

	Essence = FMath::Max(0.f, Essence - Conso * DeltaTime);
	if (Essence <= 0.f)
	{
		Panne();
	}
}

void UFuelSubsystem::AjouterEssence(float Quantite)
{
	if (bPanne)
	{
		return;
	}
	Essence = FMath::Clamp(Essence + Quantite, 0.f, EssenceMax);
}

void UFuelSubsystem::Panne()
{
	bPanne = true;

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, DelaiRedemarrage, FColor::Red, TEXT("Panne seche ! Retour au debut de la zone..."));
	}

	UWorld* Monde = GetWorld();
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(Monde, 0))
	{
		PC->DisableInput(PC);
		if (APawn* Voiture = PC->GetPawn())
		{
			Voiture->DisableInput(PC);
		}
	}
	BloquerVoiture();

	Monde->GetTimerManager().SetTimer(TimerRedemarrage, FTimerDelegate::CreateUObject(this, &UFuelSubsystem::Redemarrer),
		DelaiRedemarrage, false);
}

void UFuelSubsystem::BloquerVoiture()
{
	APawn* Voiture = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Voiture)
	{
		return;
	}
	if (UChaosVehicleMovementComponent* Mouvement = Voiture->FindComponentByClass<UChaosVehicleMovementComponent>())
	{
		Mouvement->SetThrottleInput(0.f);
		Mouvement->SetBrakeInput(1.f);
		Mouvement->SetHandbrakeInput(true);
	}
}

void UFuelSubsystem::Redemarrer()
{
	// Repart au debut de la zone en cours (gere par la partie)
	if (UPartieSubsystem* Partie = GetWorld()->GetSubsystem<UPartieSubsystem>())
	{
		Partie->Respawn();
		return;
	}

	// Secours : recharge la map en cours
	const FString NomMap = UGameplayStatics::GetCurrentLevelName(this, true);
	UGameplayStatics::OpenLevel(this, FName(*NomMap));
}

void UFuelSubsystem::Reprendre(float Niveau)
{
	GetWorld()->GetTimerManager().ClearTimer(TimerRedemarrage);
	Essence = FMath::Clamp(Niveau, 0.f, EssenceMax);
	bPanne = false;
}

void UFuelSubsystem::CreerJauge(UWorld& InWorld)
{
	UGameViewportClient* Client = InWorld.GetGameViewport();
	if (!Client)
	{
		return;
	}

	TWeakObjectPtr<UFuelSubsystem> Self(this);

	Jauge = SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(40.f, 0.f, 0.f, 40.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
				.ColorAndOpacity(FLinearColor::White)
				.ShadowOffset(FVector2D(1.f, 1.f))
				.Text_Lambda([Self]() -> FText
				{
					if (!Self.IsValid())
					{
						return FText::GetEmpty();
					}
					if (Self->EstEnPanne())
					{
						return FText::FromString(TEXT("PANNE SECHE !"));
					}
					return FText::FromString(FString::Printf(TEXT("ESSENCE  %d %%"), FMath::RoundToInt(Self->GetEssence())));
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.WidthOverride(320.f)
				.HeightOverride(22.f)
				[
					SNew(SProgressBar)
					.Percent_Lambda([Self]() -> TOptional<float>
					{
						return Self.IsValid() ? Self->GetPourcentage() : 0.f;
					})
					.FillColorAndOpacity_Lambda([Self]() -> FSlateColor
					{
						const float P = Self.IsValid() ? Self->GetPourcentage() : 0.f;
						if (P > 0.5f)
						{
							return FSlateColor(FLinearColor(0.2f, 0.8f, 0.2f));
						}
						if (P > 0.2f)
						{
							return FSlateColor(FLinearColor(1.f, 0.6f, 0.f));
						}
						return FSlateColor(FLinearColor(0.9f, 0.1f, 0.1f));
					})
				]
			]
		];

	Client->AddViewportWidgetContent(Jauge.ToSharedRef(), 10);
	Viewport = Client;
}

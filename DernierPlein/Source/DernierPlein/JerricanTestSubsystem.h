#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "JerricanTestSubsystem.generated.h"

/**
 * TEST : pose automatiquement quelques jerricans et une station-service devant la voiture au lancement de la partie,
 * pour ne pas avoir a les placer a la main dans la map.
 * A desactiver (bActif = false) quand les jerricans seront places dans les vraies maps.
 */
UCLASS()
class DERNIERPLEIN_API UJerricanTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** Passer a false pour couper le placement automatique. */
	static constexpr bool bActif = true;

	/** Nombre de jerricans poses. */
	static constexpr int32 Nombre = 5;

	/** Distance du premier jerrican devant la voiture, puis ecart entre deux (en cm). */
	static constexpr float DistanceDepart = 1500.f;
	static constexpr float Ecart = 2000.f;

	/** Hauteur au-dessus du sol (en cm). */
	static constexpr float Hauteur = 80.f;

	/** Distance de la station-service devant la voiture (en cm), entre le 1er et le 2e jerrican. */
	static constexpr float DistanceStation = 2500.f;

	bool bFait = false;
};

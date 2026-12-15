#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FuelSubsystem.generated.h"

class SWidget;
class UGameViewportClient;

/**
 * Jauge d'essence du joueur.
 * - Se vide en continu : un peu au ralenti, plus on roule vite plus elle descend.
 * - Les jerricans la remplissent (AjouterEssence).
 * - A 0 : panne seche, la voiture est bloquee puis repart au debut de la zone (UPartieSubsystem).
 * - Affiche une barre en bas a gauche de l'ecran (pas besoin de widget Blueprint).
 */
UCLASS()
class DERNIERPLEIN_API UFuelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Ajoute de l'essence (en %), plafonne a 100. */
	UFUNCTION(BlueprintCallable, Category = "Essence")
	void AjouterEssence(float Quantite);

	/** Essence restante, de 0 a 100. */
	UFUNCTION(BlueprintPure, Category = "Essence")
	float GetEssence() const { return Essence; }

	/** Essence restante, de 0 a 1 (pour une barre). */
	UFUNCTION(BlueprintPure, Category = "Essence")
	float GetPourcentage() const { return Essence / EssenceMax; }

	UFUNCTION(BlueprintPure, Category = "Essence")
	bool EstEnPanne() const { return bPanne; }

	/** Fin de panne : remet la jauge au niveau donne (en %) et relance la consommation. */
	void Reprendre(float Niveau);

	/** Bloque la voiture du joueur (accelerateur coupe, freins serres). */
	void BloquerVoiture();

	/** Consommation de la voiture choisie (1 = normale, 0.75 = economique, 1.25 = gourmande). */
	void DefinirConsommation(float Multiplicateur) { Consommation = Multiplicateur; }

	/** Consommation propre a la carte / a l'etape (s'ajoute a celle de la voiture). */
	void DefinirFacteurMonde(float Multiplicateur) { FacteurMonde = Multiplicateur; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Panne();
	void Redemarrer();
	void CreerJauge(UWorld& InWorld);

	// --- Reglages ---
	static constexpr float EssenceMax = 100.f;
	/** Essence au depart : le plein. (Sur les maps de test du template, le JerricanTestSubsystem la descend a 40 %.) */
	static constexpr float EssenceDepart = EssenceMax;
	/** Consommation moteur au ralenti, en % par seconde. */
	static constexpr float ConsoRalenti = 0.2f;
	/** Consommation en plus, en % par seconde pour chaque km/h. A 100 km/h : 0.2 + 0.9 = 1.1 %/s, soit ~2,5 km avec un plein. */
	static constexpr float ConsoParKmh = 0.009f;
	/** Temps entre la panne et le redemarrage, en secondes. */
	static constexpr float DelaiRedemarrage = 3.f;

	float Essence = EssenceDepart;
	float Consommation = 1.f;
	float FacteurMonde = 1.f;
	bool bPanne = false;

	TSharedPtr<SWidget> Jauge;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	FTimerHandle TimerRedemarrage;
};

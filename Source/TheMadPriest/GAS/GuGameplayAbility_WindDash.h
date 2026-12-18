#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "GuGameplayAbility_WindDash.generated.h"

UCLASS()
class THEMADPRIEST_API UGuWindDashCooldownEffect : public UGameplayEffect
{
    GENERATED_BODY()

public:
    UGuWindDashCooldownEffect();
};

UCLASS()
class THEMADPRIEST_API UGuGameplayAbility_WindDash : public UGameplayAbility
{
    GENERATED_BODY()

public:
    UGuGameplayAbility_WindDash();

    virtual const FGameplayTagContainer* GetCooldownTags() const override;
    virtual bool CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
    virtual void ApplyCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo) const override;
    virtual void ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gu|Dash", meta = (ClampMin = "0.01"))
    float DashStrength = 1200.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gu|Dash", meta = (ClampMin = "0.01"))
    float DashDuration = 0.25f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gu|Dash", meta = (ClampMin = "0"))
    float InvulnerableDuration = 0.45f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gu|Dash", meta = (ClampMin = "0"))
    float EssenceCost = 10.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gu|Dash", meta = (ClampMin = "0"))
    float CooldownDuration = 3.f;

    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
    void ExpireInvulnerability();
    void FinishDash();

    FTimerHandle InvulnerabilityTimer;
    FTimerHandle FinishTimer;
    TWeakObjectPtr<UAbilitySystemComponent> ProtectedASC;
};

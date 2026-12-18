#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "GuAttributeSet.generated.h"

#define ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
    GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
    GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
    GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

UCLASS()
class THEMADPRIEST_API UGuAttributeSet : public UAttributeSet
{
    GENERATED_BODY()

public:
    UGuAttributeSet();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
    virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
    virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "GAS")
    FGameplayAttributeData Health;
    ATTRIBUTE_ACCESSORS(UGuAttributeSet, Health)

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "GAS")
    FGameplayAttributeData MaxHealth;
    ATTRIBUTE_ACCESSORS(UGuAttributeSet, MaxHealth)

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_PrimevalEssence, Category = "GAS")
    FGameplayAttributeData PrimevalEssence;
    ATTRIBUTE_ACCESSORS(UGuAttributeSet, PrimevalEssence)

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxPrimevalEssence, Category = "GAS")
    FGameplayAttributeData MaxPrimevalEssence;
    ATTRIBUTE_ACCESSORS(UGuAttributeSet, MaxPrimevalEssence)

    // Transient damage accumulator. Only the resulting Health is replicated.
    UPROPERTY()
    FGameplayAttributeData IncomingDamage;
    ATTRIBUTE_ACCESSORS(UGuAttributeSet, IncomingDamage)

    // Server-only meta attribute. Only the resulting Health is replicated.
    UPROPERTY(Transient)
    FGameplayAttributeData IncomingHeal;
    ATTRIBUTE_ACCESSORS(UGuAttributeSet, IncomingHeal)

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_GuMasterRank, Category = "GAS")
    FGameplayAttributeData GuMasterRank;
    ATTRIBUTE_ACCESSORS(UGuAttributeSet, GuMasterRank)

private:
    UFUNCTION()
    void OnRep_GuMasterRank(const FGameplayAttributeData& OldRank);

    void ExecuteIncomingDamage(UAbilitySystemComponent& TargetASC);

    UFUNCTION()
    void OnRep_Health(const FGameplayAttributeData& OldHealth);

    UFUNCTION()
    void OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth);

    UFUNCTION()
    void OnRep_PrimevalEssence(const FGameplayAttributeData& OldPrimevalEssence);

    UFUNCTION()
    void OnRep_MaxPrimevalEssence(const FGameplayAttributeData& OldMaxPrimevalEssence);
};

#undef ATTRIBUTE_ACCESSORS

#include "GAS/GuDamageExecCalc.h"
#include "AbilitySystemComponent.h"
#include "Character/MadPriestCharacterBase.h"
#include "GAS/GuAttributeSet.h"

UGuDamageExecCalc::UGuDamageExecCalc()
{
    RelevantAttributesToCapture.Emplace(UGuAttributeSet::GetIncomingDamageAttribute(),
        EGameplayEffectAttributeCaptureSource::Target, false);
}

void UGuDamageExecCalc::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
    static const FGameplayTag DamageTag = FGameplayTag::RequestGameplayTag(FName(TEXT("Data.Damage")));
    const float BaseDamage = ExecutionParams.GetOwningSpec().GetSetByCallerMagnitude(DamageTag, false, 0.f);
    if (BaseDamage <= 0.f)
    {
        return;
    }

    float FinalDamage = BaseDamage;
    const UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
    static const FGameplayTag JadeSkinTag = FGameplayTag::RequestGameplayTag(FName(TEXT("State.Gu.JadeSkin")));
    if (TargetASC && TargetASC->HasMatchingGameplayTag(JadeSkinTag))
    {
        if (const AMadPriestCharacterBase* TargetCharacter = Cast<AMadPriestCharacterBase>(TargetASC->GetAvatarActor()))
        {
            FinalDamage *= TargetCharacter->GetGASIncomingDamageMultiplier();
        }
    }

    OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
        UGuAttributeSet::GetIncomingDamageAttribute(), EGameplayModOp::Additive, FinalDamage));
}

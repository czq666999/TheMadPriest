#include "GAS/GuAttributeSet.h"
#include "Character/MadPriestCharacterBase.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

namespace
{
    float ClampMasterRank(float Value)
    {
        return FMath::IsFinite(Value) ? FMath::Clamp(Value, 1.f, 5.f) : 1.f;
    }
}

UGuAttributeSet::UGuAttributeSet()
{
    InitMaxHealth(100.f);
    InitHealth(100.f);
    InitMaxPrimevalEssence(100.f);
    InitPrimevalEssence(100.f);
    InitIncomingDamage(0.f);
    InitIncomingHeal(0.f);
    InitGuMasterRank(1.f);
}

void UGuAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME_CONDITION_NOTIFY(UGuAttributeSet, Health, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UGuAttributeSet, GuMasterRank, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UGuAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UGuAttributeSet, PrimevalEssence, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UGuAttributeSet, MaxPrimevalEssence, COND_None, REPNOTIFY_Always);
}

void UGuAttributeSet::OnRep_GuMasterRank(const FGameplayAttributeData& OldRank)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UGuAttributeSet, GuMasterRank, OldRank);
}

void UGuAttributeSet::OnRep_Health(const FGameplayAttributeData& OldHealth)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UGuAttributeSet, Health, OldHealth);
}

void UGuAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UGuAttributeSet, MaxHealth, OldMaxHealth);
}

void UGuAttributeSet::OnRep_PrimevalEssence(const FGameplayAttributeData& OldPrimevalEssence)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UGuAttributeSet, PrimevalEssence, OldPrimevalEssence);
}

void UGuAttributeSet::OnRep_MaxPrimevalEssence(const FGameplayAttributeData& OldMaxPrimevalEssence)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UGuAttributeSet, MaxPrimevalEssence, OldMaxPrimevalEssence);
}

void UGuAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
    Super::PostGameplayEffectExecute(Data);

    const FGameplayAttribute& Attribute = Data.EvaluatedData.Attribute;
    if (Attribute == GetPrimevalEssenceAttribute())
    {
        SetPrimevalEssence(FMath::Clamp(GetPrimevalEssence(), 0.f, GetMaxPrimevalEssence()));
    }
    else if (Attribute == GetHealthAttribute())
    {
        SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
        if (GetHealth() <= 0.f)
        {
            if (AMadPriestCharacterBase* Character = Cast<AMadPriestCharacterBase>(GetOwningActor());
                Character && Character->HasAuthority())
            {
                Character->HandleDeath();
            }
        }
    }
    else if (Attribute == GetIncomingDamageAttribute())
    {
        ExecuteIncomingDamage(Data.Target);
    }
    else if (Attribute == GetIncomingHealAttribute())
    {
        const float LocalHeal = GetIncomingHeal();
        SetIncomingHeal(0.f);
        const AMadPriestCharacterBase* Character = Cast<AMadPriestCharacterBase>(GetOwningActor());
        if (LocalHeal > 0.f && FMath::IsFinite(LocalHeal) && Character
            && Character->HasAuthority() && !Character->IsGASDead())
        {
            SetHealth(FMath::Clamp(GetHealth() + LocalHeal, 0.f, GetMaxHealth()));
        }
    }
}

void UGuAttributeSet::ExecuteIncomingDamage(UAbilitySystemComponent& TargetASC)
{
    static const FGameplayTag Invulnerable = FGameplayTag::RequestGameplayTag(TEXT("State.Invulnerable"));
    const float LocalDamage = TargetASC.HasMatchingGameplayTag(Invulnerable) ? 0.f : GetIncomingDamage();
    // 即使闪避、死亡或客户端预测，也不能把本次伤害累积到下一击。
    SetIncomingDamage(0.f);
    AActor* Owner = GetOwningActor();
    AMadPriestCharacterBase* Character = Cast<AMadPriestCharacterBase>(Owner);
    if (!Owner || !Owner->HasAuthority() || LocalDamage <= 0.f || (Character && Character->IsGASDead()))
    {
        return;
    }

    SetHealth(FMath::Clamp(GetHealth() - LocalDamage, 0.f, GetMaxHealth()));
    if (Character && GetHealth() <= 0.f)
    {
        Character->HandleDeath();
    }
}

void UGuAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
    Super::PreAttributeBaseChange(Attribute, NewValue);
    if (Attribute == GetGuMasterRankAttribute())
    {
        NewValue = ClampMasterRank(NewValue);
    }
}

void UGuAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
    Super::PreAttributeChange(Attribute, NewValue);

    if (Attribute == GetGuMasterRankAttribute())
    {
        NewValue = ClampMasterRank(NewValue);
    }
    else if (Attribute == GetHealthAttribute())
    {
        NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
    }
    else if (Attribute == GetPrimevalEssenceAttribute())
    {
        NewValue = FMath::Clamp(NewValue, 0.f, GetMaxPrimevalEssence());
    }
}

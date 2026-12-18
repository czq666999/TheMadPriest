#include "GAS/GuGameplayAbility_WindDash.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "AbilitySystemComponent.h"
#include "Character/MadPriestCharacterBase.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "TimerManager.h"

namespace
{
    FGameplayTag InvulnerabilityTag()
    {
        static const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TEXT("State.Invulnerable"));
        return Tag;
    }
}

UGuWindDashCooldownEffect::UGuWindDashCooldownEffect()
{
    DurationPolicy = EGameplayEffectDurationType::HasDuration;
    DurationMagnitude = FScalableFloat(3.f);
}

UGuGameplayAbility_WindDash::UGuGameplayAbility_WindDash()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dead")));
    CooldownGameplayEffectClass = UGuWindDashCooldownEffect::StaticClass();
}

const FGameplayTagContainer* UGuGameplayAbility_WindDash::GetCooldownTags() const
{
    static const FGameplayTagContainer Tags(FGameplayTag::RequestGameplayTag(TEXT("Cooldown.Gu.WindDash")));
    return &Tags;
}

bool UGuGameplayAbility_WindDash::CheckCost(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
    const auto* Character = ActorInfo ? Cast<AMadPriestCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
    if (!Character || Character->IsGASDead())
    {
        return false;
    }
    if (GetCostGameplayEffect())
    {
        return Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags);
    }
    return Character->GetGASPrimevalEssence() >= EssenceCost * Character->GetRankEssenceCostMultiplier();
}

void UGuGameplayAbility_WindDash::ApplyCost(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const
{
    if (GetCostGameplayEffect())
    {
        Super::ApplyCost(Handle, ActorInfo, ActivationInfo);
        return;
    }
    if (auto* Character = Cast<AMadPriestCharacterBase>(ActorInfo->AvatarActor.Get()))
    {
        Character->ModifyGASPrimevalEssence(-EssenceCost * Character->GetRankEssenceCostMultiplier());
    }
}

void UGuGameplayAbility_WindDash::ApplyCooldown(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const
{
    if (CooldownDuration <= 0.f)
    {
        return;
    }
    const TSubclassOf<UGameplayEffect> EffectClass = CooldownGameplayEffectClass
        ? CooldownGameplayEffectClass : TSubclassOf<UGameplayEffect>(UGuWindDashCooldownEffect::StaticClass());
    FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(Handle, ActorInfo, ActivationInfo,
        EffectClass, GetAbilityLevel(Handle, ActorInfo));
    if (Spec.IsValid())
    {
        Spec.Data->SetDuration(CooldownDuration, true);
        Spec.Data->DynamicGrantedTags.AppendTags(*GetCooldownTags());
        ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, Spec);
    }
}

void UGuGameplayAbility_WindDash::ActivateAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    auto* Character = Cast<AMadPriestCharacterBase>(ActorInfo->AvatarActor.Get());
    if (!Character || !Character->HasAuthority() || Character->IsGASDead() || !Character->GetCharacterMovement()
        || DashDuration <= 0.f || DashStrength <= 0.f || !CommitAbility(Handle, ActorInfo, ActivationInfo))
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // Remote players send acceleration with character movement, not local input vectors.
    FVector Direction = Character->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
    if (Direction.IsNearlyZero())
    {
        Direction = Character->GetVelocity().GetSafeNormal2D();
    }
    if (Direction.IsNearlyZero())
    {
        Direction = Character->GetActorForwardVector().GetSafeNormal2D();
    }

    auto* Motion = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
        this, TEXT("WindDash"), Direction, DashStrength, DashDuration, false, nullptr,
        ERootMotionFinishVelocityMode::ClampVelocity, FVector::ZeroVector,
        Character->GetCharacterMovement()->GetMaxSpeed(), true);
    if (!Motion)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    FTimerManager& Timers = Character->GetWorldTimerManager();
    // Let the motion task finish independently of the longer protection window.
    Timers.SetTimer(FinishTimer, this, &UGuGameplayAbility_WindDash::FinishDash,
        FMath::Max(DashDuration, InvulnerableDuration), false);
    if (InvulnerableDuration > 0.f)
    {
        ProtectedASC = ActorInfo->AbilitySystemComponent;
        if (InvulnerableDuration < DashDuration)
        {
            Timers.SetTimer(InvulnerabilityTimer, this, &UGuGameplayAbility_WindDash::ExpireInvulnerability,
                InvulnerableDuration, false);
        }
        ProtectedASC->AddLooseGameplayTag(InvulnerabilityTag(), 1, EGameplayTagReplicationState::TagOnly);
    }
    if (IsActive())
    {
        Motion->ReadyForActivation();
    }
}

void UGuGameplayAbility_WindDash::FinishDash()
{
    if (IsActive())
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
    }
}

void UGuGameplayAbility_WindDash::ExpireInvulnerability()
{
    if (UAbilitySystemComponent* ASC = ProtectedASC.Get())
    {
        ProtectedASC.Reset();
        ASC->RemoveLooseGameplayTag(InvulnerabilityTag(), 1, EGameplayTagReplicationState::TagOnly);
    }
}

void UGuGameplayAbility_WindDash::EndAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
    bool bReplicateEndAbility, bool bWasCancelled)
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(InvulnerabilityTimer);
        World->GetTimerManager().ClearTimer(FinishTimer);
    }
    ExpireInvulnerability();
    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

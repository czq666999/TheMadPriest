#include "Character/MadPriestCharacterBase.h"
#include "Save/GuSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "GAS/GuAttributeSet.h"
#include "GAS/GuAbilitySystemComponent.h"
#include "Inventory/GuInventoryComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/CameraOcclusionComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
    template <typename RowType>
    bool TryGetTableRow(const UDataTable* Table, FName RowName, RowType& OutRow)
    {
        if (IsValid(Table) && !RowName.IsNone())
        {
            if (const RowType* Row = Table->FindRow<RowType>(RowName, TEXT("MadPriestCharacterBase"), false))
            {
                OutRow = *Row;
                return true;
            }
        }

        OutRow = RowType{};
        return false;
    }
}

bool AMadPriestCharacterBase::GetGuDefinitionRow(FName GuID, FGuDefinitionRow& OutRow) const
{
    return TryGetTableRow(GuDefinitionTable, GuID, OutRow);
}

bool AMadPriestCharacterBase::GetKillerMoveRecipeRow(FName RecipeID, FKillerMoveRecipeRow& OutRow) const
{
    return TryGetTableRow(KillerMoveTable, RecipeID, OutRow);
}

float AMadPriestCharacterBase::ComputeKillerMoveSuccessChance(
    const FKillerMoveRecipeRow& Recipe, int32 InjuredGuCount) const
{
    return FMath::Clamp(Recipe.BaseSuccessChance - InjuredGuCount * Recipe.InjuredPenaltyPerGu, 0.05f, 1.0f);
}

AMadPriestCharacterBase::AMadPriestCharacterBase()
{
    bReplicates = true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(100.f);

    AbilitySystemComponent = CreateDefaultSubobject<UGuAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
    AbilitySystemComponent->SetIsReplicated(true);
    AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

    AttributeSet = CreateDefaultSubobject<UGuAttributeSet>(TEXT("AttributeSet"));
    GuInventoryComponent = CreateDefaultSubobject<UGuInventoryComponent>(TEXT("GuInventoryComponent"));
    CameraOcclusionComponent = CreateDefaultSubobject<UCameraOcclusionComponent>(TEXT("CameraOcclusionComponent"));
}

UAbilitySystemComponent* AMadPriestCharacterBase::GetAbilitySystemComponent() const
{
    return AbilitySystemComponent;
}

void AMadPriestCharacterBase::BeginPlay()
{
    InitialSpawnTransform = GetActorTransform();
    Super::BeginPlay();
    InitializeAbilityActorInfo();
}

void AMadPriestCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AMadPriestCharacterBase, bGASIsDead);
    DOREPLIFETIME(AMadPriestCharacterBase, PlayerDisplayName);
}

void AMadPriestCharacterBase::HandleDeath()
{
    if (!HasAuthority() || bGASIsDead)
    {
        return;
    }

    bGASIsDead = true;
    if (AController* CurrentController = GetController())
    {
        CurrentController->StopMovement();
    }
    AbilitySystemComponent->AddLooseGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dead")),
        1, EGameplayTagReplicationState::TagOnly);
    AbilitySystemComponent->CancelAllAbilities();
    // 已提交的限时护体独立于技能实例，取消技能后仍需移除。
    AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(
        FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("State.Gu.JadeSkin"))));
    OnRep_IsDead();
    ForceNetUpdate();

    // 零秒配置也必须在下一帧重生，SetTimer 的非正时长会直接取消定时器。
    if (RespawnDelaySeconds > 0.f)
    {
        GetWorldTimerManager().SetTimer(RespawnTimerHandle, this,
            &AMadPriestCharacterBase::HandleRespawn, RespawnDelaySeconds, false);
    }
    else
    {
        RespawnTimerHandle = GetWorldTimerManager().SetTimerForNextTick(
            this, &AMadPriestCharacterBase::HandleRespawn);
    }
}

void AMadPriestCharacterBase::HandleRespawn()
{
    if (!HasAuthority() || !bGASIsDead)
    {
        return;
    }

    GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
    AbilitySystemComponent->RemoveLooseGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dead")),
        1, EGameplayTagReplicationState::TagOnly);
    SetActorTransform(InitialSpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
    AttributeSet->SetHealth(GetGASMaxHealth());
    AttributeSet->SetPrimevalEssence(GetGASMaxPrimevalEssence());
    BroadcastInitialGASAttributes();
    bGASIsDead = false;
    OnRep_IsDead();
    ForceNetUpdate();
}

void AMadPriestCharacterBase::OnRep_IsDead()
{
    ApplyDeathStateVisuals(bGASIsDead);
    if (bGASIsDead)
    {
        BP_OnGASDeath();
    }
    else
    {
        BP_OnGASRespawn();
    }
}

void AMadPriestCharacterBase::ApplyDeathStateVisuals(bool bDead)
{
    if (bDeathVisualsApplied == bDead)
    {
        return;
    }
    bDeathVisualsApplied = bDead;
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    UCapsuleComponent* Capsule = GetCapsuleComponent();
    USkeletalMeshComponent* Body = GetMesh();
    if (bDead)
    {
        Movement->StopMovementImmediately();
        Movement->DisableMovement();
        LivingCapsuleCollision = Capsule->GetCollisionEnabled();
        Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (!Body || GetNetMode() == NM_DedicatedServer)
        {
            return;
        }

        LivingMeshTransform = Body->GetRelativeTransform();
        LivingMeshProfile = Body->GetCollisionProfileName();
        LivingMeshResponses = Body->GetCollisionResponseToChannels();
        LivingMeshObjectType = Body->GetCollisionObjectType();
        LivingMeshCollision = Body->GetCollisionEnabled();
        if (Body->GetPhysicsAsset() && Body->CanEditSimulatePhysics())
        {
            Body->SetCollisionProfileName(TEXT("Ragdoll"));
            Body->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
            Body->SetSimulatePhysics(true);
            Body->WakeAllRigidBodies();
        }
        if (!Body->IsAnySimulatingPhysics())
        {
            // 无可模拟的物理骨骼时，绕脚底横倒，保持胶囊和出生点不变。
            Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            FTransform Fallen = LivingMeshTransform;
            Fallen.SetRotation(FQuat(FVector::RightVector, HALF_PI) * Fallen.GetRotation());
            Fallen.AddToTranslation(FVector(0.f, 0.f, 12.f));
            Body->SetRelativeTransform(Fallen, false, nullptr, ETeleportType::TeleportPhysics);
        }
        return;
    }

    if (Body && GetNetMode() != NM_DedicatedServer)
    {
        Body->SetSimulatePhysics(false);
        Body->SetAllBodiesSimulatePhysics(false);
        Body->SetCollisionProfileName(LivingMeshProfile);
        Body->SetCollisionObjectType(LivingMeshObjectType);
        Body->SetCollisionResponseToChannels(LivingMeshResponses);
        Body->SetCollisionEnabled(LivingMeshCollision);
        Body->AttachToComponent(Capsule, FAttachmentTransformRules::KeepWorldTransform);
        Body->SetRelativeTransform(LivingMeshTransform, false, nullptr, ETeleportType::TeleportPhysics);
    }
    Capsule->SetCollisionEnabled(LivingCapsuleCollision);
    Movement->SetMovementMode(MOVE_Walking);
}

void AMadPriestCharacterBase::PossessedBy(AController* NewController)
{
    Super::PossessedBy(NewController);
    InitializeAbilityActorInfo();
}

void AMadPriestCharacterBase::OnRep_Controller()
{
    Super::OnRep_Controller();
    InitializeAbilityActorInfo();
}

void AMadPriestCharacterBase::OnRep_PlayerState()
{
    Super::OnRep_PlayerState();
    InitializeAbilityActorInfo();
}

void AMadPriestCharacterBase::InitializeAbilityActorInfo()
{
    if (!IsValid(AbilitySystemComponent))
    {
        return;
    }

    if (AbilitySystemComponent->GetOwnerActor() == this && AbilitySystemComponent->GetAvatarActor() == this)
    {
        // Possession can change the controller while owner and avatar stay the same.
        AbilitySystemComponent->RefreshAbilityActorInfo();
    }
    else
    {
        AbilitySystemComponent->InitAbilityActorInfo(this, this);
    }

    if (!bAttributeDelegatesBound)
    {
        AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGuAttributeSet::GetHealthAttribute())
            .AddUObject(this, &AMadPriestCharacterBase::HandleHealthChanged);
        AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGuAttributeSet::GetMaxHealthAttribute())
            .AddUObject(this, &AMadPriestCharacterBase::HandleHealthChanged);
        AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGuAttributeSet::GetPrimevalEssenceAttribute())
            .AddUObject(this, &AMadPriestCharacterBase::HandlePrimevalEssenceChanged);
        AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGuAttributeSet::GetMaxPrimevalEssenceAttribute())
            .AddUObject(this, &AMadPriestCharacterBase::HandlePrimevalEssenceChanged);
        bAttributeDelegatesBound = true;
    }
}

void AMadPriestCharacterBase::HandleHealthChanged(const FOnAttributeChangeData&)
{
    OnHealthChanged.Broadcast(GetGASHealth(), GetGASMaxHealth());
}

void AMadPriestCharacterBase::HandlePrimevalEssenceChanged(const FOnAttributeChangeData&)
{
    OnPrimevalEssenceChanged.Broadcast(GetGASPrimevalEssence(), GetGASMaxPrimevalEssence());
}

void AMadPriestCharacterBase::BroadcastInitialGASAttributes()
{
    OnHealthChanged.Broadcast(GetGASHealth(), GetGASMaxHealth());
    OnPrimevalEssenceChanged.Broadcast(GetGASPrimevalEssence(), GetGASMaxPrimevalEssence());
}

float AMadPriestCharacterBase::GetGASIncomingDamageMultiplier_Implementation() const
{
    return 1.f;
}

bool AMadPriestCharacterBase::GetCooldownRemainingByTag(FGameplayTag CooldownTag,
    float& OutTimeRemaining, float& OutTotalDuration) const
{
    OutTimeRemaining = 0.f;
    OutTotalDuration = 0.f;
    if (!IsValid(AbilitySystemComponent) || !CooldownTag.IsValid())
    {
        return false;
    }

    const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(
        FGameplayTagContainer(CooldownTag));
    for (const TPair<float, float>& Timing : AbilitySystemComponent->GetActiveEffectsTimeRemainingAndDuration(Query))
    {
        if (Timing.Key > OutTimeRemaining)
        {
            OutTimeRemaining = Timing.Key;
            OutTotalDuration = Timing.Value;
        }
    }

    return OutTimeRemaining > 0.f;
}

float AMadPriestCharacterBase::GetGASHealth() const
{
    return AttributeSet->GetHealth();
}

float AMadPriestCharacterBase::GetGASMaxHealth() const
{
    return AttributeSet->GetMaxHealth();
}

float AMadPriestCharacterBase::GetGASPrimevalEssence() const
{
    return AttributeSet->GetPrimevalEssence();
}

float AMadPriestCharacterBase::GetGASMaxPrimevalEssence() const
{
    return AttributeSet->GetMaxPrimevalEssence();
}

float AMadPriestCharacterBase::GetGASMasterRank() const
{
    return AttributeSet->GetGuMasterRank();
}

float AMadPriestCharacterBase::GetRankEssenceCostMultiplier() const
{
    static constexpr float Multipliers[] = { 1.f, 0.8f, 0.65f, 0.5f, 0.4f };
    const int32 Rank = FMath::Clamp(FMath::FloorToInt(GetGASMasterRank()), 1, 5);
    return Multipliers[Rank - 1];
}

void AMadPriestCharacterBase::ApplyRankAttributeLimits(float Rank)
{
    const auto* DefaultAttributes = GetDefault<UGuAttributeSet>();
    AttributeSet->SetMaxPrimevalEssence(Rank >= 2.f ? 140.f : DefaultAttributes->GetMaxPrimevalEssence());
    AttributeSet->SetMaxHealth(Rank >= 2.f ? 120.f : DefaultAttributes->GetMaxHealth());
}

bool AMadPriestCharacterBase::TryBreakthroughToNextRank(FText& OutMessage)
{
    if (!HasAuthority() || GetNetMode() == NM_Client || !AttributeSet || !GuInventoryComponent
        || IsGASDead() || bRankUpdateInProgress)
    {
        OutMessage = NSLOCTEXT("GuRank", "BreakthroughUnavailable", "当前无法突破");
        return false;
    }
    if (GetGASMasterRank() >= 2.f)
    {
        OutMessage = NSLOCTEXT("GuRank", "HighestRank", "已达到当前版本最高修为（二转）");
        return false;
    }

    // ConsumeItem broadcasts synchronously, so guard the whole commit against delegate re-entry.
    const TGuardValue<bool> RankUpdateGuard(bRankUpdateInProgress, true);
    const FName EssenceItemID(TEXT("GuEssence"));
    if (GuInventoryComponent->GetItemCount(EssenceItemID) < 1 || !GuInventoryComponent->ConsumeItem(EssenceItemID, 1))
    {
        OutMessage = NSLOCTEXT("GuRank", "NeedEssence", "需要 1 份精华方可突破至二转");
        return false;
    }

    AttributeSet->SetGuMasterRank(2.f);
    ApplyRankAttributeLimits(2.f);
    SetGASPrimevalEssence(GetGASMaxPrimevalEssence());
    SetGASHealth(GetGASMaxHealth());
    GuInventoryComponent->UpgradeLimitsForRank(2);
    BroadcastInitialGASAttributes();
    OutMessage = NSLOCTEXT("GuRank", "BreakthroughSucceeded", "突破成功！晋升二转蛊师（空窍10 / 一心三用 / 真元140）");
    return true;
}

void AMadPriestCharacterBase::SetGASHealth(float NewValue)
{
    if (HasAuthority() && !bGASIsDead)
    {
        AttributeSet->SetHealth(FMath::Clamp(NewValue, 0.f, GetGASMaxHealth()));
        if (GetGASHealth() <= 0.f)
        {
            HandleDeath();
        }
    }
}

float AMadPriestCharacterBase::SetGASPrimevalEssence(float NewValue)
{
    if (HasAuthority())
    {
        AttributeSet->SetPrimevalEssence(FMath::Clamp(NewValue, 0.f, GetGASMaxPrimevalEssence()));
    }
    return GetGASPrimevalEssence();
}

float AMadPriestCharacterBase::ModifyGASPrimevalEssence(float Delta)
{
    if (!HasAuthority())
    {
        return GetGASPrimevalEssence();
    }
    return SetGASPrimevalEssence(GetGASPrimevalEssence() + Delta);
}

void AMadPriestCharacterBase::GrantGameplayAbility(TSubclassOf<UGameplayAbility> AbilityClass, int32 Level)
{
    if (HasAuthority() && AbilityClass && Level > 0)
    {
        AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, Level));
    }
}

bool AMadPriestCharacterBase::SaveCharacterToSlot(const FString& SlotName, int32 UserIndex)
{
    if (!HasAuthority() || SlotName.IsEmpty() || !GuInventoryComponent || !AttributeSet || bRankUpdateInProgress)
    {
        return false;
    }
    auto* Save = NewObject<UGuSaveGame>();
    Save->SavedHealth = GetGASHealth();
    Save->SavedPrimevalEssence = GetGASPrimevalEssence();
    Save->SavedGuMasterRank = GetGASMasterRank();
    Save->SavedPlayerTransform = GetActorTransform();
    GuInventoryComponent->ExportSaveSnapshot(Save->SavedGuInstances, Save->SavedInventoryItems,
        Save->SavedApertureCapacityMax, Save->SavedMaxMindSlots);
    return UGameplayStatics::SaveGameToSlot(Save, SlotName, UserIndex);
}

bool AMadPriestCharacterBase::LoadCharacterFromSlot(const FString& SlotName, int32 UserIndex)
{
    if (!HasAuthority() || GetNetMode() == NM_Client || SlotName.IsEmpty() || !GuInventoryComponent || !AttributeSet
        || bRankUpdateInProgress)
    {
        return false;
    }
    const auto* Save = Cast<UGuSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex));
    if (!Save || Save->SaveVersion != 1 || !Save->SavedPlayerTransform.IsValid()
        || !FMath::IsFinite(Save->SavedHealth) || !FMath::IsFinite(Save->SavedPrimevalEssence)
        || !FMath::IsFinite(Save->SavedGuMasterRank) || Save->SavedApertureCapacityMax < 0 || Save->SavedMaxMindSlots < 0)
    {
        return false;
    }
    const TGuardValue<bool> RankUpdateGuard(bRankUpdateInProgress, true);
    if (bGASIsDead && Save->SavedHealth > 0.f)
    {
        GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
        HandleRespawn();
    }
    SetActorTransform(Save->SavedPlayerTransform, false, nullptr, ETeleportType::TeleportPhysics);
    AttributeSet->SetGuMasterRank(Save->SavedGuMasterRank);
    ApplyRankAttributeLimits(Save->SavedGuMasterRank);
    SetGASPrimevalEssence(Save->SavedPrimevalEssence);
    SetGASHealth(Save->SavedHealth);
    GuInventoryComponent->RestoreFromSaveSnapshot(Save->SavedGuInstances, Save->SavedInventoryItems,
        Save->SavedApertureCapacityMax, Save->SavedMaxMindSlots);
    if (Save->SavedGuMasterRank >= 2.f)
    {
        GuInventoryComponent->UpgradeLimitsForRank(2);
    }
    BroadcastInitialGASAttributes();
    ForceNetUpdate();
    return true;
}

void AMadPriestCharacterBase::TriggerHitStop(float DurationSeconds, float TimeDilation)
{
    if (!IsLocallyControlled() || GetNetMode() == NM_DedicatedServer || DurationSeconds <= 0.f)
    {
        return;
    }
    const float ClampedDilation = FMath::Clamp(TimeDilation, 0.02f, 1.f);
    CustomTimeDilation = ClampedDilation;
    GetWorldTimerManager().ClearTimer(HitStopTimerHandle);
    GetWorldTimerManager().SetTimer(HitStopTimerHandle, this, &AMadPriestCharacterBase::EndHitStop,
        FMath::Clamp(DurationSeconds, 0.01f, 0.25f), false);
}

void AMadPriestCharacterBase::EndHitStop()
{
    CustomTimeDilation = 1.f;
}

void AMadPriestCharacterBase::ApplyCombatKnockback(AActor* TargetActor, FVector Direction,
    float HorizontalStrength, float VerticalBoost)
{
    if (!HasAuthority() || !IsValid(TargetActor) || TargetActor == this)
    {
        return;
    }
    FVector HorizontalDir(Direction.X, Direction.Y, 0.f);
    if (HorizontalDir.IsNearlyZero())
    {
        HorizontalDir = TargetActor->GetActorLocation() - GetActorLocation();
        HorizontalDir.Z = 0.f;
    }
    HorizontalDir = HorizontalDir.GetSafeNormal();
    if (HorizontalDir.IsNearlyZero())
    {
        return;
    }
    if (ACharacter* TargetChar = Cast<ACharacter>(TargetActor))
    {
        const FVector LaunchVelocity = HorizontalDir * FMath::Clamp(HorizontalStrength, 0.f, 2000.f)
            + FVector(0.f, 0.f, FMath::Clamp(VerticalBoost, 0.f, 600.f));
        TargetChar->LaunchCharacter(LaunchVelocity, true, true);
    }
}

void AMadPriestCharacterBase::BufferCombatInput(FName ActionTag, float WindowSeconds)
{
    if (ActionTag.IsNone() || !GetWorld())
    {
        return;
    }
    BufferedCombatAction = ActionTag;
    BufferedCombatExpireTime = GetWorld()->GetTimeSeconds() + FMath::Clamp(WindowSeconds, 0.05f, 1.0f);
}

bool AMadPriestCharacterBase::HasBufferedCombatInput() const
{
    return !BufferedCombatAction.IsNone() && GetWorld()
        && GetWorld()->GetTimeSeconds() <= BufferedCombatExpireTime;
}

bool AMadPriestCharacterBase::ConsumeBufferedCombatInput(FName& OutActionTag)
{
    if (!HasBufferedCombatInput())
    {
        BufferedCombatAction = NAME_None;
        OutActionTag = NAME_None;
        return false;
    }
    OutActionTag = BufferedCombatAction;
    BufferedCombatAction = NAME_None;
    BufferedCombatExpireTime = 0.0;
    return true;
}

void AMadPriestCharacterBase::SetPlayerDisplayName(const FString& NewName)
{
    if (HasAuthority() && !NewName.TrimStartAndEnd().IsEmpty())
    {
        PlayerDisplayName = NewName.TrimStartAndEnd().Left(24);
        ForceNetUpdate();
    }
}

void AMadPriestCharacterBase::Server_SendChatMessage_Implementation(const FString& RawMessage)
{
    FString Trimmed = RawMessage.TrimStartAndEnd();
    if (Trimmed.IsEmpty())
    {
        return;
    }
    if (Trimmed.Len() > 160)
    {
        Trimmed = Trimmed.Left(160);
    }
    const FString Sender = PlayerDisplayName.IsEmpty() ? TEXT("道友") : PlayerDisplayName;
    if (UWorld* World = GetWorld())
    {
        for (TActorIterator<AMadPriestCharacterBase> It(World); It; ++It)
        {
            if (IsValid(*It))
            {
                It->Multicast_ReceiveChatMessage(Sender, Trimmed);
            }
        }
    }
}

void AMadPriestCharacterBase::Multicast_ReceiveChatMessage_Implementation(const FString& SenderName, const FString& Message)
{
    OnChatMessageReceived.Broadcast(SenderName, Message);
}

TArray<FGuTeammateInfo> AMadPriestCharacterBase::GetAllTeammateStates() const
{
    TArray<FGuTeammateInfo> Results;
    UWorld* World = GetWorld();
    if (!World)
    {
        return Results;
    }
    for (TActorIterator<AMadPriestCharacterBase> It(World); It; ++It)
    {
        const AMadPriestCharacterBase* Char = *It;
        if (!IsValid(Char))
        {
            continue;
        }
        FGuTeammateInfo Info;
        Info.DisplayName = Char->PlayerDisplayName.IsEmpty() ? TEXT("道友") : Char->PlayerDisplayName;
        Info.MasterRank = FMath::Max(1, FMath::FloorToInt(Char->GetGASMasterRank()));
        Info.Health = Char->GetGASHealth();
        Info.MaxHealth = FMath::Max(1.f, Char->GetGASMaxHealth());
        Info.Location = Char->GetActorLocation();
        Info.bIsLocalPlayer = Char->IsLocallyControlled();
        Info.bIsDead = Char->IsGASDead();
        Results.Add(Info);
    }
    return Results;
}

TArray<FGuRadarBlip> AMadPriestCharacterBase::GetNearbyRadarBlips(float MaxRadius) const
{
    TArray<FGuRadarBlip> Blips;
    UWorld* World = GetWorld();
    if (!World)
    {
        return Blips;
    }
    const FVector Origin = GetActorLocation();
    const float RadiusSq = FMath::Square(FMath::Max(100.f, MaxRadius));

    for (TActorIterator<AActor> It(World); It; ++It)
    {
        const AActor* Actor = *It;
        if (!IsValid(Actor) || Actor == this)
        {
            continue;
        }
        const FVector Loc = Actor->GetActorLocation();
        if (FVector::DistSquared2D(Origin, Loc) > RadiusSq)
        {
            continue;
        }

        if (const AMadPriestCharacterBase* OtherPlayer = Cast<AMadPriestCharacterBase>(Actor))
        {
            FGuRadarBlip Blip;
            Blip.Label = OtherPlayer->PlayerDisplayName;
            Blip.Category = FName("Teammate");
            Blip.WorldLocation = Loc;
            Blips.Add(Blip);
            continue;
        }

        const FString ClassName = Actor->GetClass()->GetName();
        if (ClassName.Contains(TEXT("Boss")))
        {
            Blips.Add({ TEXT("Boss"), FName("Boss"), Loc });
        }
        else if (ClassName.Contains(TEXT("BP_Enemy_")))
        {
            Blips.Add({ TEXT("妖兽"), FName("Enemy"), Loc });
        }
        else if (ClassName.Contains(TEXT("BP_Pickup_")))
        {
            Blips.Add({ TEXT("野蛊"), FName("WildGu"), Loc });
        }
        else if (ClassName.Contains(TEXT("VillageElder")) || ClassName.Contains(TEXT("Workbench")))
        {
            Blips.Add({ TEXT("营地"), FName("NPC"), Loc });
        }
    }
    return Blips;
}

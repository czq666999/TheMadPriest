#include "Inventory/GuInventoryComponent.h"
#include "Character/MadPriestCharacterBase.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

namespace
{
    const FName HeavenID(TEXT("Heaven"));
    const FName WildID(TEXT("Wild"));

    FName NormalizeOwner(FName OwnerID)
    {
        // Accept legacy wild records, but never emit a placeholder owner.
        return OwnerID == WildID || OwnerID == HeavenID ? NAME_None : OwnerID;
    }

    bool IsOwned(const FGuInstanceNetItem& Item)
    {
        return !NormalizeOwner(Item.OwnerID).IsNone();
    }

    bool IsPositive(float Value)
    {
        return FMath::IsFinite(Value) && Value > 0.f;
    }

    bool Fail(FName& Reason, FName Code)
    {
        Reason = Code;
        return false;
    }

    void UpdateCondition(FGuInstanceNetItem& Item, const FGuDefinitionRow& Row)
    {
        Item.CurrentDurability = FMath::Clamp(Item.CurrentDurability, 0.f, Row.MaxDurability);
        Item.IsInjured = Item.CurrentDurability <= Row.InjuredThreshold;
        Item.IsDraining = Item.IsDraining && Item.IsInjured && Item.CurrentDurability > 0.f
            && Row.DrainRatePerSec > 0.f && Row.IdleStopDrainSeconds > 0.f;
    }
}

UGuInventoryComponent::UGuInventoryComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UGuInventoryComponent::OnRegister()
{
    Super::OnRegister();
    GuInstancesArray.OwningComponent = this;
    InventoryArray.OwningComponent = this;
}

void UGuInventoryComponent::BeginPlay()
{
    Super::BeginPlay();
    SetComponentTickEnabled(HasInventoryAuthority());
}

bool UGuInventoryComponent::HasInventoryAuthority() const
{
    return GetOwner() && GetOwner()->HasAuthority() && GetNetMode() != NM_Client;
}

void UGuInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UGuInventoryComponent, GuInstancesArray);
    DOREPLIFETIME(UGuInventoryComponent, InventoryArray);
    DOREPLIFETIME(UGuInventoryComponent, ApertureCapacityMax);
    DOREPLIFETIME(UGuInventoryComponent, MaxMindSlots);
    DOREPLIFETIME(UGuInventoryComponent, UsedMindSlots);
}

void UGuInventoryComponent::OnRep_GuLimits()
{
    OnGuInstancesChanged.Broadcast();
}

void UGuInventoryComponent::UpgradeLimitsForRank(int32 NewRank)
{
    if (!HasInventoryAuthority() || NewRank < 2)
    {
        return;
    }

    ApertureCapacityMax = FMath::Max(ApertureCapacityMax, 10);
    MaxMindSlots = FMath::Max(MaxMindSlots, 3);
    OnGuInstancesChanged.Broadcast();
    GetOwner()->ForceNetUpdate();
}

FGuDefinitionRow UGuInventoryComponent::Definition(FName GuID) const
{
    FGuDefinitionRow Row;
    if (const AMadPriestCharacterBase* Character = Cast<AMadPriestCharacterBase>(GetOwner()))
    {
        Character->GetGuDefinitionRow(GuID, Row);
    }
    Row.ApertureCost = FMath::Max(0, Row.ApertureCost);
    if (!IsPositive(Row.MaxDurability))
    {
        Row.MaxDurability = 100.f;
    }
    return Row;
}

int32 UGuInventoryComponent::SlotOf(FName ID) const
{
    return InventoryArray.Items.IndexOfByPredicate(
        [ID](const FGuInventorySlotItem& Slot) { return Slot.ItemID == ID; });
}

int32 UGuInventoryComponent::GetItemCount(FName ItemID) const
{
    const int32 Index = SlotOf(ItemID);
    return Index == INDEX_NONE ? 0 : InventoryArray.Items[Index].Quantity;
}

TArray<FGuInventorySlotItem> UGuInventoryComponent::GetAllInventoryItems() const
{
    return InventoryArray.Items;
}

bool UGuInventoryComponent::AddItem(FName ItemID, int32 Delta)
{
    if (!HasInventoryAuthority() || ItemID.IsNone() || Delta == 0)
    {
        return false;
    }
    const int32 Index = SlotOf(ItemID);
    const int64 Total = int64(Delta) + (Index == INDEX_NONE ? 0 : InventoryArray.Items[Index].Quantity);
    if (Total < 0 || Total > MAX_int32)
    {
        return false;
    }
    if (Total == 0)
    {
        InventoryArray.Items.RemoveAtSwap(Index);
        InventoryArray.MarkArrayDirty();
    }
    else
    {
        FGuInventorySlotItem& Slot = Index == INDEX_NONE
            ? InventoryArray.Items.AddDefaulted_GetRef() : InventoryArray.Items[Index];
        Slot.ItemID = ItemID;
        Slot.Quantity = int32(Total);
        InventoryArray.MarkItemDirty(Slot);
    }
    if (!bDeferInventoryBroadcast)
    {
        OnInventoryItemsChanged.Broadcast();
    }
    return true;
}

bool UGuInventoryComponent::ConsumeItem(FName ItemID, int32 Quantity)
{
    return Quantity > 0 && AddItem(ItemID, -Quantity);
}

int32 UGuInventoryComponent::IndexOf(FGuid ID) const
{
    return GuInstancesArray.Items.IndexOfByPredicate(
        [ID](const FGuInstanceNetItem& Item) { return Item.InstanceID == ID; });
}

void UGuInventoryComponent::Publish(FGuInstanceNetItem& Item)
{
    Item.DrainPublishElapsed = 0.f;
    GuInstancesArray.MarkItemDirty(Item);
    OnGuInstancesChanged.Broadcast();
}

FGuid UGuInventoryComponent::RegisterWildGu(FName GuID, float InitialHeavenWill)
{
    if (!HasInventoryAuthority() || GuID.IsNone() || !IsPositive(InitialHeavenWill))
    {
        return FGuid();
    }
    FGuInstanceNetItem Item;
    Item.InstanceID = FGuid::NewGuid();
    Item.GuID = GuID;
    Item.OwnerID = NAME_None;
    Item.CurrentDurability = Definition(GuID).MaxDurability;
    FGuWillEntryNet& Will = Item.WillEntries.AddDefaulted_GetRef();
    Will.SourceID = HeavenID;
    Will.WillType = TEXT("HeavenWill");
    Will.Amount = InitialHeavenWill;
    return AddExistingGuInstance(Item) ? Item.InstanceID : FGuid();
}

bool UGuInventoryComponent::AddExistingGuInstance(const FGuInstanceNetItem& InItem)
{
    if (!HasInventoryAuthority() || !InItem.InstanceID.IsValid() || InItem.GuID.IsNone()
        || IndexOf(InItem.InstanceID) != INDEX_NONE || !FMath::IsFinite(InItem.CurrentDurability))
    {
        return false;
    }
    double Total = 0.0;
    for (const FGuWillEntryNet& Entry : InItem.WillEntries)
    {
        if (Entry.SourceID.IsNone() || Entry.WillType.IsNone() || !FMath::IsFinite(Entry.Amount) || Entry.Amount < 0.f)
        {
            return false;
        }
        Total += Entry.Amount;
    }
    if (Total > MAX_flt)
    {
        return false;
    }
    const FGuDefinitionRow Row = Definition(InItem.GuID);
    if (InItem.bInAperture && (!IsOwned(InItem) || InItem.CurrentDurability <= 0.f
        || int64(GetApertureUsedCapacity()) + Row.ApertureCost > ApertureCapacityMax))
    {
        return false;
    }

    // Copy construction resets the source Fast Array replication ID.
    FGuInstanceNetItem& Item = GuInstancesArray.Items.Add_GetRef(InItem);
    Item.OwnerID = NormalizeOwner(Item.OwnerID);
    UpdateCondition(Item, Row);
    Item.LastUsedWorldTime = GetWorld()->GetTimeSeconds();
    Publish(Item);
    return true;
}

bool UGuInventoryComponent::RemoveGuInstanceByID(FGuid TargetID, FGuInstanceNetItem& OutRemoved)
{
    OutRemoved = FGuInstanceNetItem();
    const int32 Index = IndexOf(TargetID);
    if (!HasInventoryAuthority() || Index == INDEX_NONE)
    {
        return false;
    }
    OutRemoved = GuInstancesArray.Items[Index];
    OutRemoved.bInAperture = false;
    GuInstancesArray.Items.RemoveAtSwap(Index);
    GuInstancesArray.MarkArrayDirty();
    OnGuInstancesChanged.Broadcast();
    return true;
}

bool UGuInventoryComponent::FindGuInstanceByID(FGuid TargetID, FGuInstanceNetItem& OutItem) const
{
    const int32 Index = IndexOf(TargetID);
    OutItem = Index == INDEX_NONE ? FGuInstanceNetItem() : GuInstancesArray.Items[Index];
    return Index != INDEX_NONE;
}

TArray<FGuInstanceNetItem> UGuInventoryComponent::GetAllGuInstances() const
{
    return GuInstancesArray.Items;
}

bool UGuInventoryComponent::RefineGuInstance(FGuid TargetID, FName RefinerID, FName RefinerWillType,
    float ReplaceAmount, float EssenceCost, float& OutActualReplaced, bool& OutOwnerChanged,
    FName& OutNewOwner, FName& OutFailureReason)
{
    OutActualReplaced = 0.f;
    OutOwnerChanged = false;
    OutNewOwner = NAME_None;
    OutFailureReason = NAME_None;
    if (!HasInventoryAuthority())
    {
        return Fail(OutFailureReason, TEXT("NotAuthority"));
    }
    AMadPriestCharacterBase* Character = Cast<AMadPriestCharacterBase>(GetOwner());
    const int32 Index = IndexOf(TargetID);
    if (!Character || Index == INDEX_NONE)
    {
        return Fail(OutFailureReason, TEXT("InvalidTarget"));
    }
    FGuInstanceNetItem& Item = GuInstancesArray.Items[Index];
    OutNewOwner = Item.OwnerID;
    if (Character->IsGASDead() || Item.CurrentDurability <= 0.f)
    {
        return Fail(OutFailureReason, TEXT("Dead"));
    }
    if (NormalizeOwner(RefinerID).IsNone() || RefinerWillType.IsNone()
        || !IsPositive(ReplaceAmount) || !FMath::IsFinite(EssenceCost) || EssenceCost < 0.f)
    {
        return Fail(OutFailureReason, TEXT("InvalidParameters"));
    }
    if (IsOwned(Item) && Item.OwnerID == RefinerID)
    {
        return Fail(OutFailureReason, TEXT("AlreadyOwned"));
    }
    const float Essence = Character->GetGASPrimevalEssence();
    if (!FMath::IsFinite(Essence) || Essence < EssenceCost)
    {
        return Fail(OutFailureReason, TEXT("InsufficientEssence"));
    }

    // Work on a snapshot. Only transfer amounts actually removed from the other parties.
    TArray<FGuWillEntryNet> Wills = Item.WillEntries;
    double OriginalTotal = 0.0;
    double Debited = 0.0;
    double OtherTotal = 0.0;
    double OwnTotal = 0.0;
    for (FGuWillEntryNet& Entry : Wills)
    {
        OriginalTotal += Entry.Amount;
        if (Entry.SourceID == RefinerID && Entry.WillType == RefinerWillType)
        {
            OwnTotal += Entry.Amount;
            Entry.Amount = 0.f;
            continue;
        }
        const double Available = Entry.Amount;
        const double Budget = FMath::Max(0.0, double(ReplaceAmount) - Debited);
        Entry.Amount = float(FMath::Max(0.0, Available - Budget));
        Debited += Available - Entry.Amount;
        OtherTotal += Entry.Amount;
    }
    if (Debited <= 0.0)
    {
        return Fail(OutFailureReason, TEXT("NoReplaceableWill"));
    }
    Wills.RemoveAll([](const FGuWillEntryNet& Entry) { return Entry.Amount == 0.f; });
    FGuWillEntryNet& Recipient = Wills.AddDefaulted_GetRef();
    Recipient.SourceID = RefinerID;
    Recipient.WillType = RefinerWillType;
    Recipient.Amount = float(OriginalTotal - OtherTotal);
    if (Recipient.Amount <= OwnTotal || !FMath::IsFinite(Recipient.Amount)
        || FMath::Abs(OtherTotal + Recipient.Amount - OriginalTotal) > 1.e-5)
    {
        return Fail(OutFailureReason, TEXT("WillPrecisionLoss"));
    }

    Item.WillEntries = MoveTemp(Wills);
    OutActualReplaced = float(Debited);
    if (OtherTotal == 0.0)
    {
        Item.OwnerID = RefinerID;
        OutNewOwner = RefinerID;
        OutOwnerChanged = true;
    }
    // Attribute delegates may call back into inventory and invalidate the item reference.
    GuInstancesArray.MarkItemDirty(Item);
    if (EssenceCost > 0.f)
    {
        Character->SetGASPrimevalEssence(Essence - EssenceCost);
    }
    OnGuInstancesChanged.Broadcast();
    return true;
}

int32 UGuInventoryComponent::GetApertureUsedCapacity() const
{
    int64 Used = 0;
    for (const FGuInstanceNetItem& Item : GuInstancesArray.Items)
    {
        if (Item.bInAperture)
        {
            Used += Definition(Item.GuID).ApertureCost;
        }
    }
    return int32(FMath::Min<int64>(Used, MAX_int32));
}

bool UGuInventoryComponent::MoveGuToAperture(FGuid TargetID, FName& OutFailureReason)
{
    OutFailureReason = NAME_None;
    if (!HasInventoryAuthority())
    {
        return Fail(OutFailureReason, TEXT("NotAuthority"));
    }
    const int32 Index = IndexOf(TargetID);
    if (Index == INDEX_NONE)
    {
        return Fail(OutFailureReason, TEXT("InvalidTarget"));
    }
    FGuInstanceNetItem& Item = GuInstancesArray.Items[Index];
    if (!IsOwned(Item))
    {
        return Fail(OutFailureReason, TEXT("NotOwned"));
    }
    if (Item.CurrentDurability <= 0.f)
    {
        return Fail(OutFailureReason, TEXT("Dead"));
    }
    if (Item.bInAperture)
    {
        return Fail(OutFailureReason, TEXT("AlreadyInAperture"));
    }
    if (int64(GetApertureUsedCapacity()) + Definition(Item.GuID).ApertureCost > ApertureCapacityMax)
    {
        return Fail(OutFailureReason, TEXT("InsufficientCapacity"));
    }
    Item.bInAperture = true;
    Publish(Item);
    return true;
}

bool UGuInventoryComponent::RemoveGuFromAperture(FGuid TargetID)
{
    const int32 Index = IndexOf(TargetID);
    if (!HasInventoryAuthority() || Index == INDEX_NONE || !GuInstancesArray.Items[Index].bInAperture)
    {
        return false;
    }
    FGuInstanceNetItem& Item = GuInstancesArray.Items[Index];
    Item.bInAperture = false;
    Publish(Item);
    return true;
}

bool UGuInventoryComponent::FindAvailableApertureGu(FName TargetGuID, FGuid& OutInstanceID) const
{
    OutInstanceID.Invalidate();
    for (const FGuInstanceNetItem& Item : GuInstancesArray.Items)
    {
        if (Item.bInAperture && Item.GuID == TargetGuID && IsOwned(Item) && Item.CurrentDurability > 0.f)
        {
            OutInstanceID = Item.InstanceID;
            return true;
        }
    }
    return false;
}

float UGuInventoryComponent::GetGuEffectMultiplier(FGuid TargetID) const
{
    const int32 Index = IndexOf(TargetID);
    if (Index == INDEX_NONE || GuInstancesArray.Items[Index].CurrentDurability <= 0.f)
    {
        return 0.f;
    }
    const FGuInstanceNetItem& Item = GuInstancesArray.Items[Index];
    return Item.IsInjured ? Definition(Item.GuID).InjuredEffectMultiplier : 1.f;
}

bool UGuInventoryComponent::ApplyGuUsageDurability(FGuid TargetID, float BaseLoss,
    float& OutNewDurability, bool& OutInjured, bool& OutDraining)
{
    OutNewDurability = 0.f;
    OutInjured = false;
    OutDraining = false;
    const int32 Index = IndexOf(TargetID);
    if (!HasInventoryAuthority() || Index == INDEX_NONE || !IsPositive(BaseLoss))
    {
        return false;
    }
    FGuInstanceNetItem& Item = GuInstancesArray.Items[Index];
    if (Item.CurrentDurability <= 0.f)
    {
        return false;
    }
    const FGuDefinitionRow Row = Definition(Item.GuID);
    const float Loss = BaseLoss * (Item.IsInjured ? Row.InjuredCostMultiplier : 1.f);
    if (!IsPositive(Loss) || Item.CurrentDurability - Loss == Item.CurrentDurability)
    {
        return false;
    }
    Item.CurrentDurability -= Loss;
    Item.LastUsedWorldTime = GetWorld()->GetTimeSeconds();
    Item.IsDraining = true;
    UpdateCondition(Item, Row);
    OutNewDurability = Item.CurrentDurability;
    OutInjured = Item.IsInjured;
    OutDraining = Item.IsDraining;
    Publish(Item);
    return true;
}

bool UGuInventoryComponent::Restore(FGuid ID, float Amount, bool bHealing, float& OutDurability)
{
    OutDurability = 0.f;
    const int32 Index = IndexOf(ID);
    if (!HasInventoryAuthority() || Index == INDEX_NONE || !IsPositive(Amount))
    {
        return false;
    }
    FGuInstanceNetItem& Item = GuInstancesArray.Items[Index];
    const FGuDefinitionRow Row = Definition(Item.GuID);
    OutDurability = Item.CurrentDurability;
    if (Item.CurrentDurability <= 0.f)
    {
        return false;
    }
    const bool bWasDraining = Item.IsDraining;
    Item.IsDraining = false;
    const float Limit = !bHealing && Item.IsInjured
        ? FMath::Clamp(Row.InjuredThreshold, 0.f, Row.MaxDurability) : Row.MaxDurability;
    Item.CurrentDurability = FMath::Min(Item.CurrentDurability + Amount, Limit);
    if (bHealing)
    {
        UpdateCondition(Item, Row);
    }
    if (!bWasDraining && OutDurability == Item.CurrentDurability)
    {
        return false;
    }
    OutDurability = Item.CurrentDurability;
    Publish(Item);
    return true;
}

bool UGuInventoryComponent::FeedGuInstance(FGuid TargetID, float RestoreAmount, float& OutNewDurability)
{
    return Restore(TargetID, RestoreAmount, false, OutNewDurability);
}

bool UGuInventoryComponent::HealGuInstance(FGuid TargetID, float RestoreAmount, float& OutNewDurability)
{
    return Restore(TargetID, RestoreAmount, true, OutNewDurability);
}

void UGuInventoryComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (!HasInventoryAuthority() || DeltaTime <= 0.f)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    bool bChanged = false;
    for (FGuInstanceNetItem& Item : GuInstancesArray.Items)
    {
        if (!Item.IsDraining)
        {
            continue;
        }
        const FGuDefinitionRow Row = Definition(Item.GuID);
        const double Start = Item.LastUsedWorldTime;
        const double Stop = Start + Row.IdleStopDrainSeconds;
        const double ActiveSeconds = FMath::Max(0.0, FMath::Min(Now, Stop) - FMath::Max(Now - DeltaTime, Start));
        Item.CurrentDurability -= float(ActiveSeconds * Row.DrainRatePerSec);
        Item.IsDraining = Now < Stop;
        UpdateCondition(Item, Row);
        // Simulate every frame. Flush the final zero/idle transition immediately.
        constexpr float PublishInterval = 0.2f;
        Item.DrainPublishElapsed += float(ActiveSeconds);
        if (!Item.IsDraining || Item.DrainPublishElapsed >= PublishInterval)
        {
            Item.DrainPublishElapsed = Item.IsDraining
                ? FMath::Fmod(Item.DrainPublishElapsed, PublishInterval) : 0.f;
            GuInstancesArray.MarkItemDirty(Item);
            bChanged = true;
        }
    }
    if (bChanged)
    {
        OnGuInstancesChanged.Broadcast();
    }
}

bool UGuInventoryComponent::CanReserveMindSlot(int32 Count) const
{
    return Count > 0 && int64(UsedMindSlots) + Count <= MaxMindSlots;
}

bool UGuInventoryComponent::TryReserveMindSlot(int32 Count)
{
    if (!HasInventoryAuthority() || !CanReserveMindSlot(Count))
    {
        return false;
    }
    UsedMindSlots += Count;
    OnGuInstancesChanged.Broadcast();
    return true;
}

bool UGuInventoryComponent::ReleaseMindSlot(int32 Count)
{
    if (!HasInventoryAuthority() || Count <= 0 || Count > UsedMindSlots)
    {
        return false;
    }
    UsedMindSlots -= Count;
    OnGuInstancesChanged.Broadcast();
    return true;
}

bool UGuInventoryComponent::CraftHealingPotion(FText& OutMessage)
{
    if (!HasInventoryAuthority() || GetItemCount("Herb") < 3 || GetItemCount("BeastMaterial") < 1
        || GetItemCount("HealingPotion") == MAX_int32)
    {
        OutMessage = NSLOCTEXT("Gu", "PotionFailed", "Cannot craft healing potion.");
        return false;
    }
    {
        TGuardValue<bool> Batch(bDeferInventoryBroadcast, true);
        ConsumeItem("Herb", 3);
        ConsumeItem("BeastMaterial", 1);
        AddItem("HealingPotion", 1);
    }
    OnInventoryItemsChanged.Broadcast();
    OutMessage = NSLOCTEXT("Gu", "PotionCrafted", "Healing potion crafted.");
    return true;
}

bool UGuInventoryComponent::CraftEnhanceMoonlightGu(FName OwnerID, FText& OutMessage)
{
    auto* Moon = GuInstancesArray.Items.FindByPredicate([OwnerID](const FGuInstanceNetItem& Item)
    {
        return Item.OwnerID == OwnerID && Item.GuID == "MoonlightGu";
    });
    if (!HasInventoryAuthority() || !Moon || GetItemCount("BeastMaterial") < 3 || GetItemCount("GuEssence") < 1)
    {
        OutMessage = NSLOCTEXT("Gu", "EnhanceFailed", "Cannot enhance Moonlight Gu.");
        return false;
    }
    {
        TGuardValue<bool> Batch(bDeferInventoryBroadcast, true);
        ConsumeItem("BeastMaterial", 3);
        ConsumeItem("GuEssence", 1);
        Moon->GuID = "EnhancedMoonlightGu";
        GuInstancesArray.MarkItemDirty(*Moon);
    }
    OnInventoryItemsChanged.Broadcast();
    OnGuInstancesChanged.Broadcast();
    OutMessage = NSLOCTEXT("Gu", "Enhanced", "Moonlight Gu enhanced.");
    return true;
}

bool UGuInventoryComponent::CraftFuseBloodMoonGu(FName OwnerID, float RollOverride, FText& OutMessage)
{
    auto* BaseMoon = GuInstancesArray.Items.FindByPredicate([OwnerID](const FGuInstanceNetItem& Item)
    {
        return Item.OwnerID == OwnerID
            && (Item.GuID == "EnhancedMoonlightGu" || Item.GuID == "MoonlightGu");
    });
    if (!HasInventoryAuthority() || !BaseMoon || GetItemCount("SpiderVenomSac") < 2 || GetItemCount("GuEssence") < 1)
    {
        OutMessage = NSLOCTEXT("Gu", "FuseBloodMoonNeed", "合炼血月蛊需：已认主月光蛊×1、毒蛛囊×2、蛊精×1");
        return false;
    }
    const float Roll = RollOverride >= 0.f ? FMath::Clamp(RollOverride, 0.f, 1.f) : FMath::FRand();
    const bool bSucceeded = Roll <= 0.80f;
    {
        TGuardValue<bool> Batch(bDeferInventoryBroadcast, true);
        ConsumeItem("GuEssence", 1);
        if (bSucceeded)
        {
            ConsumeItem("SpiderVenomSac", 2);
            BaseMoon->GuID = "BloodMoonGu";
            const FGuDefinitionRow Row = Definition("BloodMoonGu");
            BaseMoon->CurrentDurability = Row.MaxDurability;
            BaseMoon->IsInjured = false;
            BaseMoon->IsDraining = false;
            GuInstancesArray.MarkItemDirty(*BaseMoon);
        }
        else
        {
            // 保底机制：失败仅消耗 1 份毒蛛囊，保留主蛊并扣 20 耐久
            ConsumeItem("SpiderVenomSac", 1);
            const FGuDefinitionRow Row = Definition(BaseMoon->GuID);
            BaseMoon->CurrentDurability = FMath::Max(1.f, BaseMoon->CurrentDurability - 20.f);
            BaseMoon->IsInjured = BaseMoon->CurrentDurability <= Row.InjuredThreshold;
            GuInstancesArray.MarkItemDirty(*BaseMoon);
        }
    }
    OnInventoryItemsChanged.Broadcast();
    OnGuInstancesChanged.Broadcast();
    OutMessage = bSucceeded
        ? NSLOCTEXT("Gu", "FuseBloodMoonOk", "合炼成功！获得二转·血月蛊（月刃威力大幅提升）")
        : NSLOCTEXT("Gu", "FuseBloodMoonFail", "合炼失败！返还 1 份毒蛛囊，主蛊损耗 20 耐久");
    return bSucceeded;
}

bool UGuInventoryComponent::CraftFuseVenomScaleGu(FName OwnerID, float RollOverride, FText& OutMessage)
{
    auto* BaseJade = GuInstancesArray.Items.FindByPredicate([OwnerID](const FGuInstanceNetItem& Item)
    {
        return Item.OwnerID == OwnerID && Item.GuID == "JadeSkinGu";
    });
    auto* BaseVenom = GuInstancesArray.Items.FindByPredicate([OwnerID](const FGuInstanceNetItem& Item)
    {
        return Item.OwnerID == OwnerID && Item.GuID == "VenomGu";
    });
    if (!HasInventoryAuthority() || !BaseJade || !BaseVenom || GetItemCount("WolfFang") < 2)
    {
        OutMessage = NSLOCTEXT("Gu", "FuseVenomScaleNeed", "合炼毒鳞蛊需：已认主玉皮蛊×1、已认主毒蛊×1、妖狼牙×2");
        return false;
    }
    const FGuid JadeID = BaseJade->InstanceID;
    const FGuid VenomID = BaseVenom->InstanceID;
    const float Roll = RollOverride >= 0.f ? FMath::Clamp(RollOverride, 0.f, 1.f) : FMath::FRand();
    const bool bSucceeded = Roll <= 0.80f;
    {
        TGuardValue<bool> Batch(bDeferInventoryBroadcast, true);
        if (bSucceeded)
        {
            ConsumeItem("WolfFang", 2);
            const int32 VenomIdx = IndexOf(VenomID);
            if (VenomIdx != INDEX_NONE)
            {
                GuInstancesArray.Items.RemoveAt(VenomIdx);
                GuInstancesArray.MarkArrayDirty();
            }
            const int32 JadeIdx = IndexOf(JadeID);
            if (JadeIdx != INDEX_NONE)
            {
                FGuInstanceNetItem& Target = GuInstancesArray.Items[JadeIdx];
                Target.GuID = "VenomScaleGu";
                const FGuDefinitionRow Row = Definition("VenomScaleGu");
                Target.CurrentDurability = Row.MaxDurability;
                Target.IsInjured = false;
                Target.IsDraining = false;
                GuInstancesArray.MarkItemDirty(Target);
            }
        }
        else
        {
            ConsumeItem("WolfFang", 1);
            const int32 JadeIdx = IndexOf(JadeID);
            if (JadeIdx != INDEX_NONE)
            {
                FGuInstanceNetItem& Target = GuInstancesArray.Items[JadeIdx];
                const FGuDefinitionRow Row = Definition(Target.GuID);
                Target.CurrentDurability = FMath::Max(1.f, Target.CurrentDurability - 20.f);
                Target.IsInjured = Target.CurrentDurability <= Row.InjuredThreshold;
                GuInstancesArray.MarkItemDirty(Target);
            }
        }
    }
    OnInventoryItemsChanged.Broadcast();
    OnGuInstancesChanged.Broadcast();
    OutMessage = bSucceeded
        ? NSLOCTEXT("Gu", "FuseVenomScaleOk", "合炼成功！获得二转·毒鳞蛊（50% 护体减伤）")
        : NSLOCTEXT("Gu", "FuseVenomScaleFail", "合炼失败！返还 1 份妖狼牙，双蛊保留，玉皮蛊损耗 20 耐久");
    return bSucceeded;
}

bool UGuInventoryComponent::UseHealingPotion()
{
    auto* Character = Cast<AMadPriestCharacterBase>(GetOwner());
    if (!HasInventoryAuthority() || !Character || Character->IsGASDead()
        || Character->GetGASHealth() >= Character->GetGASMaxHealth())
    {
        return false;
    }
    {
        TGuardValue<bool> Batch(bDeferInventoryBroadcast, true);
        if (!ConsumeItem("HealingPotion", 1))
        {
            return false;
        }
    }
    Character->SetGASHealth(Character->GetGASHealth() + 35.f);
    OnInventoryItemsChanged.Broadcast();
    return true;
}

bool UGuInventoryComponent::FindBestAvailableMoonlightGu(FGuid& OutInstanceID, FName& OutGuID) const
{
    for (FName Type : { FName("BloodMoonGu"), FName("EnhancedMoonlightGu"), FName("MoonlightGu") })
    {
        if (FindAvailableApertureGu(Type, OutInstanceID))
        {
            OutGuID = Type;
            return true;
        }
    }
    OutGuID = NAME_None;
    return false;
}

bool UGuInventoryComponent::FindBestAvailableJadeSkinGu(FGuid& OutInstanceID, FName& OutGuID) const
{
    for (FName Type : { FName("VenomScaleGu"), FName("JadeSkinGu") })
    {
        if (FindAvailableApertureGu(Type, OutInstanceID))
        {
            OutGuID = Type;
            return true;
        }
    }
    OutGuID = NAME_None;
    return false;
}

bool UGuInventoryComponent::FindKillerMoveLunarAegisGus(FGuid& OutMoonGuID, FGuid& OutJadeGuID, int32& OutInjuredCount) const
{
    return FindKillerMoveGus("VenomScaleGu", OutMoonGuID, OutJadeGuID, OutInjuredCount)
        || FindKillerMoveGus("JadeSkinGu", OutMoonGuID, OutJadeGuID, OutInjuredCount);
}

bool UGuInventoryComponent::FindKillerMoveVenomMoonGus(FGuid& OutMoonGuID, FGuid& OutVenomGuID, int32& OutInjuredCount) const
{
    return FindKillerMoveGus("VenomGu", OutMoonGuID, OutVenomGuID, OutInjuredCount);
}

bool UGuInventoryComponent::FindKillerMoveGus(FName PartnerGuType, FGuid& OutMoonGuID, FGuid& OutPartnerGuID, int32& OutInjuredCount) const
{
    FName MoonGuType;
    OutInjuredCount = 0;
    if (!FindBestAvailableMoonlightGu(OutMoonGuID, MoonGuType) || !FindAvailableApertureGu(PartnerGuType, OutPartnerGuID)
        || OutMoonGuID == OutPartnerGuID)
    {
        OutMoonGuID.Invalidate();
        OutPartnerGuID.Invalidate();
        return false;
    }
    OutInjuredCount = GuInstancesArray.Items[IndexOf(OutMoonGuID)].IsInjured
        + GuInstancesArray.Items[IndexOf(OutPartnerGuID)].IsInjured;
    return true;
}

void UGuInventoryComponent::ExportSaveSnapshot(TArray<FGuInstanceNetItem>& Gu, TArray<FGuInventorySlotItem>& Items, int32& Capacity, int32& Slots) const
{
    Gu = GuInstancesArray.Items;
    Items = InventoryArray.Items;
    Capacity = ApertureCapacityMax;
    Slots = MaxMindSlots;
}

bool UGuInventoryComponent::RestoreFromSaveSnapshot(const TArray<FGuInstanceNetItem>& Gu, const TArray<FGuInventorySlotItem>& Items, int32 Capacity, int32 Slots)
{
    if (!HasInventoryAuthority() || Capacity < 0 || Slots < 0)
    {
        return false;
    }
    GuInstancesArray.Items = Gu;
    InventoryArray.Items = Items;
    for (auto& Item : GuInstancesArray.Items)
    {
        Item.ReplicationID = INDEX_NONE;
        Item.LastUsedWorldTime = GetWorld()->GetTimeSeconds();
        GuInstancesArray.MarkItemDirty(Item);
    }
    for (auto& Item : InventoryArray.Items)
    {
        Item.ReplicationID = INDEX_NONE;
        InventoryArray.MarkItemDirty(Item);
    }
    ApertureCapacityMax = Capacity;
    MaxMindSlots = Slots;
    UsedMindSlots = 0;
    InventoryArray.MarkArrayDirty();
    GuInstancesArray.MarkArrayDirty();
    OnInventoryItemsChanged.Broadcast();
    OnGuInstancesChanged.Broadcast();
    return true;
}

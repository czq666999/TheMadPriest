#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/GuFastArrayTypes.h"
#include "GuInventoryComponent.generated.h"

struct FGuDefinitionRow;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGuInventoryChanged);

UCLASS(ClassGroup = (Gu), meta = (BlueprintSpawnableComponent))
class THEMADPRIEST_API UGuInventoryComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UGuInventoryComponent();
    virtual void OnRegister() override;
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

    UPROPERTY(BlueprintAssignable, Category = "Gu|Inventory")
    FGuInventoryChanged OnGuInstancesChanged;

    UPROPERTY(BlueprintAssignable, Category = "Gu|Inventory")
    FGuInventoryChanged OnInventoryItemsChanged;

    UPROPERTY(ReplicatedUsing = OnRep_GuLimits, EditDefaultsOnly, BlueprintReadOnly, Category = "Gu|Inventory", meta = (ClampMin = "0"))
    int32 ApertureCapacityMax = 6;

    UPROPERTY(ReplicatedUsing = OnRep_GuLimits, EditDefaultsOnly, BlueprintReadOnly, Category = "Gu|Inventory", meta = (ClampMin = "0"))
    int32 MaxMindSlots = 2;

    UPROPERTY(ReplicatedUsing = OnRep_GuLimits, BlueprintReadOnly, Category = "Gu|Inventory")
    int32 UsedMindSlots = 0;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool AddItem(FName ItemID, int32 Delta);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool ConsumeItem(FName ItemID, int32 Quantity);

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    int32 GetItemCount(FName ItemID) const;

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    TArray<FGuInventorySlotItem> GetAllInventoryItems() const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    FGuid RegisterWildGu(FName GuID, float InitialHeavenWill = 80.f);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool AddExistingGuInstance(const FGuInstanceNetItem& InItem);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool RemoveGuInstanceByID(FGuid TargetID, FGuInstanceNetItem& OutRemoved);

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    bool FindGuInstanceByID(FGuid TargetID, FGuInstanceNetItem& OutItem) const;

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    TArray<FGuInstanceNetItem> GetAllGuInstances() const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool RefineGuInstance(FGuid TargetID, FName RefinerID, FName RefinerWillType,
        float ReplaceAmount, float EssenceCost, float& OutActualReplaced,
        bool& OutOwnerChanged, FName& OutNewOwner, FName& OutFailureReason);

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    int32 GetApertureUsedCapacity() const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Rank")
    void UpgradeLimitsForRank(int32 NewRank);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool MoveGuToAperture(FGuid TargetID, FName& OutFailureReason);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool RemoveGuFromAperture(FGuid TargetID);

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    bool FindAvailableApertureGu(FName TargetGuID, FGuid& OutInstanceID) const;

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    float GetGuEffectMultiplier(FGuid TargetID) const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool ApplyGuUsageDurability(FGuid TargetID, float BaseLoss, float& OutNewDurability,
        bool& OutInjured, bool& OutDraining);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool FeedGuInstance(FGuid TargetID, float RestoreAmount, float& OutNewDurability);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool HealGuInstance(FGuid TargetID, float RestoreAmount, float& OutNewDurability);

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    bool CanReserveMindSlot(int32 Count) const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool TryReserveMindSlot(int32 Count);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Gu|Inventory")
    bool ReleaseMindSlot(int32 Count);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Inventory")
    bool CraftHealingPotion(FText& OutMessage);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Inventory")
    bool CraftEnhanceMoonlightGu(FName OwnerID, FText& OutMessage);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Inventory")
    bool CraftFuseBloodMoonGu(FName OwnerID, float RollOverride, FText& OutMessage);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Inventory")
    bool CraftFuseVenomScaleGu(FName OwnerID, float RollOverride, FText& OutMessage);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Inventory")
    bool UseHealingPotion();

    UFUNCTION(BlueprintPure, Category="Gu|Inventory")
    bool FindBestAvailableMoonlightGu(FGuid& OutInstanceID, FName& OutGuID) const;

    UFUNCTION(BlueprintPure, Category="Gu|Inventory")
    bool FindBestAvailableJadeSkinGu(FGuid& OutInstanceID, FName& OutGuID) const;

    UFUNCTION(BlueprintPure, Category="Gu|Inventory")
    bool FindKillerMoveLunarAegisGus(FGuid& OutMoonGuID, FGuid& OutJadeGuID, int32& OutInjuredCount) const;

    UFUNCTION(BlueprintPure, Category="Gu|Inventory")
    bool FindKillerMoveVenomMoonGus(FGuid& OutMoonGuID, FGuid& OutVenomGuID, int32& OutInjuredCount) const;

    UFUNCTION(BlueprintPure, Category="Gu|Inventory")
    void ExportSaveSnapshot(TArray<FGuInstanceNetItem>& Gu, TArray<FGuInventorySlotItem>& Items, int32& Capacity, int32& Slots) const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Inventory")
    bool RestoreFromSaveSnapshot(const TArray<FGuInstanceNetItem>& Gu, const TArray<FGuInventorySlotItem>& Items, int32 Capacity, int32 Slots);

private:
    bool bDeferInventoryBroadcast = false;
    UFUNCTION()
    void OnRep_GuLimits();

    UPROPERTY(Replicated)
    FGuInstanceFastArray GuInstancesArray;

    UPROPERTY(Replicated)
    FGuInventoryFastArray InventoryArray;

    bool HasInventoryAuthority() const;
    FGuDefinitionRow Definition(FName GuID) const;
    bool FindKillerMoveGus(FName PartnerGuType, FGuid& OutMoonGuID, FGuid& OutPartnerGuID, int32& OutInjuredCount) const;
    int32 IndexOf(FGuid ID) const;
    int32 SlotOf(FName ID) const;
    void Publish(FGuInstanceNetItem& Item);
    bool Restore(FGuid ID, float Amount, bool bHealing, float& OutDurability);
};

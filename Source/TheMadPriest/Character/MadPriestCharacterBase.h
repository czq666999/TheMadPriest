#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Data/GuDataTypes.h"
#include "GameFramework/Character.h"
#include "GameplayTagContainer.h"
#include "MadPriestCharacterBase.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UGuAttributeSet;
class UGuInventoryComponent;
struct FOnAttributeChangeData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnGASAttributeChanged, float, NewValue, float, MaxValue);

UCLASS()
class THEMADPRIEST_API AMadPriestCharacterBase : public ACharacter, public IAbilitySystemInterface
{
    GENERATED_BODY()

public:
    AMadPriestCharacterBase();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gu|Inventory")
    TObjectPtr<UGuInventoryComponent> GuInventoryComponent;

    UFUNCTION(BlueprintPure, Category = "Gu|Inventory")
    UGuInventoryComponent* GetGuInventoryComponent() const { return GuInventoryComponent; }

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(ReplicatedUsing = OnRep_IsDead, BlueprintReadOnly, Category = "GAS|State")
    bool bGASIsDead = false;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GAS|State", meta = (ClampMin = "0.0"))
    float RespawnDelaySeconds = 3.0f;

    UFUNCTION(BlueprintPure, Category = "GAS|State")
    bool IsGASDead() const { return bGASIsDead; }

    void HandleDeath();

    UFUNCTION(BlueprintImplementableEvent, Category = "GAS|State")
    void BP_OnGASDeath();

    UFUNCTION(BlueprintImplementableEvent, Category = "GAS|State")
    void BP_OnGASRespawn();

    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
    virtual void PossessedBy(AController* NewController) override;
    virtual void OnRep_Controller() override;
    virtual void OnRep_PlayerState() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
    TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
    TObjectPtr<UGuAttributeSet> AttributeSet;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GAS|Data")
    TObjectPtr<UDataTable> GuDefinitionTable;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GAS|Data")
    TObjectPtr<UDataTable> KillerMoveTable;

    UFUNCTION(BlueprintPure, Category = "GAS|Data")
    bool GetGuDefinitionRow(FName GuID, FGuDefinitionRow& OutRow) const;

    UFUNCTION(BlueprintPure, Category = "GAS|Data")
    bool GetKillerMoveRecipeRow(FName RecipeID, FKillerMoveRecipeRow& OutRow) const;

    UFUNCTION(BlueprintPure, Category = "GAS|Data")
    float ComputeKillerMoveSuccessChance(const FKillerMoveRecipeRow& Recipe, int32 InjuredGuCount) const;

    UPROPERTY(BlueprintAssignable, Category = "GAS")
    FOnGASAttributeChanged OnHealthChanged;

    UPROPERTY(BlueprintAssignable, Category = "GAS")
    FOnGASAttributeChanged OnPrimevalEssenceChanged;

    UFUNCTION(BlueprintCallable, Category = "GAS")
    void BroadcastInitialGASAttributes();

    UFUNCTION(BlueprintNativeEvent, Category = "GAS")
    float GetGASIncomingDamageMultiplier() const;
    virtual float GetGASIncomingDamageMultiplier_Implementation() const;

    UFUNCTION(BlueprintPure, Category = "GAS")
    bool GetCooldownRemainingByTag(FGameplayTag CooldownTag, float& OutTimeRemaining, float& OutTotalDuration) const;

    UFUNCTION(BlueprintPure, Category = "GAS")
    float GetGASHealth() const;

    UFUNCTION(BlueprintPure, Category = "GAS")
    float GetGASMaxHealth() const;

    UFUNCTION(BlueprintPure, Category = "GAS")
    float GetGASPrimevalEssence() const;

    UFUNCTION(BlueprintPure, Category = "GAS")
    float GetGASMaxPrimevalEssence() const;

    UFUNCTION(BlueprintPure, Category = "GAS|Rank")
    float GetGASMasterRank() const;

    UFUNCTION(BlueprintPure, Category = "GAS|Rank")
    float GetRankEssenceCostMultiplier() const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="GAS|Rank")
    bool TryBreakthroughToNextRank(FText& OutMessage);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "GAS")
    void SetGASHealth(float NewValue);

    UFUNCTION(BlueprintCallable, Category = "GAS")
    float SetGASPrimevalEssence(float NewValue);

    UFUNCTION(BlueprintCallable, Category = "GAS")
    float ModifyGASPrimevalEssence(float Delta);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "GAS")
    void GrantGameplayAbility(TSubclassOf<UGameplayAbility> AbilityClass, int32 Level = 1);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Save")
    bool SaveCharacterToSlot(const FString& SlotName, int32 UserIndex = 0);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Save")
    bool LoadCharacterFromSlot(const FString& SlotName, int32 UserIndex = 0);

protected:
    virtual void BeginPlay() override;

private:
    UFUNCTION()
    void OnRep_IsDead();

    void HandleRespawn();
    void ApplyDeathStateVisuals(bool bDead);

    FTransform InitialSpawnTransform;
    FTimerHandle RespawnTimerHandle;
    FTransform LivingMeshTransform;
    FName LivingMeshProfile;
    FCollisionResponseContainer LivingMeshResponses;
    ECollisionChannel LivingMeshObjectType = ECC_Pawn;
    ECollisionEnabled::Type LivingMeshCollision = ECollisionEnabled::NoCollision;
    ECollisionEnabled::Type LivingCapsuleCollision = ECollisionEnabled::QueryAndPhysics;
    bool bDeathVisualsApplied = false;

    void ApplyRankAttributeLimits(float Rank);
    void InitializeAbilityActorInfo();
    void HandleHealthChanged(const FOnAttributeChangeData& Data);
    void HandlePrimevalEssenceChanged(const FOnAttributeChangeData& Data);

    bool bAttributeDelegatesBound = false;
    bool bRankUpdateInProgress = false;
};

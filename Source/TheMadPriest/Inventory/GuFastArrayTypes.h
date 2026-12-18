#pragma once

#include "CoreMinimal.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "GuFastArrayTypes.generated.h"

class UGuInventoryComponent;

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuWillEntryNet
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    FName SourceID;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    FName WillType;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    float Amount = 0.f;
};

struct FGuInstanceFastArray;

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuInstanceNetItem : public FFastArraySerializerItem
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    FGuid InstanceID;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    FName GuID;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    FName OwnerID = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    float CurrentDurability = 100.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    bool IsInjured = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    bool IsDraining = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    bool bInAperture = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    TArray<FGuWillEntryNet> WillEntries;

    UPROPERTY(NotReplicated, Transient)
    float LastUsedWorldTime = 0.f;

    UPROPERTY(NotReplicated, Transient)
    float DrainPublishElapsed = 0.f;

    void PostReplicatedAdd(const FGuInstanceFastArray& Serializer);
    void PostReplicatedChange(const FGuInstanceFastArray& Serializer);
    void PreReplicatedRemove(const FGuInstanceFastArray& Serializer);
};

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuInstanceFastArray : public FFastArraySerializer
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FGuInstanceNetItem> Items;

    UPROPERTY(NotReplicated, Transient)
    TObjectPtr<UGuInventoryComponent> OwningComponent = nullptr;

    bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParams);
    void PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters& Parameters);
    void QueueRefresh() const { bRefreshPending = true; }

private:
    // PreReplicatedRemove runs while the old slot is still visible to readers.
    mutable bool bRefreshPending = false;
};

template<>
struct TStructOpsTypeTraits<FGuInstanceFastArray> : TStructOpsTypeTraitsBase2<FGuInstanceFastArray>
{
    enum { WithNetDeltaSerializer = true };
};

struct FGuInventoryFastArray;

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuInventorySlotItem : public FFastArraySerializerItem
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    FName ItemID;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu|Inventory")
    int32 Quantity = 0;

    void PostReplicatedAdd(const FGuInventoryFastArray& Serializer);
    void PostReplicatedChange(const FGuInventoryFastArray& Serializer);
    void PreReplicatedRemove(const FGuInventoryFastArray& Serializer);
};

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuInventoryFastArray : public FFastArraySerializer
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FGuInventorySlotItem> Items;

    UPROPERTY(NotReplicated, Transient)
    TObjectPtr<UGuInventoryComponent> OwningComponent = nullptr;

    bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParams);
    void PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters& Parameters);
    void QueueRefresh() const { bRefreshPending = true; }

private:
    // PreReplicatedRemove runs while the old slot is still visible to readers.
    mutable bool bRefreshPending = false;
};

template<>
struct TStructOpsTypeTraits<FGuInventoryFastArray> : TStructOpsTypeTraitsBase2<FGuInventoryFastArray>
{
    enum { WithNetDeltaSerializer = true };
};

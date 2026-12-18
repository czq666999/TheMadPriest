#pragma once

#include "GameFramework/SaveGame.h"
#include "Inventory/GuFastArrayTypes.h"
#include "GuSaveGame.generated.h"

UCLASS()
class THEMADPRIEST_API UGuSaveGame : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY()
    int32 SaveVersion = 1;

    UPROPERTY()
    float SavedHealth = 0.f;

    UPROPERTY()
    float SavedPrimevalEssence = 0.f;

    UPROPERTY()
    float SavedGuMasterRank = 0.f;

    UPROPERTY()
    FTransform SavedPlayerTransform;

    UPROPERTY()
    int32 SavedApertureCapacityMax = 0;

    UPROPERTY()
    int32 SavedMaxMindSlots = 0;

    UPROPERTY()
    TArray<FGuInstanceNetItem> SavedGuInstances;

    UPROPERTY()
    TArray<FGuInventorySlotItem> SavedInventoryItems;
};

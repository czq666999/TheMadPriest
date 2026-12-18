#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GuDataTypes.generated.h"

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuDefinitionRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    int32 Rank = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    int32 ApertureCost = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float MaxDurability = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float BaseDurabilityLoss = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float InjuredThreshold = 30.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float InjuredCostMultiplier = 1.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float InjuredEffectMultiplier = 0.7f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float DrainRatePerSec = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float IdleStopDrainSeconds = 10.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gu")
    float BaseEffectValue = 24.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gu|UI")
    TSoftObjectPtr<UTexture2D> GuIcon;
};

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FKillerMoveRecipeRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    TArray<FName> RequiredGuIDs;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    int32 PeakMindSlots = 2;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    float EssenceCost = 28.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    float CooldownSeconds = 8.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    float BaseSuccessChance = 0.85f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    float InjuredPenaltyPerGu = 0.15f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    float BacklashHealthDamage = 15.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    float BacklashDurabilityLoss = 8.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KillerMove")
    float SuccessDamage = 42.0f;
};

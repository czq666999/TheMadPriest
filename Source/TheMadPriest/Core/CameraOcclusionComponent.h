#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CameraOcclusionComponent.generated.h"

class UMaterialInterface;
class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class UPrimitiveComponent;

USTRUCT()
struct FOccludedRecord
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;

    bool bHiddenFallback = false;
    bool bWasVisible = true;
    double LastOccludedTime = 0.0;
};

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class THEMADPRIEST_API UCameraOcclusionComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UCameraOcclusionComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion")
    TObjectPtr<UMaterialInterface> OcclusionFadeMaterial = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion", meta=(ClampMin="0.0"))
    float TraceRadius = 15.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion")
    bool bUseMPCShaderCutout = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion")
    TObjectPtr<UMaterialParameterCollection> OcclusionMPC = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion", meta=(ClampMin="0.0"))
    float CutoutRadius = 135.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion", meta=(ClampMin="0.0"))
    float CutoutFadeSpeed = 10.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion")
    float TargetHeightOffset = 40.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion", meta=(ClampMin="0.0"))
    float TraceEndPullback = 25.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion", meta=(ClampMin="0.0"))
    float GroundIgnoreHeightMargin = 35.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion", meta=(ClampMin="0.0"))
    float RestoreDelaySeconds = 0.15f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Occlusion")
    bool bEnableOcclusionFade = true;

    UFUNCTION(BlueprintPure, Category="Occlusion")
    int32 GetCurrentOccludedCount() const;

    UFUNCTION(BlueprintPure, Category="Occlusion")
    float GetCurrentCutoutAlpha() const { return CurrentCutoutAlpha; }

    UFUNCTION(BlueprintPure, Category="Occlusion")
    bool IsCurrentlyOccluded() const { return bCurrentlyOccluded; }

    UFUNCTION(BlueprintCallable, Category="Occlusion")
    void RestoreAllOccluded();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

private:
    UPROPERTY(Transient)
    TMap<TWeakObjectPtr<UPrimitiveComponent>, FOccludedRecord> OccludedComponents;

    TWeakObjectPtr<UMaterialParameterCollectionInstance> ActiveCutoutInstance;
    float CurrentCutoutAlpha = 0.f;
    bool bCurrentlyOccluded = false;

    void ResetCutout();
    void RestoreOccludedComponents();
    void MarkOccluded(UPrimitiveComponent& Component, double Now);
    static void RestoreComponent(UPrimitiveComponent& Component, const FOccludedRecord& Record);
};

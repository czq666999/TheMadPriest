#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "GuAssetAsyncSubsystem.generated.h"

struct FStreamableHandle;
DECLARE_DYNAMIC_DELEGATE_OneParam(FOnGuAssetLoaded, UObject*, LoadedAsset);

UCLASS()
class THEMADPRIEST_API UGuAssetAsyncSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Gu|Assets")
    bool RequestAsyncLoadObject(TSoftObjectPtr<UObject> SoftAsset, FOnGuAssetLoaded OnLoadedCallback);

    UFUNCTION(BlueprintCallable, Category="Gu|Assets")
    void GetAsyncLoadStats(int32& OutAsyncRequests, int32& OutCompletedLoads, int32& OutCacheHits) const;

    virtual void Deinitialize() override;

private:
    TMap<FGuid, TSharedPtr<FStreamableHandle>> Pending;
    int32 AsyncRequests = 0;
    int32 AsyncLoadedCount = 0;
    int32 CacheHitCount = 0;
    bool bShuttingDown = false;
};

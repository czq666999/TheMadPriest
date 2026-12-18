#include "Core/GuAssetAsyncSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"

bool UGuAssetAsyncSubsystem::RequestAsyncLoadObject(TSoftObjectPtr<UObject> SoftAsset, FOnGuAssetLoaded OnLoadedCallback)
{
    if (bShuttingDown || SoftAsset.IsNull())
    {
        return false;
    }
    if (UObject* Resident = SoftAsset.Get())
    {
        ++CacheHitCount;
        OnLoadedCallback.ExecuteIfBound(Resident);
        return true;
    }
    const FGuid ID = FGuid::NewGuid();
    const TWeakObjectPtr<UGuAssetAsyncSubsystem> WeakThis(this);
    const TWeakObjectPtr<UWorld> RequestWorld(GetWorld());
    auto Completion = FStreamableDelegate::CreateLambda([WeakThis, RequestWorld, ID, SoftAsset, OnLoadedCallback]()
    {
        auto* Self = WeakThis.Get();
        if (!Self || Self->bShuttingDown || !Self->Pending.Remove(ID))
        {
            return;
        }
        ++Self->AsyncLoadedCount;
        if (RequestWorld.IsValid() && RequestWorld.Get() == Self->GetWorld())
        {
            OnLoadedCallback.ExecuteIfBound(SoftAsset.Get());
        }
    });
    auto Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(SoftAsset.ToSoftObjectPath(), MoveTemp(Completion));
    if (!Handle)
    {
        return false;
    }
    Pending.Add(ID, MoveTemp(Handle));
    ++AsyncRequests;
    return true;
}

void UGuAssetAsyncSubsystem::GetAsyncLoadStats(int32& OutAsyncRequests, int32& OutCompletedLoads, int32& OutCacheHits) const
{
    OutAsyncRequests = AsyncRequests;
    OutCompletedLoads = AsyncLoadedCount;
    OutCacheHits = CacheHitCount;
}

void UGuAssetAsyncSubsystem::Deinitialize()
{
    bShuttingDown = true;
    for (auto& Entry : Pending)
    {
        Entry.Value->CancelHandle();
    }
    Pending.Empty();
    Super::Deinitialize();
}

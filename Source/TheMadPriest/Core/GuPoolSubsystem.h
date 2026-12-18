#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GuPoolSubsystem.generated.h"

class UProjectileMovementComponent;

/** Per-world pool. Acquire and release replicated actors on the server. */
UCLASS()
class THEMADPRIEST_API UGuPoolSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    /** Ensure at least Count idle actors of this exact class. */
    UFUNCTION(BlueprintCallable, Category = "Gu|Pool")
    void PrewarmPool(TSubclassOf<AActor> ActorClass, int32 Count);

    UFUNCTION(BlueprintCallable, Category = "Gu|Pool")
    AActor* AcquireActor(TSubclassOf<AActor> ActorClass, const FTransform& SpawnTransform,
        AActor* Owner = nullptr);

    /** Only actors acquired from this world pool can be returned. */
    UFUNCTION(BlueprintCallable, Category = "Gu|Pool")
    void ReleaseActor(AActor* ActorToRelease);

    UFUNCTION(BlueprintPure, Category = "Gu|Pool")
    void GetPoolStats(TSubclassOf<AActor> ActorClass, int32& OutIdleCount,
        int32& OutTotalSpawned, int32& OutTotalReused) const;

    virtual void Deinitialize() override;

private:
    struct FBucket
    {
        TArray<TWeakObjectPtr<AActor>> Idle;
        int32 SpawnCount = 0;
        int32 ReuseCount = 0;
    };

    struct FActorState
    {
        bool bIdle = false;
        bool bTick = false;
        bool bCollision = false;
        float LifeSpan = 0.f;
        TArray<TWeakObjectPtr<UActorComponent>, TInlineAllocator<8>> TickingComponents;
        TWeakObjectPtr<UProjectileMovementComponent> Projectile;
        TWeakObjectPtr<USceneComponent> UpdatedComponent;
        FVector LocalVelocity = FVector::ZeroVector;
    };

    TMap<TWeakObjectPtr<UClass>, FBucket> Buckets;
    TMap<TWeakObjectPtr<AActor>, FActorState> States;

    bool CanPool(UClass* ActorClass) const;
    AActor* SpawnPooled(UClass* ActorClass, const FTransform& Transform, AActor* Owner, bool bPrewarm);

    UFUNCTION()
    void OnPooledActorDestroyed(AActor* DestroyedActor);
};

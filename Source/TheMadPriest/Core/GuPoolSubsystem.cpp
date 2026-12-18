#include "Core/GuPoolSubsystem.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "TimerManager.h"

bool UGuPoolSubsystem::CanPool(UClass* ActorClass) const
{
    if (!GetWorld() || !IsValid(ActorClass) || ActorClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated))
    {
        return false;
    }
    return GetWorld()->GetNetMode() != NM_Client || !ActorClass->GetDefaultObject<AActor>()->GetIsReplicated();
}

AActor* UGuPoolSubsystem::SpawnPooled(UClass* ActorClass, const FTransform& Transform,
    AActor* Owner, bool bPrewarm)
{
    FActorSpawnParameters Params;
    Params.Owner = Owner;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.bDeferConstruction = true;
    Params.ObjectFlags |= RF_Transient;
    AActor* Actor = GetWorld()->SpawnActor<AActor>(ActorClass, Transform, Params);
    if (!IsValid(Actor))
    {
        return nullptr;
    }

    const bool bInitialCollision = Actor->GetActorEnableCollision();
    if (bPrewarm)
    {
        Actor->SetActorHiddenInGame(true);
        Actor->SetActorEnableCollision(false);
    }
    Actor->FinishSpawning(Transform);
    if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
    {
        return nullptr;
    }

    FActorState& State = States.Add(Actor);
    State.bTick = Actor->IsActorTickEnabled();
    State.bCollision = bPrewarm ? bInitialCollision : Actor->GetActorEnableCollision();
    State.LifeSpan = Actor->GetLifeSpan();
    TInlineComponentArray<UActorComponent*> Components(Actor);
    for (UActorComponent* Component : Components)
    {
        if (Component->IsComponentTickEnabled())
        {
            State.TickingComponents.Add(Component);
        }
    }
    if (auto* Projectile = Actor->FindComponentByClass<UProjectileMovementComponent>())
    {
        State.Projectile = Projectile;
        State.UpdatedComponent = Projectile->UpdatedComponent.Get();
        State.LocalVelocity = Transform.InverseTransformVectorNoScale(Projectile->Velocity);
    }
    Actor->OnDestroyed.AddDynamic(this, &UGuPoolSubsystem::OnPooledActorDestroyed);
    ++Buckets.FindOrAdd(ActorClass).SpawnCount;
    return Actor;
}

void UGuPoolSubsystem::PrewarmPool(TSubclassOf<AActor> ActorClass, int32 Count)
{
    if (Count <= 0 || !CanPool(ActorClass.Get()))
    {
        return;
    }
    int32 Idle, Spawned, Reused;
    GetPoolStats(ActorClass, Idle, Spawned, Reused);
    for (int32 Index = Idle; Index < Count; ++Index)
    {
        AActor* Actor = SpawnPooled(ActorClass.Get(), FTransform::Identity, nullptr, true);
        if (!Actor)
        {
            break;
        }
        ReleaseActor(Actor);
    }
}

AActor* UGuPoolSubsystem::AcquireActor(TSubclassOf<AActor> ActorClass,
    const FTransform& SpawnTransform, AActor* Owner)
{
    if (!CanPool(ActorClass.Get()) || SpawnTransform.ContainsNaN()
        || (Owner && (!IsValid(Owner) || Owner->GetWorld() != GetWorld())))
    {
        return nullptr;
    }

    FBucket& Bucket = Buckets.FindOrAdd(ActorClass.Get());
    while (!Bucket.Idle.IsEmpty())
    {
        AActor* Actor = Bucket.Idle.Pop(EAllowShrinking::No).Get();
        FActorState* State = Actor ? States.Find(Actor) : nullptr;
        if (!State || !State->bIdle || Actor->IsActorBeingDestroyed())
        {
            continue;
        }
        State->bIdle = false;
        ++Bucket.ReuseCount;
        // Component activation and overlap callbacks may re-enter the pool.
        const FActorState Snapshot = *State;
        Actor->SetOwner(Owner);
        Actor->SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
        Actor->SetLifeSpan(Snapshot.LifeSpan);
        Actor->SetActorHiddenInGame(false);
        Actor->SetActorTickEnabled(Snapshot.bTick);
        for (const auto& Component : Snapshot.TickingComponents)
        {
            if (Component.IsValid())
            {
                Component->SetComponentTickEnabled(true);
            }
        }
        if (UProjectileMovementComponent* Projectile = Snapshot.Projectile.Get())
        {
            Projectile->SetUpdatedComponent(Snapshot.UpdatedComponent.IsValid()
                ? Snapshot.UpdatedComponent.Get() : Actor->GetRootComponent());
            Projectile->Velocity = SpawnTransform.TransformVectorNoScale(Snapshot.LocalVelocity);
            Projectile->Activate(true);
            Projectile->UpdateComponentVelocity();
        }
        Actor->SetActorEnableCollision(Snapshot.bCollision);
        const FActorState* Current = States.Find(Actor);
        if (!IsValid(Actor) || !Current || Current->bIdle)
        {
            return nullptr;
        }
        Actor->ForceNetUpdate();
        return Actor;
    }
    return SpawnPooled(ActorClass.Get(), SpawnTransform, Owner, false);
}

void UGuPoolSubsystem::ReleaseActor(AActor* ActorToRelease)
{
    if (!IsValid(ActorToRelease) || ActorToRelease->IsActorBeingDestroyed())
    {
        return;
    }
    FActorState* State = States.Find(ActorToRelease);
    if (!State || State->bIdle)
    {
        return;
    }
    State->bIdle = true;
    const auto Projectile = State->Projectile;
    ActorToRelease->SetLifeSpan(0.f);
    GetWorld()->GetTimerManager().ClearAllTimersForObject(ActorToRelease);
    ActorToRelease->SetActorEnableCollision(false);
    ActorToRelease->SetActorHiddenInGame(true);
    ActorToRelease->SetActorTickEnabled(false);
    ActorToRelease->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    ActorToRelease->SetOwner(nullptr);
    ActorToRelease->SetInstigator(nullptr);
    if (Projectile.IsValid())
    {
        Projectile->StopMovementImmediately();
        Projectile->Deactivate();
    }
    TInlineComponentArray<UActorComponent*> Components(ActorToRelease);
    for (UActorComponent* Component : Components)
    {
        Component->SetComponentTickEnabled(false);
    }
    if (IsValid(ActorToRelease))
    {
        Buckets.FindOrAdd(ActorToRelease->GetClass()).Idle.Add(ActorToRelease);
        ActorToRelease->ForceNetUpdate();
    }
}

void UGuPoolSubsystem::GetPoolStats(TSubclassOf<AActor> ActorClass, int32& OutIdleCount,
    int32& OutTotalSpawned, int32& OutTotalReused) const
{
    OutIdleCount = OutTotalSpawned = OutTotalReused = 0;
    if (const FBucket* Bucket = Buckets.Find(ActorClass.Get()))
    {
        OutTotalSpawned = Bucket->SpawnCount;
        OutTotalReused = Bucket->ReuseCount;
        for (const auto& Actor : Bucket->Idle)
        {
            OutIdleCount += Actor.IsValid() ? 1 : 0;
        }
    }
}

void UGuPoolSubsystem::OnPooledActorDestroyed(AActor* DestroyedActor)
{
    States.Remove(DestroyedActor);
    if (FBucket* Bucket = Buckets.Find(DestroyedActor->GetClass()))
    {
        Bucket->Idle.RemoveSwap(TWeakObjectPtr<AActor>(DestroyedActor));
    }
}

void UGuPoolSubsystem::Deinitialize()
{
    for (const auto& Pair : States)
    {
        if (AActor* Actor = Pair.Key.Get())
        {
            Actor->OnDestroyed.RemoveDynamic(this, &UGuPoolSubsystem::OnPooledActorDestroyed);
        }
    }
    States.Reset();
    Buckets.Reset();
    Super::Deinitialize();
}

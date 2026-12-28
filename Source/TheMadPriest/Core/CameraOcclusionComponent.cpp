#include "Core/CameraOcclusionComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace
{
    const FName PlayerWorldPosParameter(TEXT("PlayerWorldPos"));
    const FName CameraWorldPosParameter(TEXT("CameraWorldPos"));
    const FName CutoutRadiusParameter(TEXT("CutoutRadius"));
    const FName CutoutActiveParameter(TEXT("CutoutActive"));
}

UCameraOcclusionComponent::UCameraOcclusionComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UCameraOcclusionComponent::BeginPlay()
{
    Super::BeginPlay();

    const APawn* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn || GetNetMode() == NM_DedicatedServer)
    {
        SetComponentTickEnabled(false);
    }
    else if (!Pawn->IsLocallyControlled())
    {
        // Possession can arrive after BeginPlay, so keep the tick available.
        RestoreAllOccluded();
    }
}

void UCameraOcclusionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    const APawn* Pawn = Cast<APawn>(GetOwner());
    UWorld* World = GetWorld();
    if (!bEnableOcclusionFade || !World || !Pawn || !Pawn->IsLocallyControlled()
        || GetNetMode() == NM_DedicatedServer)
    {
        RestoreAllOccluded();
        return;
    }

    FVector CameraLocation;
    const APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
    if (!PC)
    {
        RestoreAllOccluded();
        return;
    }

    if (IsValid(PC->PlayerCameraManager) && PC->PlayerCameraManager->GetViewTarget())
    {
        CameraLocation = PC->PlayerCameraManager->GetCameraLocation();
    }
    else if (const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>())
    {
        CameraLocation = Camera->GetComponentLocation();
    }
    else
    {
        RestoreAllOccluded();
        return;
    }

    UMaterialParameterCollectionInstance* CutoutInstance = bUseMPCShaderCutout && IsValid(OcclusionMPC)
        ? World->GetParameterCollectionInstance(OcclusionMPC) : nullptr;
    if (!CutoutInstance || ActiveCutoutInstance.Get() != CutoutInstance)
    {
        ResetCutout();
    }
    if (CutoutInstance && !OccludedComponents.IsEmpty())
    {
        RestoreOccludedComponents();
    }

    bCurrentlyOccluded = false;
    const double Now = World->GetTimeSeconds();
    const FVector Target = Pawn->GetActorLocation() + FVector(0, 0, TargetHeightOffset);
    const FVector ToCamera = CameraLocation - Target;
    const double Distance = ToCamera.Size();
    if (Distance > UE_SMALL_NUMBER && Distance > TraceEndPullback)
    {
        const FVector TraceEnd = Target + (ToCamera / Distance) * FMath::Max(0.f, TraceEndPullback);
        const ACharacter* Character = Cast<ACharacter>(Pawn);
        const double FeetZ = Character && Character->GetCharacterMovement()
            ? Character->GetCharacterMovement()->GetActorFeetLocation().Z
            : Pawn->GetComponentsBoundingBox().Min.Z;

        FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CameraOcclusion), false, Pawn);
        const FCollisionShape Shape = FCollisionShape::MakeSphere(FMath::Max(0.f, TraceRadius));
        TArray<FHitResult> Hits;
        UPrimitiveComponent* BlockingComponent = nullptr;

        // A multi sweep ends at its first blocker. Ignore each blocker and sweep again
        // to find props behind it, including behind pawns and ground filtered below.
        do
        {
            Hits.Reset();
            BlockingComponent = nullptr;
            World->SweepMultiByChannel(Hits, CameraLocation, TraceEnd, FQuat::Identity,
                ECC_Visibility, Shape, QueryParams);

            for (const FHitResult& Hit : Hits)
            {
                UPrimitiveComponent* Component = Hit.GetComponent();
                if (!IsValid(Component))
                {
                    continue;
                }

                if (Hit.bBlockingHit)
                {
                    BlockingComponent = Component;
                }

                const bool bGround = Hit.ImpactPoint.Z < FeetZ + GroundIgnoreHeightMargin
                    && Hit.ImpactNormal.Z > 0.75f;
                if (!bGround && !Cast<APawn>(Component->GetOwner()))
                {
                    bCurrentlyOccluded |= Hit.bBlockingHit;
                    if (CutoutInstance && bCurrentlyOccluded)
                    {
                        break;
                    }
                    if (!CutoutInstance)
                    {
                        MarkOccluded(*Component, Now);
                    }
                }
            }

            if (CutoutInstance && bCurrentlyOccluded)
            {
                break;
            }

            if (BlockingComponent)
            {
                if (const APawn* BlockingPawn = Cast<APawn>(BlockingComponent->GetOwner()))
                {
                    QueryParams.AddIgnoredActor(BlockingPawn);
                }
                else
                {
                    QueryParams.AddIgnoredComponent(BlockingComponent);
                }
            }
        }
        while (BlockingComponent);
    }

    if (CutoutInstance)
    {
        CurrentCutoutAlpha = FMath::FInterpTo(CurrentCutoutAlpha, bCurrentlyOccluded ? 1.f : 0.f,
            DeltaTime, CutoutFadeSpeed);
        CutoutInstance->SetVectorParameterValue(PlayerWorldPosParameter,
            FLinearColor(static_cast<float>(Target.X), static_cast<float>(Target.Y), static_cast<float>(Target.Z)));
        CutoutInstance->SetVectorParameterValue(CameraWorldPosParameter,
            FLinearColor(static_cast<float>(CameraLocation.X), static_cast<float>(CameraLocation.Y),
                static_cast<float>(CameraLocation.Z)));
        CutoutInstance->SetScalarParameterValue(CutoutRadiusParameter, CutoutRadius);
        CutoutInstance->SetScalarParameterValue(CutoutActiveParameter, CurrentCutoutAlpha);
        ActiveCutoutInstance = CutoutInstance;
        return;
    }

    for (auto It = OccludedComponents.CreateIterator(); It; ++It)
    {
        UPrimitiveComponent* Component = It.Key().Get();
        const FOccludedRecord& Record = It.Value();
        if (!Component)
        {
            It.RemoveCurrent();
        }
        else if (Record.LastOccludedTime != Now && Now - Record.LastOccludedTime >= RestoreDelaySeconds)
        {
            RestoreComponent(*Component, Record);
            It.RemoveCurrent();
        }
    }
}

void UCameraOcclusionComponent::MarkOccluded(UPrimitiveComponent& Component, double Now)
{
    if (FOccludedRecord* Existing = OccludedComponents.Find(&Component))
    {
        Existing->LastOccludedTime = Now;
        return;
    }

    FOccludedRecord& Record = OccludedComponents.Add(&Component);
    Record.LastOccludedTime = Now;
    const int32 NumMaterials = Component.GetNumMaterials();
    if (!IsValid(OcclusionFadeMaterial) || NumMaterials == 0)
    {
        Record.bHiddenFallback = true;
        Record.bWasVisible = Component.IsVisible();
        Component.SetVisibility(false);
        return;
    }

    Record.OriginalMaterials.Reserve(NumMaterials);
    for (int32 Index = 0; Index < NumMaterials; ++Index)
    {
        Record.OriginalMaterials.Add(Component.GetMaterial(Index));
        Component.SetMaterial(Index, OcclusionFadeMaterial);
    }
}

void UCameraOcclusionComponent::RestoreComponent(UPrimitiveComponent& Component, const FOccludedRecord& Record)
{
    if (Record.bHiddenFallback)
    {
        Component.SetVisibility(Record.bWasVisible);
        return;
    }

    for (int32 Index = 0; Index < Record.OriginalMaterials.Num(); ++Index)
    {
        Component.SetMaterial(Index, Record.OriginalMaterials[Index]);
    }
}

int32 UCameraOcclusionComponent::GetCurrentOccludedCount() const
{
    int32 Count = 0;
    for (const auto& Pair : OccludedComponents)
    {
        Count += Pair.Key.IsValid() ? 1 : 0;
    }
    return Count;
}

void UCameraOcclusionComponent::RestoreAllOccluded()
{
    bCurrentlyOccluded = false;
    ResetCutout();
    RestoreOccludedComponents();
}

void UCameraOcclusionComponent::ResetCutout()
{
    CurrentCutoutAlpha = 0.f;
    // Only clear the world instance this component actually drove. Remote pawns
    // also enter cleanup and must not reset the local player's cutout.
    if (UMaterialParameterCollectionInstance* Instance = ActiveCutoutInstance.Get())
    {
        Instance->SetScalarParameterValue(CutoutActiveParameter, 0.f);
    }
    ActiveCutoutInstance.Reset();
}

void UCameraOcclusionComponent::RestoreOccludedComponents()
{
    for (const auto& Pair : OccludedComponents)
    {
        if (UPrimitiveComponent* Component = Pair.Key.Get())
        {
            RestoreComponent(*Component, Pair.Value);
        }
    }
    OccludedComponents.Reset();
}

void UCameraOcclusionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    RestoreAllOccluded();
    Super::EndPlay(EndPlayReason);
}

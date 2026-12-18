#include "Combat/GuAOEWarningActor.h"
#include "AbilitySystemComponent.h"
#include "Character/MadPriestCharacterBase.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AGuAOEWarningActor::AGuAOEWarningActor()
{
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Boundary = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Boundary"));
    Progress = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Progress"));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ColorMaterial(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    for (UStaticMeshComponent* Disc : {Boundary.Get(), Progress.Get()})
    {
        Disc->SetupAttachment(GetRootComponent());
        Disc->SetAbsolute(false, false, true);
        Disc->SetStaticMesh(Cylinder.Object);
        Disc->SetMaterial(0, ColorMaterial.Object);
        Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Disc->SetGenerateOverlapEvents(false);
        Disc->SetCastShadow(false);
    }
    Boundary->SetRelativeLocation(FVector(0, 0, 2));
    Progress->SetRelativeLocation(FVector(0, 0, 4));
}

void AGuAOEWarningActor::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        ServerStartTime = GetServerTime();
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        if (auto* Material = Boundary->CreateDynamicMaterialInstance(0))
        {
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.015f, 0.015f));
        }
        UpdateVisuals(0.f);
    }
}

double AGuAOEWarningActor::GetServerTime() const
{
    const AGameStateBase* GameState = GetWorld()->GetGameState();
    return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void AGuAOEWarningActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (ServerStartTime < 0.0 || (!HasAuthority() && !GetWorld()->GetGameState()))
    {
        return;
    }

    const double Elapsed = GetServerTime() - ServerStartTime;
    const float Fraction = TelegraphDuration > 0.f
        ? float(FMath::Clamp(Elapsed / TelegraphDuration, 0.0, 1.0)) : 1.f;
    if (HasAuthority() && !bResolved && Fraction >= 1.f)
    {
        bResolved = true;
        ResolveDamage();
        ForceNetUpdate();
        SetLifeSpan(0.2f);
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        UpdateVisuals(bResolved ? 1.f : Fraction);
    }
}

void AGuAOEWarningActor::UpdateVisuals(float Fraction)
{
    const float DiameterScale = FMath::Max(0.f, Radius) / 50.f;
    Boundary->SetWorldScale3D(FVector(DiameterScale, DiameterScale, 0.02f));
    const float InnerScale = DiameterScale * Fraction * (bResolved ? 1.f : 0.98f);
    Progress->SetWorldScale3D(FVector(InnerScale, InnerScale, 0.02f));
    Progress->SetVisibility(InnerScale > 0.f);
    auto* Material = Cast<UMaterialInstanceDynamic>(Progress->GetMaterial(0));
    if (!Material)
    {
        Material = Progress->CreateDynamicMaterialInstance(0);
    }
    if (Material)
    {
        Material->SetVectorParameterValue(TEXT("Color"),
            bResolved ? FLinearColor(1.f, 0.45f, 0.05f) : FLinearColor(1.f, 0.08f, 0.08f));
    }
}

void AGuAOEWarningActor::ResolveDamage()
{
    if (!HasAuthority() || !DamageEffectClass || DamageAmount <= 0.f)
    {
        return;
    }

    static const FGameplayTag DamageTag = FGameplayTag::RequestGameplayTag(TEXT("Data.Damage"));
    const double RadiusSquared = FMath::Square(double(FMath::Max(0.f, Radius)));
    AActor* Source = GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner();
    for (TActorIterator<AMadPriestCharacterBase> It(GetWorld()); It; ++It)
    {
        if (It->IsGASDead() || FVector::DistSquaredXY(GetActorLocation(), It->GetActorLocation()) > RadiusSquared)
        {
            continue;
        }

        if (UAbilitySystemComponent* ASC = It->GetAbilitySystemComponent())
        {
            FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
            Context.AddInstigator(Source, this);
            FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(DamageEffectClass, 1.f, Context);
            if (Spec.IsValid())
            {
                Spec.Data->SetSetByCallerMagnitude(DamageTag, DamageAmount);
                ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data);
            }
        }
    }
}

void AGuAOEWarningActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AGuAOEWarningActor, Radius);
    DOREPLIFETIME(AGuAOEWarningActor, TelegraphDuration);
    DOREPLIFETIME(AGuAOEWarningActor, DamageAmount);
    DOREPLIFETIME(AGuAOEWarningActor, DamageEffectClass);
    DOREPLIFETIME(AGuAOEWarningActor, ServerStartTime);
    DOREPLIFETIME(AGuAOEWarningActor, bResolved);
}

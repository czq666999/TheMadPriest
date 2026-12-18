#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GuAOEWarningActor.generated.h"

class UGameplayEffect;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class THEMADPRIEST_API AGuAOEWarningActor : public AActor
{
    GENERATED_BODY()

public:
    AGuAOEWarningActor();
    void Tick(float DeltaSeconds) override;
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "AOE", meta = (ExposeOnSpawn = "true", ClampMin = "0"))
    float Radius = 260.f;

    UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "AOE", meta = (ExposeOnSpawn = "true", ClampMin = "0"))
    float TelegraphDuration = 1.2f;

    UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "AOE", meta = (ExposeOnSpawn = "true", ClampMin = "0"))
    float DamageAmount = 35.f;

    UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "AOE", meta = (ExposeOnSpawn = "true"))
    TSubclassOf<UGameplayEffect> DamageEffectClass;

protected:
    void BeginPlay() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AOE")
    TObjectPtr<UStaticMeshComponent> Boundary;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AOE")
    TObjectPtr<UStaticMeshComponent> Progress;

private:
    UPROPERTY(Replicated)
    double ServerStartTime = -1.0;

    UPROPERTY(Replicated)
    bool bResolved = false;

    double GetServerTime() const;
    void ResolveDamage();
    void UpdateVisuals(float Fraction);
};

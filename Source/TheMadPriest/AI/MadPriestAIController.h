#pragma once
#include "CoreMinimal.h"
#include "AIController.h"
#include "MadPriestAIController.generated.h"

class UBehaviorTree;

UCLASS()
class THEMADPRIEST_API AMadPriestAIController : public AAIController
{
    GENERATED_BODY()

public:
    static const FName TargetActorKey;
    static const FName DistanceToTargetKey;
    static const FName HomeLocationKey;
    static const FName CanUseAOEKey;

protected:
    UPROPERTY(EditDefaultsOnly, Category = "AI")
    TObjectPtr<UBehaviorTree> DefaultBehaviorTree;

    void OnPossess(APawn* InPawn) override;
};

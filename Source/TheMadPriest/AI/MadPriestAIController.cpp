#include "AI/MadPriestAIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"

const FName AMadPriestAIController::TargetActorKey(TEXT("TargetActor"));
const FName AMadPriestAIController::DistanceToTargetKey(TEXT("DistanceToTarget"));
const FName AMadPriestAIController::HomeLocationKey(TEXT("HomeLocation"));
const FName AMadPriestAIController::CanUseAOEKey(TEXT("bCanUseAOE"));

void AMadPriestAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    if (!HasAuthority() || !InPawn || !DefaultBehaviorTree || !DefaultBehaviorTree->BlackboardAsset)
    {
        return;
    }

    // Seed the Blackboard before the tree can evaluate its first branch.
    UBlackboardComponent* BlackboardComponent = nullptr;
    if (UseBlackboard(DefaultBehaviorTree->BlackboardAsset, BlackboardComponent))
    {
        BlackboardComponent->SetValueAsVector(HomeLocationKey, InPawn->GetActorLocation());
        RunBehaviorTree(DefaultBehaviorTree);
    }
}

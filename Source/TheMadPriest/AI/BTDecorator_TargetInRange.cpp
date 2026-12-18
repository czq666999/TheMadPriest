#include "AI/BTDecorator_TargetInRange.h"
#include "AI/MadPriestAIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTDecorator_TargetInRange::UBTDecorator_TargetInRange()
{
    NodeName = TEXT("Target In Range");
    DistanceKey.AddFloatFilter(this, GET_MEMBER_NAME_CHECKED(UBTDecorator_TargetInRange, DistanceKey));
    DistanceKey.SelectedKeyName = AMadPriestAIController::DistanceToTargetKey;
}

void UBTDecorator_TargetInRange::InitializeFromAsset(UBehaviorTree& Asset)
{
    Super::InitializeFromAsset(Asset);
    if (Asset.BlackboardAsset)
    {
        DistanceKey.ResolveSelectedKey(*Asset.BlackboardAsset);
    }
}

bool UBTDecorator_TargetInRange::CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory) const
{
    const UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
    return Blackboard && DistanceKey.IsSet()
        && IsValid(Blackboard->GetValueAsObject(AMadPriestAIController::TargetActorKey))
        && Blackboard->GetValueAsFloat(DistanceKey.SelectedKeyName) <= RangeThreshold;
}

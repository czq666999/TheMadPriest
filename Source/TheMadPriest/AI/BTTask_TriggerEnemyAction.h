#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_TriggerEnemyAction.generated.h"

UCLASS()
class THEMADPRIEST_API UBTTask_TriggerEnemyAction : public UBTTaskNode
{
    GENERATED_BODY()

public:
    UBTTask_TriggerEnemyAction();

protected:
    UPROPERTY(EditAnywhere, Category = "AI")
    FName ActionName = TEXT("MeleeAttack");

    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};

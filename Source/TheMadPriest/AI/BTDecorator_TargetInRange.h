#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"
#include "BTDecorator_TargetInRange.generated.h"

UCLASS()
class THEMADPRIEST_API UBTDecorator_TargetInRange : public UBTDecorator
{
    GENERATED_BODY()

public:
    UBTDecorator_TargetInRange();
    void InitializeFromAsset(UBehaviorTree& Asset) override;

protected:
    UPROPERTY(EditAnywhere, Category = "AI", meta = (ClampMin = "0"))
    float RangeThreshold = 200.f;

    UPROPERTY(EditAnywhere, Category = "Blackboard")
    FBlackboardKeySelector DistanceKey;

    bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};

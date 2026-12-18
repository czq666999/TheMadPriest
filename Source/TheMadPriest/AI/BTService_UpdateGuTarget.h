#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_UpdateGuTarget.generated.h"

UCLASS()
class THEMADPRIEST_API UBTService_UpdateGuTarget : public UBTService
{
    GENERATED_BODY()

public:
    UBTService_UpdateGuTarget();

protected:
    UPROPERTY(EditAnywhere, Category = "AI", meta = (ClampMin = "0"))
    float DetectRadius = 1500.f;

    void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};

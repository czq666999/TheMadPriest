#include "AI/BTService_UpdateGuTarget.h"
#include "AI/MadPriestAIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Character/MadPriestCharacterBase.h"
#include "EngineUtils.h"

UBTService_UpdateGuTarget::UBTService_UpdateGuTarget()
{
    NodeName = TEXT("Update Gu Target");
    Interval = 0.25f;
    RandomDeviation = 0.f;
    bNotifyTick = true;
    bCallTickOnSearchStart = true;
}

void UBTService_UpdateGuTarget::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory,
    float DeltaSeconds)
{
    Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
    const AAIController* Controller = OwnerComp.GetAIOwner();
    const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
    UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
    if (!Pawn || !Pawn->HasAuthority() || !Blackboard)
    {
        return;
    }

    AMadPriestCharacterBase* Nearest = nullptr;
    double BestSquared = FMath::Square(double(DetectRadius));
    for (TActorIterator<AMadPriestCharacterBase> It(Pawn->GetWorld()); It; ++It)
    {
        if (*It == Pawn || It->IsGASDead())
        {
            continue;
        }
        const double DistanceSquared = FVector::DistSquared(Pawn->GetActorLocation(), It->GetActorLocation());
        if (DistanceSquared <= BestSquared)
        {
            Nearest = *It;
            BestSquared = DistanceSquared;
        }
    }

    Blackboard->SetValueAsFloat(AMadPriestAIController::DistanceToTargetKey,
        Nearest ? float(FMath::Sqrt(BestSquared)) : MAX_flt);
    Blackboard->SetValueAsObject(AMadPriestAIController::TargetActorKey, Nearest);
}

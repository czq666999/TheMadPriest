#include "AI/BTTask_TriggerEnemyAction.h"
#include "AI/MadPriestAIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Character/MadPriestCharacterBase.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

UBTTask_TriggerEnemyAction::UBTTask_TriggerEnemyAction()
{
    NodeName = TEXT("Trigger Enemy Action");
}

EBTNodeResult::Type UBTTask_TriggerEnemyAction::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    const AAIController* Controller = OwnerComp.GetAIOwner();
    APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
    const UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
    if (!Pawn || !Pawn->HasAuthority() || !Blackboard || ActionName.IsNone())
    {
        return EBTNodeResult::Failed;
    }

    const auto* Target = Cast<AMadPriestCharacterBase>(
        Blackboard->GetValueAsObject(AMadPriestAIController::TargetActorKey));
    UFunction* Hook = Pawn->FindFunction(TEXT("ExecuteAIAction"));
    if (!IsValid(Target) || Target->IsGASDead() || !Hook || Hook->NumParms != 1
        || Hook->HasAnyFunctionFlags(FUNC_Net))
    {
        return EBTNodeResult::Failed;
    }

    const FNameProperty* Parameter = FindFProperty<FNameProperty>(Hook, TEXT("ActionName"));
    if (!Parameter || !Parameter->HasAnyPropertyFlags(CPF_Parm)
        || Parameter->HasAnyPropertyFlags(CPF_OutParm | CPF_ReferenceParm | CPF_ReturnParm))
    {
        return EBTNodeResult::Failed;
    }

    FStructOnScope Arguments(Hook);
    Parameter->SetPropertyValue_InContainer(Arguments.GetStructMemory(), ActionName);
    Pawn->ProcessEvent(Hook, Arguments.GetStructMemory());
    return EBTNodeResult::Succeeded;
}

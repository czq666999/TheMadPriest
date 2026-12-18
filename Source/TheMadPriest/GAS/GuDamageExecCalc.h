#pragma once

#include "GameplayEffectExecutionCalculation.h"
#include "GuDamageExecCalc.generated.h"

UCLASS()
class THEMADPRIEST_API UGuDamageExecCalc : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()

public:
    UGuDamageExecCalc();

    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
        FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};

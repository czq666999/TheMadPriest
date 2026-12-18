#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GuAbilitySystemComponent.generated.h"

UCLASS()
class THEMADPRIEST_API UGuAbilitySystemComponent : public UAbilitySystemComponent
{
    GENERATED_BODY()

public:
    virtual bool AreAbilityTagsBlocked(const FGameplayTagContainer& Tags) const override;
};

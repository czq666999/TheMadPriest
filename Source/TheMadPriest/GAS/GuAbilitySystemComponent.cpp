#include "GAS/GuAbilitySystemComponent.h"
#include "Character/MadPriestCharacterBase.h"

bool UGuAbilitySystemComponent::AreAbilityTagsBlocked(const FGameplayTagContainer& Tags) const
{
    // 服务器 RPC 同样经过 GAS 激活检查，不依赖本地输入或每个技能单独配置标签。
    const AMadPriestCharacterBase* Character = Cast<AMadPriestCharacterBase>(GetAvatarActor());
    return (Character && Character->IsGASDead()) || Super::AreAbilityTagsBlocked(Tags);
}

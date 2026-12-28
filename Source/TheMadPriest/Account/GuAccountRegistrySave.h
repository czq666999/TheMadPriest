#pragma once

#include "Account/GuAccountTypes.h"
#include "GameFramework/SaveGame.h"
#include "GuAccountRegistrySave.generated.h"

UCLASS()
class THEMADPRIEST_API UGuAccountRegistrySave : public USaveGame
{
    GENERATED_BODY()

public:
    static const FString SlotName;
    static constexpr int32 CurrentSchemaVersion = 1;

    UPROPERTY(SaveGame)
    int32 SchemaVersion = CurrentSchemaVersion;

    UPROPERTY(SaveGame)
    TMap<FString, FGuAccountRecord> Accounts;
};

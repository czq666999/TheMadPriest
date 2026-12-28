#pragma once

#include "CoreMinimal.h"
#include "GuAccountTypes.generated.h"

UENUM(BlueprintType)
enum class EGuAuthResult : uint8
{
    Success,
    AccountNotFound,
    WrongPassword,
    AccountAlreadyExists,
    InvalidAccountFormat,
    InvalidPasswordFormat,
    PasswordMismatch,
    AlreadyOnline,
    ServerError
};

UENUM(BlueprintType)
enum class EGuWorldMode : uint8
{
    Solo,
    CoopHost,
    CoopClient,
    MultiplayerPublic
};

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuAccountRecord
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    FString AccountID;

    UPROPERTY()
    FGuid Salt;

    UPROPERTY()
    FString PasswordHash;

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    FString SaveSlotName;

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    FString CreatedAtIso;

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    FString LastLoginIso;
};

USTRUCT(BlueprintType)
struct THEMADPRIEST_API FGuAuthResponse
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    EGuAuthResult Result = EGuAuthResult::ServerError;

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    FString Message;

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    FString NormalizedAccountID;

    UPROPERTY(BlueprintReadOnly, Category="Gu|Account")
    FString SaveSlotName;
};

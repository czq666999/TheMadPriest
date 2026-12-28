#pragma once

#include "GameFramework/GameModeBase.h"
#include "MadPriestGameModeBase.generated.h"

class AMadPriestCharacterBase;

UCLASS()
class THEMADPRIEST_API AMadPriestGameModeBase : public AGameModeBase
{
    GENERATED_BODY()

public:
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
        FString& ErrorMessage) override;
    virtual APlayerController* Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal,
        const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Account")
    void SaveAllOnlinePlayers();

    UFUNCTION(BlueprintCallable, Category="Gu|Account")
    FString GetAccountForController(AController* Controller) const;

    bool SavePlayerForTravel(APlayerController* Controller);

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    TMap<TWeakObjectPtr<AController>, FString> ControllerAccountMap;
    TSet<FString> OnlineNormalizedAccounts;
    TSet<TWeakObjectPtr<AController>> InitializedControllers;
    TSet<TWeakObjectPtr<AController>> SaveBlockedControllers;
    TMap<TWeakObjectPtr<AController>, TWeakObjectPtr<AMadPriestCharacterBase>> ControlledCharacters;

    // Login scopes this to an authenticated remote connection or the host's local session.
    FString JoiningAccountID;

    FString ValidateRemoteOptions(const FString& Options, FString& OutAccountID) const;
    void InitializeCharacterSave(AController* Controller);
    bool SaveBoundCharacter(AController* Controller, AMadPriestCharacterBase* Character);
    void OnPawnChanged(APawn* NewPawn, TWeakObjectPtr<AController> Controller);
};

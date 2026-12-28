#pragma once

#include "Account/GuAccountTypes.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GuAccountSubsystem.generated.h"

class UGuAccountRegistrySave;
class UNetDriver;

UCLASS()
class THEMADPRIEST_API UGuAccountSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    UFUNCTION(BlueprintCallable, Category="Gu|Account")
    FGuAuthResponse RegisterAccount(const FString& RawAccountID, const FString& Password, const FString& ConfirmPassword);

    UFUNCTION(BlueprintCallable, Category="Gu|Account")
    FGuAuthResponse LoginAccount(const FString& RawAccountID, const FString& Password);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gu|Account")
    FGuAuthResponse AuthenticateForServer(const FString& RawAccountID, const FString& Password) const;

    UFUNCTION(BlueprintCallable, Category="Gu|Account")
    void LogoutLocalSession();

    UFUNCTION(BlueprintPure, Category="Gu|Account")
    bool IsLoggedIn() const { return bIsLoggedIn; }

    UFUNCTION(BlueprintPure, Category="Gu|Account")
    FString GetCurrentAccountID() const { return CurrentAccountID; }

    UFUNCTION(BlueprintPure, Category="Gu|Account")
    FString GetCurrentSaveSlotName() const { return CurrentSaveSlotName; }

    UFUNCTION(BlueprintPure, Category="Gu|Account")
    bool HasCharacterSaveForCurrentAccount() const;

    UFUNCTION(BlueprintPure, Category="Gu|Account")
    EGuWorldMode GetCurrentWorldMode() const { return CurrentWorldMode; }

    UFUNCTION(BlueprintPure, Category="Gu|Account")
    FString GetLastNetworkErrorMessage() const { return LastNetworkErrorMessage; }

    UFUNCTION(BlueprintCallable, Category="Gu|Account")
    void SetLastNetworkErrorMessage(const FString& Msg) { LastNetworkErrorMessage = Msg; }

    UFUNCTION(BlueprintCallable, Category="Gu|World")
    void EnterSoloWorld(FName MapName);

    UFUNCTION(BlueprintCallable, Category="Gu|World")
    void OpenMyWorldForFriends(FName MapName);

    UFUNCTION(BlueprintCallable, Category="Gu|World")
    void JoinRemoteWorld(const FString& ServerAddress, EGuWorldMode TargetMode);

    UFUNCTION(BlueprintCallable, Category="Gu|World")
    void ReturnToSoloWorld(FName MapName);

    static bool NormalizeAccountID(const FString& RawAccountID, FString& OutNormalizedID);
    static FString MakeSaveSlotName(const FString& NormalizedAccountID);

private:
    UPROPERTY(Transient)
    TObjectPtr<UGuAccountRegistrySave> Registry;

    bool bIsLoggedIn = false;
    FString CurrentAccountID;
    FString CurrentPasswordSession;
    FString CurrentSaveSlotName;
    FString LastNetworkErrorMessage;
    EGuWorldMode CurrentWorldMode = EGuWorldMode::Solo;

    FGuAuthResponse CheckCredentials(const FString& RawAccountID, const FString& Password) const;
    bool SaveRegistry() const;
    bool PrepareTravel();
    void OpenLocalWorld(FName MapName, EGuWorldMode Mode);
    void HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
    void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
};

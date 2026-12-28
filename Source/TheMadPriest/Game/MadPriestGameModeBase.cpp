#include "Game/MadPriestGameModeBase.h"

#include "Account/GuAccountSubsystem.h"
#include "Character/MadPriestCharacterBase.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Base64.h"

namespace
{
    const TCHAR* AlreadyOnlineMessage = TEXT("该账号已在线，请勿重复登录");

    FString WithoutPasswordOptions(FString Options)
    {
        FString Result;
        FString Option;
        while (UGameplayStatics::GrabOption(Options, Option))
        {
            FString Key;
            FString Value;
            UGameplayStatics::GetKeyValue(Option, Key, Value);
            if (!Key.Equals(TEXT("Pass"), ESearchCase::IgnoreCase)
                && !Key.Equals(TEXT("GuPassEncoding"), ESearchCase::IgnoreCase))
            {
                Result += TEXT("?") + Option;
            }
        }
        return Result;
    }
}

FString AMadPriestGameModeBase::ValidateRemoteOptions(const FString& Options, FString& OutAccountID) const
{
    OutAccountID.Reset();
    const FString Account = UGameplayStatics::ParseOption(Options, TEXT("Account"));
    const FString Pass = UGameplayStatics::ParseOption(Options, TEXT("Pass"));
    const FString Encoding = UGameplayStatics::ParseOption(Options, TEXT("GuPassEncoding"));
    if (Account.IsEmpty() && Pass.IsEmpty() && Encoding.IsEmpty())
    {
        return {}; // Legacy anonymous sessions receive no account or save slot.
    }
    if (Account.IsEmpty() || Pass.IsEmpty())
    {
        return TEXT("请提供账号和密码");
    }

    FString Password;
    if (Encoding.IsEmpty())
    {
        Password = Pass;
    }
    else if (Encoding != TEXT("Base64Url") || !FBase64::Decode(Pass, Password, EBase64Mode::UrlSafe))
    {
        return TEXT("登录凭证格式错误");
    }

    const UGameInstance* Instance = GetGameInstance();
    const auto* Accounts = Instance ? Instance->GetSubsystem<UGuAccountSubsystem>() : nullptr;
    if (!Accounts)
    {
        return TEXT("服务器账号服务不可用");
    }
    const FGuAuthResponse Auth = Accounts->AuthenticateForServer(Account, Password);
    if (Auth.Result == EGuAuthResult::WrongPassword)
    {
        return TEXT("密码错误");
    }
    if (Auth.Result != EGuAuthResult::Success)
    {
        return Auth.Message;
    }
    if (OnlineNormalizedAccounts.Contains(Auth.NormalizedAccountID))
    {
        return AlreadyOnlineMessage;
    }
    OutAccountID = Auth.NormalizedAccountID;
    return {};
}

void AMadPriestGameModeBase::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
    FString& ErrorMessage)
{
    FString AccountID;
    ErrorMessage = ValidateRemoteOptions(Options, AccountID);
    if (!ErrorMessage.IsEmpty())
    {
        FGameModeEvents::OnGameModePreLoginEvent().Broadcast(this, UniqueId, ErrorMessage);
        return;
    }
    Super::PreLogin(WithoutPasswordOptions(Options), Address, UniqueId, ErrorMessage);
}

APlayerController* AMadPriestGameModeBase::Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal,
    const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    FString AccountID;
    if (Cast<ULocalPlayer>(NewPlayer))
    {
        const auto* Accounts = GetGameInstance()->GetSubsystem<UGuAccountSubsystem>();
        if (Accounts && Accounts->IsLoggedIn())
        {
            UGuAccountSubsystem::NormalizeAccountID(Accounts->GetCurrentAccountID(), AccountID);
        }

        const FString Requested = UGameplayStatics::ParseOption(Options, TEXT("Account"));
        FString NormalizedRequested;
        if (!Requested.IsEmpty() && (!UGuAccountSubsystem::NormalizeAccountID(Requested, NormalizedRequested)
            || AccountID != NormalizedRequested))
        {
            ErrorMessage = TEXT("本机账号与登录会话不匹配");
            return nullptr;
        }
    }
    else
    {
        // Repeat the check at join time in case another connection claimed the ID after PreLogin.
        ErrorMessage = ValidateRemoteOptions(Options, AccountID);
        if (!ErrorMessage.IsEmpty())
        {
            return nullptr;
        }
    }

    TGuardValue<FString> JoinScope(JoiningAccountID, AccountID);
    return Super::Login(NewPlayer, InRemoteRole, Portal, WithoutPasswordOptions(Options), UniqueId, ErrorMessage);
}

FString AMadPriestGameModeBase::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
    const FString& Options, const FString& Portal)
{
    if (!JoiningAccountID.IsEmpty() && OnlineNormalizedAccounts.Contains(JoiningAccountID))
    {
        return AlreadyOnlineMessage;
    }
    const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
    if (Error.IsEmpty() && NewPlayerController && !JoiningAccountID.IsEmpty())
    {
        ControllerAccountMap.Add(NewPlayerController, JoiningAccountID);
        OnlineNormalizedAccounts.Add(JoiningAccountID);
        const TWeakObjectPtr<AController> ControllerKey(NewPlayerController);
        NewPlayerController->GetOnNewPawnNotifier().AddUObject(this, &AMadPriestGameModeBase::OnPawnChanged, ControllerKey);
    }
    return Error;
}

void AMadPriestGameModeBase::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    InitializeCharacterSave(NewPlayer);
}

void AMadPriestGameModeBase::RestartPlayer(AController* NewPlayer)
{
    Super::RestartPlayer(NewPlayer);
    InitializeCharacterSave(NewPlayer);
}

void AMadPriestGameModeBase::InitializeCharacterSave(AController* Controller)
{
    const FString* ID = ControllerAccountMap.Find(Controller);
    auto* Character = Controller ? Cast<AMadPriestCharacterBase>(Controller->GetPawn()) : nullptr;
    if (!ID || !IsValid(Character) || !Character->HasAuthority() || InitializedControllers.Contains(Controller))
    {
        return;
    }

    InitializedControllers.Add(Controller);
    ControlledCharacters.Add(Controller, Character);
    Character->SetPlayerDisplayName(*ID);
    const FString Slot = UGuAccountSubsystem::MakeSaveSlotName(*ID);
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
    {
        if (!Character->LoadCharacterFromSlot(Slot))
        {
            SaveBlockedControllers.Add(Controller); // Never replace an unreadable save with default state.
            UE_LOG(LogTemp, Warning, TEXT("Could not load account character save; automatic overwrites disabled."));
        }
    }
    else
    {
        SaveBoundCharacter(Controller, Character);
    }
}

FString AMadPriestGameModeBase::GetAccountForController(AController* Controller) const
{
    return ControllerAccountMap.FindRef(Controller);
}

bool AMadPriestGameModeBase::SaveBoundCharacter(AController* Controller, AMadPriestCharacterBase* Character)
{
    const FString* ID = ControllerAccountMap.Find(Controller);
    if (!ID || SaveBlockedControllers.Contains(Controller) || !IsValid(Character) || !Character->HasAuthority())
    {
        return false;
    }
    if (!Character->SaveCharacterToSlot(UGuAccountSubsystem::MakeSaveSlotName(*ID)))
    {
        UE_LOG(LogTemp, Warning, TEXT("Could not write account character save."));
        return false;
    }
    return true;
}

void AMadPriestGameModeBase::OnPawnChanged(APawn* NewPawn, TWeakObjectPtr<AController> Controller)
{
    AController* OwnerController = Controller.Get();
    if (!OwnerController)
    {
        return;
    }
    auto* Previous = ControlledCharacters.FindRef(Controller).Get();
    auto* Current = Cast<AMadPriestCharacterBase>(NewPawn);
    if (Previous && Previous != Current)
    {
        // Some disconnect paths lose possession before GameMode::Logout.
        SaveBoundCharacter(OwnerController, Previous);
    }
    if (Current)
    {
        ControlledCharacters.Add(Controller, Current);
    }
    else
    {
        ControlledCharacters.Remove(Controller);
    }
}

bool AMadPriestGameModeBase::SavePlayerForTravel(APlayerController* Controller)
{
    auto* Character = Controller ? Cast<AMadPriestCharacterBase>(Controller->GetPawn()) : nullptr;
    if (!Character)
    {
        return false;
    }
    if (ControllerAccountMap.Contains(Controller))
    {
        return SaveBoundCharacter(Controller, Character);
    }
    const auto* Accounts = GetGameInstance()->GetSubsystem<UGuAccountSubsystem>();
    return Controller->IsLocalController() && Accounts && Accounts->IsLoggedIn()
        && (Accounts->HasCharacterSaveForCurrentAccount()
            || Character->SaveCharacterToSlot(Accounts->GetCurrentSaveSlotName()));
}

void AMadPriestGameModeBase::SaveAllOnlinePlayers()
{
    for (const auto& Pair : ControllerAccountMap)
    {
        AController* Controller = Pair.Key.Get();
        if (Controller)
        {
            SaveBoundCharacter(Controller, Cast<AMadPriestCharacterBase>(Controller->GetPawn()));
        }
    }
}

void AMadPriestGameModeBase::Logout(AController* Exiting)
{
    if (const FString* ID = ControllerAccountMap.Find(Exiting))
    {
        if (Exiting)
        {
            SaveBoundCharacter(Exiting, Cast<AMadPriestCharacterBase>(Exiting->GetPawn()));
            Exiting->GetOnNewPawnNotifier().RemoveAll(this);
        }
        OnlineNormalizedAccounts.Remove(*ID);
        ControllerAccountMap.Remove(Exiting);
        InitializedControllers.Remove(Exiting);
        SaveBlockedControllers.Remove(Exiting);
        ControlledCharacters.Remove(Exiting);
    }
    Super::Logout(Exiting);
}

void AMadPriestGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    SaveAllOnlinePlayers();
    for (const auto& Pair : ControllerAccountMap)
    {
        if (AController* Controller = Pair.Key.Get())
        {
            Controller->GetOnNewPawnNotifier().RemoveAll(this);
        }
    }
    ControlledCharacters.Reset();
    InitializedControllers.Reset();
    SaveBlockedControllers.Reset();
    ControllerAccountMap.Reset();
    OnlineNormalizedAccounts.Reset();
    Super::EndPlay(EndPlayReason);
}

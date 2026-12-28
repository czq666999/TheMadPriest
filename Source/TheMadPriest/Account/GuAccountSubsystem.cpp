#include "Account/GuAccountSubsystem.h"

#include "Account/GuAccountRegistrySave.h"
#include "Character/MadPriestCharacterBase.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Game/MadPriestGameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Base64.h"
#include "Misc/SecureHash.h"

namespace
{
    FGuAuthResponse AuthResponse(EGuAuthResult Result, const TCHAR* Message, const FString& ID = {},
        const FString& Slot = {})
    {
        return FGuAuthResponse{Result, Message, ID, Slot};
    }

    FGuAuthResponse CheckFormat(const FString& RawAccountID, const FString& Password)
    {
        FString NormalizedID;
        if (!UGuAccountSubsystem::NormalizeAccountID(RawAccountID, NormalizedID))
        {
            return AuthResponse(EGuAuthResult::InvalidAccountFormat, TEXT("账号须为 3～16 位英文字母、数字或下划线"));
        }
        if (Password.Len() < 4)
        {
            return AuthResponse(EGuAuthResult::InvalidPasswordFormat, TEXT("密码至少需要 4 位"));
        }
        return AuthResponse(EGuAuthResult::Success, TEXT(""), NormalizedID);
    }

    FString HashPassword(const FGuid& Salt, const FString& Password)
    {
        const FString SaltedPassword = Salt.ToString(EGuidFormats::Digits) + TEXT(":") + Password;
        const FTCHARToUTF8 Bytes(*SaltedPassword, SaltedPassword.Len());
        uint8 Digest[FSHA1::DigestSize];
        FSHA1::HashBuffer(Bytes.Get(), Bytes.Length(), Digest);
        return BytesToHex(Digest, UE_ARRAY_COUNT(Digest));
    }

    bool IsServerAddress(const FString& Address)
    {
        if (Address.IsEmpty())
        {
            return false;
        }
        for (TCHAR Ch : Address)
        {
            if (!((Ch >= TEXT('a') && Ch <= TEXT('z')) || (Ch >= TEXT('A') && Ch <= TEXT('Z'))
                || (Ch >= TEXT('0') && Ch <= TEXT('9')) || Ch == TEXT('.') || Ch == TEXT('-')
                || Ch == TEXT(':') || Ch == TEXT('[') || Ch == TEXT(']')))
            {
                return false;
            }
        }
        const FURL URL(nullptr, *Address, TRAVEL_Absolute);
        return URL.Valid && !URL.Host.IsEmpty() && URL.Port > 0 && URL.Port <= 65535;
    }
}

void UGuAccountSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (UGameplayStatics::DoesSaveGameExist(UGuAccountRegistrySave::SlotName, 0))
    {
        Registry = Cast<UGuAccountRegistrySave>(UGameplayStatics::LoadGameFromSlot(UGuAccountRegistrySave::SlotName, 0));
        if (!Registry || Registry->SchemaVersion != UGuAccountRegistrySave::CurrentSchemaVersion)
        {
            Registry = nullptr; // Preserve an unreadable or newer registry on disk.
        }
    }
    else
    {
        Registry = NewObject<UGuAccountRegistrySave>(this);
    }

    if (GEngine)
    {
        GEngine->OnNetworkFailure().AddUObject(this, &UGuAccountSubsystem::HandleNetworkFailure);
        GEngine->OnTravelFailure().AddUObject(this, &UGuAccountSubsystem::HandleTravelFailure);
    }
}

void UGuAccountSubsystem::Deinitialize()
{
    if (GEngine)
    {
        GEngine->OnNetworkFailure().RemoveAll(this);
        GEngine->OnTravelFailure().RemoveAll(this);
    }
    LogoutLocalSession();
    Super::Deinitialize();
}

bool UGuAccountSubsystem::NormalizeAccountID(const FString& RawAccountID, FString& OutNormalizedID)
{
    OutNormalizedID.Reset();
    const FString Trimmed = RawAccountID.TrimStartAndEnd();
    if (Trimmed.Len() < 3 || Trimmed.Len() > 16)
    {
        return false;
    }
    for (TCHAR Ch : Trimmed)
    {
        if (!((Ch >= TEXT('a') && Ch <= TEXT('z')) || (Ch >= TEXT('A') && Ch <= TEXT('Z'))
            || (Ch >= TEXT('0') && Ch <= TEXT('9')) || Ch == TEXT('_')))
        {
            return false;
        }
    }
    OutNormalizedID = Trimmed.ToLower();
    return true;
}

FString UGuAccountSubsystem::MakeSaveSlotName(const FString& NormalizedAccountID)
{
    return TEXT("Account_") + NormalizedAccountID;
}

bool UGuAccountSubsystem::SaveRegistry() const
{
    return Registry && UGameplayStatics::SaveGameToSlot(Registry, UGuAccountRegistrySave::SlotName, 0);
}

FGuAuthResponse UGuAccountSubsystem::RegisterAccount(const FString& RawAccountID, const FString& Password,
    const FString& ConfirmPassword)
{
    FGuAuthResponse Response = CheckFormat(RawAccountID, Password);
    if (Response.Result != EGuAuthResult::Success)
    {
        return Response;
    }
    if (Password != ConfirmPassword)
    {
        return AuthResponse(EGuAuthResult::PasswordMismatch, TEXT("两次输入的密码不一致"));
    }
    if (!Registry)
    {
        return AuthResponse(EGuAuthResult::ServerError, TEXT("账号表无法读取"));
    }

    const FString& ID = Response.NormalizedAccountID;
    if (Registry->Accounts.Contains(ID))
    {
        return AuthResponse(EGuAuthResult::AccountAlreadyExists, TEXT("该账号已被注册，请直接登录"));
    }

    FGuAccountRecord Record;
    Record.AccountID = RawAccountID;
    Record.Salt = FGuid::NewGuid();
    Record.PasswordHash = HashPassword(Record.Salt, Password);
    Record.CreatedAtIso = FDateTime::UtcNow().ToIso8601();
    Record.SaveSlotName = MakeSaveSlotName(ID);
    Response.SaveSlotName = Record.SaveSlotName;
    Registry->Accounts.Add(ID, MoveTemp(Record));
    if (!SaveRegistry())
    {
        Registry->Accounts.Remove(ID);
        return AuthResponse(EGuAuthResult::ServerError, TEXT("账号注册保存失败"));
    }
    Response.Message = TEXT("注册成功，请登录");
    return Response;
}

FGuAuthResponse UGuAccountSubsystem::CheckCredentials(const FString& RawAccountID, const FString& Password) const
{
    FGuAuthResponse Response = CheckFormat(RawAccountID, Password);
    if (Response.Result != EGuAuthResult::Success)
    {
        return Response;
    }
    if (!Registry)
    {
        return AuthResponse(EGuAuthResult::ServerError, TEXT("账号表无法读取"));
    }

    const FGuAccountRecord* Record = Registry->Accounts.Find(Response.NormalizedAccountID);
    if (!Record)
    {
        return AuthResponse(EGuAuthResult::AccountNotFound, TEXT("账号不存在，请先注册"));
    }
    if (HashPassword(Record->Salt, Password) != Record->PasswordHash)
    {
        return AuthResponse(EGuAuthResult::WrongPassword, TEXT("密码错误，请重试"));
    }
    Response.SaveSlotName = MakeSaveSlotName(Response.NormalizedAccountID);
    Response.Message = TEXT("登录成功");
    return Response;
}

FGuAuthResponse UGuAccountSubsystem::AuthenticateForServer(const FString& RawAccountID, const FString& Password) const
{
    return CheckCredentials(RawAccountID, Password);
}

FGuAuthResponse UGuAccountSubsystem::LoginAccount(const FString& RawAccountID, const FString& Password)
{
    FGuAuthResponse Response = CheckCredentials(RawAccountID, Password);
    if (Response.Result != EGuAuthResult::Success)
    {
        return Response;
    }

    FGuAccountRecord& Record = Registry->Accounts.FindChecked(Response.NormalizedAccountID);
    const FString PreviousLogin = Record.LastLoginIso;
    Record.LastLoginIso = FDateTime::UtcNow().ToIso8601();
    if (!SaveRegistry())
    {
        Record.LastLoginIso = PreviousLogin;
        return AuthResponse(EGuAuthResult::ServerError, TEXT("登录记录保存失败"));
    }
    LogoutLocalSession();
    CurrentAccountID = Record.AccountID;
    CurrentPasswordSession = Password;
    CurrentSaveSlotName = Response.SaveSlotName;
    bIsLoggedIn = true;
    return Response;
}

void UGuAccountSubsystem::LogoutLocalSession()
{
    bIsLoggedIn = false;
    CurrentAccountID.Reset();
    if (!CurrentPasswordSession.IsEmpty())
    {
        FMemory::Memzero(CurrentPasswordSession.GetCharArray().GetData(),
            CurrentPasswordSession.GetCharArray().Num() * sizeof(TCHAR));
    }
    CurrentPasswordSession.Empty();
    CurrentSaveSlotName.Reset();
    LastNetworkErrorMessage.Reset();
}

bool UGuAccountSubsystem::HasCharacterSaveForCurrentAccount() const
{
    return bIsLoggedIn && UGameplayStatics::DoesSaveGameExist(CurrentSaveSlotName, 0);
}

bool UGuAccountSubsystem::PrepareTravel()
{
    LastNetworkErrorMessage.Reset();
    if (!bIsLoggedIn || !GetWorld())
    {
        LastNetworkErrorMessage = TEXT("请先登录账号");
        return false;
    }

    APlayerController* Controller = GetGameInstance()->GetFirstLocalPlayerController();
    auto* Character = Controller ? Cast<AMadPriestCharacterBase>(Controller->GetPawn()) : nullptr;
    if (Character && Character->HasAuthority())
    {
        auto* Mode = GetWorld()->GetAuthGameMode<AMadPriestGameModeBase>();
        // A legacy world can seed a new account but has no binding to an existing save.
        const bool bSaved = Mode ? Mode->SavePlayerForTravel(Controller)
            : HasCharacterSaveForCurrentAccount() || Character->SaveCharacterToSlot(CurrentSaveSlotName);
        if (!bSaved)
        {
            LastNetworkErrorMessage = TEXT("当前角色存档失败，未切换世界");
            return false;
        }
    }
    return true;
}

void UGuAccountSubsystem::OpenLocalWorld(FName MapName, EGuWorldMode Mode)
{
    FString ID;
    if (!PrepareTravel() || !NormalizeAccountID(CurrentAccountID, ID))
    {
        return;
    }
    const FString Map = MapName.ToString();
    if (MapName.IsNone() || Map.Contains(TEXT("?")) || Map.Contains(TEXT("#")))
    {
        LastNetworkErrorMessage = TEXT("目标地图无效");
        return;
    }

    const FString Options = (Mode == EGuWorldMode::CoopHost ? TEXT("listen?Account=") : TEXT("Account=")) + ID;
    CurrentWorldMode = Mode;
    UGameplayStatics::OpenLevel(this, MapName, true, Options);
}

void UGuAccountSubsystem::EnterSoloWorld(FName MapName)
{
    OpenLocalWorld(MapName, EGuWorldMode::Solo);
}

void UGuAccountSubsystem::OpenMyWorldForFriends(FName MapName)
{
    OpenLocalWorld(MapName, EGuWorldMode::CoopHost);
}

void UGuAccountSubsystem::ReturnToSoloWorld(FName MapName)
{
    EnterSoloWorld(MapName);
}

void UGuAccountSubsystem::JoinRemoteWorld(const FString& ServerAddress, EGuWorldMode TargetMode)
{
    const FString Address = ServerAddress.TrimStartAndEnd();
    if (!IsServerAddress(Address) || (TargetMode != EGuWorldMode::CoopClient && TargetMode != EGuWorldMode::MultiplayerPublic))
    {
        LastNetworkErrorMessage = TEXT("服务器地址或联机模式无效");
        return;
    }

    FString ID;
    if (!PrepareTravel() || !NormalizeAccountID(CurrentAccountID, ID))
    {
        return;
    }
    APlayerController* Controller = GetGameInstance()->GetFirstLocalPlayerController();
    if (!Controller)
    {
        LastNetworkErrorMessage = TEXT("找不到本地玩家控制器");
        return;
    }

    // URL-safe encoding protects option delimiters. It does not encrypt the credentials.
    const FString URL = Address + TEXT("?Account=") + ID + TEXT("?Pass=")
        + FBase64::Encode(CurrentPasswordSession, EBase64Mode::UrlSafe) + TEXT("?GuPassEncoding=Base64Url");
    CurrentWorldMode = TargetMode;
    Controller->ClientTravel(URL, TRAVEL_Absolute);
}

void UGuAccountSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type,
    const FString& Error)
{
    UWorld* FailureWorld = World ? World : (Driver ? Driver->GetWorld() : nullptr);
    if (!FailureWorld && Driver && GEngine)
    {
        if (const FWorldContext* Context = GEngine->GetWorldContextFromPendingNetGameNetDriver(Driver))
        {
            FailureWorld = Context->World();
        }
    }
    if (FailureWorld && FailureWorld->GetGameInstance() == GetGameInstance())
    {
        LastNetworkErrorMessage = Error.IsEmpty() ? TEXT("联机连接失败") : Error;
        if (CurrentWorldMode == EGuWorldMode::CoopClient || CurrentWorldMode == EGuWorldMode::MultiplayerPublic)
        {
            CurrentWorldMode = FailureWorld->GetNetMode() == NM_ListenServer ? EGuWorldMode::CoopHost : EGuWorldMode::Solo;
        }
    }
}

void UGuAccountSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
    if (World && World->GetGameInstance() == GetGameInstance())
    {
        LastNetworkErrorMessage = Error.IsEmpty() ? TEXT("世界切换失败") : Error;
        CurrentWorldMode = World->GetNetMode() == NM_ListenServer ? EGuWorldMode::CoopHost : EGuWorldMode::Solo;
    }
}

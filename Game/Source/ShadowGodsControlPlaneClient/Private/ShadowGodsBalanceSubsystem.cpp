#include "ShadowGodsBalanceSubsystem.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/PlatformMisc.h"
#include "ShadowGods.h"
#include "Engine/GameInstance.h"

namespace
{
	constexpr float PollIntervalSeconds = 45.f;
}

bool UShadowGodsBalanceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return GIsEditor || (GameInstance && GameInstance->IsDedicatedServerInstance());
}

void UShadowGodsBalanceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	ControlPlaneBaseUrl = FPlatformMisc::GetEnvironmentVariable(TEXT("SHADOWGODS_CONTROL_PLANE_URL"));
	if (ControlPlaneBaseUrl.IsEmpty())
	{
		ControlPlaneBaseUrl = TEXT("http://localhost:8787");
	}
	ServerSharedSecret = FPlatformMisc::GetEnvironmentVariable(TEXT("SHADOWGODS_SERVER_SHARED_SECRET"));
	if (ServerSharedSecret.IsEmpty())
	{
		UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsBalanceSubsystem: SHADOWGODS_SERVER_SHARED_SECRET is not set - balance polling will be rejected (401)."));
	}

	RequestBalanceRefresh();
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UShadowGodsBalanceSubsystem::Tick), PollIntervalSeconds);
}

void UShadowGodsBalanceSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	Super::Deinitialize();
}

bool UShadowGodsBalanceSubsystem::Tick(float DeltaTime)
{
	RequestBalanceRefresh();
	return true;
}

float UShadowGodsBalanceSubsystem::GetBalanceFloat(FName Key, float DefaultValue) const
{
	if (const float* Value = CachedParams.Find(Key))
	{
		return *Value;
	}
	return DefaultValue;
}

void UShadowGodsBalanceSubsystem::RequestBalanceRefresh()
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(ControlPlaneBaseUrl + TEXT("/api/balance"));
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("X-Server-Secret"), ServerSharedSecret);
	Request->SetTimeout(6.0f);

	Request->OnProcessRequestComplete().BindUObject(this, &UShadowGodsBalanceSubsystem::HandleBalanceResponse);
	Request->ProcessRequest();
}

void UShadowGodsBalanceSubsystem::HandleBalanceResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bSucceeded)
{
	if (!bSucceeded || !Response.IsValid() || Response->GetResponseCode() != 200)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsBalanceSubsystem: balance poll failed (connected=%d, HTTP %d); keeping cached values."),
			bSucceeded ? 1 : 0, Response.IsValid() ? Response->GetResponseCode() : 0);
		return;
	}

	TSharedPtr<FJsonObject> JsonObject;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		return;
	}

	int32 Version = LastKnownVersion;
	JsonObject->TryGetNumberField(TEXT("version"), Version);
	if (Version == LastKnownVersion)
	{
		return;
	}
	LastKnownVersion = Version;

	const TSharedPtr<FJsonObject>* ParamsObject = nullptr;
	if (JsonObject->TryGetObjectField(TEXT("params"), ParamsObject) && ParamsObject && ParamsObject->IsValid())
	{
		CachedParams.Reset();
		for (const auto& Pair : (*ParamsObject)->Values)
		{
			double NumberValue = 0.0;
			if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(NumberValue))
			{
				CachedParams.Add(FName(*Pair.Key), static_cast<float>(NumberValue));
			}
			else
			{
				UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsBalanceSubsystem: ignoring non-numeric balance param '%s'."), *Pair.Key);
			}
		}
	}

	UE_LOG(LogShadowGods, Log, TEXT("UShadowGodsBalanceSubsystem: refreshed balance params to version %d"), LastKnownVersion);
}

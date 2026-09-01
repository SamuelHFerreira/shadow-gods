#include "ShadowGodsBalanceSubsystem.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/PlatformMisc.h"
#include "ShadowGods.h"

namespace
{
	constexpr float PollIntervalSeconds = 45.f;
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
		}
	}

	UE_LOG(LogShadowGods, Log, TEXT("UShadowGodsBalanceSubsystem: refreshed balance params to version %d"), LastKnownVersion);
}

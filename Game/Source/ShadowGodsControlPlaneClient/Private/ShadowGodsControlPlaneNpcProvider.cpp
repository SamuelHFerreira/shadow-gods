#include "ShadowGodsControlPlaneNpcProvider.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Guid.h"
#include "Engine/GameInstance.h"
#include "ShadowGods.h"

namespace
{
	FString GetFallbackLine()
	{
		return TEXT("(the NPC seems distracted and doesn't respond clearly)");
	}
}

bool UShadowGodsControlPlaneNpcProvider::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return GIsEditor || (GameInstance && GameInstance->IsDedicatedServerInstance());
}

void UShadowGodsControlPlaneNpcProvider::Initialize(FSubsystemCollectionBase& Collection)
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
		UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsControlPlaneNpcProvider: SHADOWGODS_SERVER_SHARED_SECRET is not set - every Control Plane call will be rejected (401)."));
	}

	const FString TimeoutOverride = FPlatformMisc::GetEnvironmentVariable(TEXT("SHADOWGODS_NPC_DIALOGUE_TIMEOUT_SECONDS"));
	if (!TimeoutOverride.IsEmpty())
	{
		DialogueTimeoutSeconds = FMath::Clamp(FCString::Atof(*TimeoutOverride), 1.f, 600.f);
		UE_LOG(LogShadowGods, Display, TEXT("UShadowGodsControlPlaneNpcProvider: NPC dialogue timeout %.0f s."), DialogueTimeoutSeconds);
	}

	ServerSessionId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
}

void UShadowGodsControlPlaneNpcProvider::RequestDialogue(const FString& NpcControlPlaneId, const FString& PlayerId, const FString& PlayerLine, const TArray<FString>& WorldContextTags, FShadowGodsNpcDialogueDelegate OnComplete)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("playerId"), PlayerId);
	Body->SetStringField(TEXT("playerLine"), PlayerLine);

	// The Control Plane rejects a request with more (or longer) tags than it allows, and the player
	// would then only ever hear the canned line - so send what it accepts, the most relevant first.
	TArray<FString> SentTags = WorldContextTags;
	if (ShadowGodsNpcDialogue::FitWorldContextTags(SentTags) > 0)
	{
		UE_LOG(LogShadowGods, Log, TEXT("NPC dialogue: sending %d of %d world-context tags (the Control Plane takes at most %d, each up to %d characters)."),
			SentTags.Num(), WorldContextTags.Num(), ShadowGodsNpcDialogue::MaxWorldContextTags, ShadowGodsNpcDialogue::MaxWorldContextTagLength);
	}

	TArray<TSharedPtr<FJsonValue>> TagsJson;
	for (const FString& Tag : SentTags)
	{
		TagsJson.Add(MakeShared<FJsonValueString>(Tag));
	}
	Body->SetArrayField(TEXT("worldContextTags"), TagsJson);

	FString RequestBody;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&RequestBody);
	FJsonSerializer::Serialize(Body, Writer);

	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(FString::Printf(TEXT("%s/api/npcs/%s/dialogue"), *ControlPlaneBaseUrl, *NpcControlPlaneId));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("X-Server-Secret"), ServerSharedSecret);
	Request->SetContentAsString(RequestBody);
	Request->SetTimeout(DialogueTimeoutSeconds);
	// The Control Plane sends nothing until the line is ready, so the idle timeout must be as long.
	Request->SetActivityTimeout(DialogueTimeoutSeconds);

	Request->OnProcessRequestComplete().BindLambda([OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bSucceeded)
	{
		FString Line = GetFallbackLine();

		if (bSucceeded && Response.IsValid() && Response->GetResponseCode() == 200)
		{
			TSharedPtr<FJsonObject> JsonObject;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (FJsonSerializer::Deserialize(Reader, JsonObject) && JsonObject.IsValid())
			{
				JsonObject->TryGetStringField(TEXT("line"), Line);
			}
		}
		else
		{
			UE_LOG(LogShadowGods, Warning, TEXT("Control Plane dialogue request failed (connected=%d, HTTP %d); using fallback line."),
				bSucceeded ? 1 : 0, Response.IsValid() ? Response->GetResponseCode() : 0);
		}

		OnComplete.ExecuteIfBound(Line);
	});

	Request->ProcessRequest();
}

void UShadowGodsControlPlaneNpcProvider::RegisterDynamicNpc(const FString& DisplayName, const FString& SystemPrompt, const TArray<FString>& LoreTags, TFunction<void(const FString&)> OnComplete)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("displayName"), DisplayName);
	Body->SetStringField(TEXT("systemPrompt"), SystemPrompt);
	Body->SetStringField(TEXT("spawnedByServerSessionId"), ServerSessionId);

	TArray<TSharedPtr<FJsonValue>> TagsJson;
	for (const FString& Tag : LoreTags)
	{
		TagsJson.Add(MakeShared<FJsonValueString>(Tag));
	}
	Body->SetArrayField(TEXT("loreTags"), TagsJson);

	FString RequestBody;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&RequestBody);
	FJsonSerializer::Serialize(Body, Writer);

	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(ControlPlaneBaseUrl + TEXT("/api/npcs/register"));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("X-Server-Secret"), ServerSharedSecret);
	Request->SetContentAsString(RequestBody);
	Request->SetTimeout(DialogueTimeoutSeconds);
	// The Control Plane sends nothing until the line is ready, so the idle timeout must be as long.
	Request->SetActivityTimeout(DialogueTimeoutSeconds);

	Request->OnProcessRequestComplete().BindLambda([OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bSucceeded)
	{
		FString ControlPlaneId;

		if (bSucceeded && Response.IsValid() && Response->GetResponseCode() == 201)
		{
			TSharedPtr<FJsonObject> JsonObject;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (FJsonSerializer::Deserialize(Reader, JsonObject) && JsonObject.IsValid())
			{
				JsonObject->TryGetStringField(TEXT("id"), ControlPlaneId);
			}
		}
		else
		{
			UE_LOG(LogShadowGods, Warning, TEXT("Control Plane NPC registration failed (connected=%d, HTTP %d)."),
				bSucceeded ? 1 : 0, Response.IsValid() ? Response->GetResponseCode() : 0);
		}

		if (OnComplete)
		{
			OnComplete(ControlPlaneId);
		}
	});

	Request->ProcessRequest();
}

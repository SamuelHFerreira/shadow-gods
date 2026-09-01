#include "ShadowGodsControlPlaneNpcProvider.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "HAL/PlatformMisc.h"

namespace
{
	FString GetFallbackLine()
	{
		return TEXT("(the NPC seems distracted and doesn't respond clearly)");
	}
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
}

void UShadowGodsControlPlaneNpcProvider::RequestDialogue(const FString& NpcControlPlaneId, const FString& PlayerId, const FString& PlayerLine, const TArray<FString>& WorldContextTags, FShadowGodsNpcDialogueDelegate OnComplete)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("playerId"), PlayerId);
	Body->SetStringField(TEXT("playerLine"), PlayerLine);

	TArray<TSharedPtr<FJsonValue>> TagsJson;
	for (const FString& Tag : WorldContextTags)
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
	Request->SetTimeout(6.0f);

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

		OnComplete.ExecuteIfBound(Line);
	});

	Request->ProcessRequest();
}

void UShadowGodsControlPlaneNpcProvider::RegisterDynamicNpc(const FString& DisplayName, const FString& SystemPrompt, const TArray<FString>& LoreTags, TFunction<void(const FString&)> OnComplete)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("displayName"), DisplayName);
	Body->SetStringField(TEXT("systemPrompt"), SystemPrompt);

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
	Request->SetTimeout(6.0f);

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

		if (OnComplete)
		{
			OnComplete(ControlPlaneId);
		}
	});

	Request->ProcessRequest();
}

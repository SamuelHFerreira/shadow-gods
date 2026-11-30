#include "Net/ShadowGodsNpcDialogueProvider.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ShadowGods.h"

TArray<FString> ShadowGodsNpcDialogue::BuildWorldContextTags(const FGameplayTagContainer& CompletedQuests, const FGameplayTagContainer& WorldEvents)
{
	const TArray<FGameplayTag>& Quests = CompletedQuests.GetGameplayTagArray();
	const TArray<FGameplayTag>& Events = WorldEvents.GetGameplayTagArray();

	TArray<FString> Tags;
	Tags.Reserve(Quests.Num() + Events.Num());
	for (int32 Back = 1; Back <= FMath::Max(Quests.Num(), Events.Num()); ++Back)
	{
		if (Back <= Quests.Num())
		{
			Tags.Add(Quests[Quests.Num() - Back].ToString());
		}
		if (Back <= Events.Num())
		{
			Tags.Add(Events[Events.Num() - Back].ToString());
		}
	}
	return Tags;
}

int32 ShadowGodsNpcDialogue::FitWorldContextTags(TArray<FString>& Tags)
{
	const int32 Before = Tags.Num();
	Tags.RemoveAll([](const FString& Tag) { return Tag.IsEmpty() || Tag.Len() > MaxWorldContextTagLength; });
	if (Tags.Num() > MaxWorldContextTags)
	{
		Tags.SetNum(MaxWorldContextTags);
	}
	return Before - Tags.Num();
}

FString ShadowGodsNpcDialogue::MakeDialogueRequestBody(const FString& PlayerId, const FString& PlayerLine, const TArray<FString>& WorldContextTags)
{
	TArray<FString> SentTags = WorldContextTags;
	if (FitWorldContextTags(SentTags) > 0)
	{
		UE_LOG(LogShadowGods, Log, TEXT("NPC dialogue: sending %d of %d world-context tags (the Control Plane takes at most %d, each up to %d characters)."),
			SentTags.Num(), WorldContextTags.Num(), MaxWorldContextTags, MaxWorldContextTagLength);
	}

	TArray<TSharedPtr<FJsonValue>> TagsJson;
	for (const FString& Tag : SentTags)
	{
		TagsJson.Add(MakeShared<FJsonValueString>(Tag));
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("playerId"), PlayerId);
	Body->SetStringField(TEXT("playerLine"), PlayerLine);
	Body->SetArrayField(TEXT("worldContextTags"), TagsJson);

	FString RequestBody;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&RequestBody);
	FJsonSerializer::Serialize(Body, Writer);
	return RequestBody;
}

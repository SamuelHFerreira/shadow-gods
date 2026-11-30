#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "ShadowGodsAutoPlayComponent.generated.h"

class AShadowGodsPlayerCharacter;
class AShadowGodsCharacterBase;
class AShadowGodsPlayerController;
class AShadowGodsPlayerState;
class AShadowGodsNPCActor;

/**
 * How a simulated player plays. The numbers model human limits rather than bot perfection:
 * reaction time to a telegraph, how often a telegraph is read correctly at all, timing error,
 * greed (swinging when you should defend), and healing discipline.
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsBotProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Bot") FString Name = TEXT("average");

	/** Seconds between a telegraph starting and the player physically responding (normal distribution). */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float ReactionTimeMean = 0.33f;
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float ReactionTimeStdDev = 0.08f;

	/** Chance a given telegraph is noticed and answered at all (the rest are missed - you get hit). */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float TelegraphReadChance = 0.75f;

	/** Chance the response is badly timed (an extra +/-0.15-0.3 s error). */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float MisTimingChance = 0.2f;

	/** Chance of attacking right after an enemy's swing (the punish window) rather than at a random moment. */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float PunishSkill = 0.65f;

	/** Chance of taking one more swing when stamina or the situation says back off. */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float Greed = 0.2f;

	/** Prefer blocking (if the class can) over dodging. */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float BlockPreference = 0.5f;

	/** Drink a potion below this health fraction. */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float HealThreshold = 0.4f;

	/** Chance of waiting for a safe moment before drinking (instead of drinking into a swing). */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") float HealDiscipline = 0.7f;

	/** Swings per opening before backing off. */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") int32 MaxSwingsPerOpening = 2;

	/** Buy potions at the trader when below this many and gold allows. */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") int32 PotionShoppingThreshold = 3;

	/** Also play the optional side quests. */
	UPROPERTY(BlueprintReadOnly, Category = "Bot") bool bDoOptionalQuests = false;

	static FShadowGodsBotProfile FromName(const FString& ProfileName);
};

UENUM()
enum class EShadowGodsBotGoal : uint8
{
	None,
	Quest,
	Shop,
	Rest,
	Fight,
	WaitRespawn,
	Done
};

/**
 * Autoplay: plays the vertical slice end to end through the same inputs a human uses
 * (AShadowGodsPlayerCharacter::PressAbilityInput, movement input, interact, lock-on), so a run
 * exercises the real game. It follows the HUD's tracked quest, fights whatever engages it,
 * shops for potions, rests at the shrine, spends talent points, and writes a JSON report when
 * the slice is finished, the time limit runs out, or it gets stuck.
 *
 * Enable with -autoplay=<masher|novice|average|skilled> (or ?autoplay= on the URL, or the
 * SGAutoPlay console command). Options: -AutoPlayTimeLimit=<game seconds>,
 * -AutoPlayReport=<file name>, -AutoPlayNoExit (keep the game running after the report),
 * -AutoPlayScreenshotEvery=<game seconds> (rendered runs: saves screenshots under Saved/Screenshots).
 * Headless example (fast, deterministic): see Game/Tools/run-playtests.sh.
 */
UCLASS(ClassGroup = (ShadowGods), meta = (BlueprintSpawnableComponent))
class SHADOWGODS_API UShadowGodsAutoPlayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsAutoPlayComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void Configure(const FShadowGodsBotProfile& InProfile, float InTimeLimitSeconds, const FString& InReportName, bool bInExitWhenDone);

	/** Short line describing what the bot is doing (drawn by the HUD). */
	FString GetStatusLine() const;

	const FShadowGodsBotProfile& GetProfile() const { return Profile; }

protected:
	virtual void BeginPlay() override;

private:
	struct FPendingReaction
	{
		TWeakObjectPtr<AShadowGodsCharacterBase> Enemy;
		double ReactAt = 0.0;
		bool bBlock = false;
		bool bDodge = false;
	};

	AShadowGodsPlayerCharacter* GetCharacter() const;
	AShadowGodsPlayerController* GetController() const;
	AShadowGodsPlayerState* GetShadowGodsPlayerState() const;

	void TickPlanning(double Now);
	void TickPerception(double Now, AShadowGodsPlayerCharacter* Character);
	void TickCombat(double Now, float DeltaTime, AShadowGodsPlayerCharacter* Character);
	void TickTravel(double Now, AShadowGodsPlayerCharacter* Character);
	void SpendTalentPoints();

	AShadowGodsCharacterBase* FindThreat(const AShadowGodsPlayerCharacter* Character) const;
	AShadowGodsCharacterBase* FindObjectiveEnemy(const AShadowGodsPlayerCharacter* Character, const struct FST_QuestDefinition* Quest) const;
	AActor* FindNpcByQuestId(FName QuestNpcID) const;

	/** A wearable upgrade the trader sells that this character can use and afford (or None). */
	FName FindAffordableUpgrade(const class AShadowGodsNPCActor* Trader) const;

	/** Where a player stands to talk to an NPC: in front of it, not inside its collision. */
	static FVector GetInteractionSpot(const AActor* Npc);

	void SetTravelGoal(const FVector& Goal, float AcceptanceRadius);
	void RebuildPath(const FVector& From);
	void SteerTowards(AShadowGodsPlayerCharacter* Character, const FVector& Location, float Scale = 1.f);

	/** True if a character-sized sweep from From to To hits no level geometry. */
	bool HasClearPath(const AActor* Ignore, const FVector& From, const FVector& To) const;
	void FaceTowards(AShadowGodsPlayerCharacter* Character, const FVector& Location, float DeltaTime);
	float SampleReactionTime();

	void Finish(const FString& Result);
	void WriteReport(const FString& Result) const;
	void LogEvent(const FString& Event);

	/** Presses Interact at an NPC and, with -AutoPlayDialogueWait, starts listening for its reply. */
	void TalkTo(AShadowGodsPlayerCharacter* Character, const AActor* Npc, double Now);

	/** True while hearing out an NPC that is composing an LLM-voiced reply (the bot stays put). */
	bool TickListening();

	/** Moves new Dialogue lines from the HUD message feed into the report. */
	void CollectHeardDialogue();

	FShadowGodsBotProfile Profile;
	float TimeLimitSeconds = 2700.f;
	FString ReportName;
	bool bExitWhenDone = true;
	bool bFinished = false;
	FRandomStream Random;

	EShadowGodsBotGoal Goal = EShadowGodsBotGoal::None;
	FString GoalDescription;
	double NextPlanTime = 0.0;
	double NextHeartbeatTime = 0.0;
	double StartTime = 0.0;

	// Travel
	FVector TravelGoal = FVector::ZeroVector;
	float TravelAcceptance = 150.f;
	bool bHasTravelGoal = false;
	TArray<FVector> PathPoints;
	int32 PathIndex = 0;
	double NextRepathTime = 0.0;
	FVector LastProgressLocation = FVector::ZeroVector;
	double LastProgressTime = 0.0;
	double UnstickUntil = 0.0;
	FVector UnstickDirection = FVector::ZeroVector;
	int32 StuckEvents = 0;
	int32 NavPathsFound = 0;
	int32 NavPathsMissing = 0;
	int32 ConsecutiveStuck = 0;
	bool bUseRouteFallback = false;
	/** Set while the travel goal lies across the ferry: this side's ferry master, to talk to on arrival. */
	TWeakObjectPtr<const AActor> FerryMaster;
	FVector DetourGoal = FVector::ZeroVector;
	double DetourUntil = 0.0;

	// Combat
	TWeakObjectPtr<AShadowGodsCharacterBase> CombatTarget;
	TArray<FPendingReaction> PendingReactions;
	TSet<TWeakObjectPtr<AShadowGodsCharacterBase>> SeenWindups;
	/** Wind-ups this player actually noticed (passed the TelegraphReadChance roll). */
	TSet<TWeakObjectPtr<AShadowGodsCharacterBase>> NoticedWindups;
	TMap<FName, float> LearnedWindupSeconds;
	TMap<TWeakObjectPtr<AShadowGodsCharacterBase>, double> WindupStartedAt;
	double BlockUntil = 0.0;
	bool bBlockHeld = false;
	FVector DodgeDirection = FVector::ZeroVector;
	double DodgeAt = 0.0;
	double LastEnemySwingEndedAt = -100.0;
	double NextAttackDecisionTime = 0.0;
	double BackOffUntil = 0.0;
	double BlockedLineSince = -1.0;
	int32 SwingsThisOpening = 0;
	double NextHealCheckTime = 0.0;
	double LastInteractTime = -100.0;

	// Screenshots (rendered runs)
	float ScreenshotInterval = 0.f;
	double NextScreenshotTime = 0.0;
	int32 ScreenshotIndex = 0;

	// Report
	int32 PotionsUsed = 0;
	float DamageTaken = 0.f;
	int32 DodgesAttempted = 0;
	int32 BlocksAttempted = 0;
	int32 BlocksLanded = 0;
	int32 PerfectBlocks = 0;
	int32 GuardBreaks = 0;
	bool bWantSprint = false;
	float SprintSeconds = 0.f;
	int32 TelegraphsMissed = 0;
	int32 AttacksPressed = 0;
	int32 LastSeenDeaths = 0;
	TMap<FString, float> DamageBySource;
	TMap<FString, int32> HitsBySource;
	TMap<FString, int32> DeathsBySource;
	int32 PotionsActuallyDrunk = 0;
	int32 LastPotionCount = -1;
	TArray<FString> Events;

	/** Real seconds to wait for an NPC's LLM-voiced reply before walking on (-AutoPlayDialogueWait=; 0 = don't wait). */
	float DialogueWaitSeconds = 0.f;
	TWeakObjectPtr<const AShadowGodsNPCActor> ListeningTo;
	double ListenStartedRealTime = 0.0;
	bool bListenSawPendingReply = false;
	double LastHeardMessageTime = 0.0;

	struct FHeardLine
	{
		float GameSeconds = 0.f;
		FString Speaker;
		FString Text;
	};
	TArray<FHeardLine> HeardDialogue;
	TArray<FString> TalentsBought;
	TSet<FName> BoughtItems;

	/**
	 * Quests to take where a choice is offered (-AutoPlayChoose=Quest_A,Quest_B): taken first once
	 * open, and the quests exclusive with them are passed over. Empty: the first quest of a choice
	 * in table order.
	 */
	TArray<FName> ChosenQuestIDs;
};

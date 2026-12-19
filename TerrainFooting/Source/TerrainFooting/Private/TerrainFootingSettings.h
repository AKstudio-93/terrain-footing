#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "TerrainFootingSettings.generated.h"

UCLASS(Config=EditorPerProjectUserSettings, meta=(DisplayName="Sequencer Terrain Footing"))
class UTerrainFootingSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

    /** Ground and stair meshes must block this channel. The character is ignored. */
    UPROPERTY(Config, EditAnywhere, Category="Ground")
    TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;
    /** Search distance above and below each sampled foot, in centimeters. */
    UPROPERTY(Config, EditAnywhere, Category="Ground", meta=(ClampMin="10", ClampMax="250"))
    float ProbeHeight = 75;
    /** Added clearance under the shoe, in centimeters. */
    UPROPERTY(Config, EditAnywhere, Category="Ground", meta=(ClampMin="-10", ClampMax="20"))
    float SoleOffset = 0;
    /** Maximum terrain slope accepted as a surface for planting. */
    UPROPERTY(Config, EditAnywhere, Category="Ground", meta=(ClampMin="10", ClampMax="65"))
    float MaxSlope = 48;
    UPROPERTY(Config, EditAnywhere, Category="Pose", meta=(ClampMin="0", ClampMax="90"))
    float MaxHipShift = 50;
    UPROPERTY(Config, EditAnywhere, Category="Pose", meta=(ClampMin="0", ClampMax="50"))
    float MaxFootTilt = 30;
    /** How far a foot may move away from its source position in XY to reduce skating. */
    UPROPERTY(Config, EditAnywhere, Category="Pose", meta=(ClampMin="0", ClampMax="50"))
    float MaxPlantDrift = 24;
    /** Height above the original take's low foot position used to detect contact. */
    UPROPERTY(Config, EditAnywhere, Category="Pose", meta=(ClampMin="1", ClampMax="35"))
    float PlantHeight = 8;
    /** Foot plant transition in seconds. */
    UPROPERTY(Config, EditAnywhere, Category="Pose", meta=(ClampMin="0.03", ClampMax="0.4"))
    float PlantBlendTime = 0.10f;
    UPROPERTY(Config, EditAnywhere, Category="Bones") FName Pelvis = TEXT("pelvis");
    UPROPERTY(Config, EditAnywhere, Category="Bones") FName LeftFoot = TEXT("foot_l");
    UPROPERTY(Config, EditAnywhere, Category="Bones") FName RightFoot = TEXT("foot_r");
    UPROPERTY(Config, EditAnywhere, Category="Bones") FName LeftBall = TEXT("ball_l");
    UPROPERTY(Config, EditAnywhere, Category="Bones") FName RightBall = TEXT("ball_r");
};
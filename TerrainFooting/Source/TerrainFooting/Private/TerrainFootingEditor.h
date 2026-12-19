#pragma once
#include "CoreMinimal.h"
#include "FootingSolve.h"

class ISequencer;
class USkeleton;
class UAnimSequence;
class UMovieSceneSkeletalAnimationTrack;
class UMovieSceneSkeletalAnimationSection;

namespace TerrainFooting
{
    /** Seven local delta channels, ordered pelvis, left thigh/knee/foot, right thigh/knee/foot. */
    bool WriteAdditive(UAnimSequence& Animation, USkeleton& Skeleton, const TArray<FName>& Bones,
        FFrameRate Rate, const TArray<FKeys>& Keys);
    UMovieSceneSkeletalAnimationSection* AddLayer(UMovieSceneSkeletalAnimationTrack& Track,
        UAnimSequence& Animation, FFrameNumber Start, FFrameNumber End, FName Slot);
    FGround ProbeWorld(UWorld& World, const FCollisionQueryParams& Query, ECollisionChannel Channel,
        const FVector& Position, const FVector& Forward, double Height, double MinNormalZ);
}

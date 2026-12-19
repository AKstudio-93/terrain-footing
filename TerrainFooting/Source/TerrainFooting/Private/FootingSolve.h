#pragma once
#include "CoreMinimal.h"

namespace TerrainFooting
{
    struct FLegPose
    {
        FTransform Thigh, Knee, Foot;
        FVector Forward = FVector::ForwardVector;
        double Height = 0;
    };

    struct FSample
    {
        FTransform Parent, Pelvis;
        FLegPose Leg[2];
    };

    struct FGround
    {
        FVector Point = FVector::ZeroVector, Normal = FVector::UpVector;
        bool Hit = false;
    };

    struct FOptions
    {
        double Dt = 1.0/30, PlantHeight = 8, Blend = .10, HipLimit = 50, Drift = 24, Tilt = 30;
        double Ankle[2] = {8, 8};
    };

    struct FKeys
    {
        FTransform Pelvis;
        FTransform Thigh[2], Knee[2], Foot[2];
    };

    struct FReport
    {
        int32 ProbeHits = 0, Plants = 0, Unreachable = 0;
        double MaxTranslation = 0, MaxAngle = 0;
    };

    // The returned rotations/translations are local deltas, not full transforms.
    FReport Solve(const TArray<FSample>& Input, const FOptions& Options,
        TFunctionRef<FGround(const FVector&, const FVector&)> Probe, TArray<FKeys>& Out);
    FTransform EncodeDelta(const FTransform& Ref, const FTransform& Delta);
}

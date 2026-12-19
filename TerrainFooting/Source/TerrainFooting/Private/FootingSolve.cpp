#include "FootingSolve.h"

namespace TerrainFooting
{
    struct FTarget
    {
        FGround Ground;
        FVector Position = FVector::ZeroVector;
        double Contact = 0, Offset = 0;
    };

    static double Smooth(double T)
    {
        T = FMath::Clamp(T, 0., 1.);
        return T*T*(3.-2.*T);
    }

    static FTransform Delta(const FTransform& New, const FTransform& Old)
    {
        return FTransform((New.GetRotation()*Old.GetRotation().Inverse()).GetNormalized(),
            New.GetTranslation()-Old.GetTranslation(), FVector::OneVector);
    }

    FTransform EncodeDelta(const FTransform& Ref, const FTransform& D)
    {
        return FTransform((D.GetRotation()*Ref.GetRotation()).GetNormalized(),
            Ref.GetTranslation()+D.GetTranslation(), Ref.GetScale3D());
    }

    static void SolveLeg(const FLegPose& L, const FTransform& OldPelvis, const FTransform& NewPelvis,
        const FVector& Goal, const FVector& Normal, double Tilt, double Contact, FKeys& K, int32 Side, FReport& R)
    {
        FVector H = L.Thigh.GetLocation(), B = L.Knee.GetLocation(), F = L.Foot.GetLocation();
        const double A = FVector::Distance(H,B), C = FVector::Distance(B,F);
        const FVector Shift = NewPelvis.GetLocation() - OldPelvis.GetLocation();
        H += Shift; B += Shift; F += Shift;
        if (Goal.Equals(F,.001) && (Contact<=0. || Tilt<=0. || Normal.Equals(FVector::UpVector,.0001))) return;
        FVector Axis = (Goal-H).GetSafeNormal();
        if (Axis.IsNearlyZero()) Axis = (F-H).GetSafeNormal();
        if (Axis.IsNearlyZero() || A < 1. || C < 1.) return;
        const double RawDistance = FVector::Distance(Goal,H);
        const double D = FMath::Clamp(RawDistance, FMath::Abs(A-C)+0.01, A+C-0.01);
        if (RawDistance > A+C+0.3 && Contact > .7) ++R.Unreachable;
        const double Along = (A*A - C*C + D*D)/(2.*D);
        const FVector OriginalAxis = (F-H).GetSafeNormal();
        FVector Pole = FVector::VectorPlaneProject(B-H, OriginalAxis).GetSafeNormal();
        if (Pole.IsNearlyZero()) Pole = L.Forward.GetSafeNormal();
        Pole = FQuat::FindBetweenNormals(OriginalAxis.IsNearlyZero() ? Axis : OriginalAxis, Axis).RotateVector(Pole);
        Pole = FVector::VectorPlaneProject(Pole, Axis).GetSafeNormal();
        if (Pole.IsNearlyZero()) Pole = FVector::VectorPlaneProject(FVector::ForwardVector, Axis).GetSafeNormal();
        if (Pole.IsNearlyZero()) Pole = FVector::VectorPlaneProject(FVector::RightVector, Axis).GetSafeNormal();

        const FVector NewKnee = H + Axis*Along + Pole*FMath::Sqrt(FMath::Max(0., A*A-Along*Along));
        const FVector NewAnkle = H + Axis*D;
        FTransform Upper = L.Thigh, Lower = L.Knee, Foot = L.Foot;
        Upper.SetLocation(H);
        Upper.SetRotation((FQuat::FindBetweenVectors(B-H, NewKnee-H)*Upper.GetRotation()).GetNormalized());
        Lower.SetLocation(NewKnee);
        Lower.SetRotation((FQuat::FindBetweenVectors(F-B, NewAnkle-NewKnee)*Lower.GetRotation()).GetNormalized());
        Foot.SetLocation(NewAnkle);
        if (Contact > 0. && Normal.Z > .01)
        {
            FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Normal);
            const double Angle = FMath::RadiansToDegrees(Q.GetAngle());
            const double Ratio = Angle > UE_SMALL_NUMBER ? FMath::Min(1., Tilt/Angle)*Contact : 0.;
            Foot.SetRotation((FQuat::Slerp(FQuat::Identity, Q, Ratio)*Foot.GetRotation()).GetNormalized());
        }

        K.Thigh[Side] = Delta(Upper.GetRelativeTransform(NewPelvis), L.Thigh.GetRelativeTransform(OldPelvis));
        K.Knee[Side] = Delta(Lower.GetRelativeTransform(Upper), L.Knee.GetRelativeTransform(L.Thigh));
        K.Foot[Side] = Delta(Foot.GetRelativeTransform(Lower), L.Foot.GetRelativeTransform(L.Knee));
        // Two-bone IK rotates the chain; only the pelvis may translate. Do not write
        // numerical roundoff on the leg links (or scale them).
        K.Thigh[Side].SetTranslation(FVector::ZeroVector);
        K.Knee[Side].SetTranslation(FVector::ZeroVector);
        K.Foot[Side].SetTranslation(FVector::ZeroVector);
    }

    FReport Solve(const TArray<FSample>& Input, const FOptions& O,
        TFunctionRef<FGround(const FVector&, const FVector&)> Probe, TArray<FKeys>& Out)
    {
        FReport R;
        const int32 Count = Input.Num();
        Out.Reset();
        if (Count < 2) return R;
        Out.SetNum(Count);
        TArray<FTarget> T[2];
        for (int32 Side = 0; Side < 2; ++Side)
        {
            T[Side].SetNum(Count);
            TArray<double> Heights;
            for (const FSample& S : Input) Heights.Add(S.Leg[Side].Height);
            Heights.Sort();
            const double Low = Heights[FMath::FloorToInt((Count-1)*.07)];
            TArray<bool> Contact;
            Contact.SetNum(Count);
            for (int32 I=0; I<Count; ++I)
            {
                const FLegPose& L = Input[I].Leg[Side];
                FTarget& G = T[Side][I];
                G.Ground = Probe(L.Foot.GetLocation(), L.Forward);
                G.Position = L.Foot.GetLocation();
                if (G.Ground.Hit)
                {
                    ++R.ProbeHits;
                    G.Position.Z = G.Ground.Point.Z + O.Ankle[Side];
                    G.Offset = G.Position.Z - L.Foot.GetLocation().Z;
                }
                const double Speed = FMath::Abs(Input[FMath::Min(I+1,Count-1)].Leg[Side].Height -
                    Input[FMath::Max(I-1,0)].Leg[Side].Height) / (O.Dt * (I==0 || I==Count-1 ? 1. : 2.));
                Contact[I] = G.Ground.Hit && L.Height < Low+O.PlantHeight && Speed < 130.;
            }
            const double BlendFrames = FMath::Max(1., O.Blend/O.Dt);
            for (int32 Begin=0, End=0; Begin<Count; Begin=End)
            {
                if (!Contact[Begin]) { End=Begin+1; continue; }
                End=Begin+1;
                while (End<Count && Contact[End]) ++End;
                if (End-Begin < FMath::Max(2, FMath::RoundToInt(.05/O.Dt))) continue;
                ++R.Plants;
                const int32 Mid = (Begin+End-1)/2;
                const FTarget Anchor = T[Side][Mid];
                for (int32 I=Begin; I<End; ++I)
                {
                    FTarget& G = T[Side][I];
                    const double In = Begin==0 ? 1. : (I-Begin+1)/BlendFrames;
                    const double Exit = End==Count ? 1. : (End-I)/BlendFrames;
                    G.Contact = Smooth(FMath::Min(In, Exit));
                    const double Drift = FVector::Dist2D(G.Position, Anchor.Position);
                    const double HeightDiff = FMath::Abs(G.Position.Z-Anchor.Position.Z);
                    // Do not drag a foot off its tread onto the next step.
                    if (O.Drift>0. && Drift<O.Drift && HeightDiff<12.)
                    {
                        const double Lock = Smooth(1.-Drift/O.Drift);
                        G.Position = FMath::Lerp(G.Position, Anchor.Position, Lock);
                        G.Ground.Normal = FMath::Lerp(G.Ground.Normal, Anchor.Ground.Normal, Lock).GetSafeNormal();
                    }
                }
            }
        }

        TArray<double> Hips;
        Hips.SetNumZeroed(Count);
        for (int32 I=0; I<Count; ++I)
        {
            // Use ground elevation relative to the authored ankle baseline. With
            // neither foot down, average the terrain under the current stride
            // while retaining the take's swing/jump arc.
            double Sum=0, W=0, SupportSum=0, SupportW=0;
            for (int32 Side=0; Side<2; ++Side)
            {
                const FTarget& G=T[Side][I];
                if (!G.Ground.Hit) continue;
                const FLegPose& L=Input[I].Leg[Side];
                Sum += G.Offset + FMath::Max(0., L.Height-O.Ankle[Side]);
                ++W;
                SupportSum += G.Contact*(G.Position.Z-L.Foot.GetLocation().Z);
                SupportW += G.Contact;
            }
            const double Swing=W>0 ? Sum/W : 0.;
            const double Support=SupportW>0 ? SupportSum/SupportW : Swing;
            Hips[I]=FMath::Clamp(FMath::Lerp(Swing, Support, FMath::Min(1., SupportW)), -O.HipLimit, O.HipLimit);
        }
        const int32 Radius=FMath::Clamp(FMath::RoundToInt(.14/O.Dt),1,24);
        for (int32 I=0; I<Count; ++I)
        {
            const FSample& S=Input[I];
            double Sum=0, Total=0;
            for (int32 J=FMath::Max(0,I-Radius); J<=FMath::Min(Count-1,I+Radius); ++J)
            {
                const double W=Radius+1-FMath::Abs(I-J); Sum+=Hips[J]*W; Total+=W;
            }
            const double Hip=Sum/Total;
            double CorrectedHip=Hip;
            for (int32 Side=0; Side<2; ++Side)
            {
                const FTarget& G=T[Side][I];
                if (G.Contact <= 0.) continue;
                const FLegPose& L=S.Leg[Side];
                const FVector H=L.Thigh.GetLocation();
                if (G.Position.Equals(L.Foot.GetLocation()+FVector(0,0,Hip),.01)) continue;
                const double MaxReach=FVector::Distance(H,L.Knee.GetLocation())+
                    FVector::Distance(L.Knee.GetLocation(), L.Foot.GetLocation())-.15;
                const double XY=FVector::Dist2D(H,G.Position);
                const double Upper=G.Position.Z-H.Z+FMath::Sqrt(FMath::Max(0., MaxReach*MaxReach-XY*XY));
                CorrectedHip=FMath::Min(CorrectedHip, FMath::Lerp(Hip, Upper, G.Contact));
            }
            CorrectedHip=FMath::Clamp(CorrectedHip,-O.HipLimit,O.HipLimit);
            const FVector Shift(0,0,CorrectedHip);
            FTransform Raised=S.Pelvis; Raised.AddToTranslation(Shift);
            FKeys& K=Out[I];
            K.Pelvis=Delta(Raised.GetRelativeTransform(S.Parent),S.Pelvis.GetRelativeTransform(S.Parent));
            for (int32 Side=0; Side<2; ++Side)
            {
                const FLegPose& L=S.Leg[Side];
                const FTarget& G=T[Side][I];
                const FVector Original=L.Foot.GetLocation()+Shift;
                FVector Goal=FMath::Lerp(Original,G.Position,G.Contact);
                if (G.Ground.Hit)
                {
                    // Lift a swing foot only enough to clear the local tread.
                    Goal.Z=FMath::Max(Goal.Z,FMath::Min(G.Ground.Point.Z+O.Ankle[Side],Original.Z+30.));
                }
                SolveLeg(L,S.Pelvis,Raised,Goal,G.Ground.Normal,O.Tilt,G.Contact,K,Side,R);
                R.MaxAngle=FMath::Max(R.MaxAngle,FMath::Max3(K.Thigh[Side].GetRotation().GetAngle(),
                    K.Knee[Side].GetRotation().GetAngle(),K.Foot[Side].GetRotation().GetAngle()));
            }
            R.MaxTranslation=FMath::Max(R.MaxTranslation,K.Pelvis.GetTranslation().Size());
        }
        return R;
    }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimData/IAnimationDataModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainFootingMathTest,"TerrainFooting.Solve.SlopeAndSteps",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FTerrainFootingMathTest::RunTest(const FString&)
{
    using namespace TerrainFooting;
    TArray<FSample> Samples;
    for (int32 I=0; I<31; ++I)
    {
        auto& S=Samples.AddDefaulted_GetRef(); S.Pelvis.SetLocation(FVector(0,0,90));
        for (int32 Side=0; Side<2; ++Side)
        {
            auto& L=S.Leg[Side]; const double Y=Side==0 ? -12 : 12;
            L.Thigh.SetLocation(FVector(0,Y,90)); L.Knee.SetLocation(FVector(7,Y,49));
            L.Foot.SetLocation(FVector(0,Y,8)); L.Height=8;
        }
    }
    TArray<FKeys> Key;
    const auto Flat=Solve(Samples,FOptions(),[](const FVector& P,const FVector&)
    { return FGround{FVector(P.X,P.Y,0),FVector::UpVector,true}; },Key);
    TestTrue(TEXT("Flat ground is identity"),Flat.MaxTranslation<.01 && Flat.MaxAngle<.001);
    const auto Missing=Solve(Samples,FOptions(),[](const FVector&,const FVector&) { return FGround{}; },Key);
    TestEqual(TEXT("Missing collision stays unchanged"),Missing.ProbeHits,0);
    const auto Raised=Solve(Samples,FOptions(),[](const FVector& P,const FVector&)
    { return FGround{FVector(P.X,P.Y,P.Y<0 ? 14 : 27),FVector::UpVector,true}; },Key);
    TestEqual(TEXT("Two planted spans"),Raised.Plants,2);
    const auto& S=Samples[15]; const auto& K=Key[15];
    FTransform PH=S.Pelvis; PH.AddToTranslation(K.Pelvis.GetLocation());
    for (int32 Side=0; Side<2; ++Side)
    {
        const auto& L=S.Leg[Side];
        const FTransform H=EncodeDelta(L.Thigh.GetRelativeTransform(S.Pelvis),K.Thigh[Side])*PH;
        const FTransform B=EncodeDelta(L.Knee.GetRelativeTransform(L.Thigh),K.Knee[Side])*H;
        const FTransform F=EncodeDelta(L.Foot.GetRelativeTransform(L.Knee),K.Foot[Side])*B;
        TestTrue(TEXT("Solved ankle reaches its tread"),FMath::IsNearlyEqual(F.GetLocation().Z,Side==0?22.:35.,.15));
        TestTrue(TEXT("Leg length preserved"),FMath::IsNearlyEqual(FVector::Distance(H.GetLocation(),B.GetLocation()),FVector::Distance(L.Thigh.GetLocation(),L.Knee.GetLocation()),.01));
    }
    const FVector Normal=FVector(-.3,0,1).GetSafeNormal();
    Solve(Samples,FOptions(),[&](const FVector& P,const FVector&)
    { return FGround{FVector(P.X,P.Y,16),Normal,true}; },Key);
    const auto& L=S.Leg[0];
    const FTransform H=EncodeDelta(L.Thigh.GetRelativeTransform(S.Pelvis),Key[15].Thigh[0])*PH;
    const FTransform B=EncodeDelta(L.Knee.GetRelativeTransform(L.Thigh),Key[15].Knee[0])*H;
    const FTransform F=EncodeDelta(L.Foot.GetRelativeTransform(L.Knee),Key[15].Foot[0])*B;
    TestTrue(TEXT("Slope tilts the foot"),F.GetRotation().RotateVector(FVector::UpVector).Equals(Normal,.01));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainFootingCurveTest,"TerrainFooting.Curves.BakeEditApply",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FTerrainFootingCurveTest::RunTest(const FString&){
 using namespace TerrainFooting;
 auto* Mesh=NewObject<USkeletalMesh>();
 auto* Skel=NewObject<USkeleton>();
 const TArray<FName> Bones={"pelvis","thigh_l","calf_l","foot_l","thigh_r","calf_r","foot_r"};
 {FReferenceSkeletonModifier Mod(Mesh->GetRefSkeleton(),Skel);
  Mod.Add(FMeshBoneInfo("root","root",INDEX_NONE),FTransform::Identity);
  const int Parents[]={0,1,2,3,1,5,6};
  for(int I=0;I<7;++I)Mod.Add(FMeshBoneInfo(Bones[I],Bones[I].ToString(),Parents[I]),FTransform(FRotator(2,7,3),FVector(3,4,10+I)));
 }
 if(!TestTrue(TEXT("Reference hierarchy"),Skel->MergeAllBonesToBoneTree(Mesh,false)))return false;
 auto* A=NewObject<UAnimSequence>(GetTransientPackage(),TEXT("AN_TerrainFooting_CurveSmoke"));
 TArray<FKeys> Keys;Keys.SetNum(4);
 for(int I=0;I<4;++I){Keys[I].Pelvis.SetTranslation(FVector(1,2,I*2));Keys[I].Foot[0].SetRotation(FRotator(2+I,4-I,5+I).Quaternion());}
 if(!TestTrue(TEXT("Create original additive tracks"),WriteAdditive(*A,*Skel,Bones,FFrameRate(30,1),Keys)))return false;
 const auto* M=A->GetDataModel();const FFrameNumber Frame(2);
 const auto HipBefore=M->GetBoneTrackTransform(Bones[0],Frame);
 const auto FootBefore=M->GetBoneTrackTransform(Bones[3],Frame);
 TestTrue(TEXT("Expose curves on existing bake"),TerrainCurves(*A,false,false));
 TestEqual(TEXT("Six local channels on all seven bones"),M->GetFloatCurves().Num(),42);
 TestTrue(TEXT("Exposing does not change bone keys"),M->GetBoneTrackTransform(Bones[0],Frame).Equals(HipBefore,1.e-6));
 const auto Id=CurveId(Bones[0],2);const auto* Curve=M->FindFloatCurve(Id);
 if(!TestNotNull(TEXT("Pelvis Z curve"),Curve))return false;
 TestEqual(TEXT("Curve contains original offset"),Curve->FloatCurve.Eval(2.f/30),4.f);
 TestTrue(TEXT("No-op apply"),TerrainCurves(*A,true,false));
 TestTrue(TEXT("No-op keeps rotated foot key"),M->GetBoneTrackTransform(Bones[3],Frame).Equals(FootBefore,1.e-5));
 TArray<FRichCurveKey> Changed=Curve->FloatCurve.GetCopyOfKeys();
 Changed[2].Value+=3.f;
 TestTrue(TEXT("Curves accept hand edit"),A->GetController().SetCurveKeys(Id,Changed,false));
 TestTrue(TEXT("Apply edited offset"),TerrainCurves(*A,true,true));
 TestTrue(TEXT("Local bone key changes by exactly 3 cm"),M->GetBoneTrackTransform(Bones[0],Frame).GetLocation().Equals(HipBefore.GetLocation()+FVector(0,0,3),1.e-5));
 TestTrue(TEXT("Other bone unaffected"),M->GetBoneTrackTransform(Bones[3],Frame).Equals(FootBefore,1.e-5));
 TestTrue(TEXT("Preserves frame count rate and additive mode"),M->GetNumberOfKeys()==4&&M->GetFrameRate()==FFrameRate(30,1)&&A->IsValidAdditive());
 return true;
}
#endif

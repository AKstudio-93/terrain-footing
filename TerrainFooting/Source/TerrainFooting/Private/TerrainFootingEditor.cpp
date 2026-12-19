#include "TerrainFootingEditor.h"
#include "TerrainFootingSettings.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "AnimationToolMenuContext.h"
#include "IAnimationEditor.h"
#include "IPersonaToolkit.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "ISequencer.h"
#include "LevelSequence.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "MovieScene.h"
#include "MovieSceneBinding.h"
#include "ScopedTransaction.h"
#include "Sections/MovieSceneSkeletalAnimationSection.h"
#include "SequencerToolMenuContext.h"
#include "ToolMenus.h"
#include "Tracks/MovieSceneSkeletalAnimationTrack.h"
#include "UObject/Package.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SequencerTerrainFooting"

namespace TerrainFooting
{
    static const FText LayerName = LOCTEXT("Layer", "Terrain Footing");

    FGround ProbeWorld(UWorld& World, const FCollisionQueryParams& Query, ECollisionChannel Channel,
        const FVector& Position, const FVector& Forward, double Height, double MinNormalZ)
    {
        const auto Trace = [&](FVector P)
        {
            FHitResult H;
            FGround G;
            const FVector Z(0,0,Height);
            if (World.LineTraceSingleByChannel(H,P+Z,P-Z,Channel,Query) && !H.bStartPenetrating && H.ImpactNormal.Z >= MinNormalZ)
            { G.Point=H.ImpactPoint; G.Normal=H.ImpactNormal.GetSafeNormal(); G.Hit=true; }
            return G;
        };
        FGround Center=Trace(Position);
        if (!Center.Hit) return Center;
        const FVector Fwd=FVector(Forward.X,Forward.Y,0).GetSafeNormal();
        if (Fwd.IsNearlyZero()) return Center;
        const FGround Toe=Trace(Position+Fwd*13.);
        const FGround Heel=Trace(Position-Fwd*6.);
        // At a stair nosing, do not infer a slope from two different treads.
        // Leave the foot aligned to the center tread and avoid its upper edge.
        for (const FGround* Sample : { &Toe, &Heel })
        {
            if (!Sample->Hit) continue;
            const FVector D=Sample->Point-Center.Point;
            const double Error=FVector::DotProduct(D,Center.Normal);
            if (FMath::Abs(Error)>3. && Sample->Point.Z>Center.Point.Z && Sample->Point.Z-Center.Point.Z<=25.)
            { Center.Point.Z=Sample->Point.Z; Center.Normal=Sample->Normal; }
        }
        return Center;
    }

    bool WriteAdditive(UAnimSequence& Anim, USkeleton& Skeleton, const TArray<FName>& Bones,
        FFrameRate Rate, const TArray<FKeys>& Keys)
    {
        if (Bones.Num()!=7 || Keys.Num()<2) return false;
        const FReferenceSkeleton& Ref=Skeleton.GetReferenceSkeleton();
        TArray<int32> Indices;
        for (const FName Bone : Bones)
        {
            const int32 Index=Ref.FindBoneIndex(Bone);
            if (Index==INDEX_NONE) return false;
            Indices.Add(Index);
        }
        Anim.SetSkeleton(&Skeleton);
        Anim.AdditiveAnimType=AAT_LocalSpaceBase;
        Anim.RefPoseType=ABPT_RefPose;
        Anim.bEnableRootMotion=false;
        Anim.bForceRootLock=false;
        IAnimationDataController& D=Anim.GetController();
        D.InitializeModel();
        D.OpenBracket(LOCTEXT("Write","Write terrain correction"),false);
        D.SetFrameRate(Rate,false);
        D.SetNumberOfFrames(FFrameNumber(Keys.Num()-1),false);
        bool Ok=true;
        for (int32 J=0; J<Bones.Num(); ++J)
        {
            TArray<FVector3f> P, S;
            TArray<FQuat4f> Q;
            P.Reserve(Keys.Num()); S.Reserve(Keys.Num()); Q.Reserve(Keys.Num());
            for (const FKeys& K : Keys)
            {
                const FTransform* Channels[]={&K.Pelvis,&K.Thigh[0],&K.Knee[0],&K.Foot[0],
                    &K.Thigh[1],&K.Knee[1],&K.Foot[1]};
                const FTransform Encoded=EncodeDelta(Ref.GetRefBonePose()[Indices[J]],*Channels[J]);
                P.Add(FVector3f(Encoded.GetTranslation())); Q.Add(FQuat4f(Encoded.GetRotation()));
                S.Add(FVector3f(Encoded.GetScale3D()));
            }
            Ok &= D.AddBoneCurve(Bones[J],false) && D.SetBoneTrackKeys(Bones[J],P,Q,S,false);
        }
        D.NotifyPopulated();
        D.CloseBracket(false);
        return Ok && Anim.IsValidAdditive();
    }


static bool TerrainClip(const UAnimSequence& A){
 return A.GetName().StartsWith(TEXT("AN_TerrainFooting_")) && A.IsValidAdditive() && A.GetAdditiveAnimType()==AAT_LocalSpaceBase && A.RefPoseType==ABPT_RefPose && A.GetSkeleton() && A.GetDataModel() && A.GetDataModel()->GetNumBoneTracks()==7;
}
static FAnimationCurveIdentifier CurveId(FName Bone,int C){
 static const TCHAR* Labels[]={TEXT("X_cm"),TEXT("Y_cm"),TEXT("Z_cm"),TEXT("Roll_deg"),TEXT("Pitch_deg"),TEXT("Yaw_deg")};
 return {FName(*FString::Printf(TEXT("TF_%s_%s"),*Bone.ToString(),Labels[C])),ERawCurveTrackTypes::RCT_Float};
}
static bool HasCurves(const UAnimSequence& A){
 if(!TerrainClip(A))return false;
 TArray<FName> Names;A.GetDataModel()->GetBoneTrackNames(Names);
 for(FName N:Names)for(int C=0;C<6;++C)if(A.GetDataModel()->FindFloatCurve(CurveId(N,C)))return true;
 return false;
}
static void GetOffsets(const FTransform& Key,const FTransform& Ref,double (&Out)[6]){
 const FVector P=Key.GetLocation()-Ref.GetLocation();
 const FRotator R=(Key.GetRotation()*Ref.GetRotation().Inverse()).GetNormalized().Rotator();
 Out[0]=P.X;Out[1]=P.Y;Out[2]=P.Z;Out[3]=R.Roll;Out[4]=R.Pitch;Out[5]=R.Yaw;
}
static bool TerrainCurves(UAnimSequence& A,bool Apply,bool Undo){
 if(!TerrainClip(A)||HasCurves(A)!=Apply)return false;
 const auto* M=A.GetDataModel();const auto& Ref=A.GetSkeleton()->GetReferenceSkeleton();
 const int N=M->GetNumberOfKeys();const double Step=M->GetFrameRate().AsInterval();if(N<2||!FMath::IsFinite(Step)||Step<=0)return false;
 struct FEdit{FName Bone;TArray<FRichCurveKey> Keys[6];TArray<FVector3f>P,S;TArray<FQuat4f>Q;bool Changed=false;};
 TArray<FName> Bones;M->GetBoneTrackNames(Bones);TArray<FEdit> Edits;
 for(FName Bone:Bones){
  const int Idx=Ref.FindBoneIndex(Bone);if(Idx==INDEX_NONE)return false;
  const auto& R=Ref.GetRefBonePose()[Idx];auto& E=Edits.AddDefaulted_GetRef();E.Bone=Bone;
  const FFloatCurve* Tracks[6]={};double Prev[6]={};if(Apply)for(int C=0;C<6;++C)Tracks[C]=M->FindFloatCurve(CurveId(Bone,C));
  for(int I=0;I<N;++I){
   const auto Original=M->GetBoneTrackTransform(Bone,FFrameNumber(I));double V[6];GetOffsets(Original,R,V);
   for(int C=0;C<6;++C){
    if(Apply&&Tracks[C]&&Tracks[C]->FloatCurve.GetNumKeys()>0)V[C]=Tracks[C]->FloatCurve.Eval(float(I*Step));
    if(!FMath::IsFinite(V[C])||FMath::Abs(V[C])>100000.)return false;
    if(!Apply){
     if(I&&C>=3)V[C]=Prev[C]+FMath::FindDeltaAngleDegrees(Prev[C],V[C]);
     Prev[C]=V[C];FRichCurveKey K(float(I*Step),float(V[C]));K.InterpMode=RCIM_Linear;E.Keys[C].Add(K);
    }
   }
   if(Apply){
    auto T=EncodeDelta(R,FTransform(FRotator(V[4],V[5],V[3]),FVector(V[0],V[1],V[2])));T.SetScale3D(Original.GetScale3D());
    E.Changed|=!T.Equals(Original,1.e-5);E.P.Add(FVector3f(T.GetLocation()));E.Q.Add(FQuat4f(T.GetRotation()));E.S.Add(FVector3f(T.GetScale3D()));
   }
  }
  if(!Apply)for(auto& Keys:E.Keys){
   const float First=Keys[0].Value;
   if(!Keys.ContainsByPredicate([First](const FRichCurveKey& K){return !FMath::IsNearlyEqual(K.Value,First,1.e-6f);})){
    const auto Last=Keys.Last();Keys.SetNum(1);Keys.Add(Last);
   }
  }
 }
 if(Apply&&!Edits.ContainsByPredicate([](const FEdit& E){return E.Changed;}))return true;
 if(Undo)A.Modify();auto& D=A.GetController();
 D.OpenBracket(Apply?LOCTEXT("ApplyBracket","Apply Terrain Curves"):LOCTEXT("ShowBracket","Show Terrain Curves"),Undo);
 bool Ok=true;
 for(const auto& E:Edits){
  if(Apply){if(E.Changed)Ok&=D.SetBoneTrackKeys(E.Bone,E.P,E.Q,E.S,Undo);}
  else for(int C=0;C<6;++C){const auto Id=CurveId(E.Bone,C);Ok&=D.AddCurve(Id,AACF_Editable,Undo)&&D.SetCurveKeys(Id,E.Keys[C],Undo);}
 }
 D.CloseBracket(Undo);if(Ok)A.MarkPackageDirty();return Ok;
}
    UMovieSceneSkeletalAnimationSection* AddLayer(UMovieSceneSkeletalAnimationTrack& Track,
        UAnimSequence& Anim, FFrameNumber Start, FFrameNumber End, FName Slot)
    {
        Track.Modify();
        // Allocate explicitly so Unreal doesn't slide a generated layer into a free time slot.
        int32 Row=0;
        for (const UMovieSceneSection* Section : Track.GetAllSections()) Row=FMath::Max(Row,Section->GetRowIndex()+1);
        auto* Layer=CastChecked<UMovieSceneSkeletalAnimationSection>(Track.CreateNewSection());
        Layer->SetFlags(RF_Transactional);
        Layer->Params.Animation=&Anim;
        Layer->Params.SlotName=Slot;
        Layer->Params.bSkipAnimNotifiers=true;
        Layer->Params.Weight.SetDefault(1.f);
        Layer->SetRowIndex(Row);
        Layer->SetRange(TRange<FFrameNumber>(Start,End));
        Layer->SetCompletionMode(EMovieSceneCompletionMode::RestoreState);
        Layer->Easing.bManualEaseIn=true;
        Layer->Easing.bManualEaseOut=true;
        Track.AddSection(*Layer);
        Track.SetTrackRowDisplayName(LayerName, Row);
        return Layer;
    }

    struct FChain
    {
        int32 Thigh=INDEX_NONE, Knee=INDEX_NONE, Foot=INDEX_NONE, Ball=INDEX_NONE;
        FVector RefForward;
        double Ankle=0;
    };

    static void Explain(const FText& Reason) { FMessageDialog::Open(EAppMsgType::Ok,Reason,LayerName); }

    static void Bake(TWeakPtr<ISequencer> Weak, bool bQuiet)
    {
        const auto ReportMessage=[bQuiet](const FText& T) { if (bQuiet) { UE_LOG(LogTemp, Display, TEXT("Terrain Footing: %s"),*T.ToString()); } else { Explain(T); } };
        const TSharedPtr<ISequencer> Seq=Weak.Pin();
        if (!Seq || !Seq->IsAllowedToChange()) return;
        auto* Focus=Cast<ULevelSequence>(Seq->GetFocusedMovieSceneSequence());
        UMovieScene* Scene=Focus ? Focus->GetMovieScene() : nullptr;
        if (!Scene || Scene->IsReadOnly()) return;
        if (Focus!=Seq->GetRootMovieSceneSequence())
        { ReportMessage(LOCTEXT("RootOnly","Open the Level Sequence directly to bake its body clip. Nested shots are not supported in this version.")); return; }
        if (Seq->GetPlaybackStatus()==EMovieScenePlayerStatus::Playing)
        { ReportMessage(LOCTEXT("Stop","Stop playback or recording before baking terrain.")); return; }
        TArray<UMovieSceneSection*> Selected;
        Seq->GetSelectedSections(Selected);
        auto* Source=Selected.Num()==1 ? Cast<UMovieSceneSkeletalAnimationSection>(Selected[0]) : nullptr;
        auto* Track=Source ? Cast<UMovieSceneSkeletalAnimationTrack>(Source->GetOuter()) : nullptr;
        if (!Source || !Track || !Source->Params.Animation || Source->Params.Animation->IsValidAdditive() ||
            !Source->IsActive() || Track->IsEvalDisabled() || Track->IsRowEvalDisabled(Source->GetRowIndex()) ||
            !Source->HasStartFrame() || !Source->HasEndFrame())
        { ReportMessage(LOCTEXT("Select","Select one active, non-additive Body animation clip in the Sequencer timeline.")); return; }

        FGuid Binding;
        for (const FMovieSceneBinding& Entry : static_cast<const UMovieScene*>(Scene)->GetBindings())
        {
            if (Entry.GetTracks().Contains(Track)) { Binding=Entry.GetObjectGuid(); break; }
        }
        if (!Binding.IsValid())
        { ReportMessage(LOCTEXT("Bind","The selected clip has no character binding.")); return; }
        FFrameNumber Start=Source->GetInclusiveStartFrame(), End=Source->GetExclusiveEndFrame();
        const TRange<FFrameNumber> Selection=Seq->GetSelectionRange();
        if (Selection.HasLowerBound() && Selection.HasUpperBound() && !Selection.IsEmpty())
        { Start=FMath::Max(Start,Selection.GetLowerBoundValue()); End=FMath::Min(End,Selection.GetUpperBoundValue()); }
        for (UMovieSceneSection* Section : Track->GetAllSections())
        {
            if (Section!=Source && Section->GetRange().Overlaps(TRange<FFrameNumber>(Start,End)) &&
                Track->GetTrackRowDisplayName(Section->GetRowIndex()).EqualTo(LayerName))
            { ReportMessage(LOCTEXT("Existing","This range already has a Terrain Footing layer. Remove its section before rebaking so the new correction isn't baked over the previous one.")); return; }
        }
        const FFrameRate Rate=Scene->GetDisplayRate(), Tick=Scene->GetTickResolution();
        const double Span=FFrameRate::TransformTime(FFrameTime(End-Start),Tick,Rate).AsDecimal();
        if (Span < 2 || Span > 9000)
        { ReportMessage(LOCTEXT("Range","Use a clip or Sequencer selection range between 2 and 9,000 display frames.")); return; }
        const int32 Steps=FMath::CeilToInt(Span);
        const FString SourcePath=Focus->GetOutermost()->GetName();
        if (!SourcePath.StartsWith(TEXT("/Game/")))
        { ReportMessage(LOCTEXT("SaveLevelSequence","Save the Level Sequence under the project's Content folder before baking.")); return; }

        const auto& Settings=*GetDefault<UTerrainFootingSettings>();
        TArray<FSample> Samples;
        Samples.Reserve(Steps+1);
        TArray<FName> Bones;
        USkeletalMeshComponent* Mesh=nullptr;
        USkeleton* Skeleton=nullptr;
        FOptions O;
        O.Dt=Rate.AsInterval(); O.PlantHeight=Settings.PlantHeight; O.Blend=Settings.PlantBlendTime;
        O.HipLimit=Settings.MaxHipShift; O.Drift=Settings.MaxPlantDrift; O.Tilt=Settings.MaxFootTilt;
        FChain Legs[2];
        int32 Pelvis=INDEX_NONE, PelvisParent=INDEX_NONE;
        TArray<FGround> Terrain[2];
        for (auto& Array : Terrain) Array.Reserve(Steps+1);
        FText Failure;
        bool Cancelled=false;
        {
            const FFrameTime Was=Seq->GetLocalTime().Time;
            Seq->EnterSilentMode();
            FScopedSlowTask Progress(float(Steps+1),LOCTEXT("Sampling","Sampling body motion and nearby terrain"));
            if (!bQuiet) Progress.MakeDialogDelayed(.3f,true);
            for (int32 I=0; I<=Steps; ++I)
            {
                if (Progress.ShouldCancel()) { Cancelled=true; break; }
                Progress.EnterProgressFrame();
                const FFrameTime T=FMath::Min(FFrameTime(End)-FFrameTime(0,.01f),
                    FFrameTime(Start)+FFrameRate::TransformTime(FFrameTime(I),Rate,Tick));
                Seq->SetLocalTimeDirectly(T,false);
                Seq->ForceEvaluate();
                const auto Bound=Seq->FindObjectsInCurrentSequence(Binding);
                if (I==0)
                {
                    TArray<USkeletalMeshComponent*> Candidates;
                    for (TWeakObjectPtr<> Object : Bound)
                    {
                        if (auto* C=Cast<USkeletalMeshComponent>(Object.Get())) Candidates.AddUnique(C);
                        else if (auto* Actor=Cast<AActor>(Object.Get()))
                        {
                            TInlineComponentArray<USkeletalMeshComponent*> Components(Actor);
                            for (auto* Component : Components) Candidates.AddUnique(Component);
                        }
                    }
                    const USkeleton* SourceSkeleton=Source->Params.Animation->GetSkeleton();
                    Candidates.RemoveAll([&](USkeletalMeshComponent* C)
                    {
                        auto* Skel=C->GetSkeletalMeshAsset();
                        return !Skel || Skel->GetSkeleton()!=SourceSkeleton || C->LeaderPoseComponent.IsValid();
                    });
                    if (Candidates.Num()!=1)
                    { Failure=LOCTEXT("BodyBinding","Bind the selected animation directly to the character's Body skeletal mesh component. The tool couldn't identify exactly one compatible Body mesh."); break; }
                    Mesh=Candidates[0]; Skeleton=Mesh->GetSkeletalMeshAsset()->GetSkeleton();
                    const auto& Ref=Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
                    Pelvis=Ref.FindBoneIndex(Settings.Pelvis);
                    if (Pelvis>=0) PelvisParent=Ref.GetParentIndex(Pelvis);
                    Bones.Add(Settings.Pelvis);
                    if (PelvisParent<0)
                    { Failure=LOCTEXT("PelvisBone","No supported pelvis bone. Check the bone names in Project Settings > Plugins > Sequencer Terrain Footing."); break; }
                    TArray<FTransform> Rest;
                    for (int32 B=0; B<Ref.GetNum(); ++B)
                    {
                        const int32 Parent=Ref.GetParentIndex(B);
                        Rest.Add(Parent>=0 ? Ref.GetRefBonePose()[B]*Rest[Parent] : Ref.GetRefBonePose()[B]);
                    }
                    for (int32 Side=0; Side<2; ++Side)
                    {
                        FChain& L=Legs[Side];
                        L.Foot=Ref.FindBoneIndex(Side==0 ? Settings.LeftFoot : Settings.RightFoot);
                        L.Ball=Ref.FindBoneIndex(Side==0 ? Settings.LeftBall : Settings.RightBall);
                        if (L.Foot>=0) L.Knee=Ref.GetParentIndex(L.Foot);
                        if (L.Knee>=0) L.Thigh=Ref.GetParentIndex(L.Knee);
                        if (L.Thigh<0 || Ref.GetParentIndex(L.Thigh)!=Pelvis)
                        { Failure=LOCTEXT("Chain","Expected pelvis > thigh > calf > foot on both legs. Check the bone settings; extra links in the leg chain are not supported."); break; }
                        Bones.Append({Ref.GetBoneName(L.Thigh),Ref.GetBoneName(L.Knee),Ref.GetBoneName(L.Foot)});
                        L.Ankle=FMath::Clamp(Rest[L.Foot].GetLocation().Z-Rest[0].GetLocation().Z,1.,35.);
                        L.RefForward=FVector::ForwardVector;
                        if (L.Ball>=0)
                            L.RefForward=Rest[L.Foot].InverseTransformVectorNoScale(Rest[L.Ball].GetLocation()-Rest[L.Foot].GetLocation()).GetSafeNormal();
                        O.Ankle[Side]=L.Ankle*Mesh->GetComponentScale().Z+Settings.SoleOffset;
                    }
                    if (!Failure.IsEmpty()) break;
                }
                if (!IsValid(Mesh) || !Mesh->IsRegistered() || !Mesh->GetWorld())
                { Failure=LOCTEXT("Missing","The Body mesh wasn't available across the whole range. Check the spawn track."); break; }
                Mesh->HandleExistingParallelEvaluationTask(true,true);
                Mesh->TickAnimation(0.f,false);
                Mesh->RefreshBoneTransforms();
                const auto& Space=Mesh->GetComponentSpaceTransforms();
                const FTransform CTW=Mesh->GetComponentTransform();
                if (Space.Num()<=FMath::Max3(Pelvis,Legs[0].Foot,Legs[1].Foot) || CTW.ContainsNaN() ||
                    CTW.GetScale3D().GetMin()<=0 || !CTW.GetScale3D().Equals(FVector(CTW.GetScale3D().X),.001))
                { Failure=LOCTEXT("PoseUnavailable","The mesh pose is unavailable, or the actor has mirrored or non-uniform scale. Use uniform positive scale."); break; }
                auto& S=Samples.AddDefaulted_GetRef();
                S.Pelvis=Space[Pelvis]*CTW; S.Parent=Space[PelvisParent]*CTW;
                FCollisionQueryParams Query(SCENE_QUERY_STAT(TerrainFooting),true,Mesh->GetOwner());
                Query.AddIgnoredComponent(Mesh);
                for (int32 Side=0; Side<2; ++Side)
                {
                    const FChain& L=Legs[Side]; auto& P=S.Leg[Side];
                    P.Thigh=Space[L.Thigh]*CTW; P.Knee=Space[L.Knee]*CTW; P.Foot=Space[L.Foot]*CTW;
                    P.Forward=L.Ball>=0 ? P.Foot.TransformVectorNoScale(L.RefForward) : CTW.GetRotation().GetForwardVector();
                    P.Height=P.Foot.GetLocation().Z-(Space[0]*CTW).GetLocation().Z;
                    Terrain[Side].Add(ProbeWorld(*Mesh->GetWorld(),Query,Settings.TraceChannel,
                        P.Foot.GetLocation(),P.Forward,Settings.ProbeHeight,FMath::Cos(FMath::DegreesToRadians(Settings.MaxSlope))));
                }
            }
            Seq->SetLocalTimeDirectly(Was,false);
            Seq->ExitSilentMode();
            Seq->ForceEvaluate();
        }
        if (Cancelled) return;
        if (!Failure.IsEmpty()) { ReportMessage(Failure); return; }
        TArray<FKeys> Keys;
        int32 N=0;
        const FReport Report=Solve(Samples,O,[&](const FVector&,const FVector&)
        { const int32 J=N++; return Terrain[J/Samples.Num()][J%Samples.Num()]; },Keys);

        if (!Report.ProbeHits)
        { ReportMessage(LOCTEXT("NoHits","No walkable ground was hit near the feet. Check landscape or stair collision and the trace channel in Terrain Footing settings. No layer was created.")); return; }
        if (Report.MaxTranslation < .05 && Report.MaxAngle < .001)
        { ReportMessage(LOCTEXT("NoChange","No terrain correction was needed for this range. No layer was created.")); return; }
        FString PackageName, AssetName;
        FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get().CreateUniqueAssetName(
            FPackageName::GetLongPackagePath(SourcePath)/TEXT("AN_TerrainFooting_")+Source->Params.Animation->GetName(),
            TEXT(""),PackageName,AssetName);
        UPackage* Package=CreatePackage(*PackageName);
        auto* Anim=NewObject<UAnimSequence>(Package,*AssetName,RF_Transactional);
        if (!WriteAdditive(*Anim,*Skeleton,Bones,Rate,Keys))
        { ReportMessage(LOCTEXT("FailedWrite","Unreal couldn't create the additive animation. No layer was added.")); return; }
        if (!TerrainCurves(*Anim,false,false)) UE_LOG(LogTemp,Warning,TEXT("Terrain Footing: could not expose edit curves."));
        Anim->SetFlags(RF_Public|RF_Standalone);
        FAssetRegistryModule::AssetCreated(Anim);
        Anim->MarkPackageDirty();

        {
            const FScopedTransaction Transaction(LOCTEXT("Transaction","Add Terrain Footing layer"));
            Scene->Modify();
            auto* Layer=AddLayer(*Track,*Anim,Start,End,Source->Params.SlotName);
            Seq->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
            Seq->EmptySelection(); Seq->SelectSection(Layer);
        }
        FString Result=FString::Printf(TEXT("Added Terrain Footing: %d sampled frames and %d foot plants. Save All to keep the additive asset and sequence changes."),
            Samples.Num(),Report.Plants);
        if (!Report.Plants) Result+=TEXT("\nNo stable foot plants were detected. Review the pass or increase Plant Height for this take.");
        if (Report.Unreachable) Result+=FString::Printf(TEXT("\n%d planted foot samples exceeded leg reach. Review these steps; the pass does not stretch limbs."),Report.Unreachable);
        ReportMessage(FText::FromString(Result));
    }
}

class FTerrainFootingModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FTerrainFootingModule::RegisterMenus));
    }

    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);

        auto* AssetMenu=UToolMenus::Get()->ExtendMenu("AssetEditor.AnimationEditor.MainMenu.Asset");
        auto& CS=AssetMenu->FindOrAddSection("TerrainFooting.Curves",LOCTEXT("CurveSection","Terrain Footing"));
        CS.AddDynamicEntry("TerrainFooting.CurveActions",FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& S)
        {
            const auto* Ctx=S.FindContext<UAnimationToolMenuContext>();
            const auto Editor=Ctx ? Ctx->AnimationEditor.Pin() : TSharedPtr<IAnimationEditor>();
            auto* Anim=Editor ? Cast<UAnimSequence>(Editor->GetPersonaToolkit()->GetAnimationAsset()) : nullptr;
            if(!Anim||!TerrainFooting::TerrainClip(*Anim))return;
            const TWeakObjectPtr<UAnimSequence> Weak(Anim);
            const bool Apply=TerrainFooting::HasCurves(*Anim);
            const FText Label=Apply?LOCTEXT("ApplyTerrainCurves","Apply Terrain Curves"):LOCTEXT("ShowTerrainCurves","Show Terrain Curves");
            S.AddMenuEntry(Apply?FName("TerrainFooting.ApplyCurves"):FName("TerrainFooting.ShowCurves"),Label,
                Apply?LOCTEXT("ApplyTerrainTip","Write the edited curves back to the additive bone keys. Save the asset to keep them."):LOCTEXT("ShowTerrainTip","Expose this older bake as editable offset curves without changing the animation."),
                FSlateIcon(),FUIAction(FExecuteAction::CreateLambda([Weak,Apply,Label](){
                    if(auto* A=Weak.Get()){
                        const FScopedTransaction Tx(Label);
                        if(!TerrainFooting::TerrainCurves(*A,Apply,true))TerrainFooting::Explain(LOCTEXT("TerrainCurveError","The terrain edits could not be applied. Check the curve values."));
                    }
                })));
        }));
        auto* Menu=UToolMenus::Get()->ExtendMenu("Sequencer.MainToolBar");
        auto& Section=Menu->FindOrAddSection("TerrainFooting.ToolbarEnd",FText(),FToolMenuInsert(NAME_None,EToolMenuInsertType::Last));
        Section.AddDynamicEntry("TerrainFooting.Dynamic",FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& S)
        {
            const auto* Context=S.FindContext<USequencerToolMenuContext>();
            if (!Context) return;
            const auto Weak=Context->WeakSequencer;
            const auto Seq=Weak.Pin();
            if (!Seq || !Cast<ULevelSequence>(Seq->GetFocusedMovieSceneSequence())) return;
            const FText Label=LOCTEXT("Button","Terrain Footing");
            const FText Tip=LOCTEXT("Tip","Select a Body animation clip, then bake a removable additive foot and hip correction against the level's collision.");
            const FSlateIcon Icon(FAppStyle::GetAppStyleSetName(), "Icons.EditHierarchy");
            const auto Button=SNew(SButton)
                .ButtonStyle(FAppStyle::Get(), "SimpleButton")
                .ContentPadding(FMargin(6,2))
                .ToolTipText(Tip)
                .OnClicked_Lambda([Weak]()
                {
                    TerrainFooting::Bake(Weak,false);
                    return FReply::Handled();
                })
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,5,0)
                    [
                        SNew(SImage).Image(Icon.GetIcon())
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [
                        SNew(STextBlock).Text(Label).Font(FAppStyle::GetFontStyle("SmallFontBold"))
                            .ColorAndOpacity(FSlateColor::UseForeground())
                    ]
                ];
            S.AddEntry(FToolMenuEntry::InitWidget("TerrainFooting.Bake",Button,Label,true,true,false,Tip));
        }));
    }

    void ShutdownModule() override
    {
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
    }
};
IMPLEMENT_MODULE(FTerrainFootingModule,TerrainFooting)
#include "FootingAutomation.inl"
#undef LOCTEXT_NAMESPACE

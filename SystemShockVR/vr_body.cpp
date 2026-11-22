#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"
#include "SDK/Niagara_classes.hpp"
#include "SDK/PAWN_Hacker_Implant_classes.hpp"
#include "SDK/COMP_HackerInventory_classes.hpp"
#include "SDK/CH_Hacker_AnimBP_classes.hpp"
#include "SDK/WIDGET_VitalBars_classes.hpp"
#include "SDK/WIDGET_MediaDisplay_classes.hpp"
#include "SDK/WIDGET_Minimap_classes.hpp"
#include "SDK/WIDGET_HardwareButton_classes.hpp"
#include "SDK/WIDGET_UnreadMediaIcon_classes.hpp"
#include "SDK/WIDGET_Subtitles_classes.hpp"
#include "BridgeSDK/_BP_AccessCard_classes.hpp"

#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_LaserDot_classes.hpp"
#include "BridgeSDK/_BP_MFDMaskComponent_classes.hpp"
#include "BridgeSDK/_BP_HackerHardware_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_BP_DebugWidgetComponent_classes.hpp"
#include "BridgeSDK/_WIDGET_VRHUD_classes.hpp"

#include "BridgeSDK/_BP_VRMovementComponent_classes.hpp"

#include "vr_body.hpp"
#include "vr_minimap.hpp"
#include "vr_plugin_shared.hpp"
#include "vr_settings.hpp"
#include "vr_throwable_profiles.hpp"
#include "plugin_utils.hpp"
#include "sdk_bootstrap.hpp"

extern SDK::A_BP_VRBody_C* g_vr_body;

using namespace uevr;
using namespace SDK;

namespace {
// The data reader's place on MediaReaderSocket of the VR body mesh, so the wrist rings' screen
// faces the player. Set by hand in the running game.
constexpr FVector kMediaReaderLocation{ -0.32f, -1.39f, -0.51f };
constexpr FRotator kMediaReaderRotation{ 5.47f, 2.63f, -24.64f };

// Bones of the pawn's mesh whose physics bodies remove_pawn_forearm_bodies removes, together
// with every body below them: the roll bone, the hand and the fingers.
constexpr const wchar_t* kPawnForearmBones[] = { L"LeftForeArm", L"RightForeArm" };
}

// disables / enables collisions on close to body meshes to prevent unwanted collisions with the widget interation component trace
void VRBody::set_player_response_to_collision_channel(ECollisionChannel channel, ECollisionResponse response) {
    if (!UKismetSystemLibrary::IsValid(g_vr_body)) {
        API::get()->log_error("[vrbody][set_player_response_to_collision_channel] Invalid vr_body");
        return;
    }

    try {
        g_vr_body->HackerPawn()->CapsuleComponent->SetCollisionResponseToChannel(channel, response);
        g_vr_body->HackerPawn()->Mesh->SetCollisionResponseToChannel(channel, response);
        g_vr_body->HackerPawn()->ArmsMesh->SetCollisionResponseToChannel(channel, response);
        g_vr_body->HackerPawn()->WeaponMesh->SetCollisionResponseToChannel(channel, response);
        g_vr_body->VRBodyMesh()->SetCollisionResponseToChannel(channel, response);
    }
    catch (...) {
        API::get()->log_error("[vrbody][set_player_response_to_collision_channel] Exception");
    }
}


// Nothing in the game imports A_BP_VRBody_C, so the plugin loads the class itself before
// the spawn. Only the spawned actor then holds the class, so it is freed together with
// its imports at the title screen and read again from the mounted pak on the next level.
// The movement component scales the body and the camera to DefaultPlayerHeight. The value is
// stored first, so the component's own code sees the new height, then the components are
// adjusted to it.
void VRBody::apply_custom_vr_game_options(A_BP_VRBody_C* vr_body) {
    try {
        apply_physical_throw_flags(vr_body);
        auto* movement = vr_body != nullptr ? vr_body->VRMovementComponent() : nullptr;
        if (movement == nullptr) {
            API::get()->log_warn("[vr_body][apply_custom_vr_game_options] No VR body or movement component, nothing applied");
            return;
        }
        const float height = VRSettings::player_height();
        movement->DefaultPlayerHeight() = height;
        movement->AdjustComponentsToPlayerHeight(height);
        API::get()->log_warn("[vr_body][apply_custom_vr_game_options] Player height %.0f applied", height);
    }
    catch (...) {
        API::get()->log_error("[vr_body][apply_custom_vr_game_options] Exception");
    }
}

// Each follows its switch in ThrowableProfiles, which the plugin window changes.
void VRBody::apply_physical_throw_flags(A_BP_VRBody_C* vr_body) {
    if (vr_body == nullptr) {
        return;
    }
    const bool grenade = ThrowableProfiles::physical_grenade_throw();
    const bool mine = ThrowableProfiles::physical_mine_throw();
    vr_body->bPhysicalGrenadeThrow() = grenade;
    vr_body->bPhysicalMineThrow() = mine;
    API::get()->log_warn("[vr_body][apply_physical_throw_flags] bPhysicalGrenadeThrow=%d bPhysicalMineThrow=%d",
        grenade ? 1 : 0, mine ? 1 : 0);
}

A_BP_VRBody_C* VRBody::initialize_vr_body(APAWN_Hacker_Simple_C* pawn) {
    try {
        API::get()->log_warn("[vr_body][initialize_vr_body] Begin");
        UClass* vr_body_class = PluginUtils::load_class_for_bridge(
            L"/Game/Mods/VRBody/_BP_VRBody._BP_VRBody_C", A_BP_VRBody_C::BridgeClassRef()
        );
        if (vr_body_class == nullptr) {
            API::get()->log_error("[vr_body][initialize_vr_body] VR body class not loaded");
            return nullptr;
        }
        auto world = SdkBootstrap::get_world();

        const FVector pawn_location = pawn->K2_GetActorLocation();
        FTransform pawn_transform{};
        pawn_transform.Rotation = { 0.f, 0.f, 0.f, 1.f };
        pawn_transform.Translation = { pawn_location.X, pawn_location.Y, pawn_location.Z };
        pawn_transform.Scale3D = { 1.f, 1.f, 1.f };

        API::get()->log_warn("[vr_body][initialize_vr_body] Spawning VRBody BP actor");
        A_BP_VRBody_C* vr_body = (A_BP_VRBody_C*)UGameplayStatics::BeginDeferredActorSpawnFromClass(
            world, vr_body_class, pawn_transform, ESpawnActorCollisionHandlingMethod::AlwaysSpawn, nullptr
        );
        if (vr_body == nullptr) {
            API::get()->log_error("[vr_body][initialize_vr_body] Error spawning VRBody BP Actor");
            return nullptr;
        }

        // Before BeginPlay, so a throwable already in the hand at a load sees the flags.
        apply_physical_throw_flags(vr_body);
        UGameplayStatics::FinishSpawningActor(vr_body, pawn_transform);
        API::get()->log_warn("[vr_body][initialize_vr_body] Finishied spawning VRBody BP Actor");

        TArray<FName> actor_tags{};
        actor_tags.Data = (FName*)API::FMalloc::get()->malloc(1 * sizeof(FName));
        actor_tags.NumElements = 1;
        actor_tags.MaxElements = 1;
        actor_tags.Data[0] = UKismetStringLibrary::Conv_StringToName(L"VRModActor");

        vr_body->Tags = actor_tags;
        API::get()->log_warn("[vr_body][initialize_vr_body] Added 'VRModActor' Tag");

        vr_body->K2_AttachRootComponentTo(
            pawn->K2_GetRootComponent(),
            UKismetStringLibrary::Conv_StringToName(L"None"),
            EAttachLocation::SnapToTarget,
            true
        );

        FHitResult SweepHitResult{};
        // move vr actor down to the bottom of the collision capsule
        vr_body->K2_GetRootComponent()->K2_SetRelativeLocation({ 0.0f, 0.0f, -80.0f }, false, &SweepHitResult, false);
        API::get()->log_warn("[vr_body][initialize_vr_body] Attached to Hacker's root component");

        vr_body->TrailingRotationComponent()->K2_SetWorldRotation(vr_body->DefaultSceneRoot()->K2_GetComponentRotation(), false, &SweepHitResult, false);

        // The mesh's yaw comes only from the trailing rotation, which the plugin sets each tick.
        // With a relative rotation the mesh would also turn with the pawn, so after a snap turn
        // it would turn twice for one frame: once from the plugin, once when the pawn follows.
        vr_body->VRBodyMesh()->SetAbsolute(false, true, false);

        // HMDComponent tracks UEVR Camera offset to RootComponent (our VROrigin)
        auto hmd_state = API::UObjectHook::get_or_add_motion_controller_state((API::UObject*)vr_body->HMDComponent());
        if (hmd_state == nullptr) {
            API::get()->log_error("[vr_body][initialize_vr_body] Failed to hook HMD motion controller component");
            return nullptr;
        }
        hmd_state->set_hand(2);
        hmd_state->set_permanent(true);

        API::get()->log_warn("[vr_body][initialize_vr_body] Hooked HMD motion controller component");

        static_cast<APAWN_Hacker_Simple_C*>(pawn)->HeadRangedCollision->SphereRadius = 7.f;

        // The VR body replaces the game's first-person arms. ArmsMesh is hidden and has no
        // collision; the pawn's Mesh, which blocks the laser beam, is handled below.
        static_cast<APAWN_Hacker_Simple_C*>(pawn)->ArmsMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
        static_cast<APAWN_Hacker_Simple_C*>(pawn)->ArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        static_cast<APAWN_Hacker_Simple_C*>(pawn)->ArmsMesh->SetCollisionObjectType(ECollisionChannel::ECC_EngineTraceChannel6);
        static_cast<APAWN_Hacker_Simple_C*>(pawn)->ArmsMesh->SetVisibility(false, false);
        remove_pawn_forearm_bodies(pawn);

        //
        // Hacker Implant Pawn
        //
        if (!pawn->IsA(APAWN_Hacker_Implant_C::StaticClass())) {
            hide_neural_hud_widgets(vr_body);
            API::get()->log_warn("[vr_body][initialize_vr_body] Not a APAWN_Hacker_Implant. Returning.");
            return vr_body;
        }

        // The rest of initialization is done only for HackerImplant pawn
        // Re-Attach Hacker Hardware
        static_cast<APAWN_Hacker_Implant_C*>(pawn)->MediaReaderMesh->K2_AttachToComponent(
            vr_body->VRBodyMesh(),
            UKismetStringLibrary::Conv_StringToName(L"MediaReaderSocket"),
            EAttachmentRule::SnapToTarget,
            EAttachmentRule::SnapToTarget,
            EAttachmentRule::KeepWorld,
            true
        );
        static_cast<APAWN_Hacker_Implant_C*>(pawn)->MediaReaderMesh->K2_SetRelativeLocationAndRotation(
            kMediaReaderLocation, kMediaReaderRotation, false, nullptr, true
        );

        API::get()->log_warn("[vr_body][initialize_vr_body] Attached Media Reader");

        static_cast<APAWN_Hacker_Implant_C*>(pawn)->BioScannerMesh->K2_AttachToComponent(
            vr_body->VRBodyMesh(),
            UKismetStringLibrary::Conv_StringToName(L"BioScannerSocket"),
            EAttachmentRule::SnapToTarget,
            EAttachmentRule::SnapToTarget,
            EAttachmentRule::KeepWorld,
            true
        );
        API::get()->log_warn("[vr_body][initialize_vr_body] Attached Bio Scanner");

        // set WidgetInteractionComponent trace channel
        vr_body->WidgetInteractionRight()->TraceChannel = WIDGET_INTERACTION_TRACE_CHANNEL;

        vr_body->MFDMaskComponent()->SetCollisionResponseToChannel(
            WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Ignore
        );

        vr_body->WidgetInteractionChannel() = WIDGET_INTERACTION_TRACE_CHANNEL;

        UWIDGET_PlayerHUD_C* neural_hud{ nullptr };
        static_cast<APAWN_Hacker_Implant_C*>(pawn)->GetNeuralHUD(&neural_hud);
        if (neural_hud != nullptr) {
            vr_body->MinimapWidgetComponent()->SetWidget(neural_hud->WIDGET_Minimap);
            neural_hud->WIDGET_Minimap->RemoveFromViewport();

            // The wrist rings (VRWristVitals) show health and energy. The HUD's bars still leave
            // the viewport, or the flat HUD would show them.
            neural_hud->WIDGET_VitalBars->RemoveFromViewport();

            vr_body->MediaDisplayWidgetComponent()->SetWidget(neural_hud->WIDGET_MediaDisplay);
            neural_hud->WIDGET_MediaDisplay->RemoveFromViewport();

            vr_body->Subtitles()->SetVisibility(false, true);

            PluginUtils::reparent_panel_to_user_widget(neural_hud->PANEL_Notification, vr_body->VRHUD()->GetWidget());
            vr_body->VRHUD()->SetVisibility(false, true);
            vr_body->VRHUD()->SetVisibility(true, true);

        }
        else {
            API::get()->log_error("[vr_body][initialize_vr_body] Neural HUD pointer error");
        }

        return vr_body;
    }
    catch (...) {
        API::get()->log_error("[vr_body][initialize_vr_body] Exception");
    }
    return nullptr;
}

// The pawn's Mesh (CharacterMesh0, CH_Hacker_Rig) is never drawn, but the game keeps animating
// its first-person arms in front of the head, and their physics bodies block ECC_Visibility.
// The laser beam's Niagara system (NS_SimpleLaser) finds its end with its own Visibility trace,
// which ignores no actors, so the beam stopped at the invisible hand whenever the real hand was
// close to it. Only the forearms and below lose their bodies: enemy bullets
// (BulletProjectile_Base) trace Visibility, and the player's capsule ignores it, so the rest of
// the mesh is what bullets hit. The bodies come back when the mesh's physics state is created
// again, so this runs on every VR body setup.
void VRBody::remove_pawn_forearm_bodies(APAWN_Hacker_Simple_C* pawn) {
    USkeletalMeshComponent* mesh = pawn != nullptr ? pawn->Mesh : nullptr;
    if (!UKismetSystemLibrary::IsValid(mesh)) {
        API::get()->log_error("[vr_body][remove_pawn_forearm_bodies] No pawn mesh");
        return;
    }
    int removed = 0;
    for (const wchar_t* bone : kPawnForearmBones) {
        const FName name = UKismetStringLibrary::Conv_StringToName(bone);
        if (mesh->GetBoneIndex(name) == -1) {
            API::get()->log_error("[vr_body][remove_pawn_forearm_bodies] Bone %ls not in %s", bone,
                mesh->SkeletalMesh != nullptr ? mesh->SkeletalMesh->GetName().c_str() : "no mesh");
            continue;
        }
        mesh->TermBodiesBelow(name);
        removed++;
    }
    API::get()->log_warn("[vr_body][remove_pawn_forearm_bodies] Removed the bodies below %d forearm bone(s) of %s",
        removed, pawn->GetName().c_str());
}

void VRBody::initialize_laser_dot() {
    API::get()->log_warn("[vrbody][initialize_laser_dot] Begin");
    if (!UKismetSystemLibrary::IsValid(g_vr_body)) {
        API::get()->log_error("[vrbody][initialize_laser_dot] Invalid vr_body");
        return;
    }

    FHitResult hit_result{};
    g_vr_body->LaserDot()->TraceChannel() = ETraceTypeQuery::TraceTypeQuery3;
    g_vr_body->LaserDot()->RootComponent->K2_SetRelativeLocationAndRotation({ 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f }, false, &hit_result, false);

    // The dot's Power and Size come from _BP_LaserDot (SetPseudospaceParams in pseudospace).

    g_vr_body->LaserDot()->LaserPointerComponent()->SetFloatParameter(UKismetStringLibrary::Conv_StringToName(L"Power"), 0.1f);
    g_vr_body->LaserDot()->LaserPointerComponent()->SetColorParameter(UKismetStringLibrary::Conv_StringToName(L"LaserColour"), { 0.2f, 0.f, 0.f, 0.5f });
    g_vr_body->LaserDot()->LaserPointerComponent()->SetColorParameter(UKismetStringLibrary::Conv_StringToName(L"PrimaryColor"), { 0.2f, 0.f, 0.f, 0.5f });
}

void VRBody::overwrite_hacker_crouch_animations() {
    API::get()->log_warn("[vrbody][override_hacker_walk_animations] Start");

    SDK::UCH_Hacker_AnimBP_C* hacker_anim = (SDK::UCH_Hacker_AnimBP_C*)g_vr_body->HackerPawn()->Mesh->AnimScriptInstance;
    if (hacker_anim != nullptr) {
        // make crouch animations use walk animations
        hacker_anim->AnimGraphNode_SequencePlayer_8.Sequence = hacker_anim->AnimGraphNode_SequencePlayer_7.Sequence;
        hacker_anim->AnimGraphNode_SequenceEvaluator_5.Sequence = hacker_anim->AnimGraphNode_SequenceEvaluator_2.Sequence;
        hacker_anim->AnimGraphNode_SequenceEvaluator_6.Sequence = hacker_anim->AnimGraphNode_SequenceEvaluator_1.Sequence;
        hacker_anim->AnimGraphNode_SequenceEvaluator_11.Sequence = hacker_anim->AnimGraphNode_SequenceEvaluator_8.Sequence;
        hacker_anim->AnimGraphNode_SequenceEvaluator_12.Sequence = hacker_anim->AnimGraphNode_SequenceEvaluator_7.Sequence;
    }
}

void VRBody::set_weapon_mesh_visibility(bool visible) {
    g_vr_body->HackerPawn()->WeaponMesh->SetVisibility(visible, true);
}

void VRBody::reset_player_camera() {
    try {
        // Re-Attach Hacker Camera to original location
        g_vr_body->HackerPawn()->PlayerCamera->K2_AttachToComponent(
            g_vr_body->HackerPawn()->LookPivot,
            UKismetStringLibrary::Conv_StringToName(L"None"),
            EAttachmentRule::SnapToTarget,
            EAttachmentRule::KeepRelative,
            EAttachmentRule::KeepWorld,
            true
        );

        g_vr_body->HackerPawn()->PlayerCamera->Activate(false);
        align_control_yaw_to_look_pivot(g_vr_body->HackerPawn());
    }
    catch (...) {
        API::get()->log_error("[vr_body][reset_player_camera] Exception");
    }
}

// Turns the control rotation to the yaw of LookPivot, keeping its pitch and roll. Animated
// sequences such as the surgery machine start their camera from LookPivot; a control yaw that
// still points where the player stood sideways turns the view away from the animation.
void VRBody::align_control_yaw_to_look_pivot(SDK::APAWN_Hacker_Simple_C* pawn) {
    SDK::AController* controller = pawn->Controller;
    if (controller == nullptr) return;
    SDK::FRotator rotation = controller->GetControlRotation();
    const float control_yaw = rotation.Yaw;
    rotation.Yaw = pawn->LookPivot->K2_GetComponentRotation().Yaw;
    controller->SetControlRotation(rotation);
    API::get()->log_warn("[vr_body][align_control_yaw_to_look_pivot] Control yaw %.1f -> %.1f", control_yaw, rotation.Yaw);
}

// The actor's hidden flag is independent of each component's Visible flag, which the Blueprints
// use for their own meshes (the explosive slot, the offhand explosive). A recursive SetVisibility
// on VRBodyMesh would show those too. Actors attached to the body (access card, hardware panel)
// keep their own hidden flag, so they are shown and hidden here as well. The hardware panel
// holds neural HUD widgets, which only the Hacker Implant pawn has (hide_neural_hud_widgets).
void VRBody::show_vr_body() {
    try {
        g_vr_body->SetActorHiddenInGame(false);
        if (g_vr_body->AccessCard() != nullptr) {
            g_vr_body->AccessCard()->SetActorHiddenInGame(false);
        }
        if (g_vr_body->HackerHardware() != nullptr && PluginUtils::is_a<APAWN_Hacker_Implant_C>(g_vr_body->HackerPawn())) {
            g_vr_body->HackerHardware()->SetActorHiddenInGame(false);
        }
        g_vr_body->HackerPawn()->WeaponMesh->SetVisibility(true, true);
    }
    catch (...) {
        API::get()->log_error("[vr_body][show_vr_body] Exception");
    }
}


// The VR body's wrist widget components and its hardware panel show the neural HUD's widgets,
// which only the Hacker Implant pawn has. Without it, each component would show a standalone widget made from its
// default WidgetClass: a minimap and a media display with nothing behind them. They are also
// hidden in game, so the off/on visibility toggles that refresh some of them cannot show them.
void VRBody::hide_neural_hud_widgets(A_BP_VRBody_C* vr_body) {
    try {
        UWidgetComponent* components[] = {
            vr_body->MinimapWidgetComponent(),
            vr_body->MediaDisplayWidgetComponent(),
            vr_body->UnreadMediaIcon(),
            vr_body->ActiveHazard(),
            vr_body->TargetIDWidgetComponent(),
            vr_body->Subtitles(),
            vr_body->VRHUD(),
        };
        for (UWidgetComponent* component : components) {
            if (component == nullptr) continue;
            component->SetVisibility(false, true);
            component->SetHiddenInGame(true, true);
        }
        // The hardware panel holds the neural HUD's hardware buttons too.
        if (vr_body->HackerHardware() != nullptr) {
            vr_body->HackerHardware()->SetActorHiddenInGame(true);
        }
        API::get()->log_warn("[vr_body][hide_neural_hud_widgets] Neural HUD widgets hidden");
    }
    catch (...) {
        API::get()->log_error("[vr_body][hide_neural_hud_widgets] Exception");
    }
}

void VRBody::open_released_hands(bool left_grip_held, bool right_grip_held) {
    try {
        if (!left_grip_held) {
            g_vr_body->HandInteractionLeft()->SelectedPose() = E_ENUM_VRHandPose::NewEnumerator0;
        }
        if (!right_grip_held && !g_vr_body->HandInteractionRight()->IsHoldingWeapon()) {
            g_vr_body->HandInteractionRight()->SelectedPose() = E_ENUM_VRHandPose::NewEnumerator0;
        }
    }
    catch (...) {
        API::get()->log_error("[vr_body][open_released_hands] Exception");
    }
}


void VRBody::hide_vr_body() {
    try {
        g_vr_body->SetActorHiddenInGame(true);
        if (g_vr_body->AccessCard() != nullptr) {
            g_vr_body->AccessCard()->SetActorHiddenInGame(true);
        }
        if (g_vr_body->HackerHardware() != nullptr) {
            g_vr_body->HackerHardware()->SetActorHiddenInGame(true);
        }
        g_vr_body->HackerPawn()->WeaponMesh->SetVisibility(false, true);
    }
    catch (...) {
        API::get()->log_error("[vr_body][hide_vr_body] Exception");
    }
}


void VRBody::initialize_minimap(UWIDGET_PlayerHUD_C* neural_hud) {
    VRMinimap::apply(g_vr_body, neural_hud);
}

bool VRBody::is_valid_hacker_implant() {
    if (!UKismetSystemLibrary::IsValid(g_vr_body)) {
        API::get()->log_error("[vrbody][is_valid_hacker_implant] Invalid vr_body");
        return false;
    }

    if (!UKismetSystemLibrary::IsValid(g_vr_body->HackerPawn())) {
        API::get()->log_error("[vrbody][is_valid_hacker_implant] Invalid hacker pawn");
        return false;
    }

    if (!g_vr_body->HackerPawn()->IsA(APAWN_Hacker_Implant_C::StaticClass())) {
        API::get()->log_error("[vrbody][is_valid_hacker_implant] Not a hacker implant pawn");
        return false;
    }

    return true;
}

void VRBody::set_media_display_visibility(bool visible) {
    if (is_valid_hacker_implant()) {
        g_vr_body->MediaDisplayWidgetComponent()->SetVisibility(visible, true);
        g_vr_body->MediaDisplayWidgetComponent()->SetHiddenInGame(!visible, true);

        g_vr_body->MinimapWidgetComponent()->SetVisibility(!visible, true);
        g_vr_body->MinimapWidgetComponent()->SetHiddenInGame(visible, true);
    }
}


void VRBody::initialize_ads() {
    try {
        API::get()->log_warn("[vr_body][initialize_ads] Initializing");
        g_vr_body->ADSTriggerCollision()->SetCollisionObjectType(ADS_TRACE_CHANNEL);
        g_vr_body->ADSTriggerCollision()->SetCollisionResponseToAllChannels(SDK::ECollisionResponse::ECR_Ignore);
        g_vr_body->ADSTriggerCollision()->SetCollisionResponseToChannel(
            ADS_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Overlap
        );

        g_vr_body->ADSZone()->SetCollisionObjectType(ADS_TRACE_CHANNEL);
        g_vr_body->ADSZone()->SetCollisionResponseToAllChannels(SDK::ECollisionResponse::ECR_Ignore);
        g_vr_body->ADSZone()->SetCollisionResponseToChannel(
            ADS_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Overlap
        );
    }
    catch (...) {
        API::get()->log_error("[vr_body][initialize_ads] Exception");
    }
}


void VRBody::initialize_hacker_hardware(UWIDGET_PlayerHUD_C* neural_hud) {
    try {
        std::array<SDK::UWIDGET_HardwareButton_C*, 4> hardware_widgets{};
        std::array<SDK::UWidgetComponent*, 4> hardware_widget_components{};
        // canvas panel slots
        std::array<SDK::UCanvasPanelSlot*, 4> canvas_panel_slots{};

        // store pointers to hardware items in an array
        API::get()->log_warn("[vr_body][initialize_hacker_hardware] set hardware widgets");
        hardware_widgets[0] = neural_hud->WIDGET_HardwareButton_EnergyShield;
        hardware_widgets[1] = neural_hud->WIDGET_HardwareButton_Sensaround;
        hardware_widgets[2] = neural_hud->WIDGET_HardwareButton_EnviroPack;
        hardware_widgets[3] = neural_hud->WIDGET_HardwareButton_TurboBoots;

        API::get()->log_warn("[vr_body][initialize_hacker_hardware] set hardware widget components");
        hardware_widget_components[0] = g_vr_body->HackerHardware()->EnergyShieldWidgetComponent();
        hardware_widget_components[1] = g_vr_body->HackerHardware()->SensaroundWidgetComponent();
        hardware_widget_components[2] = g_vr_body->HackerHardware()->EnviroPakWidgetComponent();
        hardware_widget_components[3] = g_vr_body->HackerHardware()->TurboBootsWidgetComponent();


        for (int i = 0; i < 4; i++) {
            // there's some going back and forth here as we want two things:
            // - a properly sized and aligned widget component for the collisions to work correctly
            // - a working hardware slot on the MFD
            // actually the same widget instance is used in two places: MFD / VR item selector,
            // save original panel slot for widget so we can later reuse it's attributes
            canvas_panel_slots[i] = (SDK::UCanvasPanelSlot*)hardware_widgets[i]->Slot;

            // we're going to remove hotbar slot form parent because widget's layout would be messed up after
            // binding it with widget component if we didn't
            //m_hardware_widgets[i]->RemoveFromViewport();
            hardware_widget_components[i]->SetWidget(hardware_widgets[i]);

            // set properties for collision detection
            hardware_widget_components[i]->SetCollisionObjectType(WIDGET_INTERACTION_TRACE_CHANNEL);
            hardware_widget_components[i]->SetCollisionResponseToAllChannels(SDK::ECollisionResponse::ECR_Ignore);
            hardware_widget_components[i]->SetCollisionResponseToChannel(
                WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Overlap
            );

            auto material = API::get()->find_uobject<SDK::UMaterialInstanceConstant>(
                L"MaterialInstanceConstant /Engine/EngineMaterials/Widget3DPassThrough_Translucent.Widget3DPassThrough_Translucent"
                //L"MaterialInstanceConstant /Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque"
            );
            SDK::FLinearColor color{ 0.5f, 0.5f, 0.5f, 1.0f };
            hardware_widget_components[i]->SetMaterial(0, material);
            hardware_widget_components[i]->SetTintColorAndOpacity(color);
            hardware_widget_components[i]->BlendMode = EWidgetBlendMode::Masked;

            // recreate panel slot for widget and place it at original position on canvas panel
            // don't do it for right side buttons (Turbo Boots)
            auto panel_slot = i < 3
                ? (SDK::UCanvasPanelSlot*)neural_hud->PANEL_LeftHardware->AddChild(hardware_widgets[i])
                : (SDK::UCanvasPanelSlot*)neural_hud->PANEL_RightHardware->AddChild(hardware_widgets[i]);
            panel_slot->SetAlignment({ 0.5f, 0.5f });
            panel_slot->SetAnchors(SDK::FAnchors{ {0.5f, 0.5f}, {0.5f, 0.5f} });
            panel_slot->SetOffsets(canvas_panel_slots[i]->GetOffsets());
            hardware_widgets[i]->SetVisibility(SDK::ESlateVisibility::Visible);
        }

        API::get()->log_warn("[vr_body][initialize_hacker_hardware] Initialized");
    }
    catch (...) {
        API::get()->log_error("[vr_body][initialize_hacker_hardware] Exception");
    }
}

// Reparents PANEL_ActiveHazard (the poison / radiation readout) out of the flat PlayerHUD
// and into the dedicated ActiveHazard widget component so it renders in 3D space.
//
// Visibility is intentionally NOT hooked: PANEL_ActiveHazard stays a member of
// WIDGET_PlayerHUD, so the game's WIDGET_PlayerHUD::UpdateHazardLevel() keeps driving the
// panel's own visibility (Collapsed when safe, un-collapsed while a hazard is active) even
// after we move it. As long as the ActiveHazard component live-ticks, it mirrors that
// show/hide automatically.
//
// Requires: A_BP_VRBody_C must expose `UWidgetComponent* ActiveHazard` (add the component in
// the BP and regenerate the Dumper-7 SDK), and its assigned widget must have a UPanelWidget
// (CanvasPanel) root - e.g. the same _WIDGET_VRHUD_C used by VRHUD.
void VRBody::initialize_active_hazard(UWIDGET_PlayerHUD_C* neural_hud) {
    if (!UKismetSystemLibrary::IsValid(g_vr_body)) {
        API::get()->log_error("[vr_body][initialize_active_hazard] Invalid vr_body");
        return;
    }
    if (neural_hud == nullptr || !UKismetSystemLibrary::IsValid(neural_hud)) {
        API::get()->log_error("[vr_body][initialize_active_hazard] Invalid neural_hud");
        return;
    }
    if (!UKismetSystemLibrary::IsValid(g_vr_body->ActiveHazard())) {
        API::get()->log_error("[vr_body][initialize_active_hazard] Invalid ActiveHazard component");
        return;
    }

    try {
        UPanelWidget* hazard_panel = neural_hud->PANEL_ActiveHazard;
        if (!UKismetSystemLibrary::IsValid(hazard_panel)) {
            API::get()->log_error("[vr_body][initialize_active_hazard] Invalid PANEL_ActiveHazard");
            return;
        }

        // We only want the numeric level + icon, so drop the "Radiation Poisoning" type label.
        // Collapsed = gone; canvas children are positioned independently, so this does NOT reflow
        // TEXT_HazardLevel / MESH_HazardIcon - their position follows the PANEL width instead (below).
        if (UKismetSystemLibrary::IsValid(neural_hud->TEXT_HazardType)) {
            neural_hud->TEXT_HazardType->SetVisibility(ESlateVisibility::Collapsed);
        }

        // Surface now only needs the 120px-wide level value (right-anchored) + ~30px icon overhang:
        // 130px panel body + 30px icon -> 160px wide; two 28px rows + margin -> 48px tall.
        // (DrawSize is resolution; physical size / placement is the ActiveHazard component's BP transform.)
        g_vr_body->ActiveHazard()->SetDrawSize(FVector2D{ 160.0f, 48.0f });
        g_vr_body->ActiveHazard()->SetTwoSided(true);
        g_vr_body->ActiveHazard()->BlendMode = EWidgetBlendMode::Transparent; // text/icon have soft alpha

        UPanelSlot* new_slot = PluginUtils::reparent_panel_to_user_widget(
            hazard_panel, g_vr_body->ActiveHazard()->GetWidget()
        );
        if (new_slot == nullptr) {
            API::get()->log_error("[vr_body][initialize_active_hazard] Reparent failed");
            return;
        }

        // reparent_panel_to_user_widget defaults the new slot to full-stretch, which would put
        // the panel's right edge at the surface edge and clip MESH_HazardIcon (anchored beyond it).
        // Pin the panel to a 130x40 box at top-left: TEXT_HazardLevel (right-anchored, 120 wide)
        // lands at ~[10,130] and the icon at ~[132,160], leaving the right 30px of the 160px surface
        // for it. For a point anchor, FMargin reads as { posX, posY, sizeX, sizeY }.
        if (new_slot->IsA(UCanvasPanelSlot::StaticClass())) {
            UCanvasPanelSlot* canvas_slot = static_cast<UCanvasPanelSlot*>(new_slot);
            canvas_slot->SetAnchors(FAnchors{ { 0.0f, 0.0f }, { 0.0f, 0.0f } });
            canvas_slot->SetAlignment(FVector2D{ 0.0f, 0.0f });
            canvas_slot->SetOffsets(FMargin{ 0.0f, 4.0f, 130.0f, 40.0f });
        }

        // Do NOT force the panel Visible here - it ships Collapsed and the game un-collapses it
        // only while a hazard is active; forcing it on would show an empty frame. Just nudge the
        // component to rebuild its Slate tree with the new child (same off/on trick used for the
        // notification panel in initialize_vr_body).
        g_vr_body->ActiveHazard()->SetVisibility(false, true);
        g_vr_body->ActiveHazard()->SetVisibility(true, true);

        API::get()->log_warn("[vr_body][initialize_active_hazard] Initialized");
    }
    catch (...) {
        API::get()->log_error("[vr_body][initialize_active_hazard] Exception");
    }
}

// The game pins its unread media (email) icon 17px from the left edge of PANEL_GameHUD, which
// is outside the headset view on UEVR's UI quad. The icon goes to the top centre instead, just
// below WIDGET_Compass: the compass starts at y=10 of the same canvas, and its lowest parts, the
// heading letter and the centre bracket, end at y=103 and y=106. How the icon is drawn is the
// Core pak's business: it replaces the game's additive icon material with a translucent one
// (see documentation/menu-icons.md).
void VRBody::initialize_unread_media_icon(UWIDGET_PlayerHUD_C* neural_hud) {
    if (neural_hud == nullptr || !UKismetSystemLibrary::IsValid(neural_hud)) {
        API::get()->log_error("[vr_body][initialize_unread_media_icon] Invalid neural_hud");
        return;
    }

    try {
        UWidget* icon = neural_hud->WIDGET_UnreadMediaIcon;
        if (!UKismetSystemLibrary::IsValid(icon) || icon->Slot == nullptr ||
            !icon->Slot->IsA(UCanvasPanelSlot::StaticClass())) {
            API::get()->log_error("[vr_body][initialize_unread_media_icon] Invalid icon or slot");
            return;
        }
        UCanvasPanelSlot* slot = static_cast<UCanvasPanelSlot*>(icon->Slot);
        slot->SetAnchors(FAnchors{ { 0.5f, 0.0f }, { 0.5f, 0.0f } });
        slot->SetAlignment(FVector2D{ 0.5f, 0.0f });
        slot->SetPosition(FVector2D{ 0.0f, 108.0f });
        API::get()->log_warn("[vr_body][initialize_unread_media_icon] Initialized");
    }
    catch (...) {
        API::get()->log_error("[vr_body][initialize_unread_media_icon] Exception");
    }
}

namespace {

// Subtitles position below the centre of PANEL_GameHUD while the MFD is closed. The game uses 300.
constexpr float kSubtitlesTop = 400.0f;

bool same_guid(const FGuid& a, const FGuid& b) {
    return a.A == b.A && a.B == b.B && a.C == b.C && a.D == b.D;
}

// The guid an animation gives the subtitles' slot: the possessable whose parent is the
// possessable of the subtitles widget.
const FMovieScenePossessable* find_subtitles_slot_possessable(UMovieScene* scene, UClass* subtitles_class) {
    const FMovieScenePossessable* subtitles = nullptr;
    for (UC::int32 i = 0; i < scene->Possessables.Num() && subtitles == nullptr; i++) {
        if (scene->Possessables[i].PossessedObjectClass == subtitles_class) subtitles = &scene->Possessables[i];
    }
    if (subtitles == nullptr) return nullptr;

    for (UC::int32 i = 0; i < scene->Possessables.Num(); i++) {
        if (same_guid(scene->Possessables[i].ParentGuid, subtitles->Guid)) return &scene->Possessables[i];
    }
    return nullptr;
}

UMovieSceneMarginSection* find_margin_section(UMovieScene* scene, const FGuid& binding_guid) {
    for (UC::int32 i = 0; i < scene->ObjectBindings.Num(); i++) {
        FMovieSceneBinding& binding = scene->ObjectBindings[i];
        if (!same_guid(binding.ObjectGuid, binding_guid)) continue;
        for (UC::int32 j = 0; j < binding.Tracks.Num(); j++) {
            UMovieSceneTrack* track = binding.Tracks[j];
            if (track == nullptr || !track->IsA(UMovieSceneMarginTrack::StaticClass())) continue;
            auto& sections = static_cast<UMovieSceneMarginTrack*>(track)->Sections;
            if (sections.Num() > 0 && sections[0] != nullptr && sections[0]->IsA(UMovieSceneMarginSection::StaticClass())) {
                return static_cast<UMovieSceneMarginSection*>(sections[0]);
            }
        }
    }
    return nullptr;
}

// TransitionMFD animates the subtitles slot's offsets: Top runs from 300 (MFD closed, key at
// frame 0) to -250 (MFD open). Each MFD toggle sets the slot to one of the two, so the closed
// key moves to kSubtitlesTop. The animation belongs to the HUD class, so this changes every HUD.
void move_subtitles_mfd_closed_key(UWIDGET_PlayerHUD_C* neural_hud) {
    UWidgetAnimation* anim = neural_hud->TransitionMFD;
    if (anim == nullptr || anim->MovieScene == nullptr) {
        API::get()->log_error("[vr_body][move_subtitles_mfd_closed_key] No TransitionMFD");
        return;
    }
    const FMovieScenePossessable* slot = find_subtitles_slot_possessable(anim->MovieScene, neural_hud->WIDGET_Subtitles->Class);
    UMovieSceneMarginSection* section = slot ? find_margin_section(anim->MovieScene, slot->Guid) : nullptr;
    if (section == nullptr || section->TopCurve.Times.Num() == 0 || section->TopCurve.Times[0].Value != 0) {
        API::get()->log_error("[vr_body][move_subtitles_mfd_closed_key] Subtitles margin key not found");
        return;
    }
    section->TopCurve.Values[0].Value = kSubtitlesTop;
    API::get()->log_warn("[vr_body][move_subtitles_mfd_closed_key] Top key at frame 0 set to %.0f", kSubtitlesTop);
}

}

// The game centres its subtitles 300px below the centre of PANEL_GameHUD. The slot keeps the
// game's centre anchor and alignment; only the position moves, to 400px below the centre.
// TransitionMFD sets the position again on every MFD toggle, so its key moves too.
void VRBody::initialize_subtitles(UWIDGET_PlayerHUD_C* neural_hud) {
    if (neural_hud == nullptr || !UKismetSystemLibrary::IsValid(neural_hud)) {
        API::get()->log_error("[vr_body][initialize_subtitles] Invalid neural_hud");
        return;
    }

    try {
        UWidget* subtitles = neural_hud->WIDGET_Subtitles;
        if (!UKismetSystemLibrary::IsValid(subtitles) || subtitles->Slot == nullptr ||
            !subtitles->Slot->IsA(UCanvasPanelSlot::StaticClass())) {
            API::get()->log_error("[vr_body][initialize_subtitles] Invalid subtitles or slot");
            return;
        }
        UCanvasPanelSlot* slot = static_cast<UCanvasPanelSlot*>(subtitles->Slot);
        slot->SetPosition(FVector2D{ 0.0f, kSubtitlesTop });
        move_subtitles_mfd_closed_key(neural_hud);
        API::get()->log_warn("[vr_body][initialize_subtitles] Initialized");
    }
    catch (...) {
        API::get()->log_error("[vr_body][initialize_subtitles] Exception");
    }
}
void VRBody::initialize_hand_item_collisions() {
    // Index Finger Overlappers
    g_vr_body->LeftIndexFingerCollision()->SetCollisionObjectType(WIDGET_INTERACTION_TRACE_CHANNEL);
    g_vr_body->LeftIndexFingerCollision()->SetCollisionResponseToAllChannels(SDK::ECollisionResponse::ECR_Ignore);
    g_vr_body->LeftIndexFingerCollision()->SetCollisionResponseToChannel(
        WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Overlap
    );

    g_vr_body->RightIndexFingerCollision()->SetCollisionObjectType(WIDGET_INTERACTION_TRACE_CHANNEL);
    g_vr_body->RightIndexFingerCollision()->SetCollisionResponseToAllChannels(SDK::ECollisionResponse::ECR_Ignore);
    g_vr_body->RightIndexFingerCollision()->SetCollisionResponseToChannel(
        WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Overlap
    );
    g_vr_body->RightIndexFingerCollision()->SetCollisionResponseToChannel(
        SDK::ECollisionChannel::ECC_GameTraceChannel1, SDK::ECollisionResponse::ECR_Overlap // Scanner
    );

    // Hand Item Collision Boxes
    g_vr_body->HandheldConsumableCollision()->SetCollisionObjectType(WIDGET_INTERACTION_TRACE_CHANNEL);
    g_vr_body->HandheldConsumableCollision()->SetCollisionResponseToAllChannels(SDK::ECollisionResponse::ECR_Ignore);
    g_vr_body->HandheldConsumableCollision()->SetCollisionResponseToChannel(
        WIDGET_INTERACTION_TRACE_CHANNEL, SDK::ECollisionResponse::ECR_Overlap
    );
}

void VRBody::set_debug_widget_visibility(bool visible) {
    if (g_vr_body != nullptr) {
        g_vr_body->DebugWidgetComponent()->SetVisibility(visible, true);
    }
}

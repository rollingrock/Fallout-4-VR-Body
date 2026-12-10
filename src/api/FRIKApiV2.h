#pragma once

#include <Windows.h>
#include <array>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>
#include <type_traits>

#include "RE/NetImmerse/NiPoint.h"
#include "RE/NetImmerse/NiTransform.h"

namespace RE
{
    class NiNode;
}

// ----------------------------------------------------------------------------------------
// EXAMPLE USAGE:
// Copy this whole file into your project AS IS
// Use the code below as a reference of FRIK API v2 use
// Call initialize in GameLoaded event
// v2 is append-only since v2.2: a newer FRIK keeps serving this header, and entries added later are
// documented with the version that introduced them.

// {
//     const int err = frik::api::FRIKApiV2::initialize();
//     if (err != 0) {
//         logger::error("FRIK API v2 init failed with error: {}!", err);
//     }
//     logger::info("FRIK (v{}) API v2 (v{}) init successful!", frik::api::FRIKApiV2::inst->getModVersion(), frik::api::FRIKApiV2::inst->getVersion());
//
//     // later...
//     if (!frik::api::FRIKApiV2::inst->isSkeletonReady())
//         return;
//
//     RE::NiPoint3 tip = frik::api::FRIKApiV2::inst->getIndexFingerTipPosition(frik::api::FRIKApiV2::Hand::Left);
//
//     // Override the primary hand, tagged so it never clobbers another system
//     frik::api::FRIKApiV2::inst->setHandPose("MyMod_Interaction",
//         frik::api::FRIKApiV2::Hand::Primary,
//         frik::api::FRIKApiV2::HandPoseKind::Pointing,
//         frik::api::FRIKApiV2::HAND_POSE_PRIORITY_DEFAULT);
//
//     // Later:
//     frik::api::FRIKApiV2::inst->clearHandPose("MyMod_Interaction", frik::api::FRIKApiV2::Hand::Primary);
// }

namespace frik::api
{
#ifndef FRIK_API
#if defined(FRIK_API_EXPORTS)
#define FRIK_API extern "C" __declspec(dllexport)
#else
#define FRIK_API extern "C" __declspec(dllimport)
#endif
#endif

#ifndef FRIK_CALL
#define FRIK_CALL __cdecl
#endif

    /**
     * Version of the FRIK API v2 contract, independent of the v1-v4 table.
     * A v2 client never reads the older table and vice versa.
     * Since v2.2 the table is append-only: FRIK only ever adds entries at the end and bumps this
     * number, so one header serves every FRIK from the minVersion you initialize with. Each entry
     * documents the version that introduced it; check getVersion() before calling a newer one.
     */
    inline constexpr std::uint32_t FRIK_API_V2_VERSION = 5;

    struct FRIKApiV2
    {
        /**
         * The name of FRIK mod as registered in F4SE used to be able to send/receive messages from to FRIK.
         * Example:
         * _messaging->RegisterListener(onFRIKMessage, frik::api::FRIKApiV2::FRIK_F4SE_MOD_NAME);
         */
        static constexpr auto FRIK_F4SE_MOD_NAME = "F4VRBody";

        /**
         * Priority for a hand-pose override with no stronger claim.
         * This is the level every unprioritized FRIK API v1-v4 client sits at.
         */
        static constexpr int HAND_POSE_PRIORITY_DEFAULT = 50;

        /**
         * Priority FRIK's own interaction poses use - Pip-Boy pointing, forced
         * pointing, offhand grip, and Attaboy. Match it to tie with FRIK
         * (newest registration wins); exceed it to reliably outrank FRIK itself.
         *
         * Outranking FRIK means FRIK cannot reclaim the hand for its own
         * interactions, so prefer blockFeature for wholesale takeover.
         */
        static constexpr int HAND_POSE_PRIORITY_FRIK_INTERNAL = 90;

        /**
         * The player hand to act on with support of left-handed if needed.
         */
        enum class Hand : std::uint8_t
        {
            Primary,
            Offhand,
            Right,
            Left,
        };

        /**
         * Readable name of a hand enum for logging (scoped enums are not directly formattable).
         */
        static std::string_view handName(const Hand hand)
        {
            switch (hand) {
            case Hand::Primary:
                return "Primary";
            case Hand::Offhand:
                return "Offhand";
            case Hand::Right:
                return "Right";
            case Hand::Left:
                return "Left";
            }
            return "?";
        }

        /**
         * Predefined hand pose kinds exposed by the FRIK API.
         * Matches FRIK runtime hand pose kinds.
         */
        enum class HandPoseKind : std::uint8_t
        {
            // no specific pose is set
            Unset = 0,
            // pose set with custom finger positions
            Custom = 1,
            Open = 2,
            Pointing = 3,
            HoldingWeapon = 4,
            OffhandGrip = 5,
            Attaboy = 6,
            ThumbsUp = 7,
            Fist = 8,
            HoldingGun = 9,
            HoldingMelee = 10,
        };

        /**
         * Full pose values for a single finger.
         */
        struct FingerPoseData
        {
            float prox = 0.0f;
            float mid = 0.0f;
            float dist = 0.0f;
            float splay = 0.0f;
        };

        /**
         * Full pose data for one hand, including per-joint finger values and palm motion.
         *
         * Canonical float layout (22 floats, used by fromFloats / toFloats / asFloatView):
         *   [0..3]   thumb  { prox, mid, dist, splay }
         *   [4..7]   index  { prox, mid, dist, splay }
         *   [8..11]  middle { prox, mid, dist, splay }
         *   [12..15] ring   { prox, mid, dist, splay }
         *   [16..19] pinky  { prox, mid, dist, splay }
         *   [20]     palmPitch
         *   [21]     palmYaw
         */
        struct HandPoseData
        {
            static constexpr std::size_t FLOAT_COUNT = 22;

            FingerPoseData thumb;
            FingerPoseData index;
            FingerPoseData middle;
            FingerPoseData ring;
            FingerPoseData pinky;
            float palmPitch = 0.0f;
            float palmYaw = 0.0f;

            /**
             * Build a HandPoseData from the canonical 22-float packed layout.
             */
            static HandPoseData fromFloats(std::span<const float, FLOAT_COUNT> v)
            {
                return HandPoseData{
                    .thumb = { .prox = v[0], .mid = v[1], .dist = v[2], .splay = v[3] },
                    .index = { .prox = v[4], .mid = v[5], .dist = v[6], .splay = v[7] },
                    .middle = { .prox = v[8], .mid = v[9], .dist = v[10], .splay = v[11] },
                    .ring = { .prox = v[12], .mid = v[13], .dist = v[14], .splay = v[15] },
                    .pinky = { .prox = v[16], .mid = v[17], .dist = v[18], .splay = v[19] },
                    .palmPitch = v[20],
                    .palmYaw = v[21],
                };
            }

            /**
             * Copy this pose into the canonical 22-float packed layout.
             */
            std::array<float, FLOAT_COUNT> toFloats() const
            {
                return { thumb.prox,
                    thumb.mid,
                    thumb.dist,
                    thumb.splay,
                    index.prox,
                    index.mid,
                    index.dist,
                    index.splay,
                    middle.prox,
                    middle.mid,
                    middle.dist,
                    middle.splay,
                    ring.prox,
                    ring.mid,
                    ring.dist,
                    ring.splay,
                    pinky.prox,
                    pinky.mid,
                    pinky.dist,
                    pinky.splay,
                    palmPitch,
                    palmYaw };
            }

            /**
             * Zero-copy view of this pose as the canonical 22-float packed layout.
             * The struct's standard-layout / no-padding contract is enforced by static_assert below,
             * so this aliases directly onto the member fields with no copy.
             */
            std::span<const float, FLOAT_COUNT> asFloatView() const
            {
                return std::span<const float, FLOAT_COUNT>(reinterpret_cast<const float*>(this), FLOAT_COUNT);
            }

            std::span<float, FLOAT_COUNT> asFloatView()
            {
                return std::span<float, FLOAT_COUNT>(reinterpret_cast<float*>(this), FLOAT_COUNT);
            }
        };

        static_assert(std::is_standard_layout_v<HandPoseData>, "HandPoseData must be standard-layout for asFloatView() to alias safely");
        static_assert(sizeof(HandPoseData) == HandPoseData::FLOAT_COUNT * sizeof(float), "HandPoseData must be tightly packed (22 contiguous floats, no padding)");

        /**
         * The potential state of a set hand pose for specific tag as returned from FRIK.
         */
        enum class HandPoseTagState : std::uint8_t
        {
            // the tag is not set at all
            None,
            // the tag is set and actively used to override the hand pose
            Active,
            // the tag is set but currently overridden by another tag
            Overriden,
        };

        /**
         * FRIK subsystems that can be turned off by other mods via blockFeature.
         * Use when your mod replaces or conflicts with one of these parts of FRIK.
         */
        enum class Feature : std::uint8_t
        {
            // Embedded flashlight: head/hand switching and light positioning.
            Flashlight,
            // Weapon repositioning: per-weapon offsets, offhand two-handed grip, reposition mode.
            WeaponPositioning,
            // Wrist Pipboy: show/hide on arm, physical finger interaction, open/close (flashlight is unaffected).
            Pipboy,
            // Smooth movement (anti motion-sickness locomotion smoothing).
            SmoothMovement,
        };

        /**
         * Data needed to register a button to open external mod config from FRIK main config UI.
         */
        struct OpenExternalModConfigData
        {
            // required but not drawn: the button shows callbackReceiverName in capitals
            const char* buttonIconNifPath;
            const char* callbackReceiverName;
            std::uint32_t callbackMessageType;
        };

        /**
         * Explicit per-bone local transforms for the 15 finger bones of one hand.
         * Only bones whose bit is set in enabledMask are read.
         */
        struct FingerLocalTransformOverride
        {
            std::uint16_t enabledMask = 0;
            std::uint16_t reserved[3] = {};
            RE::NiTransform localTransforms[15] = {};
        };

        /**
         * How a controlled recoil response should be applied.
         */
        enum class RecoilDelivery : std::uint8_t
        {
            Damped = 0,
            Direct = 1,
        };

        /**
         * Which hands a recoil response applies to.
         */
        enum class RecoilHandMask : std::uint8_t
        {
            None = 0,
            Primary = 1u << 0,
            Offhand = 1u << 1,
        };

        /**
         * Immutable native recoil sampled immediately before FRIK neutralizes
         * the game kickback node and solves both arms for the current frame.
         *
         * nativeKickLocal is expressed in the native PrimaryWeaponKickbackRecoil
         * node's local frame. General game state is intentionally not mirrored
         * through this contract; controllers obtain it directly from FO4VR.
         */
        struct RecoilSample
        {
            std::uint32_t structSize = 0;
            std::uint32_t reserved0[3] = {};
            RE::NiTransform nativeKickLocal{};
            std::uint32_t reserved[8] = {};
        };

        /**
         * Controlled visual hand/arm recoil returned by an external controller.
         *
         * FRIK pre-fills this struct with neutral defaults before every callback -
         * identity kick, Primary hand, Direct delivery - so the usual shape of a
         * controller is to edit the fields it cares about through outResponse and
         * leave the rest alone. structSize is FRIK's own bookkeeping, reported for
         * your information only; it is ignored on the way back in, so you need
         * neither set nor preserve it.
         *
         * If you would rather build a response locally and assign it wholesale,
         * fill controlledKickLocal yourself even when you only mean to suppress
         * recoil: a default-constructed RE::NiTransform carries a zero rotation
         * matrix rather than identity, and is refused as non-rigid.
         *
         * Returning true from the callback consumes FRIK's native hand-recoil
         * contribution for that frame. controlledKickLocal uses the same local
         * frame as RecoilSample::nativeKickLocal. A zero handMask intentionally
         * suppresses hand recoil. This does not alter gameplay recoil, spread,
         * camera shake, or the engine's visual kickback node.
         */
        struct RecoilResponse
        {
            std::uint32_t structSize = 0;
            std::uint32_t handMask = static_cast<std::uint32_t>(RecoilHandMask::Primary);
            RecoilDelivery delivery = RecoilDelivery::Direct;
            std::uint32_t reserved0 = 0;
            RE::NiTransform controlledKickLocal{};
            std::uint32_t reserved[8] = {};
        };

        /**
         * Called synchronously on FRIK's game update thread at most once per
         * skeleton frame, after the native kick node and its parent frame have
         * been validated. The callback must be noexcept, bounded, nonblocking,
         * must not mutate scene nodes, and must not re-enter recoil registration
         * APIs.
         *
         * Return true to consume native hand recoil and use outResponse.
         * Return false to decline ownership for the frame; FRIK tries the next
         * registered controller and finally falls back to its regular recoil.
         */
        using WeaponHandRecoilController = bool(FRIK_CALL*)(const RecoilSample* sample, RecoilResponse* outResponse, void* userData) noexcept;

        static_assert(sizeof(RecoilSample) == 112, "RecoilSample ABI changed");
        static_assert(sizeof(RecoilResponse) == 112, "RecoilResponse ABI changed");

        /**
         * F4SE message types FRIK broadcasts over FRIK_F4SE_MOD_NAME.
         */
        enum class LifecycleEvent : std::uint8_t
        {
            kSkeletonReady = 100,
            kSkeletonDestroying = 101,
            // The looking-through-scope state flipped (no payload). Since v2.2.
            kScopeEnter = 102,
            kScopeExit = 103,
        };

        /**
         * What a scope provider takes over from FRIK while the player looks through a scope. Since v2.2.
         */
        enum class ScopeCapability : std::uint32_t
        {
            // The body root is never hidden while scoped; the provider renders the main view with the body in it.
            KeepsBodyVisible = 1u << 0,
            // FRIK leaves the primaryWeaponScopeCamera node alone.
            OwnsScopeCamera = 1u << 1,
            // setLookingThroughScope from this provider replaces the vanilla ScopeMenu state as the looking-through signal.
            PublishesLookingThrough = 1u << 2,
            // FRIK does not dampen hands or recoil while scoped; the provider smooths its own view.
            OwnsDamping = 1u << 3,
            // (v2.4) The provider places its own widget on the scope. During a carry in the other hand FRIK hangs ScopeParent
            // under that hand's wand node (world-preserving, back with its rest local when the carry ends) and carries only the
            // scope camera with the weapon node, because the scope widget is not drawn while ScopeParent hangs under the
            // first-person skeleton.
            PlacesScopeWidget = 1u << 4,
        };

        /**
         * Payload carried by kSkeletonReady and kSkeletonDestroying (msg->data, msg->dataLen == sizeof).
         * generation counts skeleton builds this session (1 for the first), so a client can tell a
         * rebuild from the body it measured. rootNode is the skeleton root and is valid for the
         * duration of the message. Since v2.2.
         */
        struct SkeletonLifecycleData
        {
            std::uint32_t structSize = 0;
            std::uint32_t generation = 0;
            RE::NiNode* rootNode = nullptr;
            bool inPowerArmor = false;
            std::uint8_t reserved0[7] = {};
            std::uint32_t reserved[4] = {};
        };

        static_assert(sizeof(SkeletonLifecycleData) == 40, "SkeletonLifecycleData ABI changed");

        /**
         * Points in FRIK's frame where a registered callback runs, in frame order. All but FrameBegin and
         * FrameEnd only run while a skeleton exists. Since v2.3.
         */
        enum class FramePhase : std::uint8_t
        {
            // The engine's animation graph output for the player, before FRIK touches the body.
            NativeGraphOutput = 0,
            // The body root is placed under the HMD and posture is set.
            BodyPlaced = 1,
            LegsSolved = 2,
            // A hand transform published here (setHandWorldTransform) is solved in this same frame.
            BeforeArmSolve = 3,
            AfterArmSolve = 4,
            AfterHandPose = 5,
            AfterWeaponPosition = 6,
            BeforeWorldFinal = 7,
            // The last phase of the frame; every bone world transform is final.
            AfterWorldFinal = 8,
            // The start of FRIK's frame, before the skeleton check: the only phase that also runs while no skeleton
            // exists (loading screens, rebuilds), for per-frame housekeeping. Runs after kScopeEnter / kScopeExit.
            FrameBegin = 9,
            // The end of FRIK's frame, after AfterWorldFinal when a skeleton ran and right after FrameBegin's
            // early return when none did; runs every frame like FrameBegin, so a FrameBegin/FrameEnd pair always
            // brackets a frame even when the skeleton phases were skipped (release or rebuild mid-frame).
            FrameEnd = 10,
        };

        /**
         * Frame-phase callback. Runs on the game update thread inside FRIK's frame; must not register or
         * unregister frame callbacks. Since v2.3.
         */
        using FrameCallback = void(FRIK_CALL*)(std::uint32_t phase, void* userData) noexcept;

        /**
         * Which tracked transform of a hand getTrackedHandTransform reads. Since v2.3.
         */
        enum class TrackedHandKind : std::uint8_t
        {
            // The VR controller node.
            Wand = 0,
            // The weapon offset node FRIK dampens and drives the first-person arm from.
            WeaponOffset = 1,
            // The first-person hand FRIK solves the body arm to when no hand transform is published.
            FirstPersonHand = 2,
        };

        /**
         * World transforms of one arm chain, shoulder to hand. validMask bit i is set when bone i exists
         * (forearm2 / forearm3 do not in power armor); a missing bone reads as identity. Since v2.3.
         */
        struct ArmChainTransforms
        {
            std::uint32_t structSize = 0;
            std::uint32_t validMask = 0;
            RE::NiTransform shoulder{};
            RE::NiTransform upperArm{};
            RE::NiTransform upperArmTwist{};
            RE::NiTransform forearm1{};
            RE::NiTransform forearm2{};
            RE::NiTransform forearm3{};
            RE::NiTransform hand{};
            std::uint32_t reserved[4] = {};
        };

        static_assert(sizeof(ArmChainTransforms) == 480, "ArmChainTransforms ABI changed");

        /**
         * How a hand was solved this frame (getHandSolveResult). Since v2.3.
         */
        enum class HandSolveState : std::uint8_t
        {
            SkeletonNotReady = 0,
            // No hand transform is published for this hand; solved to the tracked hand.
            NoClaim = 1,
            // Solved to the published hand transform.
            Consumed = 2,
            // The published target was out of reach; solved to the tracked hand for this frame instead.
            Unreachable = 3,
        };

        /**
         * Which stored weapon offset getWeaponOffset reads; each is kept per weapon. Since v2.5.
         */
        enum class WeaponOffsetMode : std::uint8_t
        {
            // The weapon node's local transform under the primary hand, scale included.
            Weapon = 0,
            // The rotation of the primary hand holding the stock.
            PrimaryHand = 1,
            // The offhand gripping the weapon.
            OffHand = 2,
            // The throwable in the primary hand.
            Throwable = 3,
            // The back-of-hand UI (HP, ammo) on the hand.
            BackOfHandUI = 4,
        };

        /**
         * Where the offset getWeaponOffset returned comes from. Since v2.5.
         */
        enum class WeaponOffsetSource : std::uint8_t
        {
            // FRIK has no offset for the weapon and mode.
            None = 0,
            // One of the default offsets FRIK ships with.
            BuiltIn = 1,
            // One the player saved in FRIK's weapon adjustment, or a file in FRIK_Config\Weapons_Offsets.
            Saved = 2,
        };

        /**
         * Get the API v2 version number.
         * Use this to check compatibility before calling other functions.
         */
        std::uint32_t(FRIK_CALL* getVersion)();

        /**
         * Get the mod version string. i.e. "0.78.0"
         */
        const char*(FRIK_CALL* getModVersion)();

        /**
         * Check if FRIK is ready and the skeleton is initialized.
         */
        bool(FRIK_CALL* isSkeletonReady)();

        /**
         * Is any of the FRIK config UI open (main, Pipboy, weapon adjustment).
         */
        bool(FRIK_CALL* isConfigOpen)();

        /**
         * Is FRIK selfie mode currently on or off.
         */
        bool(FRIK_CALL* isSelfieModeOn)();

        /**
         * Set FRIK selfie mode on or off.
         */
        void(FRIK_CALL* setSelfieModeOn)(bool setOn);

        /**
         * Is the player currently holding the weapon with two hands. i.e. offhand is holding the weapon.
         */
        bool(FRIK_CALL* isOffHandGrippingWeapon)();

        /**
         * Is the player currently have the FRIK Pipboy open.
         */
        bool(FRIK_CALL* isWristPipboyOpen)();

        /**
         * Get the world position of the index fingertip.
         */
        RE::NiPoint3(FRIK_CALL* getIndexFingerTipPosition)(Hand hand);

        /**
         * Get the current state of given hand pose tag to identify if it is active in FRIK.
         * Can be used to identify if another system is overriding the hand pose and your mod should react accordingly.
         */
        HandPoseTagState(FRIK_CALL* getHandPoseSetTagState)(const char* tag, Hand hand);

        /**
         * Get the current hand pose as active in FRIK.
         */
        HandPoseKind(FRIK_CALL* getCurrentHandPose)(Hand hand);

        /**
         * Set a predefined hand pose override at an explicit priority.
         *
         * Overrides are ordered by priority (highest wins); equal priorities are
         * broken by the most recently registered tag. Re-setting a tag you already
         * hold updates its pose in place and keeps its original position in that
         * order, so refreshing every frame never walks you past an equal-priority
         * peer - clear the tag and set it again to claim the tie.
         * Use HAND_POSE_PRIORITY_DEFAULT unless you have a reason not to, and see
         * HAND_POSE_PRIORITY_FRIK_INTERNAL for where FRIK's own poses sit.
         *
         * Use the tag to uniquely identify different systems using hand pose overrides.
         * Passing HandPoseKind::Unset clears this tag's override.
         * Use setHandPoseCustom for HandPoseKind::Custom.
         *
         * Overrides are cleared on skeleton destruction and must be republished
         * after LifecycleEvent::kSkeletonReady.
         * @param priority must be >= 0.
         * @return true if successful.
         */
        bool(FRIK_CALL* setHandPose)(const char* tag, Hand hand, HandPoseKind handPose, int priority);

        /**
         * Set a full hand pose override with per-joint finger values, per-finger splay,
         * and palm motion, at an explicit priority.
         * For a uniform per-finger flex, set prox/mid/dist of each finger to the same value.
         * Use clearHandPose to release the override.
         *
         * Overrides are cleared on skeleton destruction and must be republished
         * after LifecycleEvent::kSkeletonReady.
         * @return true if successful.
         */
        bool(FRIK_CALL* setHandPoseCustom)(const char* tag, Hand hand, const HandPoseData& handPose, int priority);

        /**
         * Replace the finger bone local transforms of an existing tagged override.
         *
         * The tag must already hold an override (set one of the setHandPose*
         * functions first); this call fails if it does not. Since v2.3 the transforms
         * survive later setHandPose* updates of the tag (before, every pose update
         * cleared them); clearHandPose or a new mask replaces them.
         * @return true if successful.
         */
        bool(FRIK_CALL* setHandPoseCustomLocalTransforms)(const char* tag, Hand hand, const FingerLocalTransformOverride* overrideData, int priority);

        /**
         * Resolve the finger bone local transforms FRIK would use for a given pose,
         * without applying it. Accounts for power armor.
         * @return true if every finger bone resolved.
         */
        bool(FRIK_CALL* getHandPoseLocalTransformsForPose)(Hand hand, const HandPoseData& handPose, FingerLocalTransformOverride* outTransforms);

        /**
         * Convert a complete physical-hand finger pose into the opposite hand's
         * anatomical pose. sourceHand must be Hand::Left or Hand::Right.
         * @return true if every finger bone mirrored.
         */
        bool(FRIK_CALL* mirrorFingerLocalTransforms)(Hand sourceHand, const FingerLocalTransformOverride* sourceTransforms, FingerLocalTransformOverride* outTargetTransforms);

        /**
         * Clear the hand pose override for this tag so FRIK regains control.
         * Only clears the specific tag hand pose override.
         * @return true if successful.
         */
        bool(FRIK_CALL* clearHandPose)(const char* tag, Hand hand);

        /**
         * Take over where a hand is placed for a specific tag, giving FRIK the world
         * transform to solve the arm to instead of the tracked controller. This is
         * independent of the hand pose functions above, which own the fingers: a tag
         * can set either, both, or neither.
         * The highest-priority tag owns the hand; equal priorities are broken by
         * the most recently published.
         *
         * The transform is consumed by FRIK's arm solve on its next skeleton frame
         * rather than applied during this call, so the arm is solved exactly once per
         * frame and everything FRIK derives from the hand stays consistent with it.
         * A published transform keeps owning the hand until it is cleared, so a client
         * holding a hand steady does not have to republish every frame; a client
         * tracking a moving target republishes whenever the target changes.
         * Call on the game update thread.
         *
         * Registrations are cleared on skeleton destruction and must be republished
         * after LifecycleEvent::kSkeletonReady.
         * @param worldTransform the wrist transform in world space, not hand-local space.
         * @param priority must be >= 0.
         * @return true if the transform was accepted. This reports validation only -
         * whether the arm can reach the target is decided per frame by the solver,
         * which falls back to FRIK's own posing for a frame it cannot solve.
         */
        bool(FRIK_CALL* setHandWorldTransform)(const char* tag, Hand hand, const RE::NiTransform& worldTransform, int priority);

        /**
         * Clear the hand transform for this tag, handing the hand back on the next
         * frame to FRIK (or to the next highest-priority tag).
         * @return true if successful.
         */
        bool(FRIK_CALL* clearHandWorldTransform)(const char* tag, Hand hand);

        /**
         * Adds a button to open external mod config via a button in FRIK main config UI.
         */
        bool(FRIK_CALL* registerOpenModSettingButtonToMainConfig)(const OpenExternalModConfigData& data);

        /**
         * Enable/disable FRIK offhand weapon gripping for a specific tag.
         * The tag must be unique per external system using this API.
         * FRIK keeps only the blocked state, so gripping remains disabled while any tag is blocking it.
         * @return true if successful.
         */
        bool(FRIK_CALL* blockOffHandWeaponGripping)(const char* tag, bool block);

        /**
         * Enable/disable a FRIK subsystem/feature for a specific tag.
         * The tag must be unique per external system using this API.
         * FRIK keeps only the blocked state, so the feature stays disabled while any tag is still blocking it.
         * Use when your mod replaces a FRIK feature (e.g. provides its own flashlight) and wants FRIK's turned off.
         * @param block true to disable the feature, false to release this tag's block.
         * @return true if successful.
         */
        bool(FRIK_CALL* blockFeature)(const char* tag, Feature feature, bool block);

        /**
         * Check whether a FRIK subsystem/feature is currently disabled (blocked by any tag).
         * @return true if the feature is currently blocked/disabled.
         */
        bool(FRIK_CALL* isFeatureBlocked)(Feature feature);

        /**
         * Block FRIK's built-in primary weapon hand pose for a specific tag.
         * While blocked, FRIK yields every built-in primary weapon hand-pose
         * contributor, including its per-weapon primary-hand grip rotation.
         * @return true if successful.
         */
        bool(FRIK_CALL* blockPrimaryHandWeaponPose)(const char* tag, bool block);

        /**
         * Block FRIK's ownership of the primary weapon scene node for a specific tag,
         * so an external system can drive the weapon transform itself. While blocked FRIK writes
         * nothing to the node (no offsets, no re-glue to the hand); since v2.3 it no longer changes
         * which hand the node is parented under, see setWeaponNodeParentHand.
         * @return true if successful.
         */
        bool(FRIK_CALL* blockPrimaryWeaponNodeOwnership)(const char* tag, bool block);

        /**
         * Read the current effective value for a FRIK config section/key into the caller-provided buffer.
         * The value returned is the active session override if one is set (see setConfigValueOverride),
         * otherwise the on-disk FRIK.toml value, otherwise defaultValue. A string value is returned as its
         * text, and any other value as its TOML text ("true", "1.5", "71.0"); the caller parses it to the
         * type it expects (e.g. std::strtof / std::atoi).
         * Always null-terminates outBuf when bufLen > 0; writes at most bufLen-1 characters plus the null.
         * Note: when the key is absent from FRIK.toml the caller's defaultValue is returned, which may
         * differ from FRIK's own built-in default for that key.
         * @param defaultValue value returned when the key is missing; may be null (treated as empty).
         * @return the full value length excluding the null terminator; if >= bufLen the value was truncated.
         */
        int(FRIK_CALL* getConfigValue)(const char* section, const char* key, char* outBuf, int bufLen, const char* defaultValue);

        /**
         * Check whether a session override is currently set for a FRIK config section/key.
         */
        bool(FRIK_CALL* hasConfigValueOverride)(const char* section, const char* key);

        /**
         * Set an in-memory override for a FRIK config section/key for the rest of this game session.
         * The override is re-applied on every config (re)load, so it survives FRIK.toml live-reload, and
         * is never written to disk (cleared on game restart). The value is given as a string and taken in
         * the type FRIK.toml has for the key ("no" for a bool, "2" for a float), so it works for any config
         * value (bool/int/float/string, and a transform, binding or hand pose as the TOML text of its table,
         * "{ pos = [1, 2, 3] }"; a binding also takes its line, "offhand tap grip" or "none"). A key renamed
         * when its type changed is reached by its old name ("sOpenConfigButton" sets "kOpenConfigButton").
         * getConfigValue then returns it as it applies ("false", "2.0"). FRIK reloads its config
         * immediately so the change takes effect right away.
         * @param caller name of the calling mod: the owner of the override, used for FRIK logging and shown to
         *        the player by Mods Config FO4 VR as who overrides the setting, so give the mod's readable name.
         *        When two owners override the same key, the one set last applies.
         * @return true if section, key, and value are all non-null and the value is of the key's type;
         *         false sets nothing.
         */
        bool(FRIK_CALL* setConfigValueOverride)(const char* caller, const char* section, const char* key, const char* value);

        /**
         * Remove a previously set session override for section/key; FRIK reloads so the value reverts to
         * its on-disk FRIK.toml value.
         * @param caller name of the calling mod: only an override set under the same name is removed.
         *        An override another owner holds on the key stays, and applies again.
         * @return true if the caller had an override for that key and it has been removed.
         */
        bool(FRIK_CALL* clearConfigValueOverride)(const char* caller, const char* section, const char* key);

        /**
         * Register or replace a tagged visual hand-recoil controller.
         *
         * Controllers are considered in descending priority and newest-first
         * order. A controller that returns false declines only the current frame,
         * allowing the next controller to respond. Registrations are cleared on
         * skeleton destruction and must be republished after kSkeletonReady.
         * Register and unregister on the game update thread; callbacks execute
         * synchronously on that same thread.
         * @return true if successful.
         */
        bool(FRIK_CALL* registerWeaponHandRecoilController)(const char* tag, WeaponHandRecoilController controller, void* userData, int priority);

        /**
         * Remove a tagged recoil controller. Removing a missing tag is idempotent.
         * @return true if successful.
         */
        bool(FRIK_CALL* unregisterWeaponHandRecoilController)(const char* tag);

        // ---- Added in v2.2 ----

        /**
         * Number of skeletons FRIK has built this session: 0 before the first, +1 on every rebuild.
         * Matches SkeletonLifecycleData::generation of the latest lifecycle message. Since v2.2.
         */
        std::uint32_t(FRIK_CALL* getSkeletonGeneration)();

        /**
         * Whether the current skeleton is the power armor rig. FRIK debounces the game's transient
         * power-armor state before rebuilding, so this only flips together with the generation. Since v2.2.
         */
        bool(FRIK_CALL* isInPowerArmor)();

        /**
         * Register or replace a scope provider with the ScopeCapability bits it takes over.
         * Providers survive skeleton rebuilds; capabilities are the union over registered tags.
         * Call once after FRIK has loaded (the GameLoaded event). Since v2.2.
         * @return false for an empty tag or unknown capability bits.
         */
        bool(FRIK_CALL* setScopeProvider)(const char* tag, std::uint32_t capabilities);

        /**
         * Drop a scope provider. Removing an unknown tag is idempotent. Since v2.2.
         */
        bool(FRIK_CALL* clearScopeProvider)(const char* tag);

        /**
         * Publish whether the player is looking through the scope. Only a provider registered with
         * PublishesLookingThrough may; publish on the game update thread whenever the state changes.
         * FRIK keys body hiding, hand and recoil damping, Pip-Boy interaction and two-handed grip
         * release on it, and broadcasts kScopeEnter / kScopeExit when it flips. Since v2.2.
         */
        bool(FRIK_CALL* setLookingThroughScope)(const char* tag, bool lookingThrough);

        /**
         * The looking-through-scope state FRIK is keying on this frame: a publishing provider's flag,
         * else whether the vanilla ScopeMenu is open. Since v2.2.
         */
        bool(FRIK_CALL* isLookingThroughScope)();

        // ---- Added in v2.3 ----

        /**
         * Register or replace a callback for one FramePhase, keyed by tag and phase. Callbacks run by descending
         * priority, then registration order. Registrations survive skeleton rebuilds; call once after FRIK has
         * loaded. Since v2.3.
         * @return false for an empty tag, null callback, unknown phase, negative priority, a full registry, or
         * when called from inside a frame callback.
         */
        bool(FRIK_CALL* registerFrameCallback)(const char* tag, std::uint32_t phase, FrameCallback callback, void* userData, int priority);

        /**
         * Drop every phase a tag registered. Removing an unknown tag is idempotent. Since v2.3.
         */
        bool(FRIK_CALL* unregisterFrameCallback)(const char* tag);

        /**
         * World transform of a tracked input for a hand, as FRIK uses it this frame. Current from
         * BeforeArmSolve on; before that phase it still holds the previous frame, and during a
         * left-carry FirstPersonHand holds the game's own re-glue instead. Since v2.3.
         * @return false without a skeleton or when the node does not exist.
         */
        bool(FRIK_CALL* getTrackedHandTransform)(Hand hand, TrackedHandKind kind, RE::NiTransform* outTransform);

        /**
         * World transform of a body bone by name, read from the flattened bone tree. Final after
         * AfterWorldFinal; earlier in the frame it holds the previous frame. Since v2.3.
         * @return false without a skeleton or for an unknown bone name.
         */
        bool(FRIK_CALL* getBoneWorldTransform)(const char* boneName, RE::NiTransform* outTransform);

        /**
         * World transforms of the live arm chain nodes for a hand. Valid after AfterArmSolve, final
         * after AfterWorldFinal. Since v2.3.
         * @return false without a skeleton or a null out pointer.
         */
        bool(FRIK_CALL* getArmChain)(Hand hand, ArmChainTransforms* outChain);

        /**
         * How a hand was solved this frame and the wrist world transform rendered for it, latched once the
         * frame's world transforms are final (so before AfterWorldFinal it holds the previous frame). A
         * published target is Consumed when the arm solved to it and Unreachable when FRIK fell back to
         * the tracked hand for that frame. Since v2.3.
         */
        HandSolveState(FRIK_CALL* getHandSolveResult)(Hand hand, RE::NiTransform* outWrist);

        /**
         * Report (active) or drop (inactive) your two-handed grip on the current weapon, keyed by tag, so
         * isOffHandGrippingWeapon and every FRIK consumer of it (Pip-Boy guards, ...) see it as gripping.
         * supportHand is the physical hand on the weapon; supportWorld, optional, its world transform.
         * The grip is tied to the current weapon: FRIK drops it on a drawn weapon change and on skeleton
         * release. Needs a skeleton. Since v2.3.
         */
        bool(FRIK_CALL* setOffHandGripping)(const char* tag, bool active, Hand supportHand, const RE::NiTransform* supportWorld);

        /**
         * Parent the primary weapon node under a hand (left-carry), keyed by tag; the newest request wins.
         * FRIK does the reparent plus its own bookkeeping (first-person arm source, weapon hand pose copy,
         * recoil hand) and restores the game's left-handed setting when the tag clears or the skeleton
         * rebuilds. Independent of blockPrimaryWeaponNodeOwnership, which since v2.3 only stops FRIK's
         * writes to the node. Since v2.3.
         */
        bool(FRIK_CALL* setWeaponNodeParentHand)(const char* tag, Hand hand);

        /**
         * Drop a tag's weapon node parent request. Since v2.3.
         */
        bool(FRIK_CALL* clearWeaponNodeParentHand)(const char* tag);

        /**
         * Is FRIK's weapon adjustment (weapon reposition mode) open. It adjusts only a weapon FRIK places,
         * so a mod that owns the weapon node yields it while this is true. Since v2.5.
         */
        bool(FRIK_CALL* isWeaponRepositionModeOpen)();

        /**
         * The offset FRIK uses for a weapon, found as FRIK finds its own: a saved offset over a built-in one,
         * the power armor offset falling back to the plain one, and the left-handed weapon offset falling back
         * to the right-handed one mirrored. weaponName is FRIK's weapon name (the display name, plus " Rifle"
         * for a weapon FRIK splits into pistol and rifle by its stock). Writes outTransform only when found.
         * Game thread. Since v2.5.
         */
        WeaponOffsetSource(FRIK_CALL* getWeaponOffset)(const char* weaponName, WeaponOffsetMode mode, bool inPowerArmor, RE::NiTransform* outTransform);

        /**
         * Size of the table as published at a given contract version; the append-only rule keeps every older prefix intact.
         */
        static constexpr std::size_t tableSizeForVersion(const std::uint32_t version)
        {
            constexpr std::size_t functionCountByVersion[] = { 0, 31, 37, 46, 46, 48 };
            const auto index = version < std::size(functionCountByVersion) ? version : std::size(functionCountByVersion) - 1;
            return functionCountByVersion[index] * sizeof(void (*)());
        }

        /**
         * Initialize the FRIK API v2 object.
         * NOTE: call after all mods have been loaded in the game (GameLoaded event).
         *
         * @param minVersion the minimal version required (default: the compiled against version).
         * Pass an older version to also run against an older FRIK, and gate every entry newer
         * than it on getVersion().
         * @return error codes:
         * 0 - Successful
         * 1 - Failed to find FRIK.dll (trying to init too early?)
         * 2 - No FRIKAPI_V2_GetApi API found
         * 3 - Failed FRIKAPI_V2_GetApi call
         * 4 - FRIK API v2 version is older than the minimal required version
         * 5 - Loaded API v2 table is smaller than minVersion requires (FRIK is older than it claims)
         */
        [[nodiscard]] static int initialize(const uint32_t minVersion = FRIK_API_V2_VERSION)
        {
            if (inst) {
                return 0;
            }

            // get FRIK.dll
            const auto frikDll = GetModuleHandleA("FRIK.dll");
            if (!frikDll) {
                return 1;
            }

            const auto getApi = reinterpret_cast<const FRIKApiV2*(FRIK_CALL*)()>(GetProcAddress(frikDll, "FRIKAPI_V2_GetApi"));
            if (!getApi) {
                return 2;
            }

            const auto frikApi = getApi();
            if (!frikApi) {
                return 3;
            }

            // check against expected version
            if (frikApi->getVersion() < minVersion) {
                return 4;
            }

            const auto getApiStructSize = reinterpret_cast<std::uint32_t(FRIK_CALL*)()>(GetProcAddress(frikDll, "FRIKAPI_V2_GetApiStructSize"));
            if (!getApiStructSize || getApiStructSize() < tableSizeForVersion(minVersion)) {
                return 5;
            }

            inst = frikApi;
            return 0;
        }

        /**
         * The initialized instance of FRIK API v2 interface.
         * Use after successful call to initialize.
         */
        inline static const FRIKApiV2* inst = nullptr;
    };

    inline constexpr std::size_t FRIK_API_V2_FUNCTION_POINTER_SIZE = sizeof(decltype(FRIKApiV2::getVersion));
    static_assert(std::is_standard_layout_v<FRIKApiV2>, "FRIKApiV2 must remain standard-layout for its exported function table ABI");
    static_assert(sizeof(FRIKApiV2) == 48 * FRIK_API_V2_FUNCTION_POINTER_SIZE, "FRIK API v2 function table layout changed");
    static_assert(FRIKApiV2::tableSizeForVersion(FRIK_API_V2_VERSION) == sizeof(FRIKApiV2), "tableSizeForVersion is out of step with the table");
}

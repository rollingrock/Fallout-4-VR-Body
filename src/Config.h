#pragma once

#include <Version.h>
#include <optional>
#include <unordered_set>

#include "core/common/CommonUtils.h"
#include "core/config/ConfigBase.h"
#include "core/modsconfig/ModsConfigFO4Api.h"
#include "resources.h"
#include "vr/game/WandActivationSphere.h"
#include "vr/input/VRControllersManager.h"
#include "weapon-position/GripMode.h"

namespace frik
{
    constexpr auto CONFIG_SECTION_MAIN = "Fallout4VRBody";
    constexpr auto CONFIG_SECTION_SMOOTH_MOVEMENT = "SmoothMovementVR";
    // Activation-sphere section for the Fallout London VR Attaboy grab gesture.
    constexpr auto CONFIG_SECTION_ATTABOY_GRAB = "FRIK_AttaboyActivationSphere";

    inline const auto BASE_PATH = common::getRelativePathInDocuments(R"(\My Games\Fallout4VR\FRIK_Config)");
    inline const auto FRIK_CONFIG_PATH = BASE_PATH + R"(\FRIK.toml)";
    inline const auto FRIK_FOLVR_CONFIG_PATH = BASE_PATH + R"(\FRIK_FOLVR.toml)";
    inline const auto MESH_HIDE_FACE_INI_PATH = BASE_PATH + R"(\Mesh_Hide\face.ini)";
    inline const auto MESH_HIDE_SKINS_INI_PATH = BASE_PATH + R"(\Mesh_Hide\skins.ini)";
    inline const auto MESH_HIDE_SLOTS_INI_PATH = BASE_PATH + R"(\Mesh_Hide\slots.ini)";
    inline const auto PIPBOY_HOLO_OFFSETS_PATH = BASE_PATH + R"(\Pipboy_Offsets\HoloPipboyPosition_v2.json)";
    inline const auto PIPBOY_SCREEN_OFFSETS_PATH = BASE_PATH + R"(\Pipboy_Offsets\PipboyPosition_v2.json)";
    inline const auto PIPBOY_ATTABOY_OFFSETS_PATH = BASE_PATH + R"(\Pipboy_Offsets\AttaboyPosition_v2.json)";
    inline const auto WEAPONS_OFFSETS_PATH = BASE_PATH + R"(\Weapons_Offsets)";

    constexpr float DEFAULT_CAMERA_HEIGHT = 120.4828f;

    /**
     * Type of weapon related position offsets.
     */
    enum class WeaponOffsetsMode : uint8_t
    {
        // The weapon offset in the primary hand.
        Weapon = 0,
        // The primary hand holding the stock.
        PrimaryHand,
        // The secondary hand gripping on the weapon.
        OffHand,
        // The throwable weapon offset in the primary hand.
        Throwable,
        // Back of hand UI (HP,Ammo,etc.) offset on hand.
        BackOfHandUI,
    };

    enum class FlashlightLocation : uint8_t
    {
        Head = 0,
        LeftArm,
        RightArm
    };

    enum class DampenPipboyScreenMode : uint8_t
    {
        None = 0,
        Movement,
        HoldInPlace
    };

    // values of [Fallout4VRBody] by their keys, as an in-game config keeps them (Config::saveMainValues)
    using MainValues = std::vector<std::pair<std::string, mods_config::api::Value>>;

    /**
     * Holds all the configuration variables used in the mod.
     * Most of the configuration variables are loaded from the FRIK.toml file.
     * Some values can be changed in-game and persisted into the FRIK.toml file.
     */
    class Config : public ConfigBase
    {
    public:
        explicit Config()
            : ConfigBase(Version::PROJECT, FRIK_CONFIG_PATH, IDR_FRIK_CONFIG)
        {}

        virtual void load() override;
        void loadConfigOnly();

        /**
         * FRIK's in-game configs were opened from Mods Config FO4 VR's page of FRIK: their changes are handed to its menu
         * as pending edits, which its Save writes, instead of FRIK writing FRIK.toml. Set as an adjustment opens from its
         * page, and cleared as the last config closes.
         */
        void setEditingForModsConfig(const bool editing)
        {
            _editingForModsConfig = editing;
        }

        bool isEditingForModsConfig() const
        {
            return _editingForModsConfig;
        }

        void saveBodyAdjustment();
        MainValues bodyAdjustmentValues() const;
        void setBodyAdjustmentValue(std::string_view key, float value);
        bool saveMainValues(const MainValues& values);

        void reloadForFalloutLondonVR();
        void setFlashlightLocation(FlashlightLocation location);
        void toggleIsHoloPipboy();
        void toggleDampenPipboyScreen();
        void togglePipBoyOpenWhenLookAt();
        void togglePipBoyCloseWhenLookAway();
        bool savePipboyScale(float scale);
        void saveIsPlayingSeated(bool iIsPlayingSeated);
        void saveHideHeadEquipment(bool hide);
        void saveDampenHands(bool iDampenHands);
        void setTwoHandedGripMode(TwoHandedGripMode mode);

        float getPlayerBodyOffsetUp() const;
        void setPlayerBodyOffsetUp(float value);
        float getPlayerBodyOffsetForward() const;
        void setPlayerBodyOffsetForward(float value);
        float getPlayerHMDOffsetUp() const;
        void setPlayerHMDOffsetUp(float value);
        float getPlayerLegSlackAdjustOffset() const;
        void setPlayerLegSlackAdjustOffset(float value);

        static void openInNotepad();
        RE::NiTransform getPipboyOffset();
        RE::NiTransform getDefaultPipboyOffset();
        bool savePipboyOffset(const RE::NiTransform& transform);

        /**
         * A weapon offset found by lookupWeaponOffsets, and whether it is one of the built-in defaults.
         */
        struct WeaponOffsetLookup
        {
            RE::NiTransform transform;
            bool builtIn = false;
        };

        std::optional<RE::NiTransform> getWeaponOffsets(const std::string& name, const WeaponOffsetsMode& mode, bool inPA) const;
        std::optional<WeaponOffsetLookup> lookupWeaponOffsets(const std::string& name, const WeaponOffsetsMode& mode, bool inPA) const;

        bool saveWeaponOffsets(const std::string& name, const RE::NiTransform& transform, const WeaponOffsetsMode& mode, bool inPA);
        void removeWeaponOffsets(const std::string& name, const WeaponOffsetsMode& mode, bool inPA, bool replaceWithEmbedded);

        // Config variables: See FRIK.toml for descriptions.

        // Player/Skeleton
        bool setScale = true;
        float fVrScale = 0;
        float playerHeight = 0;
        float armLength = 0;

        // Arm solver (see FRIK.toml; 0 on the angle keys keeps the pre-0.79.1 behaviour)
        float armElbowMinFlexionDeg = 0;
        float armElbowMaxFlexionDeg = 0;
        float armTwistWindowMinDeg = 0;
        bool armSmoothBlends = false;
        float armShoulderReachFraction = 0;
        float armShoulderDownwardDamp = 0;
        float armUpperTwistSplit = 0;
        float armForearmTwistWeight1 = 0;
        float armForearmTwistWeight2 = 0;
        float armForearmTwistWeight3 = 0;
        bool armFrameRateIndependentSmoothing = false;

        // Head Geometry Hide
        bool hideHead = false;
        bool hideHeadEquipment = false;
        bool hideSkin = false;

        const std::vector<std::string>& faceGeometry() const
        {
            return _faceGeometry;
        }

        const std::vector<std::string>& skinGeometry() const
        {
            return _skinGeometry;
        }

        const std::vector<int>& hideEquipSlotIndexes() const
        {
            return _hideEquipSlotIndexes;
        }

        // is the player playing standing or sitting
        bool isPlayingSeated = false;
        float comfortSneakHackStaticBodyPitchAngle = 0;

        // HMD, body, and leg slack adjust offsets for standing/sitting and in/out of Power Armor
        float playerHMDOffsetUpStanding = 0;
        float playerBodyOffsetUpStanding = 0;
        float playerLegSlackAdjustOffsetStanding = 0;
        float playerBodyOffsetForwardStanding = 0;
        float playerHMDOffsetUpSitting = 0;
        float playerBodyOffsetUpSitting = 0;
        float playerLegSlackAdjustOffsetSitting = 0;
        float playerBodyOffsetForwardSitting = 0;

        float playerHMDOffsetUpStandingInPA = 0;
        float playerBodyOffsetUpStandingInPA = 0;
        float playerLegSlackAdjustOffsetStandingInPA = 0;
        float playerBodyOffsetForwardStandingInPA = 0;
        float playerHMDOffsetUpSittingInPA = 0;
        float playerBodyOffsetUpSittingInPA = 0;
        float playerLegSlackAdjustOffsetSittingInPA = 0;
        float playerBodyOffsetForwardSittingInPA = 0;

        float headBackPositionOffset = 0;
        float skeletonLegSlackTarget = 0;

        // Pipboy
        float pipBoyScale = 0;
        bool hidePipboy = false;
        bool isHoloPipboy = false;
        bool holoPipboyKeepWristModel = false;
        bool leftHandedPipBoy = false;
        bool enablePrimaryControllerPipboyUse = false;
        bool pipboyOpenWhenLookAt = false;
        bool pipboyOpenWithButtonOnlyWhenLookingAt = false;
        bool pipboyCloseWhenLookAway = false;
        bool pipboyCloseWhenMovingWhileLookingAway = false;
        bool pipboyHolsterWeaponForOperation = false;
        float pipboyLookAtThreshold = 0;
        float pipboyLookAwayThreshold = 0;
        float pipboyButtonLookAtThreshold = 0;
        float pipboyOperationFingerDetectionRange = 0;
        int pipBoyOnDelay = 0;
        int pipBoyOffDelay = 0;
        // Controller input that opens / closes the Pipboy.
        input::InputBinding pipboyOpenBinding{ input::Hand::Offhand, input::ActivationType::Tap, vr::k_EButton_SteamVR_Trigger };
        input::InputBinding pipboyCloseBinding{ input::Hand::Offhand, input::ActivationType::Tap, vr::k_EButton_Grip };
        // Controller input that must be held to move the holo Pipboy screen (see DampenPipboyScreenMode::HoldInPlace).
        input::InputBinding holdPipboyScreenBinding;

        // Pipboy Torch/Flashlight
        bool removeFlashlight = false;
        bool flashlightEnabled = false;
        FlashlightLocation flashlightLocation = FlashlightLocation::Head;
        // Switch the torch between head and hand: tapped on whichever hand is near the head (one binding per hand).
        input::InputBinding switchTorchLeftBinding{ input::Hand::Left, input::ActivationType::Tap, vr::k_EButton_Grip };
        input::InputBinding switchTorchRightBinding{ input::Hand::Right, input::ActivationType::Tap, vr::k_EButton_Grip };

        // Fallout London VR support: grab the Attaboy off the belt (a proximity gesture) to toggle the Pipboy.
        // Loaded from the [AttaboyGrab] activation-sphere section; disable by setting kPrimaryBinding = { type = "none" }.
        game::WandActivationConfig attaboyGrab;

        // Weapon offhand grip
        bool enableOffHandGripping = false;
        TwoHandedGripMode twoHandedGripMode = TwoHandedGripMode::Mode3;
        float gripLetGoThreshold = 0;
        // Offhand input that grips / releases a two-handed weapon (press = grab and release toggle, modes 2/3/4).
        input::InputBinding offhandGripBinding{ input::Hand::Offhand, input::ActivationType::Press, vr::k_EButton_Grip };
        // Offhand input that must stay held to keep gripping (mode 3 releases the grip when this is no longer held).
        input::InputBinding offhandGripHoldBinding{ input::Hand::Offhand, input::ActivationType::HoldDown, vr::k_EButton_Grip };

        // Dampen hands
        bool dampenHands = false;
        bool dampenHandsInVanillaScope = false;
        bool hideBodyInVanillaScope = true;
        float dampenHandsRotation = 0;
        float dampenHandsTranslation = 0;
        float dampenHandsRotationInVanillaScope = 0;
        float dampenHandsTranslationInVanillaScope = 0;

        // Dampen Pipboy screen
        DampenPipboyScreenMode dampenPipboyScreenMode = DampenPipboyScreenMode::None;
        float dampenPipboyThreshold = 0;
        float dampenPipboyMultiplier = 0;

        // Misc
        bool showPAHUD = false;
        float selfieOutFrontDistance = 0;
        bool selfieIgnoreHideFlags = false;
        // Controller input that toggles selfie mode (only when the Pipboy is off, as it shares the button).
        input::InputBinding toggleSelfieBinding;
        float scopeAdjustDistance = 0;
        // Controller input that opens the in-VR configuration menu. Default: long-press both thumbsticks
        // (primary thumbstick held past the duration while the offhand thumbstick is also held).
        input::InputBinding openMainConfigBinding;

        // Smooth Movement
        bool disableSmoothMovement = false;
        float smoothingAmount = 0;
        float smoothingAmountHorizontal = 0;
        float dampingMultiplier = 0;
        float dampingMultiplierHorizontal = 0;
        float stoppingMultiplier = 0;
        float stoppingMultiplierHorizontal = 0;
        int disableInteriorSmoothing = 0;
        int disableInteriorSmoothingHorizontal = 0;

        // is the game is a Fallout London VR modded version
        bool isFalloutLondonVR = false;
        bool ignoreFalloutLondonVR = false;

    protected:
        virtual void loadConfigInternal(const toml::table& config) override;
        void updateConfigToLatestVersionCustom(int currentVersion, int latestVersion, const toml::table& old, common::TomlEditor& latest) const override;

    private:
        void loadHideMeshes();
        void loadHideEquipmentSlots();
        void loadPipboyOffsets();
        void loadWeaponsOffsets();
        static void setupFolders();
        static std::string getWeaponNameWithMode(const std::string& name, const WeaponOffsetsMode& mode, bool inPA, bool leftHanded);
        std::string getPipboyOffsetKey() const;
        std::string getPipboyOffsetPath() const;

        bool _editingForModsConfig = false;

        // hide meshes
        std::vector<std::string> _faceGeometry;
        std::vector<std::string> _skinGeometry;
        std::vector<int> _hideEquipSlotIndexes;

        // offsets
        std::unordered_map<std::string, RE::NiTransform> _pipboyOffsets;
        std::unordered_map<std::string, RE::NiTransform> _weaponsOffsets;
        std::unordered_map<std::string, RE::NiTransform> _weaponsEmbeddedOffsets;
        // keys of _weaponsOffsets that come from a file the player saved, not from the built-in defaults
        std::unordered_set<std::string> _weaponsSavedOffsetKeys;
    };

    // Global singleton for easy access
    inline Config g_config; // NOLINT(clang-diagnostic-unique-object-duplication)
}

// ReSharper disable StringLiteralTypo

#include "Config.h"

#include <filesystem>

#include "core/common/CommonUtils.h"
#include "core/game/GameUtils.h"
#include "vr/input/VRControllersManager.h"

using namespace common;

namespace frik
{
    namespace
    {
        /**
         * A right-handed weapon offset as the left hand holds it: a half turn about the barrel and z flipped, which is what
         * every shipped right/left weapon pair differs by (32 pairs, median 1.4 degrees off the hand-tuned left one).
         */
        RE::NiTransform mirroredForLeftHand(RE::NiTransform transform)
        {
            for (int i = 0; i < 3; ++i) {
                transform.rotate.entry[i][1] = -transform.rotate.entry[i][1];
                transform.rotate.entry[i][2] = -transform.rotate.entry[i][2];
            }
            transform.translate.z = -transform.translate.z;
            return transform;
        }

        config::ConfigValue toConfigValue(const mods_config::api::Value& value)
        {
            return std::visit(
                [](const auto& typed) {
                    return config::ConfigValue(typed);
                },
                value);
        }
    }

    /**
     * Load the FRIK.toml config, hide meshes, and weapon offsets.
     * Handle creating the FRIK.toml file if it doesn't exist, from the player's FRIK.ini when there is one.
     * Handle updating the FRIK.toml file if the version is old.
     */
    void Config::load()
    {
        setupFolders();

        logger::info("Load config...");
        loadConfig();

        logger::info("Load hide meshes...");
        loadHideMeshes();

        logger::info("Load pipboy offsets...");
        loadPipboyOffsets();

        logger::info("Load weapon offsets...");
        loadWeaponsOffsets();
    }

    /**
     * Load only the FRIK.toml config from the file and override in-memory values.
     */
    void Config::loadConfigOnly()
    {
        logger::info("Load config only...");
        loadConfig();
    }

    /**
     * Reloads the config for Fallout London VR mod.
     * Using different config file as the mod changes a lot of the game.
     */
    void Config::reloadForFalloutLondonVR()
    {
        switchConfigFile(FRIK_FOLVR_CONFIG_PATH);
    }

    void Config::setFlashlightLocation(const FlashlightLocation location)
    {
        flashlightLocation = location;
        saveMainValues({ { "iFlashlightLocation", static_cast<int>(flashlightLocation) } });
    }

    void Config::toggleIsHoloPipboy()
    {
        isHoloPipboy = !isHoloPipboy;
        saveMainValues({ { "HoloPipBoyEnabled", isHoloPipboy } });
    }

    void Config::toggleDampenPipboyScreen()
    {
        dampenPipboyScreenMode = static_cast<DampenPipboyScreenMode>((static_cast<uint8_t>(dampenPipboyScreenMode) + 1) % 3);
        saveMainValues({ { "iDampenPipboyScreenMode", static_cast<int>(dampenPipboyScreenMode) } });
    }

    void Config::togglePipBoyOpenWhenLookAt()
    {
        pipboyOpenWhenLookAt = !pipboyOpenWhenLookAt;
        saveMainValues({ { "PipBoyOpenWhenLookAt", pipboyOpenWhenLookAt } });
    }

    void Config::togglePipBoyCloseWhenLookAway()
    {
        pipboyCloseWhenLookAway = !pipboyCloseWhenLookAway;
        saveMainValues({ { "PipBoyCloseWhenLookAway", pipboyCloseWhenLookAway } });
    }

    /**
     * Keep the Pip-Boy model scale the Pip-Boy config set, see saveMainValues. One Mods Config FO4 VR's menu refuses, as
     * one outside its slider, leaves the scale as it was and returns false.
     */
    bool Config::savePipboyScale(const float scale)
    {
        const auto kept = pipBoyScale;
        pipBoyScale = scale;
        if (!saveMainValues({ { "PipboyScale", pipBoyScale } })) {
            pipBoyScale = kept;
            return false;
        }
        return true;
    }

    void Config::saveIsPlayingSeated(const bool iIsPlayingSeated)
    {
        this->isPlayingSeated = iIsPlayingSeated;
        saveMainValues({ { "bIsPlayingSeated", iIsPlayingSeated } });
    }

    void Config::saveHideHeadEquipment(const bool hide)
    {
        hideHeadEquipment = hide;
        saveMainValues({ { "bHidePlayerHeadEquipment", hide } });
    }

    void Config::saveDampenHands(const bool iDampenHands)
    {
        this->dampenHands = iDampenHands;
        saveMainValues({ { "DampenHands", iDampenHands } });
    }

    /**
     * Apply and persist the grip mode shared by both configuration menus.
     */
    void Config::setTwoHandedGripMode(const TwoHandedGripMode mode)
    {
        twoHandedGripMode = mode;
        saveMainValues({ { "iTwoHandedGripMode", static_cast<int>(twoHandedGripMode) } });
    }

    /**
     * Keep values of [Fallout4VRBody] an in-game config changed, which the caller has set in memory already. While an
     * adjustment opened from Mods Config FO4 VR's page is open, each is handed to its menu as a pending edit, which its
     * Save writes and its Discard takes back, and nothing is written: the menu's preview of it only records the value, it
     * reloads nothing. Returns false when the menu refuses one, as one outside its slider: the caller puts it back.
     * Otherwise they are written to FRIK.toml, and the menu reads FRIK's values again.
     */
    bool Config::saveMainValues(const MainValues& values)
    {
        auto& modsConfig = mods_config::api::ModsConfigFO4Client::get();
        if (_editingForModsConfig) {
            bool all = true;
            for (const auto& [key, value] : values) {
                // a setting of FRIK's config spec with no id of its own is named by its key and its section
                if (!modsConfig.setPendingValue(std::format("{}:{}", key, CONFIG_SECTION_MAIN), value)) {
                    // an adjustment held at the end of a slider is refused every frame
                    logger::sampleDebug("Mods Config FO4 VR refused '{}', which is not kept", key);
                    all = false;
                }
            }
            return all;
        }

        std::vector<config::ConfigEntry> entries;
        for (const auto& [key, value] : values) {
            entries.push_back(config::ConfigEntry{ CONFIG_SECTION_MAIN, key, toConfigValue(value) });
        }
        saveConfigValues(entries);
        modsConfig.reloadValues();
        return true;
    }

    /**
     * Move what FRIK.toml changed from FRIK.ini, for a version 0 config imported from it: the three grip flags are
     * the one iTwoHandedGripMode.
     */
    void Config::updateConfigToLatestVersionCustom(const int currentVersion, const int /*latestVersion*/, const toml::table& old, common::TomlEditor& latest) const
    {
        if (currentVersion == 0) {
            latest.set({ CONFIG_SECTION_MAIN, "iTwoHandedGripMode" }, static_cast<int>(gripModeFromIniFlags(old[CONFIG_SECTION_MAIN])));
        }
    }

    float Config::getPlayerBodyOffsetUp() const
    {
        if (isPlayingSeated) {
            return game::isInPowerArmor() ? playerBodyOffsetUpSittingInPA : playerBodyOffsetUpSitting;
        }
        return game::isInPowerArmor() ? playerBodyOffsetUpStandingInPA : playerBodyOffsetUpStanding;
    }

    void Config::setPlayerBodyOffsetUp(const float value)
    {
        if (isPlayingSeated) {
            if (game::isInPowerArmor()) {
                playerBodyOffsetUpSittingInPA = value;
            } else {
                playerBodyOffsetUpSitting = value;
            }
        } else {
            if (game::isInPowerArmor()) {
                playerBodyOffsetUpStandingInPA = value;
            } else {
                playerBodyOffsetUpStanding = value;
            }
        }
    }

    float Config::getPlayerBodyOffsetForward() const
    {
        if (isPlayingSeated) {
            return game::isInPowerArmor() ? playerBodyOffsetForwardSittingInPA : playerBodyOffsetForwardSitting;
        }
        return game::isInPowerArmor() ? playerBodyOffsetForwardStandingInPA : playerBodyOffsetForwardStanding;
    }

    void Config::setPlayerBodyOffsetForward(const float value)
    {
        if (isPlayingSeated) {
            if (game::isInPowerArmor()) {
                playerBodyOffsetForwardSittingInPA = value;
            } else {
                playerBodyOffsetForwardSitting = value;
            }
        } else {
            if (game::isInPowerArmor()) {
                playerBodyOffsetForwardStandingInPA = value;
            } else {
                playerBodyOffsetForwardStanding = value;
            }
        }
    }

    float Config::getPlayerHMDOffsetUp() const
    {
        if (isPlayingSeated) {
            return game::isInPowerArmor() ? playerHMDOffsetUpSittingInPA : playerHMDOffsetUpSitting;
        }
        return game::isInPowerArmor() ? playerHMDOffsetUpStandingInPA : playerHMDOffsetUpStanding;
    }

    void Config::setPlayerHMDOffsetUp(const float value)
    {
        if (isPlayingSeated) {
            if (game::isInPowerArmor()) {
                playerHMDOffsetUpSittingInPA = value;
            } else {
                playerHMDOffsetUpSitting = value;
            }
        } else {
            if (game::isInPowerArmor()) {
                playerHMDOffsetUpStandingInPA = value;
            } else {
                playerHMDOffsetUpStanding = value;
            }
        }
    }

    float Config::getPlayerLegSlackAdjustOffset() const
    {
        if (isPlayingSeated) {
            return game::isInPowerArmor() ? playerLegSlackAdjustOffsetSittingInPA : playerLegSlackAdjustOffsetSitting;
        }
        return game::isInPowerArmor() ? playerLegSlackAdjustOffsetStandingInPA : playerLegSlackAdjustOffsetStanding;
    }

    void Config::setPlayerLegSlackAdjustOffset(const float value)
    {
        if (isPlayingSeated) {
            if (game::isInPowerArmor()) {
                playerLegSlackAdjustOffsetSittingInPA = value;
            } else {
                playerLegSlackAdjustOffsetSitting = value;
            }
        } else {
            if (game::isInPowerArmor()) {
                playerLegSlackAdjustOffsetStandingInPA = value;
            } else {
                playerLegSlackAdjustOffsetStanding = value;
            }
        }
    }

    /**
     * Open the FRIK.toml file in Notepad for editing.
     */
    void Config::openInNotepad()
    {
        ShellExecuteA(nullptr, "open", "notepad.exe", FRIK_CONFIG_PATH.c_str(), nullptr, SW_SHOWNORMAL);
    }

    /**
     * Get the Pipboy offset of the currently used Pipboy type.
     */
    RE::NiTransform Config::getPipboyOffset()
    {
        return _pipboyOffsets[getPipboyOffsetKey()];
    }

    /**
     * Get the factory-default Pipboy offset for the currently used Pipboy type, read from the embedded resources.
     */
    RE::NiTransform Config::getDefaultPipboyOffset()
    {
        auto defaults = loadEmbeddedOffsets(IDR_PIPBOY_HOLO_OFFSETS, IDR_PIPBOY_ATTABOY_OFFSETS);
        return defaults[getPipboyOffsetKey()];
    }

    /**
     * Save the Pipboy offset to the offsets map.
     */
    bool Config::savePipboyOffset(const RE::NiTransform& transform)
    {
        const auto key = getPipboyOffsetKey();
        _pipboyOffsets[key] = transform;
        return saveOffsetsToJsonFile(key, transform, getPipboyOffsetPath());
    }

    /**
     * Get weapon offsets for given weapon name and mode.
     * Use non-PA mode if PA mode offsets not found.
     */
    std::optional<RE::NiTransform> Config::getWeaponOffsets(const std::string& name, const WeaponOffsetsMode& mode, const bool inPA) const
    {
        const auto lookup = lookupWeaponOffsets(name, mode, inPA);
        return lookup ? std::optional{ lookup->transform } : std::nullopt;
    }

    /**
     * Get weapon offsets for given weapon name and mode, and whether the entry found is a built-in default rather than
     * one the player saved. Use non-PA mode if PA mode offsets not found.
     */
    std::optional<Config::WeaponOffsetLookup> Config::lookupWeaponOffsets(const std::string& name, const WeaponOffsetsMode& mode, const bool inPA) const
    {
        const auto found = [this](const std::string& key) {
            return WeaponOffsetLookup{ .transform = _weaponsOffsets.at(key), .builtIn = !_weaponsSavedOffsetKeys.contains(key) };
        };
        const bool leftHanded = RE::VRSettings::IsLeftHandedMode();
        const auto key = getWeaponNameWithMode(name, mode, inPA, leftHanded);
        if (_weaponsOffsets.contains(key)) {
            return found(key);
        }
        // a left-handed player without a left-handed weapon entry gets the right-handed one mirrored, not as is (that held
        // the gun upside down); the hand-pose modes have no such relation between their pairs, so they still get none
        if (leftHanded && mode == WeaponOffsetsMode::Weapon) {
            const auto rightKey = getWeaponNameWithMode(name, mode, inPA, false);
            if (_weaponsOffsets.contains(rightKey)) {
                auto lookup = found(rightKey);
                lookup.transform = mirroredForLeftHand(lookup.transform);
                return lookup;
            }
        }
        // Check without PA (historic)
        return inPA ? lookupWeaponOffsets(name, mode, false) : std::nullopt;
    }

    /**
     * Save the weapon offset to config and filesystem.
     */
    bool Config::saveWeaponOffsets(const std::string& name, const RE::NiTransform& transform, const WeaponOffsetsMode& mode, const bool inPA)
    {
        const auto fullName = getWeaponNameWithMode(name, mode, inPA, RE::VRSettings::IsLeftHandedMode());
        _weaponsOffsets[fullName] = transform;
        _weaponsSavedOffsetKeys.insert(fullName);
        const auto offsetFilePath = std::filesystem::path{ WEAPONS_OFFSETS_PATH } / (sanitizePathWindows(fullName) + ".json");
        return saveOffsetsToJsonFile(fullName, transform, offsetFilePath.string());
    }

    /**
     * Remove the weapon offset from the config and filesystem.
     */
    void Config::removeWeaponOffsets(const std::string& name, const WeaponOffsetsMode& mode, const bool inPA, const bool replaceWithEmbedded)
    {
        const auto fullName = getWeaponNameWithMode(name, mode, inPA, RE::VRSettings::IsLeftHandedMode());
        _weaponsOffsets.erase(fullName);
        _weaponsSavedOffsetKeys.erase(fullName);
        if (replaceWithEmbedded && _weaponsEmbeddedOffsets.contains(fullName)) {
            _weaponsOffsets[fullName] = _weaponsEmbeddedOffsets[fullName];
        }

        const auto path = WEAPONS_OFFSETS_PATH + "\\" + fullName + ".json";
        logger::info("Removing weapon offsets '{}', file: '{}'", fullName.c_str(), path.c_str());
        if (!std::filesystem::remove(WEAPONS_OFFSETS_PATH + "\\" + fullName + ".json")) {
            logger::warn("Failed to remove weapon offset file: {}", fullName.c_str());
        }
    }

    /**
     * Read the config values from the loaded FRIK.toml, each with its default when the file does not have it.
     */
    void Config::loadConfigInternal(const toml::table& config)
    {
        const auto mainSection = config[CONFIG_SECTION_MAIN];
        const auto smoothMovement = config[CONFIG_SECTION_SMOOTH_MOVEMENT];

        // Player/Skeleton
        setScale = mainSection["setScale"].value_or(true);
        fVrScale = mainSection["fVrScale"].value_or(71.0f);
        playerHeight = mainSection["PlayerHeight"].value_or(120.482803f);
        armLength = mainSection["armLength"].value_or(36.0f);

        // Arm solver
        armElbowMinFlexionDeg = mainSection["fArmElbowMinFlexionDeg"].value_or(10.0f);
        armElbowMaxFlexionDeg = mainSection["fArmElbowMaxFlexionDeg"].value_or(145.0f);
        armTwistWindowMinDeg = mainSection["fArmTwistWindowMinDeg"].value_or(15.0f);
        armSmoothBlends = mainSection["bArmSmoothBlends"].value_or(true);
        armShoulderReachFraction = mainSection["fArmShoulderReachFraction"].value_or(0.15f);
        armShoulderDownwardDamp = mainSection["fArmShoulderDownwardDamp"].value_or(0.4f);
        armUpperTwistSplit = mainSection["fArmUpperTwistSplit"].value_or(0.0f);
        armForearmTwistWeight1 = mainSection["fArmForearmTwistWeight1"].value_or(0.0f);
        armForearmTwistWeight2 = mainSection["fArmForearmTwistWeight2"].value_or(0.5f);
        armForearmTwistWeight3 = mainSection["fArmForearmTwistWeight3"].value_or(0.5f);
        armFrameRateIndependentSmoothing = mainSection["bArmFrameRateIndependentSmoothing"].value_or(true);

        // Head Geometry Hide
        hideHead = mainSection["bHidePlayerHead"].value_or(false);
        hideHeadEquipment = mainSection["bHidePlayerHeadEquipment"].value_or(true);
        hideSkin = mainSection["bHidePlayerSkin"].value_or(false);

        // is the player playing standing or sitting
        isPlayingSeated = mainSection["bIsPlayingSeated"].value_or(false);

        // HMD, body, and leg slack adjust offsets
        playerHMDOffsetUpStanding = mainSection["fPlayerHMDOffsetUpStanding"].value_or(8.6f);
        playerBodyOffsetUpStanding = mainSection["fPlayerBodyOffsetUpStanding"].value_or(-4.2f);
        playerLegSlackAdjustOffsetStanding = mainSection["fPlayerLegSlackAdjustOffsetStanding"].value_or(0.0f);
        playerBodyOffsetForwardStanding = mainSection["fPlayerBodyOffsetForwardStanding"].value_or(-3.0f);
        playerHMDOffsetUpSitting = mainSection["fPlayerHMDOffsetUpSitting"].value_or(35.0f);
        playerBodyOffsetUpSitting = mainSection["fPlayerBodyOffsetUpSitting"].value_or(-5.0f);
        playerLegSlackAdjustOffsetSitting = mainSection["fPlayerLegSlackAdjustOffsetSitting"].value_or(12.0f);
        playerBodyOffsetForwardSitting = mainSection["fPlayerBodyOffsetForwardSitting"].value_or(-3.0f);

        playerHMDOffsetUpStandingInPA = mainSection["fPlayerHMDOffsetUpStandingInPA"].value_or(23.0f);
        playerBodyOffsetUpStandingInPA = mainSection["fPlayerBodyOffsetUpStandingInPA"].value_or(-8.0f);
        playerLegSlackAdjustOffsetStandingInPA = mainSection["fPlayerLegSlackAdjustOffsetStandingInPA"].value_or(0.0f);
        playerBodyOffsetForwardStandingInPA = mainSection["fPlayerBodyOffsetForwardStandingInPA"].value_or(-15.0f);
        playerHMDOffsetUpSittingInPA = mainSection["fPlayerHMDOffsetUpSittingInPA"].value_or(53.0f);
        playerBodyOffsetUpSittingInPA = mainSection["fPlayerBodyOffsetUpSittingInPA"].value_or(-7.0f);
        playerLegSlackAdjustOffsetSittingInPA = mainSection["fPlayerLegSlackAdjustOffsetSittingInPA"].value_or(0.0f);
        playerBodyOffsetForwardSittingInPA = mainSection["fPlayerBodyOffsetForwardSittingInPA"].value_or(-9.0f);

        headBackPositionOffset = mainSection["fHeadBackPositionOffset"].value_or(5.0f);
        skeletonLegSlackTarget = mainSection["fSkeletonLegSlackTarget"].value_or(2.0f);

        comfortSneakHackStaticBodyPitchAngle = mainSection["fComfortSneakHackStaticBodyPitchAngle"].value_or(10.0f);

        // Pipboy
        pipBoyScale = mainSection["PipboyScale"].value_or(1.0f);
        hidePipboy = mainSection["hidePipboy"].value_or(false);
        isHoloPipboy = mainSection["HoloPipBoyEnabled"].value_or(true);
        holoPipboyKeepWristModel = mainSection["HoloPipBoyKeepWristModel"].value_or(false);
        leftHandedPipBoy = mainSection["PipboyRightArmLeftHandedMode"].value_or(false);
        enablePrimaryControllerPipboyUse = mainSection["PipboyUIPrimaryController"].value_or(true);
        pipboyOpenWhenLookAt = mainSection["PipBoyOpenWhenLookAt"].value_or(true);
        pipboyOpenWithButtonOnlyWhenLookingAt = mainSection["PipBoyOpenWithButtonOnlyWhenLookingAt"].value_or(true);
        pipboyCloseWhenLookAway = mainSection["PipBoyCloseWhenLookAway"].value_or(true);
        pipboyCloseWhenMovingWhileLookingAway = mainSection["AllowMovementWhenNotLookingAtPipboy"].value_or(true);
        pipboyHolsterWeaponForOperation = mainSection["bHolsterWeaponForOperation"].value_or(false);
        pipboyLookAtThreshold = mainSection["PipBoyLookAtThreshold"].value_or(0.75f);
        pipboyLookAwayThreshold = mainSection["PipBoyLookAwayThreshold"].value_or(0.6f);
        pipboyButtonLookAtThreshold = mainSection["PipBoyButtonLookAtThreshold"].value_or(0.6f);
        pipboyOperationFingerDetectionRange = mainSection["fPipboyOperationFingerDetectionRange"].value_or(12.0f);
        pipBoyOnDelay = mainSection["PipBoyOnDelay"].value_or(400);
        pipBoyOffDelay = mainSection["PipBoyOffDelay"].value_or(1000);
        pipboyOpenBinding = getInputBindingValue(config,
            CONFIG_SECTION_MAIN,
            "kPipboyOpenButton",
            input::InputBinding{ input::Hand::Offhand, input::ActivationType::Tap, vr::k_EButton_SteamVR_Trigger });
        pipboyCloseBinding =
            getInputBindingValue(config, CONFIG_SECTION_MAIN, "kPipboyCloseButton", input::InputBinding{ input::Hand::Offhand, input::ActivationType::Tap, vr::k_EButton_Grip });
        holdPipboyScreenBinding = getInputBindingValue(config,
            CONFIG_SECTION_MAIN,
            "kHoldPipboyScreenButton",
            input::InputBinding{
                .hand = input::Hand::Offhand,
                .type = input::ActivationType::HoldDown,
                .button = vr::k_EButton_Grip,
                .duration = 0.3f,
            });

        // Torch/Flashlight
        removeFlashlight = mainSection["bRemoveFlashlight"].value_or(false);
        flashlightLocation = static_cast<FlashlightLocation>(mainSection["iFlashlightLocation"].value_or(0));
        // change hand / head button (one binding per hand)
        switchTorchLeftBinding =
            getInputBindingValue(config, CONFIG_SECTION_MAIN, "kSwitchTorchLeftButton", input::InputBinding{ input::Hand::Left, input::ActivationType::Tap, vr::k_EButton_Grip });
        switchTorchRightBinding =
            getInputBindingValue(config, CONFIG_SECTION_MAIN, "kSwitchTorchRightButton", input::InputBinding{ input::Hand::Right, input::ActivationType::Tap, vr::k_EButton_Grip });

        // Fallout London VR support: the Attaboy grab proximity gesture (anchored to the on-belt Attaboy node).
        static const game::WandActivationConfig attaboyGrabDefaults = [] {
            game::WandActivationConfig cfg;
            cfg.zone.MakeIdentity();
            cfg.zone.translate = RE::NiPoint3(5.0f, -2.0f, 1.0f);
            cfg.zone.scale = 24.0f; // sphere diameter in game units (radius = scale * beltNodeWorldScale * 0.5)
            cfg.primary = input::InputBinding{ .hand = input::Hand::Left, .type = input::ActivationType::Tap, .button = vr::k_EButton_Grip, .suppress = true };
            cfg.entryHaptic = input::HapticPattern::Tick;
            cfg.primaryHaptic = input::HapticPattern::DoubleClick;
            cfg.showSphere = game::ActivationSphereVisibility::Never;
            cfg.iconStyle.size = 1.5f;
            // the binding icon at the icon's lower right
            cfg.showBindingIcon = game::ActivationSphereVisibility::WhenInside;
            cfg.bindingIconStyle.transform.translate = RE::NiPoint3(0.65f, -0.65f, 0.0f);
            cfg.bindingIconStyle.transform.scale = 1.2f;
            return cfg;
        }();
        attaboyGrab = loadWandActivationConfig(config, CONFIG_SECTION_ATTABOY_GRAB, attaboyGrabDefaults);

        // Two-handed gripping
        enableOffHandGripping = mainSection["EnableOffHandGripping"].value_or(true);
        const auto gripMode = mainSection["iTwoHandedGripMode"].value_or(3);
        twoHandedGripMode = gripMode >= 1 && gripMode <= 4 ? static_cast<TwoHandedGripMode>(gripMode) : TwoHandedGripMode::Mode3;
        gripLetGoThreshold = mainSection["GripLetGoThreshold"].value_or(2.5f);
        offhandGripBinding =
            getInputBindingValue(config, CONFIG_SECTION_MAIN, "kGripButton", input::InputBinding{ input::Hand::Offhand, input::ActivationType::Press, vr::k_EButton_Grip });
        offhandGripHoldBinding =
            getInputBindingValue(config, CONFIG_SECTION_MAIN, "kGripHoldButton", input::InputBinding{ input::Hand::Offhand, input::ActivationType::HoldDown, vr::k_EButton_Grip });

        // Dampen hands
        dampenHands = mainSection["DampenHands"].value_or(true);
        dampenHandsInVanillaScope = mainSection["DampenHandsInVanillaScope"].value_or(false);
        hideBodyInVanillaScope = mainSection["HideBodyInVanillaScope"].value_or(true);
        dampenHandsRotation = mainSection["DampenHandsRotation"].value_or(0.6f);
        dampenHandsTranslation = mainSection["DampenHandsTranslation"].value_or(0.6f);
        dampenHandsRotationInVanillaScope = mainSection["DampenHandsRotationInVanillaScope"].value_or(0.2f);
        dampenHandsTranslationInVanillaScope = mainSection["DampenHandsTranslationInVanillaScope"].value_or(0.2f);

        // Dampen Pipboy
        dampenPipboyScreenMode = static_cast<DampenPipboyScreenMode>(mainSection["iDampenPipboyScreenMode"].value_or(1));
        dampenPipboyThreshold = mainSection["fDampenPipboyThreshold"].value_or(1.0f);
        dampenPipboyMultiplier = mainSection["fDampenPipboyMultiplier"].value_or(0.7f);

        // Misc
        showPAHUD = mainSection["showPAHUD"].value_or(true);
        selfieOutFrontDistance = mainSection["selfieOutFrontDistance"].value_or(120.0f);
        selfieIgnoreHideFlags = mainSection["bSelfieIgnoreHideFlags"].value_or(true);
        toggleSelfieBinding =
            getInputBindingValue(config, CONFIG_SECTION_MAIN, "kToggleSelfieButton", input::InputBinding{ input::Hand::Primary, input::ActivationType::Tap, vr::k_EButton_A });
        scopeAdjustDistance = mainSection["ScopeAdjustDistance"].value_or(15.0f);
        openMainConfigBinding = getInputBindingValue(config,
            CONFIG_SECTION_MAIN,
            "kOpenConfigButton",
            input::InputBinding{
                .hand = input::Hand::Primary,
                .type = input::ActivationType::LongPress,
                .button = vr::k_EButton_SteamVR_Touchpad,
                .modifier = input::InputModifier{ vr::k_EButton_SteamVR_Touchpad, input::Hand::Offhand },
                .duration = 1.5f,
            });

        // special disable of Fallout London so Pipboy can be used - a hacky hack for a specific player
        ignoreFalloutLondonVR = mainSection["bIgnoreFalloutLondonVR"].value_or(false);

        //Smooth Movement
        disableSmoothMovement = smoothMovement["DisableSmoothMovement"].value_or(false);
        smoothingAmount = smoothMovement["SmoothAmount"].value_or(5.0f);
        smoothingAmountHorizontal = smoothMovement["SmoothAmountHorizontal"].value_or(5.0f);
        dampingMultiplier = smoothMovement["Damping"].value_or(1.0f);
        dampingMultiplierHorizontal = smoothMovement["DampingHorizontal"].value_or(1.0f);
        stoppingMultiplier = smoothMovement["StoppingMultiplier"].value_or(0.5f);
        stoppingMultiplierHorizontal = smoothMovement["StoppingMultiplierHorizontal"].value_or(0.6f);
        disableInteriorSmoothing = smoothMovement["DisableInteriorSmoothing"].value_or(false);
        disableInteriorSmoothingHorizontal = smoothMovement["DisableInteriorSmoothingHorizontal"].value_or(false);
    }

    namespace
    {
        // the values the body adjustment changes with the sticks, by their keys of [Fallout4VRBody]: the world scale, the
        // arm length, and the posture of all four modes; its two toggles keep themselves as they change
        constexpr std::array<std::pair<std::string_view, float Config::*>, 18> BODY_ADJUSTMENT_VALUES{ {
            { "fVrScale", &Config::fVrScale },
            { "armLength", &Config::armLength },

            { "fPlayerBodyOffsetUpStanding", &Config::playerBodyOffsetUpStanding },
            { "fPlayerBodyOffsetForwardStanding", &Config::playerBodyOffsetForwardStanding },
            { "fPlayerHMDOffsetUpStanding", &Config::playerHMDOffsetUpStanding },
            { "fPlayerLegSlackAdjustOffsetStanding", &Config::playerLegSlackAdjustOffsetStanding },
            { "fPlayerBodyOffsetUpSitting", &Config::playerBodyOffsetUpSitting },
            { "fPlayerBodyOffsetForwardSitting", &Config::playerBodyOffsetForwardSitting },
            { "fPlayerHMDOffsetUpSitting", &Config::playerHMDOffsetUpSitting },
            { "fPlayerLegSlackAdjustOffsetSitting", &Config::playerLegSlackAdjustOffsetSitting },

            { "fPlayerBodyOffsetUpStandingInPA", &Config::playerBodyOffsetUpStandingInPA },
            { "fPlayerBodyOffsetForwardStandingInPA", &Config::playerBodyOffsetForwardStandingInPA },
            { "fPlayerHMDOffsetUpStandingInPA", &Config::playerHMDOffsetUpStandingInPA },
            { "fPlayerLegSlackAdjustOffsetStandingInPA", &Config::playerLegSlackAdjustOffsetStandingInPA },
            { "fPlayerBodyOffsetUpSittingInPA", &Config::playerBodyOffsetUpSittingInPA },
            { "fPlayerBodyOffsetForwardSittingInPA", &Config::playerBodyOffsetForwardSittingInPA },
            { "fPlayerHMDOffsetUpSittingInPA", &Config::playerHMDOffsetUpSittingInPA },
            { "fPlayerLegSlackAdjustOffsetSittingInPA", &Config::playerLegSlackAdjustOffsetSittingInPA },
        } };
    }

    /**
     * Write what the body adjustment changed with the sticks, on its Save, see bodyAdjustmentValues.
     */
    void Config::saveBodyAdjustment()
    {
        saveMainValues(bodyAdjustmentValues());
    }

    /**
     * The values the body adjustment changes with the sticks, by their keys of [Fallout4VRBody], all floats. Always in
     * the same order, so two of them compare value by value.
     */
    MainValues Config::bodyAdjustmentValues() const
    {
        MainValues values;
        values.reserve(BODY_ADJUSTMENT_VALUES.size());
        for (const auto& [key, member] : BODY_ADJUSTMENT_VALUES) {
            values.emplace_back(std::string(key), this->*member);
        }
        return values;
    }

    /**
     * Set one of bodyAdjustmentValues by its key, as one Mods Config FO4 VR's menu refused is put back.
     */
    void Config::setBodyAdjustmentValue(const std::string_view key, const float value)
    {
        for (const auto& [valueKey, member] : BODY_ADJUSTMENT_VALUES) {
            if (valueKey == key) {
                this->*member = value;
                return;
            }
        }
    }

    /**
     * Load hide meshes from config ini files. Creating if it doesn't exist on the disk.
     */
    void Config::loadHideMeshes()
    {
        createFileFromResourceIfNotExists(MESH_HIDE_FACE_INI_PATH, _module, IDR_MESH_HIDE_FACE, true);
        _faceGeometry = loadListFromFile(MESH_HIDE_FACE_INI_PATH);

        createFileFromResourceIfNotExists(MESH_HIDE_SKINS_INI_PATH, _module, IDR_MESH_HIDE_SKINS, true);
        _skinGeometry = loadListFromFile(MESH_HIDE_SKINS_INI_PATH);

        createFileFromResourceIfNotExists(MESH_HIDE_SLOTS_INI_PATH, _module, IDR_MESH_HIDE_SLOTS, true);
        loadHideEquipmentSlots();
    }

    /**
     * Slot Ids base on this link: https://falloutck.uesp.net/wiki/Biped_Slots
     */
    void Config::loadHideEquipmentSlots()
    {
        const auto slotsGeometry = loadListFromFile(MESH_HIDE_SLOTS_INI_PATH);

        std::unordered_map<std::string, int> slotToIndexMap = { { "hairtop", 0 }, // i.e. helmet
            { "hairlong", 1 },
            { "head", 2 },
            { "headband", 16 },
            { "eyes", 17 }, // i.e. glasses
            { "beard", 18 },
            { "mouth", 19 },
            { "neck", 20 },
            { "scalp", 22 } };

        _hideEquipSlotIndexes.clear();
        for (auto& geometry : slotsGeometry) {
            if (slotToIndexMap.contains(geometry)) {
                _hideEquipSlotIndexes.push_back(slotToIndexMap[geometry]);
            }
        }
    }

    /**
     * Load the pipboy screen and holo screen offsets from json files.
     */
    void Config::loadPipboyOffsets()
    {
        createFileFromResourceIfNotExists(PIPBOY_HOLO_OFFSETS_PATH, _module, IDR_PIPBOY_HOLO_OFFSETS, false);
        createFileFromResourceIfNotExists(PIPBOY_SCREEN_OFFSETS_PATH, _module, IDR_PIPBOY_SCREEN_OFFSETS, false);
        createFileFromResourceIfNotExists(PIPBOY_ATTABOY_OFFSETS_PATH, _module, IDR_PIPBOY_ATTABOY_OFFSETS, false);
        _pipboyOffsets.clear();
        loadOffsetJsonFile(PIPBOY_HOLO_OFFSETS_PATH, _pipboyOffsets);
        loadOffsetJsonFile(PIPBOY_SCREEN_OFFSETS_PATH, _pipboyOffsets);
        loadOffsetJsonFile(PIPBOY_ATTABOY_OFFSETS_PATH, _pipboyOffsets);
    }

    /**
     * Load all the weapons offsets embedded in resource and override custom from filesystem.
     */
    void Config::loadWeaponsOffsets()
    {
        _weaponsOffsets.clear();
        _weaponsSavedOffsetKeys.clear();
        _weaponsEmbeddedOffsets = loadEmbeddedOffsets(200, 600);
        _weaponsOffsets.insert(_weaponsEmbeddedOffsets.begin(), _weaponsEmbeddedOffsets.end());

        const auto weaponCustomOffsets = loadOffsetsFromFilesystem(WEAPONS_OFFSETS_PATH);
        for (auto& [key, value] : weaponCustomOffsets) {
            _weaponsOffsets.insert_or_assign(key, value);
            _weaponsSavedOffsetKeys.insert(key);
        }
        logger::info("Loaded weapon offsets ; Total:{}, Embedded:{}, Custom:{}", _weaponsOffsets.size(), _weaponsEmbeddedOffsets.size(), weaponCustomOffsets.size());
    }

    /**
     * Create all the folders needed for config to not handle later creating folders that don't exist.
     */
    void Config::setupFolders()
    {
        createDirDeep(FRIK_CONFIG_PATH);
        createDirDeep(MESH_HIDE_FACE_INI_PATH);
        createDirDeep(PIPBOY_HOLO_OFFSETS_PATH);
        createDirDeep(WEAPONS_OFFSETS_PATH);
    }

    /**
     * Get the name for the weapon offset to use depending on the mode.
     * Basically a hack to store multiple modes of the same weapon by adding suffix to the name.
     */
    std::string Config::getWeaponNameWithMode(const std::string& name, const WeaponOffsetsMode& mode, const bool inPA, const bool leftHanded)
    {
        static const std::string POWER_ARMOR_SUFFIX{ "-PowerArmor" };
        static const std::string PRIM_HAND_SUFFIX{ "-primHand" };
        static const std::string OFF_HAND_SUFFIX{ "-offHand" };
        static const std::string THROWABLE_SUFFIX{ "-throwable" };
        static const std::string BACK_OF_HAND_SUFFIX{ "-backOfHand" };
        static const std::string LEFT_HANDED_SUFFIX{ "-leftHanded" };
        switch (mode) {
        case WeaponOffsetsMode::Weapon:
            return name + (inPA ? POWER_ARMOR_SUFFIX : "") + (leftHanded ? LEFT_HANDED_SUFFIX : "");
        case WeaponOffsetsMode::PrimaryHand:
            return name + PRIM_HAND_SUFFIX + (inPA ? POWER_ARMOR_SUFFIX : "") + (leftHanded ? LEFT_HANDED_SUFFIX : "");
        case WeaponOffsetsMode::OffHand:
            return name + OFF_HAND_SUFFIX + (inPA ? POWER_ARMOR_SUFFIX : "") + (leftHanded ? LEFT_HANDED_SUFFIX : "");
        case WeaponOffsetsMode::Throwable:
            return name + THROWABLE_SUFFIX + (inPA ? POWER_ARMOR_SUFFIX : "") + (leftHanded ? LEFT_HANDED_SUFFIX : "");
        case WeaponOffsetsMode::BackOfHandUI:
            return name + BACK_OF_HAND_SUFFIX + (inPA ? POWER_ARMOR_SUFFIX : "") + (leftHanded ? LEFT_HANDED_SUFFIX : "");
        default:
            throw std::invalid_argument("Invalid weapon offset mode");
        }
    }

    std::string Config::getPipboyOffsetKey() const
    {
        if (isFalloutLondonVR) {
            return "AttaboyPosition";
        }
        return isHoloPipboy ? "HoloPipboyPosition" : "PipboyPosition";
    }

    std::string Config::getPipboyOffsetPath() const
    {
        if (isFalloutLondonVR) {
            return PIPBOY_ATTABOY_OFFSETS_PATH;
        }
        return isHoloPipboy ? PIPBOY_HOLO_OFFSETS_PATH : PIPBOY_SCREEN_OFFSETS_PATH;
    }
}

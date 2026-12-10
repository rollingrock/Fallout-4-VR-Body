#include "FRIK.h"

#include "Config.h"
#include "ExternalAuthority.h"
#include "GameHooks.h"
#include "PapyrusApi.h"
#include "api/ApiCore.h"
#include "api/FRIKApiV2.h"
#include "api/RecoilControllerRuntime.h"
#include "config-mode/PipboyConfigMode.h"
#include "core/common/Texts.h"
#include "core/devbench/DevBench.h"
#include "core/game/DebugDump.h"
#include "core/game/GameTranslations.h"
#include "core/game/GameUtils.h"
#include "core/modsconfig/ModsConfigFO4Api.h"
#include "core/perf/Perf.h"
#include "devbench/FrikDevBench.h"
#include "pipboy/Pipboy.h"
#include "skeleton/HandPose.h"
#include "skeleton/Skeleton.h"
#include "smooth-movement/SmoothMovementVR.h"
#include "utils.h"
#include "vr/game/Skelly.h"
#include "vr/game/VRPlayerNodes.h"
#include "vr/input/VRControllersManager.h"
#include "vr/vrui/UIManager.h"

using namespace common;

// This is the entry point to the mod.
extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Query(const F4SE::QueryInterface* a_skse, F4SE::PluginInfo* a_info)
{
    if (a_skse->IsEditor() || !REL::Module::IsVR() || REL::Module::get().version() != F4SE::RUNTIME_VR_1_2_72) {
        return false;
    }

    return ModBase::get().onF4SEPluginQuery(a_skse, a_info);
}

// This is the entry point to the mod.
extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
    return ModBase::get().onF4SEPluginLoad(a_f4se);
}

namespace frik
{
    namespace
    {
        constexpr std::uint32_t kSkeletonInitDelayFramesAfterRelease = 1;

        // The game can report a transient power armor state during enter/exit transitions, require the
        // new state to hold for a few frames before paying the cost of rebuilding the whole skeleton.
        constexpr std::uint32_t kPowerArmorChangeConfirmFrames = 3;
    }

    /**
     * On mod loaded by F4SE.
     */
    void FRIK::onModLoaded(const F4SE::LoadInterface*)
    {
        std::srand(static_cast<unsigned int>(time(nullptr)));

        logger::info("Run patches...");
        hook::patchAll();

        logger::info("Hook main...");
        hook::hookMain();

        // the framework registers the tool once the game has loaded, with everything set up here
        devbench::setupDevBenchTool();

        registerModsConfigEntry();
    }

    /**
     * Adds FRIK's main config to the quick launch section of Mods Config FO4 VR's front page, and the functions of the config
     * spec's buttons that open the body adjustment, the Pip-Boy config and the weapon adjustment, and the state the game's
     * Pip-Boy placement is kept in for the Pip-Boy page. The framework connects the client at kPostLoad, and nothing is
     * called while Mods Config FO4 VR is not installed. The menu calls a press on the game thread, which opens the config at
     * once, unless a config of FRIK is open already, as FRIK builds another main config UI on every open. The menu is
     * minimized while a config of FRIK is open, and shown again as the last of them closes. An adjustment opened from its
     * page hands its changes to the menu (Config::setEditingForModsConfig). One opens only while the skeleton is ready.
     */
    void FRIK::registerModsConfigEntry()
    {
        using namespace mods_config::api;
        // handOver: an adjustment opened from its page, whose changes go to the menu, which shows FRIK; FRIK's own config
        // opens from the menu's quick launch entry, and saves as it does without Mods Config FO4 VR
        const auto openConfig = [this](const auto& open, const bool handOver) {
            if (!isSkeletonReady()) {
                return FunctionResult{ .done = false, .message = common::text("frikText.config.openConfig.noGame") };
            }
            if (!api::core::isConfigOpen()) {
                g_config.setEditingForModsConfig(handOver);
                open();
            }
            _minimizedModsConfig = true;
            ModsConfigFO4Client::get().minimizeMenu();
            return FunctionResult{ .done = true, .message = {} };
        };

        auto& client = ModsConfigFO4Client::get();
        client.addQuickLaunch("openMainConfig",
            // tokens of FRIK's texts, which the menu looks up in FRIK's translation files as the config spec's
            { .text = "$frikText.config.quickLaunch", .help = "$frikText.config.quickLaunch.help", .buttonText = {} },
            [this, openConfig](const Params&) {
                return openConfig(
                    [this] {
                        _mainConfigMode.openConfigMode();
                    },
                    false);
            });

        client.addFunction("openBodyAdjustmentConfig", [this, openConfig](const Params&) {
            return openConfig(
                [this] {
                    _mainConfigMode.openBodyAdjustmentConfigMode();
                },
                true);
        });

        client.addFunction("openPipboyScreenAdjustmentConfig", [this, openConfig](const Params&) {
            if (!isPipboyEnabled()) {
                return FunctionResult{ .done = false, .message = common::text("frikText.config.openConfig.pipboyOff") };
            }
            return openConfig(
                [this] {
                    openPipboyConfigurationModeActive();
                },
                true);
        });

        client.addFunction("openWeaponAdjustmentConfig", [this, openConfig](const Params&) {
            if (!isWeaponPositionEnabled()) {
                return FunctionResult{ .done = false, .message = common::text("frikText.config.openConfig.weaponPositionOff") };
            }
            return openConfig(
                [this] {
                    toggleWeaponRepositionMode();
                },
                true);
        });

        // the game's Pip-Boy placement, which the Pip-Boy page's stepper sets and its rows key on. The menu calls the setter
        // on the game thread, and again with a value the game has, which changes nothing
        client.addState(
            "pipboyPlacement",
            [] {
                return std::optional<Value>(static_cast<int>(RE::VRSettings::GetPipboyPlacement()));
            },
            [this](const Value& value) {
                const auto placement = std::get_if<int>(&value);
                if (!placement || *placement < static_cast<int>(RE::VRSettings::PipboyPlacement::kWrist) ||
                    *placement > static_cast<int>(RE::VRSettings::PipboyPlacement::kProjected)) {
                    logger::warn("Mods Config FO4 VR gave an unknown Pip-Boy placement");
                    return;
                }
                if (static_cast<RE::VRSettings::PipboyPlacement>(*placement) != RE::VRSettings::GetPipboyPlacement()) {
                    // close the wrist Pip-Boy first: once the game no longer puts it on the wrist, the close is ignored
                    closePipboy();
                    RE::VRSettings::SetPipboyPlacement(static_cast<RE::VRSettings::PipboyPlacement>(*placement));
                }
            });
    }

    /**
     * Shows Mods Config FO4 VR's menu again once no config of FRIK is open, after one was opened from it: the Pip-Boy and
     * weapon configs open from the main config, which closes as they do.
     */
    void FRIK::restoreModsConfigMenuOnConfigClose()
    {
        if (_minimizedModsConfig && !api::core::isConfigOpen()) {
            _minimizedModsConfig = false;
            g_config.setEditingForModsConfig(false);
            mods_config::api::ModsConfigFO4Client::get().restoreMenu();
        }
    }

    /**
     * On game fully loaded initialize things that should be initialized only once.
     */
    void FRIK::onGameLoaded()
    {
        // the texts of the in-VR configs and HUD messages, Interface\Translations\FRIK_<language>.txt (data/strings/)
        common::Texts::get().load(Version::PROJECT, game::gameLanguage());

        initForFalloutLondonVR();

        // FRIK poses the hands itself, where the framework would point a hand through FRIK's own API
        vrui::uiManager().setHandPointingHandler([](const bool primaryHand, const bool toPoint) {
            HandPose::setForceHandPointingPose(primaryHand, toPoint);
        });

        logger::info("Register papyrus native functions...");
        api::initPapyrusApis();
        _boneSpheres.init();

        _gameMenusHandler.init([this](const std::string& name, const bool isOpened) {
            if (isOpened) {
                onGameMenuOpened(name, isOpened);
            }
        });

        addEmbeddedFlashlightKeywordIfNeeded();
        subscribeToConfigChanges();

        // F4SE refuses a listener for a sender no loaded plugin is named, so the registration is what detects
        // BetterScopesVR's plugin, whatever its DLL is called and whether or not its ESP is installed
        _betterScopesVRLoaded = _messaging->RegisterListener(onBetterScopesMessage, BETTER_SCOPES_VR_MOD_NAME);
        if (_betterScopesVRLoaded) {
            logger::info("BetterScopesVR mod detected, registered for its messages");
            _messaging->Dispatch(15, static_cast<void*>(nullptr), sizeof(bool), BETTER_SCOPES_VR_MOD_NAME);
            // legacy path: its near-eye message is the looking-through signal, everything else stays vanilla
            g_scopeAuthority.setProvider(BETTER_SCOPES_VR_MOD_NAME, static_cast<std::uint32_t>(ScopeCapability::PublishesLookingThrough));
        }
    }

    /**
     * Check if the Fallout London VR mod is loaded and initialize compatibility mode if so.
     * Special flag to ignore the mod can be used to use regular Pipboy instead of the Attaboy.
     */
    void FRIK::initForFalloutLondonVR()
    {
        g_config.isFalloutLondonVR = isFalloutLondonVRModLoaded();
        if (g_config.isFalloutLondonVR && g_config.ignoreFalloutLondonVR) {
            // checked before the config swap, so ignoring the mod keeps FRIK.toml and its file watch
            logger::warn("Ignore Fallout London VR flag set, do not treat the game as Fallout London!");
            g_config.isFalloutLondonVR = false;
        } else if (g_config.isFalloutLondonVR) {
            logger::info("Fallout London VR mod detected, enabling compatibility mode...");
            g_config.reloadForFalloutLondonVR();
        }
    }

    /**
     * Game session can be initialized multiple times as it is fired on new game and save loaded events.
     * We should clear and reload as much of the game state as we can.
     */
    void FRIK::onGameSessionLoaded()
    {
        // Any config left open belongs to the previous session and is attached to nodes that are about to be
        // replaced. Main config is owned by FRIK so it must be closed explicitly, the Pipboy and weapon
        // reposition configs are released together with the skeleton they observe.
        _mainConfigMode.closeConfigMode();

        if (_skelly) {
            logger::info("Resetting skeleton for new game session...");
            releaseSkeleton();
        }

        // A scope provider's published state was about the weapon and scope of the previous session, so none of
        // them can still know whether the player is looking through one; the registrations stay and each publishes
        // its next edge. Without this a provider that missed its own exit edge leaves FRIK scoped for the rest of the
        // run, and reloading - the player's instinctive fix - is the one action guaranteed not to help.
        // Safe although this function runs off the game thread (docs/features-backlog.md): ScopeAuthority takes its
        // own lock and the merged flag is atomic, so the game thread reading it mid-frame sees one value or the other.
        if (g_scopeAuthority.clearPublishedLookingThrough()) {
            logger::info("New game session: cleared the published looking-through-scope state");
        }

        _smoothMovement.reset();
        configureGameVars();

        _playerControlsHandler.hardReset();
    }

    /**
     * Called on every game frame via hooks into the game engine.
     * This is where all the magic happens by updating game state and nodes.
     */
    void FRIK::onFrameUpdate()
    {
        F4CF_PERF_FUNCTION();

        // Scope providers publish before this frame, so clients hear the flip before any phase runs
        broadcastScopeEvents();

        // the one phase that runs with or without a skeleton
        api::core::invokeFramePhase(FramePhase::FrameBegin);

        onFrameUpdateInner();

        restoreModsConfigMenuOnConfigClose();

        // always paired with FrameBegin, even when the inner update returned early
        api::core::invokeFramePhase(FramePhase::FrameEnd);

        api::core::flushHandClaimLog();
    }

    void FRIK::onFrameUpdateInner()
    {
        F4CF_PERF_FUNCTION();

        if (!RE::PlayerCharacter::GetSingleton()) {
            // game not loaded or existing
            return;
        }

        if (_skelly) {
            if (!isRootNodeValid()) {
                logger::warn("Root node released, reset skelly... PowerArmorChange?({})", _inPowerArmor != game::isInPowerArmor());
                releaseSkeleton();
            } else if (_inPowerArmor != game::isInPowerArmor()) {
                if (++_powerArmorChangeFrames >= kPowerArmorChangeConfirmFrames) {
                    logger::info("Power Armor state changed for {} frames, reset skeleton...", _powerArmorChangeFrames);
                    releaseSkeleton();
                }
            } else {
                if (_powerArmorChangeFrames > 0) {
                    logger::info("Power Armor state stabilized after {} frames", _powerArmorChangeFrames);
                }
                _powerArmorChangeFrames = 0;
            }
        }

        if (!_skelly) {
            if (_gameMenusHandler.isLoadingMenuOpen()) {
                return;
            }

            if (_skeletonInitDelayFrames > 0) {
                --_skeletonInitDelayFrames;
                return;
            }

            if (!isGameReadyForSkeletonInitialization()) {
                return;
            }

            initSkeleton();
            if (!_skelly) {
                return;
            }
        }

        if (_weaponPositionEnabled) {
            _weaponPosition->onFrameStart();
        }

        logger::trace("Update Skeleton...");
        _skelly->onFrameUpdate();

        logger::trace("Update Bone Sphere...");
        _boneSpheres.onFrameUpdate();

        logger::trace("Update player controls...");
        _playerControlsHandler.onFrameUpdate(_mainConfigMode, _pipboy.get(), _weaponPosition.get(), _pipboyConfigMode.get());

        if (_weaponPositionEnabled) {
            logger::trace("Update Weapon Position...");
            _weaponPosition->onFrameUpdate();
        }
        api::core::invokeFramePhase(FramePhase::AfterWeaponPosition);

        logger::trace("Update Pipboy...");
        _pipboy->onFrameUpdate();

        // run here, in place of the framework's own call after this update, so the UI is laid out before the config modes and the final world update
        vrui::uiManager().onFrameUpdate();

        _mainConfigMode.onFrameUpdate();

        _pipboyConfigMode->onFrameUpdate();

        api::core::invokeFramePhase(FramePhase::BeforeWorldFinal);
        updateWorldFinal();
        _skelly->latchRenderedWrists();

        if (!_skeletonReadyPublished) {
            _skeletonReadyPublished = true;
            logger::info("Broadcasting API lifecycle event: kSkeletonReady (generation {})", _skeletonGeneration);
            broadcastSkeletonLifecycle(static_cast<std::uint32_t>(api::FRIKApiV2::LifecycleEvent::kSkeletonReady));
            f4cf::devbench::emit("skeleton.ready", [this] {
                return nlohmann::json{ { "generation", _skeletonGeneration } };
            });
        }
        // After the ready broadcast so a client never sees a phase of a skeleton it was not told about
        api::core::invokeFramePhase(FramePhase::AfterWorldFinal);
    }

    void FRIK::smoothMovement()
    {
        if (!_smoothMovementEnabled) {
            return;
        }
        try {
            _smoothMovement.onFrameUpdate();
        } catch (const std::exception& e) {
            logger::error("Error in FRIK::smoothMovement: {}", e.what());
        }
    }

    void FRIK::initSkeleton()
    {
        F4CF_PERF_FUNCTION();

        _inPowerArmor = game::isInPowerArmor();
        _powerArmorChangeFrames = 0;
        _skeletonInitDelayFrames = 0;
        ++_skeletonGeneration;

        const auto player = game::getPlayer();
        logger::info("Initialize Skeleton ({}) ; Nodes: Player={}, Data={}, Root={}, Skeleton={}, Common={}",
            _inPowerArmor ? "PowerArmor" : "Regular",
            static_cast<const void*>(player),
            static_cast<const void*>(player->loadedData),
            static_cast<const void*>(player->loadedData->data3D.get()),
            static_cast<const void*>(game::getRootNode()),
            static_cast<const void*>(game::getCommonNode()));

        // init skeleton
        _workingRootNode = game::getRootNode();
        _skeletonReadyPublished = false;

        auto skelly = Skeleton::create(game::getRootNode(), _inPowerArmor);
        if (!skelly) {
            logger::warn("Skeleton initialization failed after readiness checks; retrying later.");
            _workingRootNode = nullptr;
            _skeletonInitDelayFrames = kSkeletonInitDelayFramesAfterRelease;
            return;
        }
        _skelly = std::move(skelly);

        // init handlers depending on skeleton
        _pipboy = std::make_unique<Pipboy>(_skelly.get());
        _pipboyConfigMode = std::make_unique<PipboyConfigMode>(_skelly.get());
        _weaponPosition = std::make_unique<WeaponPositionAdjuster>(_skelly.get());
    }

    /**
     * Check if game all nodes exist and ready for skeleton handling flow.
     * Based on random crashes and the objects that were missing.
     * Probably not all checks are required, but it's cheap and only happens when skeleton is not initialized.
     */
    bool FRIK::isGameReadyForSkeletonInitialization()
    {
        const auto player = game::getPlayer();
        if (!player) {
            return false;
        }

        const auto playerData = player->loadedData;
        if (!playerData) {
            return false;
        }

        const auto playerRootNode = playerData->data3D.get();
        const auto rootNode = game::getRootNode();
        const auto worldRootNode = game::getWorldRootNode();
        const auto commonNode = game::getCommonNode();
        const auto playerNodes = game::getVRPlayerNodes();
        const auto flattenedTree = RE::PlayerCharacter::GetSingleton()->GetBoneTree();
        const auto firstPersonSkeleton = game::getFirstPersonSkeleton();
        const auto rightHand = firstPersonSkeleton ? RE::NiNodeUtils::FindNode(firstPersonSkeleton, "RArm_Hand") : nullptr;
        const auto leftHand = firstPersonSkeleton ? RE::NiNodeUtils::FindNode(firstPersonSkeleton, "LArm_Hand") : nullptr;
        const auto weaponNode = game::getWeaponNode();
        const auto camera = game::getPlayerCamera();
        const auto cameraRoot = camera && camera->cameraRoot ? camera->cameraRoot.get() : nullptr;

        if (!playerRootNode || !rootNode || !worldRootNode) {
            return false;
        }

        if (!rootNode->parent) {
            return false;
        }

        if (!commonNode || !playerNodes || !flattenedTree) {
            return false;
        }

        if (!rightHand || !leftHand) {
            return false;
        }

        if (!weaponNode) {
            return false;
        }

        if (!camera || !cameraRoot) {
            return false;
        }

        return true;
    }

    /**
     * The game can change the basic root object under us.
     * It doesn't happen often but when it does, we should reinitialize the skeleton.
     * Known root release: entering/exiting power armor, after character creation in new game.
     */
    bool FRIK::isRootNodeValid() const
    {
        if (!_workingRootNode) {
            return false;
        }
        if (_workingRootNode != game::getRootNode()) {
            return false;
        }
        if (_workingRootNode->parent == nullptr) {
            return false;
        }
        return true;
    }

    /**
     * On game menu open check is loading menu is open and reset skelly if it does.
     * We want to reinit skeleton after player moves to a new location by fast travel or other.
     */
    void FRIK::onGameMenuOpened(const std::string& name, const bool isOpened)
    {
        if (isOpened && _skelly && _gameMenusHandler.isLoadingMenuOpen()) {
            logger::info("Loading menu is open, reset skeleton...");
            releaseSkeleton();
        }
        if (isOpened && _pipboy && _pipboy->isOpen() && name == "TerminalMenu") {
            logger::info("Close Pipboy due to terminal open...");
            _pipboy->openClose(false);
        }
    }

    /**
     * On switch from normal and power armor, reset the skelly and all dependencies with persistent data.
     */
    void FRIK::releaseSkeleton()
    {
        F4CF_PERF_FUNCTION();

        // Every skeleton FRIK created gets its destroy event, whether or not its ready event was reached: a client may have registered
        // against this generation before the first world-final frame, and its registrations are dropped below either way
        if (_skelly) {
            logger::info("Broadcasting API lifecycle event: kSkeletonDestroying (generation {})", _skeletonGeneration);
            broadcastSkeletonLifecycle(static_cast<std::uint32_t>(api::FRIKApiV2::LifecycleEvent::kSkeletonDestroying));
            f4cf::devbench::emit("skeleton.destroying", [this] {
                return nlohmann::json{ { "generation", _skeletonGeneration } };
            });
        }
        _skeletonReadyPublished = false;

        // Every registration was published against nodes that are about to go away, so each registry
        // drops its own here and clients republish after the next skeleton-ready event.
        g_externalAuthority.clearForSkeletonRelease();
        HandPose::clearHandPoseOverridesForSkeletonRelease();
        api::clearWeaponHandRecoilControllersForSkeletonRelease();

        _workingRootNode = nullptr;
        _skeletonInitDelayFrames = kSkeletonInitDelayFramesAfterRelease;

        _playerControlsHandler.reset();
        _smoothMovement.reset();

        // release the dependents before the skeleton they observe
        _pipboy.reset();
        _pipboyConfigMode.reset();
        _weaponPosition.reset();
        _skelly.reset();

        _inPowerArmor = false;
        _powerArmorChangeFrames = 0;
        // _dynamicCameraHeight is a script's setting for the player, not skeleton state: it survives a rebuild

        _boneSpheres.onSkeletonReleased();
    }

    /**
     * Calling three engine-level functions to update the scene graph state for the player's root node and its children,
     * specifically related to geometry bounds, skeletal bone transforms, and flattened tree data.
     * Without it some cull geometry, Pipboy interaction, and hand fingers position may not work.
     */
    void FRIK::updateWorldFinal()
    {
        F4CF_PERF_FUNCTION();

        const auto worldRootNode = game::getWorldRootNode();
        const auto worldRootFadeNode = static_cast<RE::BSFadeNode*>(worldRootNode);
        worldRootFadeNode->MergeWorldBounds();
        static_cast<RE::BSFlattenedBoneTree*>(game::getRootNode())->UpdateBoneArray();
        // just in case any transforms missed because they are not in the tree do a full flat bone array update
        worldRootFadeNode->UpdateGeomArray(1);
    }

    void FRIK::configureGameVars()
    {
        if (g_config.setScale) {
            logger::info("Setting VRScale from:({:.3f}) to:({:.3f})", game::getIniSetting("fVrScale:VR")->GetFloat(), g_config.fVrScale);
            game::getIniSetting("fVrScale:VR", true)->SetFloat(g_config.fVrScale);
        } else {
            logger::info("setScale is off; leaving the game's fVrScale:VR at {:.3f}", game::getIniSetting("fVrScale:VR")->GetFloat());
        }

        game::getIniSetting("fPipboyMaxScale:VRPipboy", true)->SetFloat(3.0000);
        game::getIniSetting("fPipboyMinScale:VRPipboy", true)->SetFloat(0.0100f);
        game::getIniSetting("fVrPowerArmorScaleMultiplier:VR", true)->SetFloat(1.0000);
    }

    /**
     * Apply again the config values FRIK reads only as it sets something up, when a load of the config changes them:
     * a change of the file, Mods Config FO4 VR's live preview, devbench's set. The rest are read every frame.
     */
    void FRIK::subscribeToConfigChanges()
    {
        g_config.subscribeForConfigChangedEvent("FRIK.vrScale",
            { { CONFIG_SECTION_MAIN, "setScale" }, { CONFIG_SECTION_MAIN, "fVrScale" } },
            [](const std::vector<config::ConfigKey>&) {
                configureGameVars();
            });

        g_config.subscribeForConfigChangedEvent("FRIK.pipboyModel",
            { { CONFIG_SECTION_MAIN, "HoloPipBoyEnabled" }, { CONFIG_SECTION_MAIN, "HoloPipBoyKeepWristModel" } },
            [this](const std::vector<config::ConfigKey>&) {
                if (_pipboy) {
                    _pipboy->reloadModel();
                }
            });

        g_config.subscribeForConfigChangedEvent("FRIK.pipboyScale", { { CONFIG_SECTION_MAIN, "PipboyScale" } }, [this](const std::vector<config::ConfigKey>&) {
            if (_pipboy) {
                _pipboy->applyModelScale();
            }
        });

        g_config.subscribeForConfigChangedEvent("FRIK.hideGeometry",
            { { CONFIG_SECTION_MAIN, "bHidePlayerHead" }, { CONFIG_SECTION_MAIN, "bHidePlayerSkin" } },
            [this](const std::vector<config::ConfigKey>&) {
                if (_skelly) {
                    _skelly->resetHideGeometry();
                }
            });
    }

    /**
     * If to add embedded flashlight to the game.
     */
    void FRIK::addEmbeddedFlashlightKeywordIfNeeded()
    {
        if (g_config.removeFlashlight) {
            F4SE::log::info("Flashlight disabled in config, skipping");
            return;
        }

        if (!g_frik.isFlashlightEnabled()) {
            F4SE::log::info("Flashlight disabled via API, skipping FRIK flashlight");
            return;
        }

        if (isDLLModLoaded("ImmersiveFlashlightVR")) {
            F4SE::log::info("Immersive Flashlight VR mod detected, skipping FRIK flashlight");
            return;
        }

        if (auto* armorObj = RE::TESForm::GetFormByID<RE::TESObjectARMO>(0x21B3B)) {
            if (const auto keywordObj = RE::TESForm::GetFormByID<RE::BGSKeyword>(0xB34A6)) {
                g_config.flashlightEnabled = true;
                if (!armorObj->HasKeyword(keywordObj)) {
                    logger::info("Init embedded flashlight, add keyword to: '{}', keyword: 0x{:x}", armorObj->GetFullName(), keywordObj->formID);
                    armorObj->AddKeyword(keywordObj);
                } else {
                    logger::warn("Init embedded flashlight, keyword already exists in '{}'", armorObj->GetFullName());
                }
            } else {
                logger::error("Failed to add init embedded flashlight, keyword not found");
            }
        } else {
            logger::error("Failed to init embedded flashlight, armor not found");
        }
    }

    /**
     * Send a message to the another mod in the game.
     */
    void FRIK::dispatchMessageToExternalMod(const std::string& receivingModName, const std::uint32_t messageType, void* data, const std::uint32_t dataLen) const
    {
        _messaging->Dispatch(messageType, data, dataLen, receivingModName.c_str());
    }

    /**
     * Broadcast kScopeEnter / kScopeExit when the looking-through-scope state flips, so clients stop inferring it.
     */
    void FRIK::broadcastScopeEvents()
    {
        const bool lookingThrough = isLookingThroughScope();
        if (lookingThrough == _lookingThroughScopeLastFrame) {
            return;
        }
        _lookingThroughScopeLastFrame = lookingThrough;
        logger::info("Broadcasting API lifecycle event: {}", lookingThrough ? "kScopeEnter" : "kScopeExit");
        broadcastMessage(static_cast<std::uint32_t>(lookingThrough ? api::FRIKApiV2::LifecycleEvent::kScopeEnter : api::FRIKApiV2::LifecycleEvent::kScopeExit), nullptr, 0);
    }

    /**
     * Broadcast a skeleton lifecycle event with its payload; the message is delivered synchronously so a stack struct is fine.
     */
    void FRIK::broadcastSkeletonLifecycle(const std::uint32_t messageType) const
    {
        api::core::SkeletonLifecycleData data{};
        data.structSize = sizeof(data);
        data.generation = _skeletonGeneration;
        data.rootNode = _workingRootNode;
        data.inPowerArmor = _inPowerArmor;
        broadcastMessage(messageType, &data, sizeof(data));
    }

    void FRIK::broadcastMessage(const std::uint32_t messageType, void* data, const std::uint32_t dataLen) const
    {
        _messaging->Dispatch(messageType, data, dataLen, nullptr);
    }

    void FRIK::onBetterScopesMessage(F4SE::MessagingInterface::Message* msg)
    {
        if (!msg) {
            return;
        }

        if (msg->type == 15) {
            // BetterScopesVR sends the bool as the pointer value itself, not as pointed-to data
            const bool lookingThroughScope = msg->data != nullptr;
            logger::info("BetterScopesVR looking through scopes: {}", lookingThroughScope);
            g_scopeAuthority.setLookingThroughScope(BETTER_SCOPES_VR_MOD_NAME, lookingThroughScope);
        }
    }

    /**
     * Dump game data if requested in the "aDumpDataOnce" names of the config.
     */
    void FRIK::checkDebugDump() const
    {
        ModBase::checkDebugDump();

        if (g_config.checkDebugDumpDataOnceFor("menus")) {
            _gameMenusHandler.debugDumpAllMenus();
        }
        if (g_config.checkDebugDumpDataOnceFor("weapon_muzzle")) {
            if (const auto muzzle = getMuzzleFlashNodes()) {
                game::DebugDump::printNodes(muzzle->flash3D.get());
                game::DebugDump::printNodes(muzzle->fireNode.get());
            }
        }
    }
}

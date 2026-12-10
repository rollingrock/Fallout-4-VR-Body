#include "Pipboy.h"

#include "Config.h"
#include "FRIK.h"
#include "core/perf/Perf.h"
#include "skeleton/HandPose.h"
#include "skeleton/QuaternionSmoothing.h"
#include "utils.h"
#include "vr/game/VRPlayerNodes.h"
#include "vr/input/VRControllersHaptic.h"
#include "vr/input/VRControllersManager.h"

using namespace common;

namespace
{
    /**
     * This is the actual thing that causes the game to turn Pipboy functionality on/off.
     * Not sure what it does exactly...
     */
    void turnPipBoyOnOff(const bool open)
    {
        RE::GetINISetting("fHMDToPipboyScaleOuterAngle:VRPipboy")->SetFloat(open ? 0.0f : 20.0f);
        RE::GetINISetting("fHMDToPipboyScaleInnerAngle:VRPipboy")->SetFloat(open ? 0.0f : 5.0f);
        RE::GetINISetting("fPipboyScaleOuterAngle:VRPipboy")->SetFloat(open ? 0.0f : 20.0f);
        RE::GetINISetting("fPipboyScaleInnerAngle:VRPipboy")->SetFloat(open ? 0.0f : 5.0f);
    }

    /**
     * Get the correct Pipboy root nif to use as a replacement for the on-wrist Pipboy.
     * Special handling for Fallout London VR mod.
     */
    const char* getPipboyReplacementNifPath()
    {
        if (frik::g_config.isFalloutLondonVR) {
            return "AttaboyVR.nif";
        }
        return frik::g_config.isHoloPipboy ? "HoloPipboyVR.nif" : "PipboyVR.nif";
    }
}

namespace frik
{
    /**
     * First frame PA fix:
     *
     */
    Pipboy::Pipboy(Skeleton* skelly)
        : _skelly(skelly),
          _flashlight(skelly),
          _physicalHandler(skelly, this)
    {
        // force hide if was open before like when fast traveling (force show if not wrist to allow changing mid-game)
        game::getVRPlayerNodes()->pipboyRootNIFOnlyNode->local.scale = RE::VRSettings::IsPipboyOnWrist() ? 0.0f : 1.0f;

        // if skeleton changed we need to re-attach the pipboy root nif
        detachReplacedPipboyRootNif();

        exitPowerArmorBugFixHack(true);
    }

    /**
     * Check if the player looking at the Pipboy on arm and the Pipboy is facing the player.
     * @param isPipboyOpen True to check look away threshold, false to check look at threshold.
     */
    bool Pipboy::isPlayerLookingAtPipboy(const bool isPipboyOpen)
    {
        return isPlayerLookingAtPipboy(isPipboyOpen ? g_config.pipboyLookAwayThreshold : g_config.pipboyLookAtThreshold);
    }

    /**
     * Check if the player is looking at the Pipboy screen with the given detection threshold.
     * Lower threshold is more relaxed (wider angle counts as "looking at").
     */
    bool Pipboy::isPlayerLookingAtPipboy(const float threshold)
    {
        const auto screen = game::getVRPlayerNodes()->screenNode;
        if (screen == nullptr) {
            return false;
        }
        return isCameraLookingAtObject(game::getPlayerCamera()->cameraRoot.get(), screen, threshold);
    }

    /**
     * Turn Pipboy On/Off.
     */
    void Pipboy::openClose(const bool open)
    {
        // ignore if Pipboy is not on wrist game config
        if (!RE::VRSettings::IsPipboyOnWrist()) {
            return;
        }

        if (_isOpen == open) {
            return;
        }

        if (open && g_config.isFalloutLondonVR && !_attaboyOnBeltNode) {
            // beginning of the game, player doesn't have the attaboy yet (but allow closing if something happens)
            logger::info("Attaboy open canceled, no attaboy on belt found");
            return;
        }

        if (g_frik.isDialogueMenuOpen()) {
            logger::debug("Dialog menu is open, cancel opening Pipboy");
            return;
        }

        logger::info("Turning Pipboy {}", open ? "ON" : "OFF");
        _isOpen = open;

        const auto pn = game::getVRPlayerNodes();
        RE::NiNodeUtils::SetVisible(pn->screenNode, open);
        pn->pipboyRootNIFOnlyNode->local.scale = open ? 1.0f : 0.0f;
        turnPipBoyOnOff(open);

        if (open) {
            // prevent immediate closing of Pipboy
            _lastLookingAtPip = nowMillis();
            if (g_frik.isFavoritesMenuOpen()) {
                game::closeFavoriteMenu();
            }
        } else {
            // Prevents Pipboy from being turned on again immediately after closing it.
            _startedLookingAtPip = nowMillis() + 10000;
            _pipboyScreenPrevFrame.clear();
            g_frik.closePipboyConfigurationModeActive();
        }

        if (g_config.isFalloutLondonVR) {
            HandPose::setAttaboyHandPose(open);
            if (_attaboyOnBeltNode && _attaboyOnBeltNode->parent && _attaboyOnBeltNode->parent->parent) {
                // show/hide the Attaboy on belt model depending if it's on as it's grabbed by the player
                RE::NiNodeUtils::SetVisible(_attaboyOnBeltNode->parent->parent, !open);
            }
        }
    }

    /**
     * Reset transient state when the Pipboy is disabled via API so nothing stays stuck:
     * close it if open (which also exits Pipboy config mode), and clear physical finger-operation
     * state so its hand pose / helper orbs don't remain after the per-frame update stops running.
     */
    void Pipboy::resetOnDisable()
    {
        if (_isOpen) {
            openClose(false);
        }
        _physicalHandler.updateIsOperatingPipboy(false);
    }

    /**
     * Swap the Pipboy model between screen and holo models.
     */
    void Pipboy::swapModel()
    {
        g_config.toggleIsHoloPipboy();
        reloadModel();
    }

    /**
     * Replace the on-wrist Pipboy model with the one of the config's screen type and wrist model, open or closed as it was.
     * Nothing while no model is replaced (not on wrist, in power armor): the frame update sets one up from the config.
     */
    void Pipboy::reloadModel()
    {
        if (!_newPipboyRootNifOnlyNode) {
            return;
        }

        turnPipBoyOnOff(false);
        detachReplacedPipboyRootNif();
        updateSetupPipboyNodes();
        const auto pn = game::getVRPlayerNodes();
        pn->pipboyRootNIFOnlyNode->local.scale = _isOpen ? 1.0f : 0.0f;
        // the loader hands back the cached nif, its screen still shown/hidden as the last open/close of that model left it
        RE::NiNodeUtils::SetVisible(pn->screenNode, _isOpen);
        pn->screenNode->local = g_config.getPipboyOffset();
        _pipboyScreenPrevFrame.clear();
        if (_isOpen) {
            turnPipBoyOnOff(true);
        }
    }

    /**
     * Set the Pipboy model on the arm to the config's scale. A hidden model keeps its zero scale, and gets the config's
     * as it is shown.
     */
    void Pipboy::applyModelScale() const
    {
        if (g_config.hidePipboy || g_config.isFalloutLondonVR) {
            return;
        }
        if (const auto pipboy = getPipboyModelOnArmNode()) {
            pipboy->local.scale = g_config.pipBoyScale;
        }
    }

    /**
     * Executed every frame to update the Pipboy location and handle interaction with pipboy config UX.
     */
    void Pipboy::onFrameUpdate()
    {
        F4CF_PERF_FUNCTION();

        exitPowerArmorBugFixHack(false);

        // flashlight is independent of the Pipboy and stays active even when the Pipboy is disabled via API
        _flashlight.onFrameUpdate();

        if (!g_frik.isPipboyEnabled()) {
            return;
        }

        hideShowPipboyOnArm();
        if (g_config.hidePipboy) {
            // nothing to do if Pipboy is hidden
            return;
        }

        // store the last Pipboy page even if in PA to have the correct dail after existing PA.
        storeLastPipboyPage();

        if (game::isInPowerArmor()) {
            return;
        }

        _physicalHandler.operate(_lastPipboyPage);

        if (!RE::VRSettings::IsPipboyOnWrist()) {
            restoreDefaultPipboyModelIfNeeded();
            return;
        }

        updateSetupPipboyNodes();

        if (g_frik.isPauseMenuOpen()) {
            return;
        }

        // while looking through a scope only the gesture paths are gated; a button press is explicit intent
        const bool lookingThroughScope = g_frik.isLookingThroughScope();
        if (_attaboyOnBeltNode && g_config.attaboyGrab.primary.type != input::ActivationType::Disabled) {
            // Fallout London VR: grabbing the Attaboy off the belt (a proximity gesture) toggles it open/closed.
            if (!lookingThroughScope) {
                checkAttaboyGrab();
            }
        } else {
            // check by looking should be first to handle closing by button not opening it again by looking at Pipboy.
            if (!lookingThroughScope) {
                checkTurningOnByLookingAt();
            }

            checkTurningOnByButton();
            checkTurningOffByButton();
        }

        if (_isOpen) {
            PipboyOperationHandler::operate();

            dampenPipboyScreen();

            // post screen position adjustments
            checkTurningOffByLookingAway();
        }
    }

    /**
     * There is a bug that when existing Power Armor you can't open the main menu.
     * But it only happens if the Pipboy is on-wrist setting (others are fine).
     * A fix is to open and close the Pipboy.
     * The hack here is to open the Pipboy in the ctor and close it ASAP in the first frame.
     */
    void Pipboy::exitPowerArmorBugFixHack(const bool set)
    {
        if (set) {
            // set Pipboy to open
            if (RE::VRSettings::IsPipboyOnWrist()) {
                turnPipBoyOnOff(true);
                _exitPowerArmorFixFirstFrame = true;
            }
        } else {
            // Close the Pipboy on first frame if existed PA
            if (_exitPowerArmorFixFirstFrame) {
                if (RE::VRSettings::IsPipboyOnWrist() && !game::isInPowerArmor())
                    turnPipBoyOnOff(false);
                _exitPowerArmorFixFirstFrame = false;
            }
        }
    }

    /**
     * Hide the Pipboy on arm model if configured to do so.
     * Check every frame in case it was changed to show.
     */
    void Pipboy::hideShowPipboyOnArm() const
    {
        F4CF_PERF_FUNCTION();

        const auto pipboy = getPipboyModelOnArmNode();
        if (!pipboy) {
            return;
        }

        if (g_config.hidePipboy || g_config.isFalloutLondonVR) {
            if (pipboy->local.scale != 0.0) {
                pipboy->local.scale = 0.0;
                RE::NiNodeUtils::SetVisibleDeep(pipboy, false);
            }
        } else if (fEqual(pipboy->local.scale, 0)) {
            pipboy->local.scale = g_config.pipBoyScale;
            RE::NiNodeUtils::SetVisibleDeep(pipboy, true);
        }
    }

    /**
     * Restore the default Pipboy nif model to be used by in-front Pipboy, hidden as the game has it while closed.
     * Only need to restore if original was replaced, only happens once.
     */
    void Pipboy::restoreDefaultPipboyModelIfNeeded()
    {
        detachReplacedPipboyRootNif();

        const auto pn = game::getVRPlayerNodes();
        if (!_originalPipboyRootNifOnlyNode) {
            return;
        }

        logger::info("Restoring original Pipboy model...");
        _originalPipboyRootNifOnlyNode->local.scale = 1;
        pn->pipboyRootNIFOnlyNode = _originalPipboyRootNifOnlyNode;
        // the game hides PipboyParent while an in-front or projected Pipboy is closed, and shows it as one opens; on the
        // wrist it stays shown, so a closed Pipboy would show its whole model in front until the game opens and closes it
        if (pn->pipboyParentNode && !isAnyPipboyOpen()) {
            RE::NiNodeUtils::SetVisible(pn->pipboyParentNode, false);
        }
        if (const auto screenNode = RE::NiNodeUtils::FindNode(_originalPipboyRootNifOnlyNode, "Screen")) {
            pn->screenNode = screenNode;
        } else {
            logger::error("Failed to find Pipboy screen node in original nif!");
        }
        _originalPipboyRootNifOnlyNode = nullptr;
    }

    /**
     * Set up the replaced Pipboy root nif if run first time.
     * Or update Pipboy screen location to make sure it's in the correct place.
     */
    void Pipboy::updateSetupPipboyNodes()
    {
        F4CF_PERF_FUNCTION();

        if (game::isInPowerArmor()) {
            return;
        }

        if (!_newPipboyRootNifOnlyNode) {
            setupPipboyRootNif();
            // The holo projection (in-front screen) is driven by the replacement nif above; the on-wrist mesh is
            // switched to the holo emitter here unless the player opted to keep the regular wrist model.
            if (g_config.isHoloPipboy && !g_config.holoPipboyKeepWristModel) {
                showHideCorrectPipboyMesh("Screen", "HoloEmitter");
            } else {
                showHideCorrectPipboyMesh("HoloEmitter", "Screen");
            }
        }

        if (!g_frik.isPipboyConfigurationModeActive()) {
            // load Pipboy screen adjusted position config
            game::getVRPlayerNodes()->screenNode->local = g_config.getPipboyOffset();
        }

        updateSetupAttaboyNodes();
    }

    /**
     * Attaboy is not on the player at the beginning of the game but picked up later
     */
    void Pipboy::updateSetupAttaboyNodes()
    {
        if (!g_config.isFalloutLondonVR) {
            return;
        }
        if (_attaboyOnBeltNode) {
            if (!_attaboyOnBeltNode->parent || !_attaboyOnBeltNode->parent->parent) {
                logger::warn("Attaboy on belt node detached!");
                _attaboyOnBeltNode = nullptr;
            }
        } else {
            const auto node = RE::NiNodeUtils::FindNode(game::getCommonNode(), "PipboyBody", 5);
            _attaboyOnBeltNode = node ? node->IsNode() : nullptr;
            if (_attaboyOnBeltNode) {
                logger::info("Attaboy on belt node found");
            }
        }
    }

    /**
     * Setup FRIK special root nif node to control the screen location and hide Pipboy frame
     */
    void Pipboy::setupPipboyRootNif() const
    {
        const auto pn = game::getVRPlayerNodes();
        if (!pn->pipboyParentNode || !pn->pipboyRootNIFOnlyNode) {
            logger::warn("No pipboy parent or root nif nodes found!");
            return;
        }

        if (!_originalPipboyRootNifOnlyNode) {
            // save the original to restore it later if needed.
            logger::info("Store original pipboy root nif node");
            _originalPipboyRootNifOnlyNode = pn->pipboyRootNIFOnlyNode;
            _originalPipboyRootNifOnlyNode->local.scale = 0;
        }

        const auto pipboyReplacementNifPath = getPipboyReplacementNifPath();
        logger::info("Loading pipboy replacement nif '{}'", pipboyReplacementNifPath);
        const auto newPipboyRootNifOnlyNode = game::loadNifFromFile(pipboyReplacementNifPath);
        const auto newScreen = RE::NiNodeUtils::FindNode(newPipboyRootNifOnlyNode, "Screen");
        if (!newScreen) {
            logger::error("Failed to find Pipboy screen node in the loaded nif!");
            return;
        }

        // replace the game Pipboy nif with ours
        pn->pipboyRootNIFOnlyNode = newPipboyRootNifOnlyNode;
        pn->pipboyRootNIFOnlyNode->local.scale = 0.0; // hide until opened
        pn->screenNode = newScreen;

        // attach where the 3rd-person Pipboy is on the arm
        if (const auto pipboyAttachNode = g_config.isFalloutLondonVR ? _skelly->getLeftArm().hand->IsNode() : getPipboyModelOnArmNode()) {
            pipboyAttachNode->AttachChild(newPipboyRootNifOnlyNode, false);
            _newPipboyRootNifOnlyNode = newPipboyRootNifOnlyNode;
            logger::info("Pipboy root nif replaced!");
        }
    }

    /**
     * Show and hide the correct 3rd-person Pipboy on the arm mesh for either regular or holo screen type.
     */
    void Pipboy::showHideCorrectPipboyMesh(const std::string& itemHide, const std::string& itemShow) const
    {
        if (g_config.isFalloutLondonVR) {
            return;
        }
        if (const auto pipboy3Rd = getPipboyModelOnArmNode()) {
            pipboy3Rd->local.scale = g_config.pipBoyScale;

            if (const auto hideNode = RE::NiNodeUtils::FindNode(pipboy3Rd, itemHide.c_str())) {
                RE::NiNodeUtils::SetVisible(hideNode, false);
                hideNode->local.scale = 0;
            }
            if (const auto showNode = RE::NiNodeUtils::FindNode(pipboy3Rd, itemShow.c_str())) {
                RE::NiNodeUtils::SetVisible(showNode, true);
                showNode->local.scale = 1;
            }
            logger::info("Pipboy Meshes replaced! Hide: {}, Show: {}", itemHide.c_str(), itemShow.c_str());
        }
    }

    /**
     * If we created a Pipboy root nif we should detach and release it if no longer needed.
     * Like if changing out of wrist Pipboy mode or if switching the Pipboy model (regular/holo)
     */
    void Pipboy::detachReplacedPipboyRootNif()
    {
        if (_newPipboyRootNifOnlyNode) {
            if (_newPipboyRootNifOnlyNode->parent != nullptr) {
                logger::info("Detach current replaced pipboy root nif node");
                _newPipboyRootNifOnlyNode->parent->DetachChild(_newPipboyRootNifOnlyNode);
            } else {
                logger::warn("Replaced pipboy root nif node is already detached from parent!");
            }
            _newPipboyRootNifOnlyNode = nullptr;
        }
    }

    /**
     * Turn Pipboy off if "on" button was pressed (short press).
     * Don't open while gripping a weapon with two hands as not to accidentally turn it on.
     */
    void Pipboy::checkTurningOnByButton()
    {
        if (_isOpen || g_frik.isMainConfigurationModeActive() || g_frik.isOffHandGrippingWeapon()) {
            return;
        }

        // Optionally require looking at the Pipboy for the open button to work, to avoid accidentally opening it.
        // Uses a more relaxed threshold than the auto-open-on-look-at.
        if (g_config.pipboyOpenWithButtonOnlyWhenLookingAt && !isPlayerLookingAtPipboy(g_config.pipboyButtonLookAtThreshold)) {
            return;
        }

        if (input::controllers().check(g_config.pipboyOpenBinding)) {
            logger::info("Open Pipboy with button");
            openClose(true);
        }
    }

    /**
     * Turn Pipboy off if "off" button was pressed (short press).
     */
    void Pipboy::checkTurningOffByButton()
    {
        if (!_isOpen) {
            return;
        }

        if (input::controllers().check(g_config.pipboyCloseBinding)) {
            logger::info("Close Pipboy with button");
            openClose(false);
        }
    }

    /**
     * Fallout London VR: toggle the Pipboy by grabbing the Attaboy off the belt.
     *
     * Driven by a WandActivationSphere anchored to the on-belt Attaboy node: while the bound hand's wand
     * is inside the zone it suppresses the grab button (if configured), pulses the one-shot entry haptic,
     * and fires on the bound press to toggle the Pipboy open/closed. Opening is guarded like the button
     * path (blocked in the main config menu or while two-hand gripping); closing is always allowed.
     */
    void Pipboy::checkAttaboyGrab()
    {
        _attaboyGrabSphere.onFrameUpdate(_attaboyOnBeltNode, g_config.attaboyGrab, [this](const input::InputBinding&) {
            if (!_isOpen && (g_frik.isMainConfigurationModeActive() || g_frik.isOffHandGrippingWeapon())) {
                return false;
            }
            logger::info("{} Pipboy with Attaboy grab", _isOpen ? "Close" : "Open");
            openClose(!_isOpen);
            return true;
        });
    }

    /**
     * Turn Pipboy on if player is looking at it for a certain amount of time.
     * When to ignore:
     * 1. Disabled by config
     * 2. Fallout london mod
     * 3. Main config UI is open
     * 4. Gripping a weapon with two hands as not to accidentally turn it on
     */
    void Pipboy::checkTurningOnByLookingAt()
    {
        F4CF_PERF_FUNCTION();

        if (_isOpen || !g_config.pipboyOpenWhenLookAt || g_config.isFalloutLondonVR || g_frik.isMainConfigurationModeActive() || g_frik.isOffHandGrippingWeapon() ||
            !isPlayerLookingAtPipboy()) {
            _startedLookingAtPip = 0;
            return;
        }
        if (_startedLookingAtPip == 0) {
            _startedLookingAtPip = nowMillis();
        } else {
            if (isNowTimePassed(_startedLookingAtPip, g_config.pipBoyOnDelay)) {
                logger::info("Open Pipboy by looking at");
                openClose(true);
            }
        }
    }

    /**
     * Turn Pipboy off if player is looking away for a certain amount of time or moving the controller.
     */
    void Pipboy::checkTurningOffByLookingAway()
    {
        F4CF_PERF_FUNCTION();

        if (!_isOpen || g_config.isFalloutLondonVR) {
            return;
        }

        if (!g_config.pipboyCloseWhenLookAway && !g_config.pipboyCloseWhenMovingWhileLookingAway) {
            return;
        }

        if (isPlayerLookingAtPipboy()) {
            _lastLookingAtPip = nowMillis();
            return;
        }

        const auto movingStick = input::controllers().getThumbstickValue(input::Hand::Offhand);
        const auto lookingStick = input::controllers().getThumbstickValue(input::Hand::Primary);
        const bool isPlayerActing = fNotEqual(movingStick.x, 0, 0.3f) || fNotEqual(movingStick.y, 0, 0.3f) || fNotEqual(lookingStick.x, 0, 0.3f) ||
                                    fNotEqual(lookingStick.y, 0, 0.3f) || input::controllers().isPressHeldDown(input::Hand::Primary, vr::k_EButton_SteamVR_Trigger);

        const bool closeLookingWayWithDelay =
            g_config.pipboyCloseWhenLookAway && !g_frik.isPipboyConfigurationModeActive() && isNowTimePassed(_lastLookingAtPip, g_config.pipBoyOffDelay);

        const bool closeLookingWayWithMovement = isPlayerActing && g_config.pipboyCloseWhenMovingWhileLookingAway && !g_frik.isPipboyConfigurationModeActive();

        if (closeLookingWayWithDelay || closeLookingWayWithMovement) {
            logger::info("Close Pipboy when looking away: byDelay({}), byMovement({})", closeLookingWayWithDelay, closeLookingWayWithMovement);
            openClose(false);
        }
    }

    /**
     * Get Current Pipboy Tab and store it.
     * For handling if Pipboy was opened in PA where most of this code is not executed.
     */
    void Pipboy::storeLastPipboyPage()
    {
        F4CF_PERF_FUNCTION();

        const auto pipboyPage = PipboyOperationHandler::getCurrentPipboyPage(PipboyOperationHandler::getPipboyMenuRoot());
        if (pipboyPage.has_value()) {
            _lastPipboyPage = pipboyPage.value();
        }
    }

    /**
     * Reduce shaking of Pipboy screen by "dampening" its movement.
     */
    void Pipboy::dampenPipboyScreen()
    {
        F4CF_PERF_FUNCTION();

        if (!_isOpen || g_config.dampenPipboyScreenMode == DampenPipboyScreenMode::None) {
            return;
        }

        const auto pipboyScreen = game::getVRPlayerNodes()->screenNode;
        if (!pipboyScreen) {
            return;
        }

        // for HoldInPlace the frame count is used to stabilize the Pipboy opening, I saw Pipboy not becoming visible if only 4 frames is used, use 12 to be safe
        const unsigned maxFrames = g_config.dampenPipboyScreenMode == DampenPipboyScreenMode::HoldInPlace ? 12 : 4;

        _pipboyScreenPrevFrame.emplace_back(pipboyScreen->world.translate);
        if (_pipboyScreenPrevFrame.size() < maxFrames) {
            _pipboyScreenStableFrame = pipboyScreen->world;
            return;
        }
        if (_pipboyScreenPrevFrame.size() > maxFrames) {
            _pipboyScreenPrevFrame.pop_front();
        }

        if (g_config.dampenPipboyScreenMode == DampenPipboyScreenMode::HoldInPlace) {
            holdPipboyScreenInPlace(pipboyScreen);
        } else {
            dampenPipboyScreenMovement(pipboyScreen);
        }
    }

    /**
     * Keep the Pipboy screen in place where it was opened unless offhand grip button is pressed to move it.
     */
    void Pipboy::holdPipboyScreenInPlace(RE::NiAVObject* const pipboyScreen)
    {
        if (input::controllers().check(g_config.holdPipboyScreenBinding)) {
            _pipboyScreenStableFrame = pipboyScreen->world;
        } else {
            pipboyScreen->world = _pipboyScreenStableFrame;
            RE::NiNodeUtils::UpdateTransformsDown(pipboyScreen, false);
        }
    }

    /**
     * Small dampening of the screen movement but still always move the screen to be in the pipboy.
     */
    void Pipboy::dampenPipboyScreenMovement(RE::NiAVObject* pipboyScreen)
    {
        const auto threshold = g_config.dampenPipboyThreshold;
        const auto deltaPos = _pipboyScreenStableFrame.translate - _pipboyScreenPrevFrame[0];
        if (std::abs(deltaPos.x) > threshold || std::abs(deltaPos.y) > threshold || std::abs(deltaPos.z) > threshold) {
            // too much movement, don't dampen at all so the screen will not lag behind the pipboy
            _pipboyScreenStableFrame = pipboyScreen->world;
            return;
        }

        const auto prevFrame = _pipboyScreenStableFrame;

        // do a spherical interpolation between previous frame and current frame for the world rotation matrix
        Quaternion rq, rt;
        rq.fromMatrix(prevFrame.rotate);
        rt.fromMatrix(pipboyScreen->world.rotate);
        // clamped: with no small-angle hold left, a multiplier above 1 would push the screen away instead of settling
        rq = slerpToward(rq, rt, std::clamp(1 - g_config.dampenPipboyMultiplier, 0.0f, 1.0f));
        pipboyScreen->world.rotate = rq.getMatrix();

        // do a linear interpolation between the position from the previous frame to current frame
        const auto dampeningDelta = (pipboyScreen->world.translate - prevFrame.translate) * g_config.dampenPipboyMultiplier;
        pipboyScreen->world.translate -= dampeningDelta;

        _pipboyScreenStableFrame = pipboyScreen->world;
        _pipboyScreenStableFrame.translate += dampeningDelta * (1 - g_config.dampenPipboyMultiplier);

        RE::NiNodeUtils::UpdateTransformsDown(pipboyScreen, false);
    }

    /**
     * Is the player currently looking at the Pipboy screen?
     * Handle different thresholds if Pipboy is on or off as looking away is more relaxed threshold.
     */
    bool Pipboy::isPlayerLookingAtPipboy() const
    {
        return isPlayerLookingAtPipboy(_isOpen);
    }

    /**
     * The left-handed Pipboy is currently broken.
     * Needs a lot of work to handle it everywhere.
     */
    void Pipboy::leftHandedModePipboy() const
    {
        if (g_config.leftHandedPipBoy) {
            auto pipbone = RE::NiNodeUtils::FindNode(_skelly->getRightArm().forearm1, "PipboyBone");

            if (!pipbone) {
                pipbone = RE::NiNodeUtils::FindNode(_skelly->getLeftArm().forearm1, "PipboyBone");

                if (!pipbone) {
                    return;
                }

                pipbone->parent->DetachChild(pipbone);
                _skelly->getRightArm().forearm3->IsNode()->AttachChild(pipbone, true);
            }

            pipbone->local.rotate = MatrixUtils::getMatrixFromEulerAngles(0, MatrixUtils::degreesToRads(180.0), 0) * pipbone->local.rotate;
            pipbone->local.translate *= -1.5;
        }
    }

    RE::NiNode* Pipboy::getPipboyModelOnArmNode() const
    {
        if (game::isInPowerArmor()) {
            return nullptr;
        }
        const auto arm = g_config.leftHandedPipBoy ? _skelly->getRightArm() : _skelly->getLeftArm();
        if (const auto boneNode = arm.forearm3 ? RE::NiNodeUtils::FindObject(arm.forearm3, "PipboyBone") : nullptr) {
            return boneNode->IsNode();
        }
        if (arm.forearm3) {
            return arm.forearm3->IsNode();
        }
        logger::warn("inconsistant state, no Pipboy model on arm found");
        return nullptr;
    }
}

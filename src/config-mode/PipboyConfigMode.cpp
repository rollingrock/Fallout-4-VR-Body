#include "PipboyConfigMode.h"

#include "Config.h"
#include "ConfigUIStyle.h"
#include "FRIK.h"
#include "core/common/MatrixUtils.h"
#include "core/common/Texts.h"
#include "core/game/GameUtils.h"
#include "core/perf/Perf.h"
#include "skeleton/Skeleton.h"
#include "utils.h"
#include "vr/game/VRPlayerNodes.h"
#include "vr/input/VRControllersHaptic.h"
#include "vr/input/VRControllersManager.h"
#include "vr/input/VRControllersSuppressor.h"
#include "vr/vrui/BindingPrompt.h"
#include "vr/vrui/UIManager.h"
#include "vr/vrui/UIMultiStateToggleButtonPanel.h"

using namespace vrui;
using namespace common;

namespace frik
{
    // owner key for suppressing the thumbstick from the game while adjusting, so it doesn't also drive the Pipboy menus
    constexpr std::string_view PIPBOY_CONFIG_SUPPRESS_KEY = "frik.pipboy_config";

    /**
     * On release, detach the UI from the global manager if it is still attached.
     * The config can be dropped mid-adjust (skeleton release, game session load), so also stop
     * suppressing the controllers or the game would never see them again.
     */
    PipboyConfigMode::~PipboyConfigMode()
    {
        if (_configUI) {
            vrui::uiManager().detachElement(_configUI, true);
            input::suppressor().release(PIPBOY_CONFIG_SUPPRESS_KEY);
        }
    }

    /**
     * Open Pipboy configuration mode (used from the main config menu / Papyrus).
     */
    void PipboyConfigMode::openPipboyConfigurationMode()
    {
        enterPipboyConfigMode();
    }

    void PipboyConfigMode::onFrameUpdate()
    {
        F4CF_PERF_FUNCTION();

        if (!g_frik.isPipboyOn() && RE::VRSettings::IsPipboyOnWrist()) {
            return;
        }

        if (!isPipBoyConfigModeActive()) {
            return;
        }

        // push the panel forward when a weapon is drawn so it doesn't overlap, like the other wand-top configs
        _configUI->setPosition(0, 0, RE::NiNodeUtils::IsVisible(game::getWeaponNode()) ? 6.0f : 0.0f);

        // while adjusting, hide controllers from the game so it doesn't also navigate the Pipboy menus
        const bool adjusting = _adjustTarget != PipboyAdjustTarget::None;
        input::suppressor().setAllSuppressed(PIPBOY_CONFIG_SUPPRESS_KEY, adjusting);

        // save/reset are only relevant while adjusting a target; disable (rather than hide) them otherwise, exit stays always enabled
        _saveBtn->setDisabled(!adjusting);
        _resetBtn->setDisabled(!adjusting);

        // opened from Mods Config FO4 VR, the model scale is handed to its menu as it changes, and its Save keeps it
        _saveBtn->setVisibility(!(_adjustTarget == PipboyAdjustTarget::ModelScale && g_config.isEditingForModsConfig()));

        // when the Pipboy isn't on the wrist, only model scale is relevant: hide the rest and show the message
        const bool onWrist = RE::VRSettings::IsPipboyOnWrist();
        _notOnWristMsg->setVisibility(!onWrist);
        _adjustScreenBtn->setVisibility(onWrist);
        _swapModelBtn->setVisibility(onWrist);
        _row2Container->setVisibility(onWrist);

        handleAdjustment();
    }

    /**
     * Enter Pipboy config mode: close the favorites menu, give haptic feedback, and build the UI.
     */
    void PipboyConfigMode::enterPipboyConfigMode()
    {
        if (isPipBoyConfigModeActive()) {
            return;
        }
        if (g_frik.isFavoritesMenuOpen()) {
            game::closeFavoriteMenu();
        }
        input::haptics().trigger(input::Hand::Primary, input::HapticPattern::RampUp);
        createConfigUI();
    }

    /**
     * Exit Pipboy config mode: remove the UI, restore the Pipboy model scale if it was changed but not
     * saved, and close the Pipboy if it's still open (config mode is done with it).
     */
    void PipboyConfigMode::exitPBConfig()
    {
        if (!isPipBoyConfigModeActive()) {
            return;
        }

        vrui::uiManager().detachElement(_configUI, true);
        _configUI.reset();
        _adjustModeGroup.reset();
        _adjustTarget = PipboyAdjustTarget::None;

        // stop suppressing now that we're no longer adjusting
        input::suppressor().release(PIPBOY_CONFIG_SUPPRESS_KEY);

        // restore pipboy scale if it was changed
        if (const auto pipboyModel = getPipboyModelNode()) {
            pipboyModel->local.scale = g_config.pipBoyScale;
        }

        // close the Pipboy if it was open; skipped when this exit was triggered by the Pipboy closing
        if (g_frik.isPipboyOn()) {
            g_frik.closePipboy();
        }
    }

    /**
     * Read the player thumbstick and adjust the currently selected target.
     */
    void PipboyConfigMode::handleAdjustment() const
    {
        switch (_adjustTarget) {
        case PipboyAdjustTarget::ScreenAdjust:
            handleScreenAdjust();
            break;
        case PipboyAdjustTarget::ModelScale:
            handleModelScaleAdjust();
            break;
        case PipboyAdjustTarget::None:
            break;
        }
    }

    /**
     * Adjust the holo-screen with a single mode driven by input combinations, like the weapon reposition mode:
     * - default: move (primary stick for two axes, offhand stick for depth)
     * - hold offhand grip: rotate (pitch/roll by primary stick, yaw by offhand stick)
     * - hold offhand A: scale
     */
    void PipboyConfigMode::handleScreenAdjust()
    {
        const auto [primAxisX, primAxisY] = input::controllers().getThumbstickValue(input::Hand::Primary);
        const auto [secAxisX, secAxisY] = input::controllers().getThumbstickValue(input::Hand::Offhand);
        if (primAxisX == 0.f && primAxisY == 0.f && secAxisX == 0.f && secAxisY == 0.f) {
            return;
        }

        auto& transform = game::getVRPlayerNodes()->screenNode->local;
        if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_A)) {
            // adjust the scale of the screen
            transform.scale = std::fmax(0.1f, transform.scale + correctAdjustmentValue(primAxisY, 100));
        } else if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_Grip)) {
            // pitch and roll rotation by primary stick, yaw rotation by offhand stick
            const auto rot = MatrixUtils::getMatrixFromEulerAngles(-MatrixUtils::degreesToRads(correctAdjustmentValue(primAxisY, 5)),
                -MatrixUtils::degreesToRads(correctAdjustmentValue(secAxisY, 5)),
                MatrixUtils::degreesToRads(correctAdjustmentValue(primAxisX, 5)));
            transform.rotate = rot * transform.rotate;
        } else {
            // move horizontally by primary stick and in depth by offhand stick
            transform.translate.x += correctAdjustmentValue(primAxisX, 12);
            transform.translate.y -= correctAdjustmentValue(primAxisY, 12);
            transform.translate.z -= correctAdjustmentValue(secAxisY, 12);
        }
    }

    /**
     * Adjust the 3rd-person Pipboy model scale by the primary stick.
     */
    void PipboyConfigMode::handleModelScaleAdjust() const
    {
        const auto primAxisY = input::controllers().getThumbstickValue(input::Hand::Primary).y;
        if (primAxisY == 0.f) {
            return;
        }
        if (const auto pipboyModel = getPipboyModelNode()) {
            setModelScale(pipboyModel, pipboyModel->local.scale + correctAdjustmentValue(primAxisY, 65));
        }
    }

    /**
     * Show the Pipboy model at the given scale. Opened from Mods Config FO4 VR, the scale is handed to its menu as it
     * changes, and one the menu refuses, as one past the end of its slider, is not shown, so the scale stops there.
     */
    void PipboyConfigMode::setModelScale(RE::NiAVObject* pipboyModel, const float scale)
    {
        if (!g_config.isEditingForModsConfig() || g_config.savePipboyScale(scale)) {
            pipboyModel->local.scale = scale;
        }
    }

    /**
     * Save the currently-adjusted target (screen offset or model scale) to config.
     * Save is only enabled while a target is being adjusted; returns true if anything was saved.
     */
    bool PipboyConfigMode::saveConfig() const
    {
        switch (_adjustTarget) {
        case PipboyAdjustTarget::ScreenAdjust:
            g_config.savePipboyOffset(game::getVRPlayerNodes()->screenNode->local);
            game::showNotification(text("frikText.notify.pipboy.savedScreen"));
            return true;
        case PipboyAdjustTarget::ModelScale:
            // 3rd person Pipboy is null for Fallout London as there is no Pipboy on the arm
            if (const auto pipboyModel = getPipboyModelNode()) {
                g_config.savePipboyScale(pipboyModel->local.scale);
            }
            game::showNotification(text("frikText.notify.pipboy.savedScale"));
            return true;
        case PipboyAdjustTarget::None:
            return false;
        }
        return false;
    }

    /**
     * Reset the currently-adjusted target (screen offset or model scale) to its factory default
     * (applied live; press Save to persist). Reset is only enabled while a target is being adjusted.
     */
    void PipboyConfigMode::resetConfig() const
    {
        switch (_adjustTarget) {
        case PipboyAdjustTarget::ScreenAdjust:
            game::showNotification(text("frikText.notify.pipboy.resetScreen"));
            game::getVRPlayerNodes()->screenNode->local = g_config.getDefaultPipboyOffset();
            break;
        case PipboyAdjustTarget::ModelScale:
            game::showNotification(text("frikText.notify.pipboy.resetScale"));
            if (const auto pipboyModel = getPipboyModelNode()) {
                setModelScale(pipboyModel, 1.0f);
            }
            break;
        case PipboyAdjustTarget::None:
            break;
        }
    }

    /**
     * Toggle "open Pipboy when looking at it" and, when enabling, notify with the configured look-at delay.
     */
    void PipboyConfigMode::onOpenWhenLookAtToggled(const bool on)
    {
        g_config.togglePipBoyOpenWhenLookAt();
        if (on) {
            game::showNotification(formatText("frikText.notify.pipboy.openLookAt", std::format("{:.1f}", g_config.pipBoyOnDelay / 1000.f)));
        }
    }

    /**
     * Toggle "close Pipboy when looking away" and, when enabling, notify with the configured look-away delay.
     */
    void PipboyConfigMode::onCloseWhenLookAwayToggled(const bool on)
    {
        g_config.togglePipBoyCloseWhenLookAway();
        if (on) {
            game::showNotification(formatText("frikText.notify.pipboy.closeLookAway", std::format("{:.1f}", g_config.pipBoyOffDelay / 1000.f)));
        }
    }

    /**
     * Show a notification describing the new dampen-screen mode (only on the non-None modes, as in the original).
     */
    void PipboyConfigMode::onDampenScreenModeChanged()
    {
        if (g_config.dampenPipboyScreenMode == DampenPipboyScreenMode::Movement) {
            game::showNotification(text("frikText.notify.pipboy.dampenSmooth"));
        } else if (g_config.dampenPipboyScreenMode == DampenPipboyScreenMode::HoldInPlace) {
            game::showNotification(text("frikText.notify.pipboy.dampenHold"));
        }
    }

    /**
     * The footer's rows for the current adjust target: how to begin, or the controls of the adjustment.
     * The adjustments read the controllers directly (see handleScreenAdjust, handleModelScaleAdjust and
     * the save in onFrameUpdate), so the prompts are built from bindings describing exactly those reads.
     */
    void PipboyConfigMode::appendFooterRows(std::vector<TextRow>& rows) const
    {
        // the screen moves with the sticks every way, the model scales with the primary stick's up / down
        const auto stick = [](const input::Hand hand, const input::Direction direction) {
            return input::InputBinding{ .hand = hand, .type = input::ActivationType::AxisDirection, .axis = input::Axis::Thumbstick, .direction = direction };
        };

        switch (_adjustTarget) {
        case PipboyAdjustTarget::None:
            rows.emplace_back(text("frikText.pipboy.footer.none1"));
            rows.emplace_back(text("frikText.pipboy.footer.none2"));
            break;
        case PipboyAdjustTarget::ScreenAdjust:
            rows.push_back({ .spans = { { .text = text("frikText.footer.adjust") + "  " } } });
            appendBindingPrompt(rows.back().spans, { stick(input::Hand::Primary, input::Direction::Any) }, CONFIG_FOOTER_PROMPT_STYLE);
            rows.back().spans.push_back({ .text = " / " });
            appendBindingPrompt(rows.back().spans, { stick(input::Hand::Offhand, input::Direction::Any) }, CONFIG_FOOTER_PROMPT_STYLE);
            rows.push_back({ .spans = { { .text = text("frikText.footer.rotation") + " " } } });
            appendBindingPrompt(rows.back().spans,
                { .hand = input::Hand::Offhand, .type = input::ActivationType::HoldDown, .button = vr::k_EButton_Grip },
                CONFIG_FOOTER_PROMPT_STYLE);
            rows.back().spans.push_back({ .text = "  " + text("frikText.footer.scale") + " " });
            appendBindingPrompt(rows.back().spans,
                { .hand = input::Hand::Offhand, .type = input::ActivationType::HoldDown, .button = vr::k_EButton_A },
                CONFIG_FOOTER_PROMPT_STYLE);
            break;
        case PipboyAdjustTarget::ModelScale:
            rows.push_back({ .spans = { { .text = text("frikText.footer.adjust") + "  " } } });
            appendBindingPrompt(rows.back().spans, { stick(input::Hand::Primary, input::Direction::UpDown) }, CONFIG_FOOTER_PROMPT_STYLE);
            if (g_config.isEditingForModsConfig()) {
                rows.emplace_back(text("frikText.footer.modsConfigSave"));
            }
            break;
        }
    }

    /**
     * Get the 3rd-person Pipboy model node (on the arm the Pipboy is worn on), or null if not present
     * (e.g. Fallout London has no Pipboy on the arm).
     */
    RE::NiAVObject* PipboyConfigMode::getPipboyModelNode() const
    {
        const auto arm = g_config.leftHandedPipBoy ? _skelly->getRightArm() : _skelly->getLeftArm();
        return arm.forearm3 ? RE::NiNodeUtils::FindObject(arm.forearm3, "PipboyBone") : nullptr;
    }

    /**
     * Create the configuration UI and attach it above the primary wand.
     */
    void PipboyConfigMode::createConfigUI()
    {
        // Row of mutually-exclusive adjustment-mode toggles; the selected one drives the thumbstick in handleAdjustment().
        // Screen move/rotate/scale are all done from the single "Adjust Screen" mode via stick + button combinations.
        _adjustScreenBtn = std::make_shared<UIToggleButtonPanel>("AdjustScreen");
        _adjustScreenBtn->setTopText(text("frikText.pipboy.adjustScreen.top"));
        _adjustScreenBtn->setImage("vrui\\pipboy\\adjust-screen.dds");
        _adjustScreenBtn->setBottomText(text("frikText.pipboy.adjustScreen.bottom"));
        _adjustScreenBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool on) {
            _adjustTarget = on ? PipboyAdjustTarget::ScreenAdjust : PipboyAdjustTarget::None;
        });

        const auto scaleModelBtn = std::make_shared<UIToggleButtonPanel>("ScaleModel");
        scaleModelBtn->setTopText(text("frikText.pipboy.scaleModel.top"));
        scaleModelBtn->setImage("vrui\\pipboy\\scale-model.dds");
        scaleModelBtn->setBottomText(text("frikText.pipboy.scaleModel.bottom"));
        scaleModelBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool on) {
            _adjustTarget = on ? PipboyAdjustTarget::ModelScale : PipboyAdjustTarget::None;
        });

        _adjustModeGroup = std::make_shared<UIToggleGroupContainer>("AdjustModes", UIContainerLayout::HorizontalCenter, 0.3f);
        _adjustModeGroup->addElement(_adjustScreenBtn);
        _adjustModeGroup->addElement(scaleModelBtn);
        // allow unselecting the active mode (the group disables un-toggling by default for radio behavior)
        _adjustScreenBtn->setUnToggleAllowed(true);
        scaleModelBtn->setUnToggleAllowed(true);

        _swapModelBtn = std::make_shared<UIButtonPanel>("SwapModel");
        _swapModelBtn->setTopText(text("frikText.pipboy.swapModel.top"));
        _swapModelBtn->setImage("vrui\\pipboy\\swap-model.dds");
        _swapModelBtn->setBottomText(text("frikText.pipboy.swapModel.bottom"));
        _swapModelBtn->setOnPressHandler([this](UIButtonPanel*) {
            if (!g_config.isFalloutLondonVR) {
                g_frik.swapPipboyModel();
                // swapping reloads the screen offset for the new model, so any active adjust selection is now stale
                _adjustModeGroup->clearToggleState();
                _adjustTarget = PipboyAdjustTarget::None;
            }
        });

        // Shown to the left of the mode group when the Pipboy isn't on the wrist (only model scale stays relevant).
        _notOnWristMsg = std::make_shared<UITextPanel>("NotOnWristMsg", 2.0f, 2.0f);
        _notOnWristMsg->setStyle(F4CF_PANEL_STYLE);
        _notOnWristMsg->setTextHeight(0.2f);
        _notOnWristMsg->setContent([](std::vector<TextRow>& rows) {
            rows.emplace_back(text("frikText.pipboy.notOnWrist"));
        });
        _notOnWristMsg->setVisibility(false);

        // First row: not-on-wrist message, the adjust-mode toggle group, then the swap-model action button.
        const auto row1Container = std::make_shared<UIContainer>("Row1", UIContainerLayout::HorizontalCenter, 0.3f);
        row1Container->addElement(_notOnWristMsg);
        row1Container->addElement(_adjustModeGroup);
        row1Container->addElement(_swapModelBtn);

        // Row of independent toggles.
        const auto glanceBtn = std::make_shared<UIToggleButtonPanel>("OpenWhenLookAt");
        glanceBtn->setTopText(text("frikText.pipboy.openLookAt.top"));
        glanceBtn->setImage("vrui\\pipboy\\open-look-at.dds");
        glanceBtn->setBottomText(text("frikText.pipboy.openLookAt.bottom"));
        glanceBtn->setToggleState(g_config.pipboyOpenWhenLookAt);
        glanceBtn->setOnToggleHandler([](UIToggleButtonPanel*, const bool on) {
            onOpenWhenLookAtToggled(on);
        });

        const auto closeLookAwayBtn = std::make_shared<UIToggleButtonPanel>("CloseWhenLookAway");
        closeLookAwayBtn->setTopText(text("frikText.pipboy.closeLookAway.top"));
        closeLookAwayBtn->setImage("vrui\\pipboy\\close-look-away.dds");
        closeLookAwayBtn->setBottomText(text("frikText.pipboy.closeLookAway.bottom"));
        closeLookAwayBtn->setToggleState(g_config.pipboyCloseWhenLookAway);
        closeLookAwayBtn->setOnToggleHandler([](UIToggleButtonPanel*, const bool on) {
            onCloseWhenLookAwayToggled(on);
        });

        // one icon for every state; the bottom line names the mode
        const auto dampenState = [](const std::string_view modeKey) {
            return UIButtonPanelContent{ .topText = text("frikText.pipboy.dampen.top"), .bottomText = text(modeKey), .image = "vrui\\pipboy\\dampen-screen.dds" };
        };
        const auto dampenBtn = std::make_shared<UIMultiStateToggleButtonPanel<DampenPipboyScreenMode>>("DampenScreen",
            std::map<DampenPipboyScreenMode, UIButtonPanelContent>{ { DampenPipboyScreenMode::None, dampenState("frikText.pipboy.dampen.off") },
                { DampenPipboyScreenMode::Movement, dampenState("frikText.pipboy.dampen.smooth") },
                { DampenPipboyScreenMode::HoldInPlace, dampenState("frikText.pipboy.dampen.hold") } });
        dampenBtn->setState(g_config.dampenPipboyScreenMode);
        dampenBtn->setOnStateChangedHandler([](UIMultiStateToggleButtonPanel<DampenPipboyScreenMode>*, const DampenPipboyScreenMode) {
            g_config.toggleDampenPipboyScreen();
            onDampenScreenModeChanged();
        });

        _row2Container = std::make_shared<UIContainer>("Row2", UIContainerLayout::HorizontalCenter, 0.3f);
        _row2Container->addElement(glanceBtn);
        _row2Container->addElement(closeLookAwayBtn);
        _row2Container->addElement(dampenBtn);

        // Row of save / reset / exit. Save and reset are only enabled while actively adjusting a target
        // (toggled each frame in onFrameUpdate); exit is always available.
        _saveBtn = std::make_shared<UIButtonPanel>("Save");
        _saveBtn->setImage("f4cf\\vrui\\save.DDS");
        _saveBtn->setBottomText(text("frikText.common.save"));
        _saveBtn->setOnPressHandler([this](UIButtonPanel*) {
            saveConfig();
        });
        _saveBtn->setDisabled(true);

        _resetBtn = std::make_shared<UIButtonPanel>("Reset");
        _resetBtn->setImage("f4cf\\vrui\\reset.DDS");
        _resetBtn->setBottomText(text("frikText.common.reset"));
        _resetBtn->setOnPressHandler([this](UIButtonPanel*) {
            resetConfig();
        });
        _resetBtn->setDisabled(true);

        const auto exitBtn = std::make_shared<UIButtonPanel>("Exit");
        exitBtn->setImage("f4cf\\vrui\\exit.DDS");
        exitBtn->setBottomText(text("frikText.common.exit"));
        exitBtn->setOnPressHandler([this](UIButtonPanel*) {
            exitPBConfig();
        });

        const auto row3Container = std::make_shared<UIContainer>("Row3", UIContainerLayout::HorizontalCenter, 0.3f);
        row3Container->addElement(_saveBtn);
        row3Container->addElement(_resetBtn);
        row3Container->addElement(exitBtn);

        const auto header = std::make_shared<UITextPanel>("Title");
        header->setStyle(UIPanelStyle{ .color = F4CF_PANEL_STYLE.color });
        header->setTextHeight(0.5f);
        header->setContent([](std::vector<TextRow>& rows) {
            rows.emplace_back(text("frikText.pipboy.title"), std::nullopt, render::TextDecoration::Underline);
        });

        // One footer whose rows follow the current adjust target. Its rows are only asked for while the UI
        // is attached, and the UI is detached before this config mode goes.
        const auto footer = std::make_shared<UITextPanel>("Footer");
        footer->setStyle(F4CF_PANEL_STYLE);
        footer->setTextHeight(CONFIG_FOOTER_TEXT_HEIGHT);
        footer->setContent([this](std::vector<TextRow>& rows) {
            appendFooterRows(rows);
        });

        const auto footerContainer = std::make_shared<UIContainer>("FooterRow", UIContainerLayout::HorizontalCenter, 0.3f);
        footerContainer->addElement(footer);

        _configUI = std::make_shared<UIContainer>("PipboyConfig", UIContainerLayout::VerticalUp, 0.35f, 1.7f);
        _configUI->addElement(footerContainer);
        _configUI->addElement(row3Container);
        _configUI->addElement(_row2Container);
        _configUI->addElement(row1Container);
        _configUI->addElement(header);

        vrui::uiManager().attachPresetToPrimaryWandTop(_configUI, { 0, 0, 0 });
    }
}

#include "BodyAdjustmentSubConfigMode.h"

#include "Config.h"
#include "ConfigUIStyle.h"
#include "core/common/Texts.h"
#include "core/game/GameUtils.h"
#include "core/game/PlayerNodes.h"
#include "utils.h"
#include "vr/vrui/BindingPrompt.h"
#include "vr/vrui/UIManager.h"
#include "vr/vrui/UIToggleButtonPanel.h"
#include "vr/vrui/UIToggleGroupContainer.h"

using namespace vrui;
using namespace common;

namespace
{
    // how long a value the height adjustment just changed stays highlighted in the values panel
    constexpr uint64_t CHANGED_VALUE_HIGHLIGHT_MS = 1500;

    // as tall as the target buttons beside it; the width follows the text
    constexpr float HEIGHT_VALUES_PANEL_HEIGHT = 2.0f;

    constexpr float HEIGHT_VALUES_TEXT_HEIGHT = 0.22f;

    // the rows spread out to fill the height of the box
    constexpr float HEIGHT_VALUES_LINE_SPACING = 2.4f;

    // where a value starts, measured from the start of its row, so the three line up in a column
    constexpr float HEIGHT_VALUES_TAB_WIDTH = 2.5f;

    void updateVRScaleGameConfig()
    {
        const auto set = RE::GetINISetting("fVrScale:VR");
        set->SetFloat(frik::g_config.fVrScale);
    }
}

namespace frik
{
    BodyAdjustmentSubConfigMode::BodyAdjustmentSubConfigMode(const std::function<void()>& onClose)
        : _onClose(onClose)
    {
        createConfigUI();

        // start from the current values, so opening the screen does not highlight all of them
        trackHeightValues();
        _hmdOffsetUp.changedTime = 0;
        _bodyOffsetUp.changedTime = 0;
        _legSlackAdjustOffset.changedTime = 0;

        // the menu has these already: the config has its pending ones as previews
        if (g_config.isEditingForModsConfig()) {
            _handedOver = g_config.bodyAdjustmentValues();
        }
    }

    /**
     * All the cleanup is done on destruction so dropping this sub-config (exit button, game session
     * load, etc.) always reverts unsaved values and removes the UI.
     */
    BodyAdjustmentSubConfigMode::~BodyAdjustmentSubConfigMode()
    {
        // reload config to revert unsaved values
        g_config.loadConfigOnly();

        // redo VR Scale if changed
        updateVRScaleGameConfig();

        if (_configUI) {
            vrui::uiManager().detachElement(_configUI, true);
        }
    }

    void BodyAdjustmentSubConfigMode::onFrameUpdate()
    {
        _configUI->setPosition(0, 0, RE::NiNodeUtils::IsVisible(game::getWeaponNode()) ? 6.0f : 0.0f);

        // save/reset only make sense once an adjustment target is selected
        const bool noTarget = _configTarget == BodyAdjustmentConfigTarget::None;
        _saveBtn->setDisabled(noTarget);
        _resetBtn->setDisabled(noTarget);

        handleAdjustment();
        handOverChanges();

        trackHeightValues();
        updateHeightValuesPanelVisibility();
    }

    /**
     * Opened from Mods Config FO4 VR, hand each body value changed since the last hand-over to its menu, every frame, so
     * it shows them as they are adjusted, and nothing is written to FRIK.toml. Runs after this frame's adjustment and
     * button presses, so nothing is left to hand over at close. A value the menu refuses, as one past the end of its
     * slider, is put back to the last one it took, so the adjustment stops at the slider's end.
     */
    void BodyAdjustmentSubConfigMode::handOverChanges()
    {
        if (!g_config.isEditingForModsConfig()) {
            return;
        }

        bool refused = false;
        const auto current = g_config.bodyAdjustmentValues();
        for (std::size_t i = 0; i < current.size() && i < _handedOver.size(); ++i) {
            const auto& [key, value] = current[i];
            const auto handedOver = std::get<float>(_handedOver[i].second);
            if (fEqual(std::get<float>(value), handedOver)) {
                continue;
            }
            if (g_config.saveMainValues({ current[i] })) {
                _handedOver[i] = current[i];
            } else {
                g_config.setBodyAdjustmentValue(key, handedOver);
                refused = true;
            }
        }

        // the world scale is the game's setting as well
        if (refused) {
            updateVRScaleGameConfig();
        }
    }

    /**
     * Note which of the three values the height adjustment changes moved since the last frame. Every
     * frame, not only while height is selected, since the leg slack follows the skeleton on its own and
     * a reset changes them too.
     */
    void BodyAdjustmentSubConfigMode::trackHeightValues()
    {
        const auto now = nowMillis();
        const auto track = [now](TrackedValue& tracked, const float value) {
            if (fNotEqual(tracked.value, value)) {
                tracked.value = value;
                tracked.changedTime = now;
            }
        };
        track(_hmdOffsetUp, g_config.getPlayerHMDOffsetUp());
        track(_bodyOffsetUp, g_config.getPlayerBodyOffsetUp());
        track(_legSlackAdjustOffset, g_config.getPlayerLegSlackAdjustOffset());
    }

    /**
     * While height is the target the other three target buttons give their place in the row to the
     * height values panel: the values are what the thumbsticks are changing.
     */
    void BodyAdjustmentSubConfigMode::updateHeightValuesPanelVisibility() const
    {
        const auto adjustingHeight = _configTarget == BodyAdjustmentConfigTarget::BodyHeight;
        _heightValuesPanel->setVisibility(adjustingHeight);
        for (const auto& btn : _nonHeightTargetBtns) {
            btn->setVisibility(!adjustingHeight);
        }
    }

    /**
     * One row of the height values panel: the value's name, then the value itself at the tab stop so the
     * three line up, highlighted while it is changing.
     */
    TextRow BodyAdjustmentSubConfigMode::heightValueRow(const std::string_view label, const TrackedValue& value)
    {
        const auto highlighted = nowMillis() - value.changedTime < CHANGED_VALUE_HIGHLIGHT_MS;
        return { .spans = { { .text = std::format("{}\t", label) },
                     { .text = std::format("{:.1f}", value.value), .color = highlighted ? std::optional(render::colors::Yellow) : std::nullopt } } };
    }

    /**
     * Create all the config elements.
     */
    void BodyAdjustmentSubConfigMode::createConfigUI()
    {
        const auto playSeatedBtn = std::make_shared<UIToggleButtonPanel>("PlaySeated");
        playSeatedBtn->setTopText(text("frikText.body.playSeated.top"));
        playSeatedBtn->setImage("vrui\\body\\play-seated.dds");
        playSeatedBtn->setBottomText(text("frikText.body.playSeated.bottom"));
        playSeatedBtn->setToggleState(g_config.isPlayingSeated);
        playSeatedBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool enabled) {
            togglePlayingSeated(enabled);
        });

        const auto hideHeadBtn = std::make_shared<UIToggleButtonPanel>("HideHeadGear");
        hideHeadBtn->setTopText(text("frikText.body.hideHead.top"));
        hideHeadBtn->setImage("vrui\\body\\hide-head.dds");
        hideHeadBtn->setBottomText(text("frikText.body.hideHead.bottom"));
        hideHeadBtn->setToggleState(g_config.hideHeadEquipment);
        hideHeadBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool enabled) {
            toggleHideHeadEquipment(enabled);
        });

        const auto row1Container = std::make_shared<UIContainer>("Row1", UIContainerLayout::HorizontalCenter, 0.5f);
        row1Container->addElement(playSeatedBtn);
        row1Container->addElement(hideHeadBtn);

        const auto heightToggleBtn = std::make_shared<UIToggleButtonPanel>("BodyHeight");
        heightToggleBtn->setTopText(text("frikText.body.height.top"));
        heightToggleBtn->setImage("vrui\\body\\body-height.dds");
        heightToggleBtn->setBottomText(text("frikText.body.height.bottom"));
        heightToggleBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool enabled) {
            _configTarget = enabled ? BodyAdjustmentConfigTarget::BodyHeight : BodyAdjustmentConfigTarget::None;
        });

        const auto forwardToggleBtn = std::make_shared<UIToggleButtonPanel>("BodyForward");
        forwardToggleBtn->setTopText(text("frikText.body.forward.top"));
        forwardToggleBtn->setImage("vrui\\body\\body-forward.dds");
        forwardToggleBtn->setBottomText(text("frikText.body.forward.bottom"));
        forwardToggleBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool enabled) {
            _configTarget = enabled ? BodyAdjustmentConfigTarget::BodyForwardOffset : BodyAdjustmentConfigTarget::None;
        });

        const auto armsLengthToggleBtn = std::make_shared<UIToggleButtonPanel>("ArmsLength");
        armsLengthToggleBtn->setTopText(text("frikText.body.armsLength.top"));
        armsLengthToggleBtn->setImage("vrui\\body\\arms-length.dds");
        armsLengthToggleBtn->setBottomText(text("frikText.body.armsLength.bottom"));
        armsLengthToggleBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool enabled) {
            _configTarget = enabled ? BodyAdjustmentConfigTarget::BodyArmsLength : BodyAdjustmentConfigTarget::None;
        });

        const auto vrScaleToggleBtn = std::make_shared<UIToggleButtonPanel>("VRScale");
        vrScaleToggleBtn->setTopText(text("frikText.body.vrScale.top"));
        vrScaleToggleBtn->setImage("vrui\\body\\vr-scale.dds");
        vrScaleToggleBtn->setBottomText(text("frikText.body.vrScale.bottom"));
        vrScaleToggleBtn->setOnToggleHandler([this](UIToggleButtonPanel*, const bool enabled) {
            _configTarget = enabled ? BodyAdjustmentConfigTarget::VRScale : BodyAdjustmentConfigTarget::None;
        });

        _row2Container = std::make_shared<UIToggleGroupContainer>("Row2", UIContainerLayout::HorizontalCenter, 0.3f);
        _row2Container->addElement(heightToggleBtn);
        _row2Container->addElement(forwardToggleBtn);
        _row2Container->addElement(armsLengthToggleBtn);
        _row2Container->addElement(vrScaleToggleBtn);

        // the toggle group disables un-toggling by default; re-enable it so the user can clear the selection back to no target
        heightToggleBtn->setUnToggleAllowed(true);
        forwardToggleBtn->setUnToggleAllowed(true);
        armsLengthToggleBtn->setUnToggleAllowed(true);
        vrScaleToggleBtn->setUnToggleAllowed(true);

        _nonHeightTargetBtns = { forwardToggleBtn, armsLengthToggleBtn, vrScaleToggleBtn };

        // no bottom padding: the last row's descender room already keeps it off the bottom edge
        auto valuesStyle = F4CF_PANEL_STYLE;
        valuesStyle.padding = { .top = 0.3f, .right = 0.3f, .bottom = 0.0f, .left = 0.3f };
        _heightValuesPanel = std::make_shared<UITextPanel>("HeightValues", 0.0f, HEIGHT_VALUES_PANEL_HEIGHT);
        _heightValuesPanel->setSizing(UIPanelSizing::FixedHeight);
        _heightValuesPanel->setStyle(valuesStyle);
        _heightValuesPanel->setTextHeight(HEIGHT_VALUES_TEXT_HEIGHT);
        _heightValuesPanel->setLineSpacing(HEIGHT_VALUES_LINE_SPACING);
        _heightValuesPanel->setTabWidth(HEIGHT_VALUES_TAB_WIDTH);
        _heightValuesPanel->setContent([this](std::vector<TextRow>& rows) {
            rows.push_back(heightValueRow(text("frikText.body.value.hmdHeight"), _hmdOffsetUp));
            rows.push_back(heightValueRow(text("frikText.body.value.bodyOffset"), _bodyOffsetUp));
            rows.push_back(heightValueRow(text("frikText.body.value.legSlack"), _legSlackAdjustOffset));
        });

        updateHeightValuesPanelVisibility();

        // the target buttons and the values panel share the row, the three non-height buttons or the panel showing
        const auto row2WithValuesContainer = std::make_shared<UIContainer>("Row2WithValues", UIContainerLayout::HorizontalCenter, 0.3f);
        row2WithValuesContainer->addElement(_row2Container);
        row2WithValuesContainer->addElement(_heightValuesPanel);

        _saveBtn = std::make_shared<UIButtonPanel>("Save");
        _saveBtn->setImage("f4cf\\vrui\\save.DDS");
        _saveBtn->setBottomText(text("frikText.common.save"));
        _saveBtn->setOnPressHandler([this](UIButtonPanel*) {
            saveConfig();
        });

        _resetBtn = std::make_shared<UIButtonPanel>("Reset");
        _resetBtn->setImage("f4cf\\vrui\\reset.DDS");
        _resetBtn->setBottomText(text("frikText.common.reset"));
        _resetBtn->setOnPressHandler([this](UIButtonPanel*) {
            resetConfig();
        });

        const auto backBtn = std::make_shared<UIButtonPanel>("Back");
        backBtn->setImage("f4cf\\vrui\\exit.DDS");
        backBtn->setBottomText(text("frikText.common.back"));
        backBtn->setOnPressHandler([this](UIButtonPanel*) {
            closeConfig();
        });

        // opened from Mods Config FO4 VR, the menu's Save keeps the adjustment, which is handed to it as it changes
        const auto row3Container = std::make_shared<UIContainer>("Row3", UIContainerLayout::HorizontalCenter, 0.3f);
        if (!g_config.isEditingForModsConfig()) {
            row3Container->addElement(_saveBtn);
        }
        row3Container->addElement(_resetBtn);
        row3Container->addElement(backBtn);

        // One footer whose rows follow the current target. Its rows are only asked for while the UI is
        // attached, and the UI is detached before this sub-config goes.
        const auto footer = std::make_shared<UITextPanel>("Footer");
        footer->setStyle(F4CF_PANEL_STYLE);
        footer->setTextHeight(CONFIG_FOOTER_TEXT_HEIGHT);
        footer->setContent([this](std::vector<TextRow>& rows) {
            appendFooterRows(rows);
        });

        // the selfie toggle works on every target, so it has its own box beside the footer
        const auto row4Container = std::make_shared<UIContainer>("Row4", UIContainerLayout::HorizontalCenter, 0.3f);
        row4Container->addElement(footer);
        row4Container->addElement(createToggleSelfieMsg(footer));

        const auto header = std::make_shared<UITextPanel>("Title");
        header->setStyle(UIPanelStyle{ .color = F4CF_PANEL_STYLE.color });
        header->setTextHeight(0.5f);
        header->setContent([](std::vector<TextRow>& rows) {
            rows.emplace_back(text("frikText.body.title"), std::nullopt, render::TextDecoration::Underline);
        });

        _configUI = std::make_shared<UIContainer>("BodyAdjustConfig", UIContainerLayout::VerticalUp, 0.35f, 1.7f);
        _configUI->addElement(row4Container);
        _configUI->addElement(row3Container);
        _configUI->addElement(row2WithValuesContainer);
        _configUI->addElement(row1Container);
        _configUI->addElement(header);

        vrui::uiManager().attachPresetToPrimaryWandTop(_configUI, { 0, 0, 0 });
    }

    /**
     * Toggle seated play.
     */
    void BodyAdjustmentSubConfigMode::togglePlayingSeated(const bool seated)
    {
        g_config.saveIsPlayingSeated(seated);
        clearConfigTarget();
    }

    /**
     * Toggle head hiding on\off.
     * Show notification regarding not hiding in selfie mode for player not to be confused.
     */
    void BodyAdjustmentSubConfigMode::toggleHideHeadEquipment(const bool hide)
    {
        g_config.saveHideHeadEquipment(hide);
        clearConfigTarget();
        if (hide) {
            std::string msg = text("frikText.notify.body.headGearHidden");
            if (g_config.selfieIgnoreHideFlags) {
                msg += "\n" + text("frikText.notify.body.headGearInSelfie");
            }
            game::showNotification(msg);
        }
    }

    /**
     * On close of the body adjustment UI notify the parent config, which drops this sub-config.
     * The actual cleanup happens in the destructor, which drops what was not kept.
     */
    void BodyAdjustmentSubConfigMode::closeConfig()
    {
        _onClose();
    }

    /**
     * Delegate adjustment to the right target.
     * Read the thumbstick value and change the taget values accordingly.
     */
    void BodyAdjustmentSubConfigMode::handleAdjustment() const
    {
        switch (_configTarget) {
        case BodyAdjustmentConfigTarget::BodyHeight:
            handleHeightAdjustment();
            break;
        case BodyAdjustmentConfigTarget::BodyForwardOffset:
            handleForwardAdjustment();
            break;
        case BodyAdjustmentConfigTarget::BodyArmsLength:
            handleArmsLengthAdjustment();
            break;
        case BodyAdjustmentConfigTarget::VRScale:
            handleVRScaleAdjustment();
            break;
        case BodyAdjustmentConfigTarget::None:
            break;
        }
    }

    /**
     * The footer's rows for the current target: what the adjustment is for and the sticks that drive it
     * (see the handle*Adjustment functions).
     */
    void BodyAdjustmentSubConfigMode::appendFooterRows(std::vector<TextRow>& rows) const
    {
        // every adjustment reads only the sticks' up / down
        const auto stick = [](const input::Hand hand) {
            return input::InputBinding{ .hand = hand, .type = input::ActivationType::AxisDirection, .axis = input::Axis::Thumbstick, .direction = input::Direction::UpDown };
        };

        switch (_configTarget) {
        case BodyAdjustmentConfigTarget::None:
            rows.emplace_back(text("frikText.body.footer.none1"));
            rows.emplace_back(text("frikText.body.footer.none2"));
            rows.emplace_back(text("frikText.body.footer.none3"));
            if (g_config.isEditingForModsConfig()) {
                rows.emplace_back(text("frikText.footer.modsConfigSave"));
            }
            break;
        case BodyAdjustmentConfigTarget::BodyHeight:
            rows.push_back({ .spans = { { .text = text("frikText.body.footer.hmdUpDown") + "  " } } });
            appendBindingPrompt(rows.back().spans, stick(input::Hand::Primary), CONFIG_FOOTER_PROMPT_STYLE);
            rows.back().spans.push_back({ .text = "  " + text("frikText.body.footer.bodyUpDown") + "  " });
            appendBindingPrompt(rows.back().spans, stick(input::Hand::Offhand), CONFIG_FOOTER_PROMPT_STYLE);
            rows.emplace_back(text("frikText.body.footer.height1"));
            rows.emplace_back(text("frikText.body.footer.height2"));
            break;
        case BodyAdjustmentConfigTarget::BodyForwardOffset:
            rows.push_back({ .spans = { { .text = text("frikText.body.footer.forward") + "  " } } });
            appendBindingPrompt(rows.back().spans, stick(input::Hand::Primary), CONFIG_FOOTER_PROMPT_STYLE);
            rows.emplace_back(text("frikText.body.footer.forward1"));
            rows.emplace_back(text("frikText.body.footer.forward2"));
            break;
        case BodyAdjustmentConfigTarget::BodyArmsLength:
            rows.push_back({ .spans = { { .text = text("frikText.body.footer.armsLength") + "  " } } });
            appendBindingPrompt(rows.back().spans, stick(input::Hand::Primary), CONFIG_FOOTER_PROMPT_STYLE);
            break;
        case BodyAdjustmentConfigTarget::VRScale:
            rows.push_back({ .spans = { { .text = text("frikText.body.footer.vrScale") + "  " } } });
            appendBindingPrompt(rows.back().spans, stick(input::Hand::Primary), CONFIG_FOOTER_PROMPT_STYLE);
            rows.emplace_back(text("frikText.body.footer.vrScale1"));
            rows.emplace_back(text("frikText.body.footer.vrScale2"));
            break;
        }
    }

    void BodyAdjustmentSubConfigMode::handleHeightAdjustment()
    {
        const auto primAxisY = input::controllers().getThumbstickValue(input::Hand::Primary).y;
        g_config.setPlayerHMDOffsetUp(g_config.getPlayerHMDOffsetUp() + correctAdjustmentValue(primAxisY, 4));
        g_config.setPlayerBodyOffsetUp(g_config.getPlayerBodyOffsetUp() + 0.2f * correctAdjustmentValue(primAxisY, 4));

        const auto offAxisY = input::controllers().getThumbstickValue(input::Hand::Offhand).y;
        g_config.setPlayerBodyOffsetUp(g_config.getPlayerBodyOffsetUp() - correctAdjustmentValue(offAxisY, 4));
        g_config.setPlayerLegSlackAdjustOffset(g_config.getPlayerLegSlackAdjustOffset() + 3 * correctAdjustmentValue(offAxisY, 4));

        if (_skeletonLegSlack > g_config.skeletonLegSlackTarget + 0.1f || _skeletonLegSlack < g_config.skeletonLegSlackTarget - 0.1f) {
            logger::debug("Update player leg slack adjust offset due to skeleton leg slack value out of optimal: {}, adjust: {}",
                _skeletonLegSlack,
                g_config.getPlayerLegSlackAdjustOffset());
            g_config.setPlayerLegSlackAdjustOffset(g_config.getPlayerLegSlackAdjustOffset() + (_skeletonLegSlack > g_config.skeletonLegSlackTarget + 0.1f ? -0.1f : 0.1f));
        }
    }

    void BodyAdjustmentSubConfigMode::handleForwardAdjustment()
    {
        const auto axisY = input::controllers().getThumbstickValue(input::Hand::Primary).y;
        g_config.setPlayerBodyOffsetForward(g_config.getPlayerBodyOffsetForward() + correctAdjustmentValue(axisY, 4));
    }

    void BodyAdjustmentSubConfigMode::handleArmsLengthAdjustment()
    {
        const auto axisY = input::controllers().getThumbstickValue(input::Hand::Primary).y;
        g_config.armLength += correctAdjustmentValue(axisY, 5);
    }

    void BodyAdjustmentSubConfigMode::handleVRScaleAdjustment()
    {
        const auto axisY = input::controllers().getThumbstickValue(input::Hand::Primary).y;
        g_config.fVrScale += correctAdjustmentValue(axisY, 5);
        updateVRScaleGameConfig();
    }

    void BodyAdjustmentSubConfigMode::saveConfig()
    {
        game::showNotification(text("frikText.notify.body.saved"));
        g_config.saveBodyAdjustment();
        clearConfigTarget();
    }

    /**
     * Reset the current config adjusting value to the default in the embedded config.
     * Use a small hack to load ONLY the embedded config into a temp config object.
     * The value is only applied live, keep the target selected so Save stays enabled to persist it.
     */
    void BodyAdjustmentSubConfigMode::resetConfig()
    {
        Config defaultConfig;
        defaultConfig.loadEmbeddedDefaultOnly();
        defaultConfig.isPlayingSeated = g_config.isPlayingSeated;

        switch (_configTarget) {
        case BodyAdjustmentConfigTarget::BodyHeight:
            game::showNotification(text("frikText.notify.body.reset.height"));
            g_config.setPlayerHMDOffsetUp(defaultConfig.getPlayerHMDOffsetUp());
            g_config.setPlayerLegSlackAdjustOffset(defaultConfig.getPlayerLegSlackAdjustOffset());
            g_config.setPlayerBodyOffsetUp(defaultConfig.getPlayerBodyOffsetUp());
            break;
        case BodyAdjustmentConfigTarget::BodyForwardOffset:
            game::showNotification(text("frikText.notify.body.reset.forward"));
            g_config.setPlayerBodyOffsetForward(defaultConfig.getPlayerBodyOffsetForward());
            break;
        case BodyAdjustmentConfigTarget::BodyArmsLength:
            game::showNotification(text("frikText.notify.body.reset.armsLength"));
            g_config.armLength = defaultConfig.armLength;
            break;
        case BodyAdjustmentConfigTarget::VRScale:
            game::showNotification(text("frikText.notify.body.reset.vrScale"));
            g_config.fVrScale = defaultConfig.fVrScale;
            updateVRScaleGameConfig();
            break;
        case BodyAdjustmentConfigTarget::None:
            game::showNotification(text("frikText.notify.body.reset.none"));
            break;
        }
    }

    void BodyAdjustmentSubConfigMode::clearConfigTarget()
    {
        _configTarget = BodyAdjustmentConfigTarget::None;
        _row2Container->clearToggleState();
    }
}

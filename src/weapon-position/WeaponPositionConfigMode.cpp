#include "WeaponPositionConfigMode.h"

#include "Config.h"
#include "FRIK.h"
#include "config-mode/ConfigUIStyle.h"
#include "core/common/MatrixUtils.h"
#include "core/common/Texts.h"
#include "skeleton/Skeleton.h"
#include "utils.h"
#include "vr/game/VRPlayerNodes.h"
#include "vr/input/VRControllersHaptic.h"
#include "vr/input/VRControllersManager.h"
#include "vr/vrui/BindingPrompt.h"
#include "vr/vrui/UIContainer.h"
#include "vr/vrui/UIManager.h"
#include "vr/vrui/UIToggleGroupContainer.h"

using namespace vrui;
using namespace common;

namespace
{
    /**
     * A reposition-target toggle: the label's two lines around the target's icon under Textures\FRIK\vrui\weapon\.
     */
    std::shared_ptr<UIToggleButtonPanel> createModeButton(const std::string& name, std::string topText, const std::string_view icon, std::string bottomText)
    {
        const auto button = std::make_shared<UIToggleButtonPanel>(name);
        button->setTopText(std::move(topText));
        button->setImage(std::format("vrui\\weapon\\{}.dds", icon));
        button->setBottomText(std::move(bottomText));
        return button;
    }

    /**
     * A box telling the player what to do before there is anything to adjust, in the place of the buttons that need it.
     * A button with no press handler, so it is as high as the buttons beside it, its lines centred in that height,
     * and as wide as its text; without a handler the finger neither points at it nor pushes it.
     */
    std::shared_ptr<UIButtonPanel> createMessageBox(const std::string& name, std::string topText, std::string middleText, std::string bottomText)
    {
        const auto box = std::make_shared<UIButtonPanel>(name);
        box->setFitWidth(true);
        box->setTopText(std::move(topText));
        box->setMiddleText(std::move(middleText));
        box->setBottomText(std::move(bottomText));
        return box;
    }

    std::shared_ptr<UITextPanel> createFooter(const std::string& name, TextRowsCallback content)
    {
        const auto footer = std::make_shared<UITextPanel>(name);
        footer->setStyle(F4CF_PANEL_STYLE);
        footer->setTextHeight(frik::CONFIG_FOOTER_TEXT_HEIGHT);
        footer->setContent(std::move(content));
        return footer;
    }

    /**
     * The prompt of a stick moved every way, as every reposition reads both of its axes.
     */
    input::InputBinding stick(const input::Hand hand)
    {
        return input::InputBinding{ .hand = hand, .type = input::ActivationType::AxisDirection, .axis = input::Axis::Thumbstick, .direction = input::Direction::Any };
    }

    /**
     * The footer row of the sticks that move the target: the primary one, and the offhand one too when it moves
     * the target as well.
     */
    void appendAdjustRow(std::vector<TextRow>& rows, const bool bothSticks)
    {
        rows.push_back({ .spans = { { .text = common::text("frikText.footer.adjust") + "  " } } });
        appendBindingPrompt(rows.back().spans, stick(input::Hand::Primary), frik::CONFIG_FOOTER_PROMPT_STYLE);
        if (bothSticks) {
            rows.back().spans.push_back({ .text = " / " });
            appendBindingPrompt(rows.back().spans, stick(input::Hand::Offhand), frik::CONFIG_FOOTER_PROMPT_STYLE);
        }
    }

    /**
     * The footer row of the offhand buttons that turn the sticks to rotating the target, and to scaling it when
     * the target scales.
     */
    void appendRotationRow(std::vector<TextRow>& rows, const bool withScale)
    {
        rows.push_back({ .spans = { { .text = common::text("frikText.footer.rotation") + " " } } });
        appendBindingPrompt(rows.back().spans,
            { .hand = input::Hand::Offhand, .type = input::ActivationType::HoldDown, .button = vr::k_EButton_Grip },
            frik::CONFIG_FOOTER_PROMPT_STYLE);
        if (withScale) {
            rows.back().spans.push_back({ .text = "  " + common::text("frikText.footer.scale") + " " });
            appendBindingPrompt(rows.back().spans,
                { .hand = input::Hand::Offhand, .type = input::ActivationType::HoldDown, .button = vr::k_EButton_A },
                frik::CONFIG_FOOTER_PROMPT_STYLE);
        }
    }
}

namespace frik
{
    /**
     * On release, we need to remove the UI from global manager.
     */
    WeaponPositionConfigMode::~WeaponPositionConfigMode()
    {
        if (_configUI) {
            // remove the UI
            vrui::uiManager().detachElement(_configUI, true);
        }
    }

    bool WeaponPositionConfigMode::isInThrowableWeaponRepositionMode() const
    {
        return _repositionTarget == RepositionTarget::Throwable;
    }

    /**
     * Get default melee weapon adjustment to match how a human holds it as game default is straight forward.
     */
    RE::NiTransform WeaponPositionConfigMode::getMeleeWeaponDefaultAdjustment(const RE::NiTransform& originalTransform)
    {
        RE::NiMatrix3 rot;
        RE::NiTransform transform;
        transform.scale = originalTransform.scale;
        if (RE::VRSettings::IsLeftHandedMode()) {
            transform.translate = RE::NiPoint3(5.5f, -2.2f, 1);
            rot = MatrixUtils::getMatrixFromEulerAngles(MatrixUtils::degreesToRads(95), MatrixUtils::degreesToRads(60), 0);
        } else {
            transform.translate = RE::NiPoint3(4.5f, -2.2f, -1);
            rot = MatrixUtils::getMatrixFromEulerAngles(MatrixUtils::degreesToRads(85), MatrixUtils::degreesToRads(-65), 0);
        }
        transform.rotate = originalTransform.rotate * rot;
        return transform;
    }

    /**
     * Get default melee weapon adjustment to match how a human holds it as game default is straight forward.
     */
    RE::NiTransform WeaponPositionConfigMode::getThrowableWeaponDefaultAdjustment(const RE::NiTransform& originalTransform, const bool inPA)
    {
        RE::NiTransform transform;
        transform.scale = originalTransform.scale;
        transform.rotate = originalTransform.rotate;
        transform.translate = RE::VRSettings::IsLeftHandedMode() ? (inPA ? RE::NiPoint3(-2.5f, 7.5f, -1) : RE::NiPoint3(-3, 4, 0))
                              : inPA                             ? RE::NiPoint3(-0.5f, 6, 2)
                                                                 : RE::NiPoint3(-2, 3, 1);
        return transform;
    }

    /**
     * Get default back of the hand UI (HP,Ammo,etc.) default adjustment for empty hand and use as base to adjust for weapon.
     */
    RE::NiTransform WeaponPositionConfigMode::getBackOfHandUIDefaultAdjustment(const RE::NiTransform& originalTransform, const bool inPA)
    {
        RE::NiTransform transform;
        transform.scale = originalTransform.scale;
        if (RE::VRSettings::IsLeftHandedMode()) {
            transform.rotate = MatrixUtils::getMatrixFromEulerAngles(MatrixUtils::degreesToRads(180), 0, MatrixUtils::degreesToRads(180));
            transform.translate = inPA ? RE::NiPoint3(5, 6.5f, -11) : RE::NiPoint3(6.2f, 4.8f, -12.2f);
        } else {
            transform.rotate = MatrixUtils::getIdentityMatrix();
            transform.translate = inPA ? RE::NiPoint3(-5.8f, 5.8f, 1.8f) : RE::NiPoint3(-6.2f, 3.6f, 0.8f);
        }
        return transform;
    }

    /**
     * Handle configuration UI interaction.
     */
    void WeaponPositionConfigMode::onFrameUpdate(RE::NiNode* weapon)
    {
        if (g_frik.isMainConfigurationModeActive() || g_frik.isPipboyConfigurationModeActive()) {
            // don't show this config UI if main config UI is shown
            _configUI->setVisibility(false);
            return;
        }
        _configUI->setVisibility(true);

        const auto throwable = game::getThrowableWeaponNode();
        if (throwable) {
            _repositionTarget = RepositionTarget::Throwable;
            _throwableUIButton->setToggleState(true);
        }

        const bool weaponEquipped = weapon != nullptr;
        showHideUIElements(weaponEquipped, throwable != nullptr);

        if (!weaponEquipped && _repositionTarget != RepositionTarget::Throwable && _repositionTarget != RepositionTarget::BackOfHandUI) {
            // only back of hand UI can be repositioned without weapon equipped
            return;
        }

        // reposition
        handleReposition(weapon, throwable);

        // save
        if (input::controllers().isLongPressed(input::Hand::Primary, vr::EVRButtonId::k_EButton_A)) {
            input::haptics().trigger(input::Hand::Primary, input::HapticPattern::Success);
            saveConfig();
        }
    }

    /**
     * Show hide the different config UI elements based on the current state of equipped weapon, throwable, and reposition target.
     * Complex number of states to help guide the player through the configuration process.
     */
    void WeaponPositionConfigMode::showHideUIElements(const bool weaponEquipped, const bool throwableEquipped) const
    {
        // Show/Hide UI that should be visible only when weapon is equipped
        _weaponModeButton->setVisibility(weaponEquipped && !throwableEquipped);
        _primaryHandModeButton->setVisibility(weaponEquipped && !throwableEquipped);
        _offhandModeButton->setVisibility(weaponEquipped && !throwableEquipped);
        if (_betterScopesModeButton) {
            _betterScopesModeButton->setVisibility(weaponEquipped && !throwableEquipped);
        }
        _emptyHandsMessageBox->setVisibility(!weaponEquipped && !throwableEquipped);

        const bool showAnything = weaponEquipped || _repositionTarget == RepositionTarget::Throwable || _repositionTarget == RepositionTarget::BackOfHandUI;
        const bool showSaveReset = showAnything && (_repositionTarget != RepositionTarget::Throwable || throwableEquipped);
        _saveButton->setVisibility(showSaveReset);
        _resetButton->setVisibility(showSaveReset);
        _throwableNotEquippedMessageBox->setVisibility(!showSaveReset && _repositionTarget == RepositionTarget::Throwable);

        // show the right footer
        const bool complexAdjust = _repositionTarget == RepositionTarget::Weapon || _repositionTarget == RepositionTarget::BackOfHandUI;
        _complexAdjustFooter->setVisibility(showSaveReset && complexAdjust);
        _throwableAdjustFooter->setVisibility(showSaveReset && throwableEquipped);
        _simpleAdjustFooter->setVisibility(showSaveReset && !complexAdjust && !throwableEquipped);
    }

    /**
     * Handle reposition by user input of the target config.
     */
    void WeaponPositionConfigMode::handleReposition(RE::NiNode* weapon, RE::NiNode* throwable) const
    {
        switch (_repositionTarget) {
        case RepositionTarget::Weapon:
            handleWeaponReposition(weapon);
            break;
        case RepositionTarget::PrimaryHand:
            handlePrimaryHandReposition();
            break;
        case RepositionTarget::Offhand:
            handleOffhandReposition();
            break;
        case RepositionTarget::Throwable:
            handleThrowableReposition(throwable);
            break;
        case RepositionTarget::BackOfHandUI:
            handleBackOfHandUIReposition();
            break;
        case RepositionTarget::BetterScopes:
            handleBetterScopesReposition();
            break;
        }
    }

    /**
     * In weapon reposition mode...
     * NOTE: because of minor tweaks on what axis are used for repositioning it doesn't make sense to create common code for it.
     */
    void WeaponPositionConfigMode::handleWeaponReposition(RE::NiNode* weapon) const
    {
        const auto [primAxisX, primAxisY] = input::controllers().getThumbstickValue(input::Hand::Primary);
        const auto [secAxisX, secAxisY] = input::controllers().getThumbstickValue(input::Hand::Offhand);
        if (primAxisX == 0.f && primAxisY == 0.f && secAxisX == 0.f && secAxisY == 0.f) {
            return;
        }

        auto& transform = _adjuster->_weaponOffsetTransform;
        const float leftHandedMult = RE::VRSettings::IsLeftHandedMode() ? -1.f : 1.f;

        // Update the weapon transform by player thumbstick and buttons input.
        // Depending on buttons pressed can horizontal/vertical position or rotation.

        if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_A)) {
            // adjust the scale of the weapon
            transform.scale = std::fmax(0.1f, transform.scale + correctAdjustmentValue(primAxisY, 100));
        } else if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_Grip)) {
            // pitch and yaw rotation by primary stick, roll rotation by secondary stick
            const auto rot = MatrixUtils::getMatrixFromEulerAngles(-MatrixUtils::degreesToRads(correctAdjustmentValue(primAxisY, 5)),
                -MatrixUtils::degreesToRads(correctAdjustmentValue(secAxisX, 3)),
                MatrixUtils::degreesToRads(correctAdjustmentValue(primAxisX, 5)));
            transform.rotate = rot * transform.rotate;
        } else {
            // adjust horizontal (y - right/left, x - forward/backward) by primary stick
            transform.translate.y += correctAdjustmentValue(leftHandedMult * primAxisX, 12);
            transform.translate.x += correctAdjustmentValue(primAxisY, 12);
            // adjust vertical (z - up/down) by secondary stick
            transform.translate.z -= correctAdjustmentValue(leftHandedMult * secAxisY, 12);
        }

        // update the weapon with the offset change
        weapon->local = _adjuster->_weaponOffsetTransform;
    }

    /**
     * In primary hand reposition mode...
     */
    void WeaponPositionConfigMode::handlePrimaryHandReposition() const
    {
        // Update the offset position by player thumbstick.
        const auto [axisX, axisY] = input::controllers().getThumbstickValue(input::Hand::Primary);
        if (axisX != 0.f || axisY != 0.f) {
            const auto rot = input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_Grip)
                                 ? MatrixUtils::getMatrixFromEulerAngles(-MatrixUtils::degreesToRads(correctAdjustmentValue(axisY, 2)), 0, 0)
                                 : MatrixUtils::getMatrixFromEulerAngles(0,
                                       -MatrixUtils::degreesToRads(correctAdjustmentValue(axisY, 2)),
                                       -MatrixUtils::degreesToRads(correctAdjustmentValue(axisX, 3)));
            _adjuster->_primaryHandOffsetRot = rot * _adjuster->_primaryHandOffsetRot;
            _adjuster->_hasPrimaryHandOffset = true;
        }
    }

    /**
     * In offhand reposition mode...
     */
    void WeaponPositionConfigMode::handleOffhandReposition() const
    {
        // Update the offset position by player thumbstick.
        const auto [axisX, axisY] = input::controllers().getThumbstickValue(input::Hand::Primary);
        if (axisX != 0.f || axisY != 0.f) {
            const auto rot = MatrixUtils::getMatrixFromEulerAngles(-MatrixUtils::degreesToRads(correctAdjustmentValue(axisY, 5)),
                0,
                MatrixUtils::degreesToRads(correctAdjustmentValue(axisX, 5)));
            _adjuster->_offhandOffsetRot = rot * _adjuster->_offhandOffsetRot;
        }
    }

    /**
     * In throwable reposition mode...
     * NOTE: because of minor tweaks on what axis are used for repositioning it doesn't make sense to create common code for it.
     */
    void WeaponPositionConfigMode::handleThrowableReposition(RE::NiNode* throwable) const
    {
        if (!throwable) {
            return;
        }

        const auto [primAxisX, primAxisY] = input::controllers().getThumbstickValue(input::Hand::Primary);
        const auto [secAxisX, secAxisY] = input::controllers().getThumbstickValue(input::Hand::Offhand);
        if (primAxisX == 0.f && primAxisY == 0.f && secAxisX == 0.f && secAxisY == 0.f) {
            return;
        }

        auto& transform = _adjuster->_throwableWeaponOffsetTransform;
        const float leftHandedMult = RE::VRSettings::IsLeftHandedMode() ? -1.f : 1.f;

        // Update the transform by player thumbstick and buttons input.
        // Depending on buttons pressed can horizontal/vertical position or rotation.
        if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_A)) {
            // adjust the scale of the weapon
            transform.scale = std::fmax(0.1f, transform.scale + correctAdjustmentValue(primAxisY, 100));
        } else if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_Grip)) {
            // pitch and yaw rotation by primary stick, roll rotation by secondary stick
            const auto rot = MatrixUtils::getMatrixFromEulerAngles(MatrixUtils::degreesToRads(correctAdjustmentValue(secAxisY, 6)),
                MatrixUtils::degreesToRads(correctAdjustmentValue(secAxisX, 6)),
                MatrixUtils::degreesToRads(correctAdjustmentValue(primAxisX, 6)));
            transform.rotate = rot * transform.rotate;
        } else {
            // adjust horizontal (x - right/left, z - forward/backward) by primary stick
            transform.translate.z += correctAdjustmentValue(-leftHandedMult * primAxisX, 14) - correctAdjustmentValue(leftHandedMult * secAxisX, 14);
            transform.translate.x += correctAdjustmentValue(-primAxisY, 14);
            // adjust vertical (y - up/down) by secondary stick
            transform.translate.y += correctAdjustmentValue(leftHandedMult * secAxisY, 14);
        }

        throwable->local = transform;
    }

    /**
     * In back of hand UI reposition mode...
     * NOTE: because of minor tweaks on what axis are used for repositioning it doesn't make sense to create common code for it.
     */
    void WeaponPositionConfigMode::handleBackOfHandUIReposition() const
    {
        const auto [primAxisX, primAxisY] = input::controllers().getThumbstickValue(input::Hand::Primary);
        const auto [secAxisX, secAxisY] = input::controllers().getThumbstickValue(input::Hand::Offhand);
        if (primAxisX == 0.f && primAxisY == 0.f && secAxisX == 0.f && secAxisY == 0.f) {
            return;
        }

        auto& transform = _adjuster->_backOfHandUIOffsetTransform;
        const float leftHandedMult = RE::VRSettings::IsLeftHandedMode() ? -1.f : 1.f;

        // Update the transform by player thumbstick and buttons input.
        // Depending on buttons pressed can horizontal/vertical position or rotation.
        if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_A)) {
            // adjust the scale of the weapon
            transform.scale = std::fmax(0.1f, transform.scale + correctAdjustmentValue(primAxisY, 100));
        } else if (input::controllers().isPressHeldDown(input::Hand::Offhand, vr::EVRButtonId::k_EButton_Grip)) {
            // pitch and yaw rotation by primary stick, roll rotation by secondary stick
            const auto rot = MatrixUtils::getMatrixFromEulerAngles(-MatrixUtils::degreesToRads(correctAdjustmentValue(secAxisY, 6)),
                -MatrixUtils::degreesToRads(correctAdjustmentValue(primAxisX, 6)),
                -MatrixUtils::degreesToRads(correctAdjustmentValue(primAxisY, 6)));
            transform.rotate = rot * transform.rotate;
        } else {
            // adjust horizontal (z - right/left, y - forward/backward) by primary stick
            transform.translate.z -= correctAdjustmentValue(leftHandedMult * primAxisX, 14);
            transform.translate.y += correctAdjustmentValue(primAxisY, 14);
            // adjust vertical (x - up/down) by secondary stick
            transform.translate.x += correctAdjustmentValue(leftHandedMult * secAxisY, 14);
        }

        // update the weapon with the offset change
        WeaponPositionAdjuster::getBackOfHandUINode()->local = transform;
    }

    /**
     * Handle configuration for BetterScopesVR mod.
     */
    void WeaponPositionConfigMode::handleBetterScopesReposition()
    {
        const auto [axisX, axisY] = input::controllers().getThumbstickValue(input::Hand::Primary);
        if (axisX != 0.f || axisY != 0.f) {
            // Axis_state y is up and down, which corresponds to reticule z axis
            RE::NiPoint3 msgData(axisX / 10, 0.f, axisY / 10);
            g_frik.dispatchMessageToExternalMod(BETTER_SCOPES_VR_MOD_NAME, 17, &msgData, sizeof(RE::NiPoint3*));
        }
    }

    void WeaponPositionConfigMode::resetConfig() const
    {
        logger::info("Reset Reposition Config for target: {}, Weapon: {}", static_cast<int>(_repositionTarget), _adjuster->_equippedWeapon.weaponNameExtended().c_str());
        switch (_repositionTarget) {
        case RepositionTarget::Weapon:
            resetWeaponConfig();
            break;
        case RepositionTarget::PrimaryHand:
            resetPrimaryHandConfig();
            break;
        case RepositionTarget::Offhand:
            resetOffhandConfig();
            break;
        case RepositionTarget::Throwable:
            resetThrowableConfig();
            break;
        case RepositionTarget::BackOfHandUI:
            resetBackOfHandUIConfig();
            break;
        case RepositionTarget::BetterScopes:
            resetBetterScopesConfig();
            break;
        }
    }

    void WeaponPositionConfigMode::saveConfig() const
    {
        logger::info("Save Reposition Config for target: {}, Weapon: {}", static_cast<int>(_repositionTarget), _adjuster->_equippedWeapon.weaponNameExtended().c_str());
        switch (_repositionTarget) {
        case RepositionTarget::Weapon:
            saveWeaponConfig();
            break;
        case RepositionTarget::PrimaryHand:
            savePrimaryHandConfig();
            break;
        case RepositionTarget::Offhand:
            saveOffhandConfig();
            break;
        case RepositionTarget::Throwable:
            saveThrowableConfig();
            break;
        case RepositionTarget::BackOfHandUI:
            saveBackOfHandUIConfig();
            break;
        case RepositionTarget::BetterScopes:
            saveBetterScopesConfig();
            break;
        }
    }

    void WeaponPositionConfigMode::resetWeaponConfig() const
    {
        game::showNotification(text("frikText.notify.weapon.reset.weapon"));
        _adjuster->_weaponOffsetTransform = game::isMeleeWeaponDrawn() ? getMeleeWeaponDefaultAdjustment(_adjuster->_weaponOriginalTransform) : _adjuster->_weaponOriginalTransform;
        g_config.removeWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(), WeaponOffsetsMode::Weapon, _adjuster->_equippedWeapon.inPowerArmor(), true);
    }

    void WeaponPositionConfigMode::saveWeaponConfig() const
    {
        const bool success = g_config.saveWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(),
            _adjuster->_weaponOffsetTransform,
            WeaponOffsetsMode::Weapon,
            _adjuster->_equippedWeapon.inPowerArmor());
        game::showNotification(text(success ? "frikText.notify.weapon.saved.weapon" : "frikText.notify.weapon.failed.weapon"));
    }

    void WeaponPositionConfigMode::resetPrimaryHandConfig() const
    {
        game::showNotification(text("frikText.notify.weapon.reset.primaryHand"));
        _adjuster->_primaryHandOffsetRot = MatrixUtils::getIdentityMatrix();
        g_config.removeWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(), WeaponOffsetsMode::PrimaryHand, _adjuster->_equippedWeapon.inPowerArmor(), true);
    }

    void WeaponPositionConfigMode::savePrimaryHandConfig() const
    {
        RE::NiTransform transform;
        transform.scale = 1;
        transform.translate = RE::NiPoint3(0, 0, 0);
        transform.rotate = _adjuster->_primaryHandOffsetRot;
        const bool success =
            g_config.saveWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(), transform, WeaponOffsetsMode::PrimaryHand, _adjuster->_equippedWeapon.inPowerArmor());
        game::showNotification(text(success ? "frikText.notify.weapon.saved.primaryHand" : "frikText.notify.weapon.failed.primaryHand"));
    }

    void WeaponPositionConfigMode::resetOffhandConfig() const
    {
        game::showNotification(text("frikText.notify.weapon.reset.offhand"));
        _adjuster->_offhandOffsetRot = MatrixUtils::getIdentityMatrix();
        g_config.removeWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(), WeaponOffsetsMode::OffHand, _adjuster->_equippedWeapon.inPowerArmor(), true);
    }

    void WeaponPositionConfigMode::saveOffhandConfig() const
    {
        RE::NiTransform transform;
        transform.scale = 1;
        transform.translate = RE::NiPoint3(0, 0, 0);
        transform.rotate = _adjuster->_offhandOffsetRot;
        const bool success =
            g_config.saveWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(), transform, WeaponOffsetsMode::OffHand, _adjuster->_equippedWeapon.inPowerArmor());
        game::showNotification(text(success ? "frikText.notify.weapon.saved.offhand" : "frikText.notify.weapon.failed.offhand"));
    }

    void WeaponPositionConfigMode::resetThrowableConfig() const
    {
        game::showNotification(text("frikText.notify.weapon.reset.throwable"));
        _adjuster->_throwableWeaponOffsetTransform = _adjuster->_throwableWeaponOriginalTransform;
        g_config.removeWeaponOffsets(_adjuster->_equippedWeapon.throwableName(), WeaponOffsetsMode::Throwable, _adjuster->_equippedWeapon.inPowerArmor(), true);
    }

    void WeaponPositionConfigMode::saveThrowableConfig() const
    {
        const bool success = g_config.saveWeaponOffsets(_adjuster->_equippedWeapon.throwableName(),
            _adjuster->_throwableWeaponOffsetTransform,
            WeaponOffsetsMode::Throwable,
            _adjuster->_equippedWeapon.inPowerArmor());
        game::showNotification(text(success ? "frikText.notify.weapon.saved.throwable" : "frikText.notify.weapon.failed.throwable"));
    }

    void WeaponPositionConfigMode::resetBackOfHandUIConfig() const
    {
        game::showNotification(text("frikText.notify.weapon.reset.backOfHand"));
        _adjuster->_backOfHandUIOffsetTransform = getBackOfHandUIDefaultAdjustment(_adjuster->_backOfHandUIOffsetTransform, _adjuster->_equippedWeapon.inPowerArmor());
        WeaponPositionAdjuster::getBackOfHandUINode()->local = _adjuster->_backOfHandUIOffsetTransform;
        g_config.removeWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(), WeaponOffsetsMode::BackOfHandUI, _adjuster->_equippedWeapon.inPowerArmor(), true);
    }

    void WeaponPositionConfigMode::saveBackOfHandUIConfig() const
    {
        game::showNotification(text("frikText.notify.weapon.saving.backOfHand"));
        g_config.saveWeaponOffsets(_adjuster->_equippedWeapon.weaponNameExtended(),
            _adjuster->_backOfHandUIOffsetTransform,
            WeaponOffsetsMode::BackOfHandUI,
            _adjuster->_equippedWeapon.inPowerArmor());
    }

    void WeaponPositionConfigMode::resetBetterScopesConfig()
    {
        game::showNotification(text("frikText.notify.weapon.reset.betterScopes"));
        RE::NiPoint3 msgData(0.f, 0.f, 0.f);
        g_frik.dispatchMessageToExternalMod(BETTER_SCOPES_VR_MOD_NAME, 17, &msgData, sizeof(RE::NiPoint3*));
    }

    void WeaponPositionConfigMode::saveBetterScopesConfig()
    {
        game::showNotification(text("frikText.notify.weapon.saving.betterScopes"));
        RE::NiPoint3 msgData(0.f, 1, 0.f);
        g_frik.dispatchMessageToExternalMod(BETTER_SCOPES_VR_MOD_NAME, 17, &msgData, sizeof(RE::NiPoint3*));
    }

    /**
     * Create the configuration UI
     */
    void WeaponPositionConfigMode::createConfigUI()
    {
        _weaponModeButton = createModeButton("Weapon", text("frikText.weapon.weapon.top"), "weapon", text("frikText.weapon.weapon.bottom"));
        _weaponModeButton->setToggleState(true);
        _weaponModeButton->setOnToggleHandler([this](UIToggleButtonPanel*, bool) {
            _repositionTarget = RepositionTarget::Weapon;
        });

        _primaryHandModeButton = createModeButton("PrimaryHand", text("frikText.weapon.primaryHand.top"), "primary-hand", text("frikText.weapon.primaryHand.bottom"));
        _primaryHandModeButton->setOnToggleHandler([this](UIToggleButtonPanel*, bool) {
            _repositionTarget = RepositionTarget::PrimaryHand;
        });

        _offhandModeButton = createModeButton("Offhand", text("frikText.weapon.offhand.top"), "offhand", text("frikText.weapon.offhand.bottom"));
        _offhandModeButton->setOnToggleHandler([this](UIToggleButtonPanel*, bool) {
            _repositionTarget = RepositionTarget::Offhand;
        });

        _throwableUIButton = createModeButton("Throwable", text("frikText.weapon.throwable.top"), "throwable", text("frikText.weapon.throwable.bottom"));
        _throwableUIButton->setOnToggleHandler([this](UIToggleButtonPanel*, bool) {
            _repositionTarget = RepositionTarget::Throwable;
        });

        const auto backOfHandUIButton = createModeButton("BackOfHandUI", text("frikText.weapon.backOfHand.top"), "back-of-hand-ui", text("frikText.weapon.backOfHand.bottom"));
        backOfHandUIButton->setOnToggleHandler([this](UIToggleButtonPanel*, bool) {
            _repositionTarget = RepositionTarget::BackOfHandUI;
        });

        const auto firstRowContainerInner = std::make_shared<UIToggleGroupContainer>("Row1Inner", UIContainerLayout::HorizontalCenter, 0.3f);
        firstRowContainerInner->addElement(_weaponModeButton);
        firstRowContainerInner->addElement(_primaryHandModeButton);
        firstRowContainerInner->addElement(_offhandModeButton);
        firstRowContainerInner->addElement(_throwableUIButton);
        firstRowContainerInner->addElement(backOfHandUIButton);

        if (g_frik.isBetterScopesVRLoaded()) {
            _betterScopesModeButton = createModeButton("BetterScopes", text("frikText.weapon.betterScopes.top"), "better-scopes-vr", text("frikText.weapon.betterScopes.bottom"));
            _betterScopesModeButton->setOnToggleHandler([this](UIToggleButtonPanel*, bool) {
                _repositionTarget = RepositionTarget::BetterScopes;
            });
            firstRowContainerInner->addElement(_betterScopesModeButton);
        }

        _emptyHandsMessageBox = createMessageBox("EmptyHandsMsg", text("frikText.weapon.emptyHands.top"), "", text("frikText.weapon.emptyHands.bottom"));

        const auto firstRowContainer = std::make_shared<UIContainer>("Row1", UIContainerLayout::HorizontalCenter, 0.3f);
        firstRowContainer->addElement(_emptyHandsMessageBox);
        firstRowContainer->addElement(firstRowContainerInner);

        _saveButton = std::make_shared<UIButtonPanel>("Save");
        _saveButton->setImage("f4cf\\vrui\\save.DDS");
        _saveButton->setBottomText(text("frikText.common.save"));
        _saveButton->setOnPressHandler([this](UIButtonPanel*) {
            saveConfig();
        });

        _resetButton = std::make_shared<UIButtonPanel>("Reset");
        _resetButton->setImage("f4cf\\vrui\\reset.DDS");
        _resetButton->setBottomText(text("frikText.common.reset"));
        _resetButton->setOnPressHandler([this](UIButtonPanel*) {
            resetConfig();
        });

        const auto exitButton = std::make_shared<UIButtonPanel>("Exit");
        exitButton->setImage("f4cf\\vrui\\exit.DDS");
        exitButton->setBottomText(text("frikText.common.exit"));
        exitButton->setOnPressHandler([this](UIButtonPanel*) {
            _adjuster->toggleWeaponRepositionMode();
        });

        _throwableNotEquippedMessageBox = createMessageBox("ThrowableNotEquippedMsg",
            text("frikText.weapon.throwableNotHeld.top"),
            text("frikText.weapon.throwableNotHeld.middle"),
            text("frikText.weapon.throwableNotHeld.bottom"));

        const auto secondRowContainer = std::make_shared<UIContainer>("Row2", UIContainerLayout::HorizontalCenter, 0.3f);
        secondRowContainer->addElement(_saveButton);
        secondRowContainer->addElement(_resetButton);
        secondRowContainer->addElement(_throwableNotEquippedMessageBox);
        secondRowContainer->addElement(exitButton);

        const auto header = std::make_shared<UITextPanel>("Title");
        header->setStyle(UIPanelStyle{ .color = F4CF_PANEL_STYLE.color });
        header->setTextHeight(0.5f);
        header->setContent([](std::vector<TextRow>& rows) {
            rows.emplace_back(text("frikText.weapon.title"), std::nullopt, render::TextDecoration::Underline);
        });

        // the footers name the controls each target's handle*Reposition reads; showHideUIElements shows the one that applies
        _complexAdjustFooter = createFooter("ComplexAdjustFooter", [](std::vector<TextRow>& rows) {
            appendAdjustRow(rows, true);
            appendRotationRow(rows, true);
        });
        _throwableAdjustFooter = createFooter("ThrowableAdjustFooter", [](std::vector<TextRow>& rows) {
            appendAdjustRow(rows, true);
            appendRotationRow(rows, true);
            rows.emplace_back(text("frikText.weapon.footer.cancelThrow"));
        });
        // shared by the hands and BetterScopes; the primary hand's grip also turns the stick to pitching the hand
        _simpleAdjustFooter = createFooter("SimpleAdjustFooter", [this](std::vector<TextRow>& rows) {
            appendAdjustRow(rows, false);
            if (_repositionTarget == RepositionTarget::PrimaryHand) {
                rows.push_back({ .spans = { { .text = text("frikText.footer.pitch") + " " } } });
                appendBindingPrompt(rows.back().spans,
                    { .hand = input::Hand::Offhand, .type = input::ActivationType::HoldDown, .button = vr::k_EButton_Grip },
                    CONFIG_FOOTER_PROMPT_STYLE);
            }
        });
        _simpleAdjustFooter->setVisibility(false);

        const auto mainContainer = std::make_shared<UIContainer>("Main", UIContainerLayout::VerticalCenter, 0.3f);
        mainContainer->addElement(firstRowContainer);
        mainContainer->addElement(secondRowContainer);
        mainContainer->addElement(_complexAdjustFooter);
        mainContainer->addElement(_throwableAdjustFooter);
        mainContainer->addElement(_simpleAdjustFooter);

        _configUI = std::make_shared<UIContainer>("WeaponConfig", UIContainerLayout::VerticalDown, 0.35f, 1.6f);
        _configUI->addElement(header);
        _configUI->addElement(mainContainer);

        // start hidden by default (will be set visible in frame update if it should be)
        _configUI->setVisibility(false);

        vrui::uiManager().attachPresetToPrimaryWandLeft(_configUI, { -16, 4, -5 });
    }
}

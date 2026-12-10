#include "SelfieHandler.h"

#include "FRIK.h"
#include "vr/game/VRPlayerNodes.h"

using namespace common;

namespace frik
{
    void SelfieHandler::onFrameUpdate() const
    {
        basicSelfie();
    }

    /**
     * Projects the 3rd person body out in front of the player by offset amount
     */
    void SelfieHandler::basicSelfie() const
    {
        if (!g_frik.isSelfieModeOn()) {
            return;
        }

        const auto root = game::getRootNode();
        if (!root) {
            return;
        }

        const float z = root->local.translate.z;
        const auto body = root->parent;

        const auto back = MatrixUtils::vec3Norm(RE::NiPoint3(-_forwardDir.x, -_forwardDir.y, 0));
        const auto bodyDir = RE::NiPoint3(0, 1, 0);

        root->local.rotate = MatrixUtils::getMatrixFromRotateVectorVec(back, bodyDir) * body->world.rotate.Transpose();
        root->local.translate = body->world.translate - game::getCameraPosition();
        root->local.translate.y += g_config.selfieOutFrontDistance;
        root->local.translate.z = z;

        RE::NiNodeUtils::UpdateTransformsDown(root, true);
    }

    void SelfieHandler::testSelfie()
    {
        if (!g_frik.isSelfieModeOn()) {
            if (_selfieActive) {
                _selfieActive = false;
                exitSelfieMode();
            }
            return;
        }

        if (!_selfieActive) {
            _selfieActive = true;
            enterSelfieMode();
        }

        const auto root = game::getRootNode();

        const auto back = MatrixUtils::vec3Norm(RE::NiPoint3(-_forwardDir.x, -_forwardDir.y, 0));
        root->local.rotate = MatrixUtils::getMatrixFromRotateVectorVec(back, RE::NiPoint3(0, 1, 0)) * root->parent->world.rotate.Transpose();

        // rotate the skeleton
        // root->local.rotate = root->local.rotate * ModBase::get().getConfig()->debug.flowFlagsAsRotation();

        const auto diff = root->parent->world.translate - _rootWorldPos;
        logger::sampleInfo("Diff: {:.2f}, {:.2f}, {:.2f}", diff.x, diff.y, diff.z);
        root->parent->local.translate -= diff;

        // RE::NiNodeUtils::UpdateWorldDataDown(pWorldNode, true);
        RE::NiNodeUtils::UpdateWorldDataDown(game::getRootNode()->parent, true);
        // game::updateDownFromRoot();
    }

    void SelfieHandler::enterSelfieMode()
    {
        const auto hmdRot = game::getVRPlayerNodes()->hmdNode->local.rotate;
        _forwardDir = RE::NiPoint3(hmdRot.entry[1][0], hmdRot.entry[1][1], 0);

        _rootWorldPos = game::getRootNode()->parent->world.translate;

        const auto player = RE::PlayerCharacter::GetSingleton();
        _playerStartPosition = player->GetPosition();

        const auto back = MatrixUtils::vec3Norm(RE::NiPoint3(-_forwardDir.x, -_forwardDir.y, 0));
        player->SetPosition(_playerStartPosition + back * g_config.selfieOutFrontDistance, true);
    }

    void SelfieHandler::exitSelfieMode() const
    {
        const auto player = RE::PlayerCharacter::GetSingleton();
        player->SetPosition(_playerStartPosition, true);
    }

    void SelfieHandler::experimental()
    {
        // const auto pWorldNode = game::getVRPlayerNodes()->playerWorldNode;
        //
        // const RE::NiNode* body = _root->parent;
        // const auto back = vec3Norm(RE::NiPoint3(-_forwardDir.x, -_forwardDir.y, 0));
        //
        // _root->local.rotate = getMatrixFromRotateVectorVec(back, RE::NiPoint3(0, 1, 0)) * body->world.rotate.Transpose();
        //
        // // pWorldNode->local.translate += back * g_config.selfieOutFrontDistance;
        //
        // pWorldNode->local.translate += RE::NiPoint3(0, 1, 0) * g_config.selfieOutFrontDistance;
        //
        // // getPlayerCamera()->cameraNode->local.translate += RE::NiPoint3(0, 1, 0) * g_config.selfieOutFrontDistance;
        // // RE::NiNodeUtils::UpdateWorldDataDown(getPlayerCamera()->cameraNode, true);
        //
        // const auto playerCamera = RE::PlayerCamera::GetSingleton();
        // const auto cameraNode = playerCamera->cameraRoot.get();
        // cameraNode->local.translate += ModBase::get().getConfig()->debug.flowFlagsAsPoint();
        // cameraNode->world.translate += ModBase::get().getConfig()->debug.flowFlagsAsPoint();
        //
        // auto& playerLocalTransformPos = pWorldNode->local.translate;
        //
        // // RE::NiNodeUtils::UpdateWorldDataUpTo(cameraNode->parent->parent->parent, cameraNode, true);
        //
        // // RE::NiUpdateData* ud = nullptr;
        // // cameraNode->Update(*ud);
        //
        // const auto player = RE::PlayerCharacter::GetSingleton();
        // player->SetPosition(player->GetPosition() + ModBase::get().getConfig()->debug.flowFlagsAsPoint(), true);
        //
        // logger::sampleInfo("Camera: {} ({:.2f},{:.2f}) ({:.2f},{:.2f})", playerCamera->enabled, playerCamera->rotationInput.x, playerCamera->rotationInput.x,
        //     playerCamera->translationInput.x, playerCamera->translationInput.x);
        //
        // if (g_config.checkDebugDumpDataOnceFor("selfie_update")) {
        //     playerCamera->Update();
        // }
        //
        // if (g_config.checkDebugDumpDataOnceFor("selfie_free")) {
        //     playerCamera->ToggleFreeCameraMode(true);
        // }
    }
}

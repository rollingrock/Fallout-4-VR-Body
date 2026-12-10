#include "BoneSpheresHandler.h"

#include <ranges>

#include "FRIK.h"
#include "core/perf/Perf.h"

using namespace common;

namespace frik
{
    namespace
    {
        // about a second at 90 Hz: a rebuild's first frames can come before the new 3D holds the bone
        constexpr std::uint32_t BONE_RESOLVE_FRAMES = 90;
    }

    void BoneSpheresHandler::init()
    {
        if (_instance) {
            throw std::exception("Bone Spheres Handler is already initialized, only single instance can be used!");
        }
        _instance = this;

        const auto vm = RE::GameVM::GetSingleton()->GetVM();
        vm->BindNativeMethod("FRIK:FRIK", "RegisterBoneSphere", registerBoneSphereFunc);
        vm->BindNativeMethod("FRIK:FRIK", "RegisterBoneSphereOffset", registerBoneSphereOffsetFunc);
        vm->BindNativeMethod("FRIK:FRIK", "DestroyBoneSphere", destroyBoneSphereFunc);
        vm->BindNativeMethod("FRIK:FRIK", "RegisterForBoneSphereEvents", registerForBoneSphereEventsFunc);
        vm->BindNativeMethod("FRIK:FRIK", "UnRegisterForBoneSphereEvents", unRegisterForBoneSphereEventsFunc);
        vm->BindNativeMethod("FRIK:FRIK", "toggleDebugBoneSpheres", toggleDebugBoneSpheresFunc);
        vm->BindNativeMethod("FRIK:FRIK", "toggleDebugBoneSpheresAtBone", toggleDebugBoneSpheresAtBoneFunc);
    }

    // ReSharper disable once CppParameterMayBeConst
    std::uint32_t BoneSpheresHandler::registerBoneSphereFunc(std::monostate, const float radius, RE::BSFixedString bone)
    {
        return _instance->registerBoneSphere(radius, bone);
    }

    // ReSharper disable once CppParameterMayBeConst
    // ReSharper disable once CppPassValueParameterByConstReference
    std::uint32_t BoneSpheresHandler::registerBoneSphereOffsetFunc(std::monostate, const float radius, RE::BSFixedString bone, std::vector<float> pos)
    {
        return _instance->registerBoneSphereOffset(radius, bone, pos);
    }

    void BoneSpheresHandler::destroyBoneSphereFunc(std::monostate, const std::uint32_t handle)
    {
        _instance->destroyBoneSphere(handle);
    }

    void BoneSpheresHandler::registerForBoneSphereEventsFunc(std::monostate, RE::BSTSmartPointer<RE::BSScript::Object> scriptObj)
    {
        _instance->registerForBoneSphereEvents(scriptObj.get());
    }

    void BoneSpheresHandler::unRegisterForBoneSphereEventsFunc(std::monostate, RE::BSTSmartPointer<RE::BSScript::Object> scriptObj)
    {
        _instance->unRegisterForBoneSphereEvents(scriptObj.get());
    }

    void BoneSpheresHandler::toggleDebugBoneSpheresFunc(std::monostate, const bool turnOn)
    {
        _instance->toggleDebugBoneSpheres(turnOn);
    }

    void BoneSpheresHandler::toggleDebugBoneSpheresAtBoneFunc(std::monostate, const std::uint32_t handle, const bool turnOn)
    {
        _instance->toggleDebugBoneSpheresAtBone(handle, turnOn);
    }

    void BoneSpheresHandler::onFrameUpdate()
    {
        F4CF_PERF_FUNCTION();
        detectBoneSphere();
        handleDebugBoneSpheres();
    }

    void BoneSpheresHandler::onSkeletonReleased()
    {
        // the nodes belong to the tree being released; the debug spheres go with it, so only the pointers are dropped here.
        // HAZARD, inherited rather than introduced: releaseSkeleton can run off the game thread (docs/features-backlog.md,
        // found by the perf work's Tracy captures), so this clear races the game thread's own liveBone() re-resolution. It
        // is no worse than everything else releaseSkeleton already touches, and it is fixed for all of them by deferring the
        // release to the next game-thread frame. Until then: a torn read here costs one frame of a stale or null bone, not
        // a use-after-free, because the pointer is only ever read through liveBone and re-resolved by name.
        // For the same reason this does NOT send BoneSphereEvent::Exit for a sticky sphere, although a script that got
        // Enter then never hears Exit: dispatching a Papyrus event off the game thread is worse than the asymmetry.
        for (const auto& sphere : _boneSphereRegisteredObjects | std::views::values) {
            sphere->bone = nullptr;
            sphere->debugSphere = nullptr;
            sphere->stickyRight = false;
            sphere->stickyLeft = false;
        }
    }

    RE::NiNode* BoneSpheresHandler::findBoneNode(const char* name, const bool inPlayerTree)
    {
        if (inPlayerTree) {
            // the skeleton FRIK just built first: while power armor is swapped the player's 3D can still hold the outgoing tree
            if (const auto bone = RE::NiNodeUtils::FindNode(game::getRootNode(), name)) {
                return bone;
            }
            return RE::NiNodeUtils::FindNode(game::getWorldRootNode(), name);
        }
        auto n = game::getWorldRootNode();
        if (!n) {
            return nullptr;
        }
        if (const auto bone = RE::NiNodeUtils::FindNode(n, name)) {
            return bone;
        }
        while (n->parent) {
            n = n->parent;
        }
        return RE::NiNodeUtils::FindNode(n, name); // ObjectLODRoot
    }

    RE::NiNode* BoneSpheresHandler::liveBone(BoneSphere& sphere)
    {
        if (!sphere.bone && !sphere.boneName.empty()) {
            const auto generation = g_frik.getSkeletonGeneration();
            if (sphere.resolveGeneration != generation) {
                sphere.resolveGeneration = generation;
                sphere.resolveFramesLeft = BONE_RESOLVE_FRAMES;
            }
            if (sphere.resolveFramesLeft > 0) {
                F4CF_PERF_SCOPE("resolveBoneSphereBone");
                --sphere.resolveFramesLeft;
                sphere.bone = findBoneNode(sphere.boneName.c_str(), sphere.inPlayerTree);
            }
        }
        return sphere.bone;
    }

    std::uint32_t BoneSpheresHandler::registerBoneSphere(const float radius, const RE::BSFixedString& bone)
    {
        if (radius == 0.0) {
            return 0;
        }

        const auto boneNode = RE::NiNodeUtils::FindNode(game::getWorldRootNode(), bone.c_str());
        if (!boneNode) {
            logger::info("RegisterBoneSphere: BONE DOES NOT EXIST!!");
            return 0;
        }

        const auto sphere = new BoneSphere(radius, boneNode, RE::NiPoint3(0, 0, 0));
        const std::uint32_t handle = _nextBoneSphereHandle++;

        _boneSphereRegisteredObjects[handle] = sphere;

        return handle;
    }

    std::uint32_t BoneSpheresHandler::registerBoneSphereOffset(const float radius, const RE::BSFixedString& bone, const std::vector<float>& pos)
    {
        if (radius == 0.0) {
            return 0;
        }

        if (pos.size() != 3) {
            return 0;
        }

        if (!game::getPlayer()->loadedData) {
            logger::info("can't register yet as new game");
            return 0;
        }

        auto n = game::getWorldRootNode();
        auto boneNode = RE::NiNodeUtils::FindNode(n, bone.c_str());
        const bool inPlayerTree = boneNode != nullptr;

        if (!boneNode) {
            while (n->parent) {
                n = n->parent;
            }

            boneNode = RE::NiNodeUtils::FindNode(n, bone.c_str()); // ObjectLODRoot

            if (!boneNode) {
                logger::info("RegisterBoneSphere: BONE DOES NOT EXIST!!");
                return 0;
            }
        }

        const RE::NiPoint3 offsetVec(pos[0], pos[1], pos[2]);

        const auto sphere = new BoneSphere(radius, boneNode, offsetVec);
        sphere->inPlayerTree = inPlayerTree;
        const std::uint32_t handle = _nextBoneSphereHandle++;

        _boneSphereRegisteredObjects[handle] = sphere;

        return handle;
    }

    void BoneSpheresHandler::destroyBoneSphere(const std::uint32_t handle)
    {
        if (_boneSphereRegisteredObjects.contains(handle)) {
            if (const auto sphere = _boneSphereRegisteredObjects[handle]->debugSphere) {
                sphere->flags.flags |= 0x1;
                sphere->local.scale = 0;
                sphere->parent->DetachChild(sphere);
            }

            delete _boneSphereRegisteredObjects[handle];
            _boneSphereRegisteredObjects.erase(handle);
        }
    }

    void BoneSpheresHandler::registerForBoneSphereEvents(const RE::BSScript::Object* scriptObj)
    {
        const auto typeInfo = scriptObj ? scriptObj->GetTypeInfo() : nullptr;
        if (!typeInfo) {
            logger::warn("Failed to register for BoneSphereEvents, no scriptObj");
            return;
        }

        const std::string scriptName = typeInfo->GetName();
        const std::uint64_t scriptHandle = scriptObj->GetHandle();
        logger::debug("Register for BoneSphereEvents by Script:'{}' ({})", scriptName, scriptHandle);
        _boneSphereEventRegs.insert_or_assign(scriptHandle, scriptName);
    }

    void BoneSpheresHandler::unRegisterForBoneSphereEvents(const RE::BSScript::Object* scriptObj)
    {
        const auto typeInfo = scriptObj ? scriptObj->GetTypeInfo() : nullptr;
        if (!typeInfo) {
            logger::warn("Failed to unregister from BoneSphereEvents, no scriptObj");
            return;
        }

        const std::uint64_t scriptHandle = scriptObj->GetHandle();
        logger::debug("UnRegister from BoneSphereEvents by Script:'{}' ({})", typeInfo->GetName(), scriptHandle);
        _boneSphereEventRegs.erase(scriptHandle);
    }

    void BoneSpheresHandler::toggleDebugBoneSpheres(const bool turnOn) const
    {
        for (const auto& val : _boneSphereRegisteredObjects | std::views::values) {
            val->turnOnDebugSpheres = turnOn;
        }
    }

    void BoneSpheresHandler::toggleDebugBoneSpheresAtBone(const std::uint32_t handle, const bool turnOn)
    {
        if (_boneSphereRegisteredObjects.contains(handle)) {
            _boneSphereRegisteredObjects[handle]->turnOnDebugSpheres = turnOn;
        }
    }

    std::vector<BoneSpheresHandler::SphereInfo> BoneSpheresHandler::getSphereInfos() const
    {
        std::vector<SphereInfo> infos;
        for (const auto& [handle, sphere] : _boneSphereRegisteredObjects) {
            infos.push_back({ handle, sphere->boneName, sphere->radius, sphere->bone != nullptr, sphere->turnOnDebugSpheres, sphere->debugSphere != nullptr });
        }
        return infos;
    }

    /**
     * Bone sphere detection
     */
    void BoneSpheresHandler::detectBoneSphere()
    {
        const auto fpSkeleton = game::getFirstPersonSkeleton();
        if (fpSkeleton == nullptr) {
            return;
        }

        // prefer to use fingers but these aren't always rendered.    so default to hand if nothing else

        const RE::NiAVObject* rFinger = RE::NiNodeUtils::FindNode(fpSkeleton, "RArm_Finger22");
        const RE::NiAVObject* lFinger = RE::NiNodeUtils::FindNode(fpSkeleton, "LArm_Finger22");

        if (rFinger == nullptr) {
            rFinger = RE::NiNodeUtils::FindNode(fpSkeleton, "RArm_Hand");
        }

        if (lFinger == nullptr) {
            lFinger = RE::NiNodeUtils::FindNode(fpSkeleton, "LArm_Hand");
        }

        if (lFinger == nullptr || rFinger == nullptr) {
            return;
        }

        for (const auto& element : _boneSphereRegisteredObjects) {
            const auto* bone = liveBone(*element.second);
            if (!bone) {
                continue;
            }
            RE::NiPoint3 offset = bone->world.rotate.Transpose() * (element.second->offset);
            offset = bone->world.translate + offset;

            double dist = MatrixUtils::vec3Len(rFinger->world.translate - offset);

            if (dist <= static_cast<double>(element.second->radius) - 0.1) {
                if (!element.second->stickyRight) {
                    element.second->stickyRight = true;

                    const std::uint32_t handle = element.first;
                    constexpr std::uint32_t device = 1;
                    _curDevice = 1;
                    sendPapyrusEventToRegisteredScripts(BoneSphereEvent::Enter, handle, device);
                }
            } else if (dist >= static_cast<double>(element.second->radius) + 0.1) {
                if (element.second->stickyRight) {
                    element.second->stickyRight = false;

                    const std::uint32_t handle = element.first;
                    _curDevice = 0;
                    sendPapyrusEventToRegisteredScripts(BoneSphereEvent::Exit, handle, 1);
                }
            }

            dist = static_cast<double>(MatrixUtils::vec3Len(lFinger->world.translate - offset));

            if (dist <= static_cast<double>(element.second->radius) - 0.1) {
                if (!element.second->stickyLeft) {
                    element.second->stickyLeft = true;

                    const std::uint32_t handle = element.first;
                    constexpr std::uint32_t device = 2;
                    _curDevice = device;
                    sendPapyrusEventToRegisteredScripts(BoneSphereEvent::Enter, handle, device);
                }
            } else if (dist >= static_cast<double>(element.second->radius) + 0.1) {
                if (element.second->stickyLeft) {
                    element.second->stickyLeft = false;

                    const std::uint32_t handle = element.first;
                    _curDevice = 0;
                    sendPapyrusEventToRegisteredScripts(BoneSphereEvent::Exit, handle, 2);
                }
            }
        }
    }

    /**
     * Send the given bone sphere event to all registered scripts.
     */
    void BoneSpheresHandler::sendPapyrusEventToRegisteredScripts(const BoneSphereEvent event, const std::uint32_t handle, const std::uint32_t device)
    {
        const int evt = static_cast<int>(event);
        for (auto [scriptHandle, scriptName] : _boneSphereEventRegs) {
            logger::debug("Send BoneSphere Event({}) to '{}' ({}): Enter, Handle: {}, Device: {}", evt, scriptName, scriptHandle, handle, device);
            const auto vm = RE::GameVM::GetSingleton()->GetVM();
            if (!vm->DispatchMethodCall(scriptHandle, scriptName.c_str(), BONE_SPHERE_EVEN_NAME, nullptr, evt, handle, device)) {
                logger::error("Failed to send BoneSphere Event to '{}' ({})", scriptName, scriptHandle);
            }
        }
    }

    /**
     * A skeleton release drops the debug sphere pointers. If the bone outlives the release, the node stays attached with no pointer
     * left, so nothing can hide or remove it: toggling the spheres off or destroying one then acts only on the new sphere drawn next
     * to it. Take any debug sphere no registration holds off this bone before attaching a new one.
     */
    void BoneSpheresHandler::detachOrphanDebugSpheres(RE::NiNode* bone) const
    {
        std::vector<RE::NiAVObject*> orphans;
        for (const auto& child : bone->children) {
            if (!child || std::string_view(child->name.c_str()) != DEBUG_SPHERE_NODE_NAME) {
                continue;
            }
            const bool held = std::ranges::any_of(_boneSphereRegisteredObjects | std::views::values, [&](const BoneSphere* s) {
                return s->debugSphere == child.get();
            });
            if (!held) {
                orphans.push_back(child.get());
            }
        }
        for (const auto orphan : orphans) {
            logger::info("Bone sphere: removing an orphaned debug sphere from '{}'", bone->name.c_str());
            bone->DetachChild(orphan);
        }
    }

    void BoneSpheresHandler::handleDebugBoneSpheres()
    {
        for (const auto& val : _boneSphereRegisteredObjects | std::views::values) {
            RE::NiNode* bone = liveBone(*val);
            if (!bone) {
                continue;
            }
            RE::NiNode* sphere = val->debugSphere;

            if (val->turnOnDebugSpheres && !val->debugSphere) {
                detachOrphanDebugSpheres(bone);
                sphere = game::getClonedNiNodeForNifFileSetName("1x1Sphere.nif");
                if (sphere) {
                    sphere->name = RE::BSFixedString(DEBUG_SPHERE_NODE_NAME);

                    bone->AttachChild(sphere, true);
                    sphere->flags.flags &= 0xfffffffffffffffe;
                    sphere->local.scale = val->radius * 2;
                    val->debugSphere = sphere;
                }
            } else if (sphere && !val->turnOnDebugSpheres) {
                sphere->flags.flags |= 0x1;
                sphere->local.scale = 0;
            } else if (sphere && val->turnOnDebugSpheres) {
                sphere->flags.flags &= 0xfffffffffffffffe;
                sphere->local.scale = val->radius * 2;
            }

            if (sphere) {
                RE::NiPoint3 offset;

                offset = bone->world.rotate.Transpose() * (val->offset);
                offset = bone->world.translate + offset;

                // wp = parWp + parWr * lp =>   lp = (wp - parWp) * parWr'
                sphere->local.translate = bone->world.rotate * ((offset - bone->world.translate));
            }
        }
    }
}

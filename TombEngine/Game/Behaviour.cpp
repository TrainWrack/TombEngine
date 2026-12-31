#include "framework.h"
#include "Game/Behaviour.h"

#include "Game/AssetRoles.h"
#include "Game/BehaviourReader.h"
#include "Game/items.h"
#include "Game/Setup.h"
#include "Game/StructuralRoles.h"
#include "Scripting/Internal/TEN/Properties/PropertyHandler.h"
#include "Specific/trutils.h"

using namespace TEN::Scripting::Properties;
using namespace TEN::Utils;

static std::array<GAME_OBJECT_ID, ID_NUMBER_OBJECTS> WadBehaviours;
static std::unordered_map<int, PropertyMap> CatalogueProfiles;

struct RoleBinding
{
    int Hash;
    GAME_OBJECT_ID BehaviourRoles::* Field;
};

static constexpr RoleBinding ROLE_BINDINGS[] =
{
    { GetHash("LocustSlot"), &BehaviourRoles::LocustSlot },
    { GetHash("MeshSwapSlot"), &BehaviourRoles::MeshSwapSlot },
    { GetHash("KeyMeshSwapSlot"), &BehaviourRoles::KeyMeshSwapSlot },
    { GetHash("MedipackMeshSwapSlot"), &BehaviourRoles::MedipackMeshSwapSlot },
    { GetHash("StatueSlot"), &BehaviourRoles::StatueSlot },
    { GetHash("AnimationSourceSlot"), &BehaviourRoles::AnimationSourceSlot },
    { GetHash("TrackMeshSlot"), &BehaviourRoles::TrackMeshSlot },
    { GetHash("RiderAnimationSlot"), &BehaviourRoles::RiderAnimationSlot },
    { GetHash("BackSegmentSlot"), &BehaviourRoles::BackSegmentSlot },
    { GetHash("FrontBonesSlot"), &BehaviourRoles::FrontBonesSlot },
    { GetHash("BackBonesSlot"), &BehaviourRoles::BackBonesSlot },
    { GetHash("BaseSlot"), &BehaviourRoles::BaseSlot },
    { GetHash("TentacleSlot"), &BehaviourRoles::TentacleSlot },
    { GetHash("SkateboardSlot"), &BehaviourRoles::SkateboardSlot },
    { GetHash("HeadSlot"), &BehaviourRoles::HeadSlot },
    { GetHash("ArmedVehicleSlot"), &BehaviourRoles::ArmedVehicleSlot },
    { GetHash("RideableVehicleSlot"), &BehaviourRoles::RideableVehicleSlot },
    { GetHash("AnchorSlot"), &BehaviourRoles::AnchorSlot },
    { GetHash("ChainSlot"), &BehaviourRoles::ChainSlot },
    { GetHash("OriginSlot"), &BehaviourRoles::OriginSlot },
    { GetHash("ImpactPointSlot"), &BehaviourRoles::ImpactPointSlot },
    { GetHash("HorseSlot"), &BehaviourRoles::HorseSlot },
    { GetHash("LizardSlot"), &BehaviourRoles::LizardSlot },
    { GetHash("ArcTargetSlot"), &BehaviourRoles::ArcTargetSlot },
    { GetHash("TorchPropSlot"), &BehaviourRoles::TorchPropSlot },
    { GetHash("RopePropSlot"), &BehaviourRoles::RopePropSlot },
    { GetHash("SeatPropSlot"), &BehaviourRoles::SeatPropSlot },
    { GetHash("KeypadSlot"), &BehaviourRoles::KeypadSlot },
    { GetHash("CageSlot"), &BehaviourRoles::CageSlot },
    { GetHash("PulleySlot"), &BehaviourRoles::PulleySlot },
    { GetHash("ObeliskSlot"), &BehaviourRoles::ObeliskSlot },
    { GetHash("TriggererSlot"), &BehaviourRoles::TriggererSlot },
    { GetHash("TrapSlot"), &BehaviourRoles::TrapSlot },
    { GetHash("CorpseSlot"), &BehaviourRoles::CorpseSlot },
    { GetHash("SentrySlot"), &BehaviourRoles::SentrySlot },
    { GetHash("SmokeEmitterSlot"), &BehaviourRoles::SmokeEmitterSlot },
    { GetHash("RaiseBlockSlot"), &BehaviourRoles::RaiseBlockSlot },
    { GetHash("TrapdoorSlot"), &BehaviourRoles::TrapdoorSlot },
};

GAME_OBJECT_ID GetWadBehaviour(GAME_OBJECT_ID slot)
{
    return slot >= 0 && slot < ID_NUMBER_OBJECTS ? WadBehaviours[slot] : ID_NO_OBJECT;
}

void ClearBehaviours()
{
    CatalogueProfiles.clear();
    for (int i = 0; i < ID_NUMBER_OBJECTS; i++)
        WadBehaviours[i] = (GAME_OBJECT_ID)i;
}

PropertyMap& GetProfile(int scope, int index)
{
    if (scope == 2 && index >= 0 && index < g_Level.NumItems)
        return g_Level.Items[index].Properties;

    if (index >= 0 && index < ID_NUMBER_OBJECTS)
    {
        if (scope == 0)
            return PropertyHandler::GetMoveableProperties((GAME_OBJECT_ID)index);
        if (scope == 1)
            return CatalogueProfiles[index];
    }
    throw std::runtime_error("Invalid compiled property target.");
}

void LoadBehaviours(const char* data, const char* end)
{
    PropertyHandler::Clear();
    BehaviourReader reader(data, end);
    reader.Parse(ID_NUMBER_OBJECTS, g_Level.NumItems, [](int scope, int index, int behaviour) -> PropertyMap&
    {
        if (scope == 0)
            WadBehaviours[index] = (GAME_OBJECT_ID)behaviour;
        if (scope == 2)
            g_Level.Items[index].BehaviourID = (GAME_OBJECT_ID)behaviour;
        return GetProfile(scope, index);
    });

    for (int i = 0; i < g_Level.NumItems; i++)
    {
        auto& item = g_Level.Items[i];
        if (item.BehaviourID == ID_NO_OBJECT)
            item.BehaviourID = GetWadBehaviour(item.ObjectNumber);
    }
}

int ItemInfo::GetStartingHP() const
{
    return PropertyHandler::Get(*this, GetHash("HitPoints"), Objects[GetBehaviour()].HitPoints);
}

int ItemInfo::GetRadius() const
{
    if (GetBehaviour() == ID_HORSEMAN)
        return ItemFlags[1] ? 409 : 170;
    return Objects[GetBehaviour()].radius;
}

static bool ResolveCombat(ItemInfo& item)
{
    constexpr HitEffect EFFECTS[] = { HitEffect::None, HitEffect::Blood, HitEffect::Smoke, HitEffect::Richochet, HitEffect::NonExplosive, HitEffect::Special };
    constexpr DamageMode MODES[] = { DamageMode::None, DamageMode::Any, DamageMode::Explosion };
    int effect = PropertyHandler::Get(item, GetHash("HitEffect"), 0);
    int mode = PropertyHandler::Get(item, GetHash("DamageType"), 0);
    if (effect < 0 || effect > (int)std::size(EFFECTS) || mode < 0 || mode > (int)std::size(MODES))
        return false;

    const auto& definition = Objects[item.GetBehaviour()];
    item.ResolvedHitEffect = effect ? EFFECTS[effect - 1] : definition.hitEffect;
    item.ResolvedDamageMode = mode ? MODES[mode - 1] : definition.damageType;
    return true;
}

static bool ValidateModel(const ItemInfo& item)
{
    if (item.GetBehaviour() == item.ObjectNumber)
        return true;

    const auto& model = Objects[item.ObjectNumber];
    const auto& definition = Objects[item.GetBehaviour()];
    for (int i = model.nmeshes; i < (int)definition.JointFlags.size(); i++)
    {
        if (definition.JointFlags[i])
            return false;
    }
    if (model.nmeshes < 32 && (definition.explodableMeshbits >> model.nmeshes))
        return false;

    const auto& animations = Objects[item.Roles.AnimationSourceSlot].Animations;
    if (definition.intelligent && (model.nmeshes < 1 || animations.empty()))
        return false;

    for (const auto& animation : animations)
    {
        if (animation.Frames.empty())
            return false;
        for (const auto& frame : animation.Frames)
        {
            if ((int)frame.BoneOrientations.size() < model.nmeshes)
                return false;
        }
    }
    return true;
}

bool ResolveBehaviour(ItemInfo& item)
{
    if (!Objects.CheckID(item.ObjectNumber) || !Objects.CheckID(item.GetBehaviour()) || !Objects[item.ObjectNumber].loaded)
        return false;

    for (const auto& binding : ROLE_BINDINGS)
    {
        float id = PropertyHandler::Get(item, binding.Hash, -1.0f);
        if (!(id >= -1.0f && id < ID_NUMBER_OBJECTS && id == std::trunc(id)))
            return false;
        item.Roles.*binding.Field = (GAME_OBJECT_ID)(int)id;
    }
    return ResolveCombat(item) && ResolveAssetRoles(item) && ValidateModel(item) && ResolveStructuralRoles(item);
}

static int InitializationPass(const ItemInfo& item)
{
    if (item.IsBridge())
        return 0;
    if (item.GetBehaviour() == ID_WRECKING_BALL || item.Roles.RopePropSlot != ID_NO_OBJECT)
        return 2;
    return 1;
}

void InitializeLevelItems()
{
    for (int i = 0; i < g_Level.NumItems; i++)
    {
        auto& item = g_Level.Items[i];
        if (!ResolveBehaviour(item))
            throw std::runtime_error(fmt::format("Incompatible configuration: item {}, slot {}, behaviour {}.", i, (int)item.ObjectNumber, (int)item.GetBehaviour()));
    }

    for (int pass = 0; pass < 3; pass++)
    {
        for (int i = 0; i < g_Level.NumItems; i++)
        {
            if (InitializationPass(g_Level.Items[i]) == pass)
                InitializeItem(i);
        }
    }
}

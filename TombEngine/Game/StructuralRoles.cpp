#include "framework.h"
#include "Game/StructuralRoles.h"

#include "Game/control/control.h"
#include "Game/items.h"
#include "Game/Setup.h"
#include "Objects/TR5/Entity/tr5_laser_head.h"
#include "Objects/TR5/Trap/tr5_wreckingball.h"

using namespace TEN::Entities::Creatures::TR5;
using namespace TEN::Entities::Traps;

static bool ReportInvalidRole(const ItemInfo& item, GAME_OBJECT_ID slot, const char* key, const char* reason, bool required)
{
    TENLog(fmt::format("Item {} (slot {}, behaviour {}): {}={} {}.", item.Index, (int)item.ObjectNumber,
        (int)item.GetBehaviour(), key, (int)slot, reason), required ? LogLevel::Error : LogLevel::Warning);
    return !required;
}

static bool HasModel(GAME_OBJECT_ID slot, int meshes, int animations)
{
    if (slot < 0 || slot >= ID_NUMBER_OBJECTS)
        return false;

    const auto& object = Objects[slot];
    if (!object.loaded || object.nmeshes < meshes || (int)object.Animations.size() < animations)
        return false;

    for (int i = 0; i < animations; i++)
    {
        const auto& animation = object.Animations[i];
        if (animation.Frames.empty() || animation.EndFrameNumber < 0 ||
            animation.EndFrameNumber >= (int)animation.Frames.size())
            return false;
    }

    return true;
}

static bool ResolveSlot(const ItemInfo& item, GAME_OBJECT_ID& slot, GAME_OBJECT_ID fallback, const char* key,
    bool required = false, int meshes = 0, int animations = 0)
{
    bool isDefault = slot == ID_NO_OBJECT;
    if (isDefault)
        slot = fallback;

    if (HasModel(slot, meshes, animations))
        return true;

    if (required || !isDefault)
        ReportInvalidRole(item, slot, key, "is unavailable or incompatible", required);

    slot = ID_NO_OBJECT;
    return !required;
}

static bool ResolvePart(const ItemInfo& item, GAME_OBJECT_ID& slot, GAME_OBJECT_ID role, const char* key,
    int meshes = 1, int animations = 1)
{
    if (!ResolveSlot(item, slot, role, key, true, meshes, animations))
        return false;

    if (slot == item.ObjectNumber)
        return ReportInvalidRole(item, slot, key, "references its owner", true);

    return true;
}

static bool ResolveSynchronizedPart(const ItemInfo& item, GAME_OBJECT_ID& slot, GAME_OBJECT_ID role,
    const char* key, int animations, int ownerMeshes, int partMeshes)
{
    if (!HasModel(item.ObjectNumber, ownerMeshes, animations))
        return ReportInvalidRole(item, item.ObjectNumber, key, "requires a compatible owner model", true);

    const auto& source = Objects[item.ObjectNumber].Animations;
    if (!ResolvePart(item, slot, role, key, partMeshes, (int)source.size()))
        return false;

    const auto& target = Objects[slot].Animations;
    for (int i = 0; i < (int)source.size(); i++)
    {
        if (target[i].EndFrameNumber < source[i].EndFrameNumber)
            return ReportInvalidRole(item, slot, key, "has insufficient frames for synchronization", true);
    }

    return true;
}

static bool ResolveDragon(ItemInfo& item)
{
    auto& roles = item.Roles;
    return ResolveSynchronizedPart(item, roles.BackSegmentSlot, ID_DRAGON_BACK, "BackSegmentSlot", 24, 31, 24) &&
        ResolvePart(item, roles.FrontBonesSlot, ID_DRAGON_BONE_FRONT, "FrontBonesSlot") &&
        ResolvePart(item, roles.BackBonesSlot, ID_DRAGON_BONE_BACK, "BackBonesSlot");
}

static bool ResolveGuardian(ItemInfo& item)
{
    auto& roles = item.Roles;
    if (!HasModel(item.ObjectNumber, 3, 1))
        return ReportInvalidRole(item, item.ObjectNumber, "Guardian", "requires two eye joints", true);

    if (!ResolvePart(item, roles.BaseSlot, ID_LASERHEAD_BASE, "BaseSlot") ||
        !ResolvePart(item, roles.TentacleSlot, ID_LASERHEAD_TENTACLE, "TentacleSlot", 2, 2))
        return false;

    if (roles.BaseSlot == roles.TentacleSlot)
        return ReportInvalidRole(item, roles.TentacleSlot, "TentacleSlot", "is also the base slot", true);

    return ResolveGuardianLinks(item);
}

static bool ResolveWreckingBall(ItemInfo& item)
{
    auto& roles = item.Roles;
    if (!ResolvePart(item, roles.AnchorSlot, ID_WRECKING_BALL_ANCHOR, "AnchorSlot") ||
        !ResolvePart(item, roles.ChainSlot, ID_WRECKING_BALL_CHAIN, "ChainSlot"))
        return false;

    if (roles.ChainSlot == roles.AnchorSlot)
        return ReportInvalidRole(item, roles.ChainSlot, "ChainSlot", "is also the anchor slot", true);

    return true;
}

bool MatchesPropSlot(GAME_OBJECT_ID slot, GAME_OBJECT_ID candidate)
{
    if (slot == ID_NO_OBJECT)
        return candidate >= ID_ANIMATING1 && candidate <= ID_ANIMATING15;

    return slot == candidate;
}

int FindPlacedPart(const ItemInfo& owner, GAME_OBJECT_ID slot, const char* name, int ocb, bool last)
{
    int match = NO_VALUE;
    for (int i = 0; i < g_Level.NumItems; i++)
    {
        const auto& candidate = g_Level.Items[i];
        if (i == owner.Index || candidate.ObjectNumber != slot || candidate.TriggerFlags != ocb)
            continue;

        if (match != NO_VALUE)
        {
            if (owner.GetBehaviour() != owner.ObjectNumber ||
                (slot != ID_HORSE && slot != ID_ANIMATING3 && slot != ID_DOPPELGANGER_ORIGIN))
            {
                TENLog(fmt::format("Item {} (slot {}, behaviour {}): ambiguous {}={}, OCB {}: items {} and {}.",
                    owner.Index, (int)owner.ObjectNumber, (int)owner.GetBehaviour(), name, (int)slot, ocb, match, i), LogLevel::Error);
                return NO_VALUE;
            }

            if (!last)
                continue;
        }

        match = i;
    }

    return match;
}

static bool ResolveArcTargets(ItemInfo& item)
{
    if (item.TriggerFlags < 3)
        return true;

    auto& slot = item.Roles.ArcTargetSlot;
    if (!ResolveSlot(item, slot, ID_ANIMATING3, "ArcTargetSlot", true, 1, 1))
        return false;

    if (FindPlacedPart(item, slot, "ArcTargetSlot", item.TriggerFlags, true) == NO_VALUE ||
        FindPlacedPart(item, slot, "ArcTargetSlot", 0, true) == NO_VALUE)
        return ReportInvalidRole(item, slot, "ArcTargetSlot", "requires matching and zero OCB placements", true);

    return true;
}

static void CheckProp(const ItemInfo& item, GAME_OBJECT_ID slot, const char* key, int meshes)
{
    if (slot != ID_NO_OBJECT && !HasModel(slot, meshes, 0))
        ReportInvalidRole(item, slot, key, "is unavailable or incompatible", false);
}

bool ResolveStructuralRoles(ItemInfo& item)
{
    auto& roles = item.Roles;
    switch (item.GetBehaviour())
    {
    case ID_DRAGON_FRONT:
        return ResolveDragon(item);

    case ID_LASERHEAD:
        return ResolveGuardian(item);

    case ID_SKATEBOARD_KID:
        return ResolveSynchronizedPart(item, roles.SkateboardSlot, ID_SKATEBOARD, "SkateboardSlot", 14, 8, 1);

    case ID_THOR_HAMMER_HANDLE:
        return ResolveSynchronizedPart(item, roles.HeadSlot, ID_THOR_HAMMER_HEAD, "HeadSlot", 5, 1, 1);

    case ID_SNOWMOBILE_DRIVER:
        return ResolvePart(item, roles.ArmedVehicleSlot, ID_SNOWMOBILE_GUN, "ArmedVehicleSlot") &&
            ResolvePart(item, roles.RideableVehicleSlot, ID_SNOWMOBILE, "RideableVehicleSlot");

    case ID_WRECKING_BALL:
        return ResolveWreckingBall(item);

    case ID_DOPPELGANGER:
        if (!ResolveSlot(item, roles.OriginSlot, ID_DOPPELGANGER_ORIGIN, "OriginSlot", true))
            return false;

        if (FindPlacedPart(item, roles.OriginSlot, "OriginSlot", item.TriggerFlags) == NO_VALUE)
            return ReportInvalidRole(item, roles.OriginSlot, "OriginSlot", "requires a matching OCB placement", true);
        break;

    case ID_ELECTRIC_BALL:
        ResolveSlot(item, roles.ImpactPointSlot, ID_ELECTRIC_BALL_IMPACT_POINT, "ImpactPointSlot");
        break;

    case ID_HORSEMAN:
        ResolveSlot(item, roles.HorseSlot, ID_HORSE, "HorseSlot", false, 20, 14);
        break;

    case ID_PUNA_BOSS:
        ResolveSlot(item, roles.LizardSlot, ID_LIZARD, "LizardSlot");
        break;

    case ID_FLAME_EMITTER3:
        return ResolveArcTargets(item);

    case ID_GUIDE:
        CheckProp(item, roles.TorchPropSlot, "TorchPropSlot", 2);
        break;

    case ID_SWAT:
    case ID_GUARD1:
    case ID_GUARD2:
    case ID_GUARD3:
    case ID_SWAT_PLUS:
    case ID_MAFIA:
    case ID_SCIENTIST:
        CheckProp(item, roles.RopePropSlot, "RopePropSlot", 3);
        CheckProp(item, roles.SeatPropSlot, "SeatPropSlot", 2);
        ResolveSlot(item, roles.KeypadSlot, ID_PUZZLE_HOLE8, "KeypadSlot");
        break;

    case ID_OBELISK:
        ResolveSlot(item, roles.CageSlot, ID_OBELISK_CAGE, "CageSlot", false, 1, 1);
        ResolveSlot(item, roles.PulleySlot, ID_PULLEY, "PulleySlot");
        break;

    case ID_HAMMER:
        ResolveSlot(item, roles.ObeliskSlot, ID_OBELISK, "ObeliskSlot");
        break;

    case ID_RAISING_COG:
    case ID_HIGH_OBJECT1:
        ResolveSlot(item, roles.PulleySlot, ID_PULLEY, "PulleySlot");
        ResolveSlot(item, roles.TriggererSlot, ID_TRIGGER_TRIGGERER, "TriggererSlot");
        break;

    case ID_WRAITH3:
    case ID_WRAITH4:
        ResolveSlot(item, roles.TrapSlot, ID_WRAITH_TRAP, "TrapSlot");
        break;

    case ID_COMPSOGNATHUS:
    case ID_FISH_EMITTER:
        ResolveSlot(item, roles.CorpseSlot, ID_CORPSE, "CorpseSlot");
        break;

    case ID_MINE:
        ResolveSlot(item, roles.SentrySlot, ID_SENTRY_GUN, "SentrySlot", false, 7);
        break;

    case ID_SENTRY_GUN:
        ResolveSlot(item, roles.SmokeEmitterSlot, ID_SMOKE_EMITTER_BLACK, "SmokeEmitterSlot");
        break;

    case ID_WHEEL_OF_FORTUNE:
        ResolveSlot(item, roles.RaiseBlockSlot, ID_RAISING_BLOCK2, "RaiseBlockSlot");
        ResolveSlot(item, roles.TrapdoorSlot, ID_TRAPDOOR1, "TrapdoorSlot");
        break;
    }

    return true;
}

short SpawnStructuralPart(const ItemInfo& owner, GAME_OBJECT_ID slot, GAME_OBJECT_ID role)
{
    if (slot == owner.ObjectNumber || role == owner.GetBehaviour() || !HasModel(slot, 1, 0))
    {
        ReportInvalidRole(owner, slot, "Companion", "is recursive or unavailable", true);
        return NO_VALUE;
    }

    short index = CreateItem();
    if (index == NO_VALUE)
    {
        ReportInvalidRole(owner, slot, "Companion", "could not be allocated", true);
        return NO_VALUE;
    }

    auto& part = g_Level.Items[index];
    part.ObjectNumber = slot;
    part.RoomNumber = owner.RoomNumber;
    part.Pose = owner.Pose;
    part.StartPose = owner.StartPose;
    part.Model.Color = NEUTRAL_COLOR;

    if (role == ID_SNOWMOBILE_GUN)
        part.Flags = IFLAG_ACTIVATION_MASK;

    if (!InitializeItemAs(index, role))
    {
        FreeItemSlots.push_back(index);
        return NO_VALUE;
    }

    part.ItemFlags[7] = (short)(owner.Index + 1);
    return index;
}

static bool MatchesPart(const ItemInfo& owner, const ItemInfo& part, GAME_OBJECT_ID slot, GAME_OBJECT_ID role)
{
    return part.ObjectNumber == slot && part.GetBehaviour() == role && !(part.Flags & IFLAG_KILLED) &&
        (part.ItemFlags[7] == owner.Index + 1 || part.ItemFlags[7] == 0);
}

bool IsStructuralPart(const ItemInfo& owner, GAME_OBJECT_ID slot, GAME_OBJECT_ID role)
{
    int index = owner.ItemFlags[0];
    if (index < g_Level.NumItems || index >= (int)g_Level.Items.size())
        return false;

    return MatchesPart(owner, g_Level.Items[index], slot, role);
}

static bool ValidatePart(ItemInfo& owner, GAME_OBJECT_ID slot, GAME_OBJECT_ID role, const char* key)
{
    if (!IsStructuralPart(owner, slot, role))
        return ReportInvalidRole(owner, slot, key, "does not match the saved companion", true);

    auto& part = g_Level.Items[owner.ItemFlags[0]];
    part.ItemFlags[7] = (short)(owner.Index + 1);
    return true;
}

bool ValidateStructuralLinks(ItemInfo& item)
{
    if (item.Flags & IFLAG_KILLED)
        return true;

    const auto& roles = item.Roles;
    switch (item.GetBehaviour())
    {
    case ID_DRAGON_FRONT:
        return ValidatePart(item, roles.BackSegmentSlot, ID_DRAGON_BACK, "BackSegmentSlot");

    case ID_SKATEBOARD_KID:
        return ValidatePart(item, roles.SkateboardSlot, ID_SKATEBOARD, "SkateboardSlot");

    case ID_THOR_HAMMER_HANDLE:
        return ValidatePart(item, roles.HeadSlot, ID_THOR_HAMMER_HEAD, "HeadSlot");

    case ID_SNOWMOBILE_DRIVER:
        if (item.ItemFlags[0] == 0 || IsStructuralPart(item, roles.RideableVehicleSlot, ID_SNOWMOBILE))
            return true;

        return ValidatePart(item, roles.ArmedVehicleSlot, ID_SNOWMOBILE_GUN, "ArmedVehicleSlot");

    case ID_LASERHEAD:
        return ResolveGuardianLinks(item);

    case ID_WRECKING_BALL:
        return ValidateWreckingBallLinks(item);

    case ID_FLAME_EMITTER3:
        if (item.TriggerFlags >= 3)
        {
            item.ItemFlags[2] = (short)FindPlacedPart(item, roles.ArcTargetSlot, "ArcTargetSlot", item.TriggerFlags, true);
            item.ItemFlags[3] = (short)FindPlacedPart(item, roles.ArcTargetSlot, "ArcTargetSlot", 0, true);
            return item.ItemFlags[2] != NO_VALUE && item.ItemFlags[3] != NO_VALUE;
        }
        break;
    }

    return true;
}

void ReleaseStructuralLinks(ItemInfo& item)
{
    const auto& roles = item.Roles;
    bool linked = false;
    switch (item.GetBehaviour())
    {
    case ID_DRAGON_FRONT:
        linked = IsStructuralPart(item, roles.BackSegmentSlot, ID_DRAGON_BACK);
        break;

    case ID_SKATEBOARD_KID:
        linked = IsStructuralPart(item, roles.SkateboardSlot, ID_SKATEBOARD);
        break;

    case ID_THOR_HAMMER_HANDLE:
        linked = IsStructuralPart(item, roles.HeadSlot, ID_THOR_HAMMER_HEAD);
        break;

    case ID_SNOWMOBILE_DRIVER:
        linked = IsStructuralPart(item, roles.ArmedVehicleSlot, ID_SNOWMOBILE_GUN);
        break;

    case ID_WRECKING_BALL:
        ReleaseWreckingBallLinks(item);
        break;
    }

    if (linked)
    {
        short index = item.ItemFlags[0];
        item.ItemFlags[0] = NO_VALUE;
        KillItem(index);
    }
}

#include "framework.h"
#include "Game/AssetRoles.h"

#include "Game/items.h"
#include "Game/Lara/lara.h"
#include "Game/Setup.h"
#include "Specific/level.h"

static bool IsLoaded(GAME_OBJECT_ID slot)
{
    return slot >= 0 && slot < ID_NUMBER_OBJECTS && Objects[slot].loaded;
}

static bool ReportInvalidAsset(const ItemInfo& item, const char* key, GAME_OBJECT_ID slot, bool required)
{
    TENLog(fmt::format("Item {} (slot {}, behaviour {}): {} slot {} is missing or incompatible. {}",
        item.Index, item.ObjectNumber, item.GetBehaviour(), key, slot,
        required ? "Cannot initialize item." : "Skipping unavailable meshes."),
        required ? LogLevel::Error : LogLevel::Warning);
    return false;
}

static void ResolveOptionalMeshes(const ItemInfo& item, GAME_OBJECT_ID& slot, GAME_OBJECT_ID fallback, const char* key, int minimum)
{
    if (slot == ID_NO_OBJECT)
        slot = fallback;

    if (slot == ID_NO_OBJECT || (IsLoaded(slot) && Objects[slot].nmeshes >= minimum))
        return;

    ReportInvalidAsset(item, key, slot, false);
    slot = ID_NO_OBJECT;
}

static bool ResolveStatue(ItemInfo& item, GAME_OBJECT_ID fallback)
{
    auto& slot = item.Roles.StatueSlot;
    if (slot == ID_NO_OBJECT)
        slot = fallback;

    int count = Objects[item.ObjectNumber].nmeshes;
    if (count <= 0 || !IsLoaded(slot) || Objects[slot].nmeshes < count)
        return ReportInvalidAsset(item, "StatueSlot", slot, true);

    return true;
}

static bool ResolveMeshes(ItemInfo& item)
{
    auto& roles = item.Roles;
    auto behaviour = item.GetBehaviour();
    int count = Objects[item.ObjectNumber].nmeshes;
    auto fallback = (GAME_OBJECT_ID)Objects[behaviour].meshSwapSlot;
    if (fallback == behaviour)
        fallback = item.ObjectNumber;

    ResolveOptionalMeshes(item, roles.MeshSwapSlot, fallback, "MeshSwapSlot", count);
    switch (behaviour)
    {
    case ID_LOCUSTS_EMITTER:
        ResolveOptionalMeshes(item, roles.LocustSlot, ID_LOCUSTS, "LocustSlot", 4);
        break;
    case ID_LOCUSTS:
        roles.LocustSlot = item.ObjectNumber;
        if (count < 4)
            return ReportInvalidAsset(item, "LocustSlot", item.ObjectNumber, true);
        break;
    case ID_BATS_EMITTER:
    case ID_LITTLE_BEETLE:
    case ID_RATS_EMITTER:
    case ID_FISH_EMITTER:
    case ID_BATS_EMITTER_TR3:
        if (count < 1 || (behaviour == ID_BATS_EMITTER && count < 4) ||
            (behaviour == ID_LITTLE_BEETLE && count < 2) ||
            (behaviour == ID_FISH_EMITTER && std::abs((int)item.TriggerFlags) >= count) ||
            (behaviour == ID_BATS_EMITTER_TR3 && Objects[item.ObjectNumber].Animations.empty()))
        {
            return ReportInvalidAsset(item, "Emitter mesh", item.ObjectNumber, true);
        }
        break;
    case ID_SPEAR_GUARDIAN:
        return ResolveStatue(item, ID_SPEAR_GUARDIAN_STATUE);
    case ID_SWORD_GUARDIAN:
        return ResolveStatue(item, ID_SWORD_GUARDIAN_STATUE);
    case ID_SHIVA:
        return ResolveStatue(item, ID_SHIVA_STATUE);
    case ID_MONKEY:
        ResolveOptionalMeshes(item, roles.KeyMeshSwapSlot, ID_MESHSWAP_MONKEY_KEY, "KeyMeshSwapSlot", count);
        ResolveOptionalMeshes(item, roles.MedipackMeshSwapSlot, ID_MESHSWAP_MONKEY_MEDIPACK, "MedipackMeshSwapSlot", count);
        break;
    case ID_SNOWMOBILE:
        ResolveOptionalMeshes(item, roles.TrackMeshSlot, ID_SNOWMOBILE_TRACKS, "TrackMeshSlot", 2);
        break;
    }

    return true;
}

static bool HasAnimations(GAME_OBJECT_ID slot, int minimum, int joints)
{
    if (!IsLoaded(slot))
        return false;

    const auto& animations = Objects[slot].Animations;
    if ((int)animations.size() < minimum)
        return false;

    for (const auto& anim : animations)
    {
        if (anim.Frames.empty() || anim.EndFrameNumber < 0 || anim.EndFrameNumber >= (int)anim.Frames.size())
            return false;

        for (const auto& frame : anim.Frames)
        {
            if ((int)frame.BoneOrientations.size() < joints)
                return false;
        }
    }

    return true;
}

static bool ResolveAnimations(ItemInfo& item, int minimum, GAME_OBJECT_ID fallback, GAME_OBJECT_ID alternate = ID_NO_OBJECT)
{
    auto& slot = item.Roles.AnimationSourceSlot;
    const auto& model = Objects[item.ObjectNumber];
    if (slot == ID_NO_OBJECT)
    {
        if (!model.Animations.empty() && model.Animations.front().Frames.size() > 1 &&
            HasAnimations(item.ObjectNumber, minimum, model.nmeshes))
        {
            slot = item.ObjectNumber;
            return true;
        }

        slot = fallback;
        if (alternate != ID_NO_OBJECT && !HasAnimations(slot, minimum, model.nmeshes))
            slot = alternate;
    }

    if (!HasAnimations(slot, minimum, model.nmeshes))
        return ReportInvalidAsset(item, "AnimationSourceSlot", slot, true);

    return true;
}

static bool ResolveAnimationSource(ItemInfo& item)
{
    // Include hardcoded death, vault and initial state animation indices.
    switch (item.GetBehaviour())
    {
    case ID_GOON_SILENCER2:
    case ID_GOON_SILENCER3:
        return ResolveAnimations(item, 21, ID_GOON_SILENCER1);
    case ID_MERCENARY_AUTOPISTOLS2:
        return ResolveAnimations(item, 10, ID_MERCENARY_AUTOPISTOLS1);
    case ID_BABOON_INV:
    case ID_BABOON_SILENT:
        return ResolveAnimations(item, 15, ID_BABOON_NORMAL);
    case ID_GUARD1:
    case ID_SWAT_PLUS:
    case ID_MAFIA:
    case ID_SCIENTIST:
    case ID_GUARD2:
    case ID_GUARD3:
    {
        bool usesComputer = item.TriggerFlags == 7 || item.TriggerFlags == 9;
        auto alternate = item.GetBehaviour() == ID_GUARD1 ? ID_NO_OBJECT : ID_GUARD1;
        return ResolveAnimations(item, usesComputer ? 59 : 50, ID_SWAT, alternate);
    }
    default:
        item.Roles.AnimationSourceSlot = item.ObjectNumber;
        return true;
    }
}

struct RiderAnimations
{
    GAME_OBJECT_ID Slot;
    int MinimumCount;
};

static RiderAnimations GetRiderAnimations(GAME_OBJECT_ID behaviour)
{
    // Counts include the highest animation directly selected by each vehicle controller.
    switch (behaviour)
    {
    case ID_SNOWMOBILE:
        return { ID_SNOWMOBILE_LARA_ANIMS, 19 };
    case ID_QUAD:
        return { ID_QUAD_LARA_ANIMS, 26 };
    case ID_SPEEDBOAT:
        return { ID_SPEEDBOAT_LARA_ANIMS, 19 };
    case ID_KAYAK:
        return { ID_KAYAK_LARA_ANIMS, 29 };
    case ID_UPV:
        return { ID_UPV_LARA_ANIMS, 14 };
    case ID_MINECART:
        return { ID_MINECART_LARA_ANIMS, 50 };
    case ID_JEEP:
        return { ID_JEEP_LARA_ANIMS, 45 };
    case ID_MOTORBIKE:
        return { ID_MOTORBIKE_LARA_ANIMS, 23 };
    case ID_RUBBER_BOAT:
        return { ID_RUBBER_BOAT_LARA_ANIMS, 19 };
    case ID_BIGGUN:
        return { ID_LARA_BIGGUN_ANIM, 3 };
    default:
        return { ID_NO_OBJECT, 0 };
    }
}

static bool ResolveRiderAnimations(ItemInfo& item)
{
    auto behaviour = item.GetBehaviour();
    auto native = GetRiderAnimations(behaviour);
    if (native.Slot == ID_NO_OBJECT)
        return true;

    auto& slot = item.Roles.RiderAnimationSlot;
    if (slot == ID_NO_OBJECT)
        slot = native.Slot;

    bool needsHand = behaviour == ID_KAYAK || behaviour == ID_MINECART;
    if (!HasAnimations(slot, native.MinimumCount, NUM_LARA_MESHES) || (needsHand && Objects[slot].nmeshes <= LM_RHAND))
        return ReportInvalidAsset(item, "RiderAnimationSlot", slot, true);

    return true;
}

bool ResolveAssetRoles(ItemInfo& item)
{
    return ResolveMeshes(item) && ResolveAnimationSource(item) && ResolveRiderAnimations(item);
}

GAME_OBJECT_ID GetRapidsAnimationSource(int vehicleIndex)
{
    if (vehicleIndex != NO_VALUE && g_Level.Items[vehicleIndex].GetBehaviour() == ID_KAYAK)
        return g_Level.Items[vehicleIndex].Roles.RiderAnimationSlot;

    // Unmounted rapids use the level's original source, or a unique replacement.
    auto native = GetRiderAnimations(ID_KAYAK);
    if (IsLoaded(native.Slot))
        return native.Slot;

    auto source = ID_NO_OBJECT;
    for (int i = 0; i < g_Level.NumItems; i++)
    {
        const auto& item = g_Level.Items[i];
        if (item.GetBehaviour() != ID_KAYAK || item.Roles.RiderAnimationSlot == ID_NO_OBJECT)
            continue;

        if (source != ID_NO_OBJECT && source != item.Roles.RiderAnimationSlot)
            return ID_NO_OBJECT;

        source = item.Roles.RiderAnimationSlot;
    }

    return source;
}

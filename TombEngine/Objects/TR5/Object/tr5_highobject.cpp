#include "framework.h"
#include "Objects/TR5/Object/tr5_highobject.h"

#include "Game/items.h"
#include "Game/room.h"
#include "Game/StructuralRoles.h"
#include "Objects/objectslist.h"
#include "Sound/sound.h"
#include "Specific/level.h"

static bool FindHighObjectLinks(ItemInfo& item, bool initialize)
{
    auto& pulley = item.ItemFlags[2];
    auto& trigger = item.ItemFlags[3];
    auto& pickup = item.ItemFlags[4];
    pulley = pickup = NO_VALUE;
    trigger = (short)FindPlacedPart(item, item.Roles.TriggererSlot, "TriggererSlot", 111);
    int marker = FindPlacedPart(item, item.Roles.TriggererSlot, "TriggererSlot", 112);
    if (trigger == NO_VALUE || marker == NO_VALUE)
        return false;

    const auto& position = g_Level.Items[marker].Pose.Position;
    for (int i = 0; i < g_Level.NumItems; i++)
    {
        auto& part = g_Level.Items[i];
        if (part.ObjectNumber == ID_PUZZLE_ITEM4_COMBO2)
            pickup = (short)i;

        if (part.ObjectNumber == item.Roles.PulleySlot && part.Pose.Position == position && pulley == NO_VALUE)
            pulley = (short)i;
    }

    if (pulley == NO_VALUE || pickup == NO_VALUE)
        return false;

    if (initialize)
        g_Level.Items[pickup].Pose.Position.y = item.Pose.Position.y - 512;

    return true;
}

void InitializeHighObject1(short itemNumber)
{
    auto& item = g_Level.Items[itemNumber];
    if (!FindHighObjectLinks(item, true))
        TENLog(fmt::format("High object {}: missing TriggererSlot {} (OCB 111/112), PulleySlot {} or puzzle pickup.",
            itemNumber, (int)item.Roles.TriggererSlot, (int)item.Roles.PulleySlot), LogLevel::Warning);
}

static bool HasHighObjectLinks(ItemInfo& item)
{
    int pulley = item.ItemFlags[2];
    int trigger = item.ItemFlags[3];
    int pickup = item.ItemFlags[4];
    return pulley >= 0 && pulley < g_Level.NumItems && g_Level.Items[pulley].ObjectNumber == item.Roles.PulleySlot &&
        trigger >= 0 && trigger < g_Level.NumItems && g_Level.Items[trigger].ObjectNumber == item.Roles.TriggererSlot &&
        pickup >= 0 && pickup < g_Level.NumItems && g_Level.Items[pickup].ObjectNumber == ID_PUZZLE_ITEM4_COMBO2;
}

void ControlHighObject1(short itemNumber)
{
    auto* item = &g_Level.Items[itemNumber];
    if (!HasHighObjectLinks(*item) && !FindHighObjectLinks(*item, false))
        return;

	if (!TriggerActive(item))
	{
		if (item->ItemFlags[0] == 4)
		{
			item->ItemFlags[1]--;

			if (!item->ItemFlags[1])
			{
                auto* targetItem = &g_Level.Items[item->ItemFlags[3]];
				targetItem->Flags = (item->Flags & 0xC1FF) | 0x20;

				item->ItemFlags[0] = 6;
				item->ItemFlags[1] = 768;
				TestTriggers(item, true);
			}

			return;
		}

		if (item->ItemFlags[0] == 6)
		{
			item->ItemFlags[1] -= 8;

			if (item->ItemFlags[1] >= 0)
			{
				int flags = 0;

				if (item->ItemFlags[1] >= 256)
				{
					if (item->ItemFlags[1] <= 512)
						flags = 31;
					else
						flags = (768 - item->ItemFlags[1]) / 8;
				}
				else
					flags = item->ItemFlags[1] / 8;

				SoundEffect(SFX_TR4_RAISING_BLOCK, &item->Pose, SoundEnvironment::Land, 1.0f, (flags * 256) / 32767.0f); // TODO: check actual sound!

				item->Pose.Position.y += 8;

                auto* targetItem = &g_Level.Items[item->ItemFlags[4]];
				targetItem->Flags |= TRIGGERED;
				targetItem->Pose.Position.y = item->Pose.Position.y - 560;
			}

			if (item->ItemFlags[1] < -60)
			{
                auto* targetItem = &g_Level.Items[item->ItemFlags[2]];
				targetItem->ItemFlags[1] = 0;
				targetItem->Flags |= TRIGGERED;

				item->ItemFlags[0] = 0;
				item->ItemFlags[1] = 0;

				RemoveActiveItem(itemNumber);

				item->Flags &= 0xC1FF;
				item->Status = ITEM_NOT_ACTIVE;
				return;
			}
		}
	}
	else if (item->ItemFlags[0] >= 3)
	{
		if (item->ItemFlags[0] == 4)
		{
			item->ItemFlags[0] = 5;
			item->ItemFlags[1] = 0;
		}
		else if (item->ItemFlags[0] == 5 && !item->ItemFlags[1] &&
            g_Level.Items[item->ItemFlags[4]].Flags < 0)
		{
			DoFlipMap(3);
			FlipMap[3] ^= CODE_BITS;
			item->ItemFlags[1] = 1;
		}
	}
	else
	{
		if (item->ItemFlags[1] >= 256)
		{
			item->ItemFlags[1] = 0;
			item->ItemFlags[0]++;

			if (item->ItemFlags[0] == 3)
			{
				item->ItemFlags[1] = 30 * item->TriggerFlags;
				item->ItemFlags[0] = 4;

                short targetItemNumber = item->ItemFlags[3];
				auto* targetItem = &g_Level.Items[targetItemNumber];

				AddActiveItem(targetItemNumber);

				targetItem->Flags |= 0x3E20u;
				targetItem->Status = ITEM_ACTIVE;

                targetItemNumber = item->ItemFlags[2];
				targetItem = &g_Level.Items[targetItemNumber];

				targetItem->ItemFlags[1] = 1;
				targetItem->Flags |= TRIGGERED;
				targetItem->Flags &= 0xC1FF;
				return;
			}

			RemoveActiveItem(itemNumber);

			item->Flags &= 0xC1FF;
			item->Status = ITEM_NOT_ACTIVE;
			return;
		}

		int flags = 0;

		if (item->ItemFlags[1] >= 31)
		{
			if (item->ItemFlags[1] <= 224)
				flags = 31;
			else
				flags = 255 - item->ItemFlags[1];
		}
		else
			flags = item->ItemFlags[1];

		SoundEffect(SFX_TR4_RAISING_BLOCK, &item->Pose, SoundEnvironment::Land, 1.0f, (flags * 256) / 32767.0f); // TODO: check actual sound!

		item->ItemFlags[1] += 16;
		item->Pose.Position.y -= 16;

        short targetItemNumber = item->ItemFlags[4];
		auto* targetItem = &g_Level.Items[targetItemNumber];
		targetItem->Flags |= TRIGGERED;
		targetItem->Pose.Position.y = item->Pose.Position.y - 560;
	}
}

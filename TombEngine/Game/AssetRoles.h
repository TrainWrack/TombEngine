#pragma once

#include "Objects/game_object_ids.h"

struct ItemInfo;

bool ResolveAssetRoles(ItemInfo& item);
GAME_OBJECT_ID GetRapidsAnimationSource(int vehicleIndex);

#pragma once

#include "Objects/game_object_ids.h"
#include "Scripting/Internal/TEN/Properties/PropertyMap.h"

struct ItemInfo;

GAME_OBJECT_ID GetWadBehaviour(GAME_OBJECT_ID slot);
void ClearBehaviours();
void LoadBehaviours(const char* data, const char* end);
bool ResolveBehaviour(ItemInfo& item);
void InitializeLevelItems();
TEN::Scripting::Properties::PropertyMap& GetProfile(int scope, int index);

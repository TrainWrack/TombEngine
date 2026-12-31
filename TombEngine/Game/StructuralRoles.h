#pragma once

#include "Objects/game_object_ids.h"

struct ItemInfo;

bool ResolveStructuralRoles(ItemInfo& item);
bool ValidateStructuralLinks(ItemInfo& item);
void ReleaseStructuralLinks(ItemInfo& item);
short SpawnStructuralPart(const ItemInfo& owner, GAME_OBJECT_ID slot, GAME_OBJECT_ID role);
bool IsStructuralPart(const ItemInfo& owner, GAME_OBJECT_ID slot, GAME_OBJECT_ID role);
bool MatchesPropSlot(GAME_OBJECT_ID slot, GAME_OBJECT_ID candidate);
int FindPlacedPart(const ItemInfo& owner, GAME_OBJECT_ID slot, const char* name, int ocb, bool last = false);

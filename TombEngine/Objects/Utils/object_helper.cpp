#include "framework.h"
#include "Objects/Utils/object_helper.h"

#include "Game/collision/collide_item.h"
#include "Game/Lara/lara_flare.h"
#include "Game/pickup/pickup.h"
#include "Objects/Generic/Object/objects.h"
#include "Objects/Generic/puzzles_keys.h"
#include "Objects/Generic/Object/Pushable/PushableObject.h"
#include "Specific/level.h"

bool CheckIfSlotExists(GAME_OBJECT_ID requiredObj, const std::string& baseName)
{
	if (!Objects[requiredObj].loaded)
	{
		TENLog("Slot " + GetObjectName(requiredObj) + " (" + std::to_string(requiredObj) + ") not loaded. " + 
			   baseName + " may not work.", LogLevel::Warning);
		return false;
	}

	return true;
}

void InitSmashObject(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializeSmashObject;
		object->collision = ObjectCollision;
		object->control = SmashObjectControl;
		object->SetHitEffect(true);
	}
}

void InitKeyHole(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->collision = KeyHoleCollision;
		object->SetHitEffect(true);
	}
}

void InitPuzzleHole(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializePuzzleHole;
		object->collision = PuzzleHoleCollision;
		object->control = AnimatingControl;
		object->isPuzzleHole = true;
		object->SetHitEffect(true);
	}
}

void InitPuzzleDone(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializePuzzleDone;
		object->collision = PuzzleDoneCollision;
		object->control = AnimatingControl;
		object->SetHitEffect(true);
	}
}

void InitAnimating(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializeAnimating;
		object->control = AnimatingControl;
		object->collision = ObjectCollision;
		object->SetHitEffect(true);
	}
}

void InitPickup(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializePickup;
		object->collision = PickupCollision;
		object->control = PickupControl;
		object->isPickup = true;
		object->SetHitEffect(true);
	}
}

void InitPickup(ObjectInfo* object, int objectNumber, std::function<ControlFunction> func)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializePickup;
		object->collision = PickupCollision;
		object->control = (func != nullptr) ? func : PickupControl;
		object->isPickup = true;
		object->SetHitEffect(true);
	}
}

void InitFlare(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->collision = PickupCollision;
		object->control = FlareControl;
		object->pivotLength = 256;
		object->isPickup = true;
	}
}

void InitProjectile(ObjectInfo* object, std::function<InitFunction> func, int objectNumber, bool noLoad)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = nullptr;
		object->collision = nullptr;
		object->control = func;
	}
}

void InitSearchObject(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializeSearchObject;
		object->collision = SearchObjectCollision;
		object->control = SearchObjectControl;
	}
}

void InitPushableObject(ObjectInfo* object, int objectNumber)
{
	object = &Objects[objectNumber];

	{
		object->Initialize = InitializePushableBlock;
		object->control = ControlPushableBlock;
		object->collision = CollidePushableBlock;
		object->SetHitEffect(true);
	}
}

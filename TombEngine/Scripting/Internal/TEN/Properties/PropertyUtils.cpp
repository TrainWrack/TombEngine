#include "framework.h"
#include "Scripting/Internal/TEN/Properties/PropertyUtils.h"

#include "Game/Setup.h"
#include "Objects/game_object_ids.h"
#include "Scripting/Internal/TEN/Properties/PropertyHandler.h"
#include "Scripting/Internal/TEN/Properties/PropertyNames.h"
#include "Specific/level.h"

using namespace TEN::Utils;

namespace TEN::Scripting::Properties
{
	void InitializeProperties()
	{
		// Per-item property application.
		for (int i = 0; i < g_Level.NumItems; i++)
		{
			auto& item = g_Level.Items[i];
			item.HitPoints = PropertyHandler::Get(item, PropName_HitPoints, item.HitPoints);
		}

	}
}

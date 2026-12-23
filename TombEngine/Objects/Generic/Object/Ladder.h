#pragma once
#include "framework.h"
#include "Game/collision/Attractor.h"
#include "Math/Math.h"


using namespace TEN::Collision::Attractor;
using namespace TEN::Math;

struct CollisionInfo;
struct ItemInfo;

namespace TEN::Entities::Generic
{
	class LadderObject
	{
	private:
		AttractorObject _attractor = AttractorObject();

	public:
		// Constructors
		LadderObject(int itemNumber);

		// Getters
		const AttractorObject& GetAttractor() const;
		AttractorObject&       GetAttractor();

		// Inquirers
		bool IsDoubleSided() const;
		int  GetHeight() const;

		// Positions resolve from the live item position, so moving the ladder moves the attractor.
		Vector3i GetBasePosition() const;
		Vector3i GetTopPosition() const;

		// Resolves a world Y position to the rung the player should snap to.
		int GetAttachmentHeight(int positionY, int topOffset = 0) const;

		// Test whether a world Y position lies between the top and the bottom of the ladder.
		bool IsHeightWithin(int positionY) const;

		// Path distance helpers. Path distance 0 is the top of the ladder.
		float GetPathDistance(int positionY) const;
		int   GetPositionY(float pathDist) const;
	};

	struct LadderAttractorCandidate
	{
		ItemInfo*        Item      = nullptr;
		AttractorObject* Attractor = nullptr;
	};

	LadderObject& GetLadderObject(const ItemInfo& item);

	// Finds the nearby ladder attractor that best matches a player mount.
	bool FindLadderAttractor(const ItemInfo& playerItem, LadderAttractorCandidate& candidate);

	// Applies attractor-driven positioning to a mounted player.
	void UpdateLadderAttractor(ItemInfo& playerItem);

	// Detaches the ladder attractor once the player leaves ladder states.
	void HandlePlayerLadderAttractor(ItemInfo& playerItem);

	// Rebuilds the ladder attractor attachment after loading a savegame.
	void RestoreLadderAttractor(ItemInfo& playerItem);

	void InitializeLadder(short itemNumber);
	void CollideLadder(short itemNumber, ItemInfo* playerItem, CollisionInfo* coll);
}


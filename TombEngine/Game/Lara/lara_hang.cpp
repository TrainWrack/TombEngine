#include "framework.h"
#include "Game/Lara/lara_hang.h"

#include "Game/camera.h"
#include "Game/collision/Attractor.h"
#include "Game/collision/collide_room.h"
#include "Game/collision/collide_item.h"
#include "Game/items.h"
#include "Game/Lara/PlayerContext.h"
#include "Game/Lara/lara.h"
#include "Game/Lara/lara_helpers.h"
#include "Game/Lara/lara_overhang.h"
#include "Game/Lara/lara_tests.h"
#include "Specific/Input/Input.h"
#include "Specific/level.h"

using namespace TEN::Entities::Player;
using namespace TEN::Collision::Attractor;
using namespace TEN::Input;

static bool IsHangAttractor(const AttractorObject* attractor)
{
	return attractor != nullptr &&
		(attractor->GetType() == AttractorType::Edge || attractor->GetType() == AttractorType::WallEdge);
}

static void FollowHangAttractor(ItemInfo& item)
{
	auto& player = GetLaraInfo(item);
	auto& attachment = player.Context.Attractor;
	if (!IsHangAttractor(attachment.Attractor))
		return;

	const auto collision = attachment.Attractor->GetCollision(attachment.PathDistance, item.Pose.Orientation.y);
	attachment.RelPosOffset.y = LARA_HEIGHT_HANG;
	const auto orientation = EulerAngles(0, collision.HeadingAngle, 0) + attachment.RelOrientOffset;
	const auto position = collision.Intersection + Vector3::Transform(attachment.RelPosOffset, orientation.ToRotationMatrix());
	item.Pose = Pose(position, orientation);
	item.RoomNumber = collision.RoomNumber;
}

static void AttachToHangAttractor(ItemInfo& item, const AttractorCollisionData& collision, bool shouldSnap = true)
{
	auto& player = GetLaraInfo(item);
	auto relPosOffset = Vector3(0.0f, LARA_HEIGHT_HANG, -LARA_RADIUS);
	const auto relOrientOffset = EulerAngles::Identity;
	const auto relPosDelta = Vector3::Zero;
	const auto relOrientDelta = EulerAngles::Identity;

	player.Context.Attractor.Attach(item, *collision.Attractor, collision.PathDistance,
		relPosOffset, relOrientOffset, relPosDelta, relOrientDelta);
	if (shouldSnap)
		FollowHangAttractor(item);
}

bool TryLaraAttractorHang(ItemInfo* item, float maxDistance)
{
	auto& player = GetLaraInfo(*item);
	if (player.Context.Attractor.Attractor != nullptr)
		return true;

	const auto edgeProbe = Geometry::TranslatePoint(item->Pose.Position.ToVector3(), item->Pose.Orientation.y,
		LARA_RADIUS, -LARA_HEIGHT_STRETCH);
	auto collisions = GetAttractorCollisions(edgeProbe, maxDistance, item->RoomNumber,
		item->Pose.Orientation.y);
	const AttractorCollisionData* best = nullptr;
	for (const auto& collision : collisions)
	{
		if (!IsHangAttractor(collision.Attractor) ||
			collision.Distance3D > maxDistance ||
			abs(collision.SlopeAngle) >= DEFAULT_STEEP_FLOOR_SLOPE_ANGLE ||
			abs(Geometry::GetShortestAngle(item->Pose.Orientation.y, collision.HeadingAngle)) > LARA_GRAB_THRESHOLD)
			continue;

		if (best == nullptr || collision.Distance3D < best->Distance3D)
			best = &collision;
	}

	if (best == nullptr)
		return false;

	AttachToHangAttractor(*item, *best);
	return true;
}

static bool TryAttachToHangAttractor(ItemInfo& item)
{
	return TryLaraAttractorHang(&item, BLOCK(1.0f / 32.0f));
}

static float GetAttractorShimmyDistance(ItemInfo& item, float requestedDistance, short movementAngle)
{
	const auto& attachment = GetLaraInfo(item).Context.Attractor;
	const auto collision = attachment.Attractor->GetCollision(attachment.PathDistance, item.Pose.Orientation.y);
	const short tangentAngle = collision.HeadingAngle + ANGLE(90.0f);
	const short signedMovementAngle = movementAngle + (requestedDistance < 0.0f ? ANGLE(180.0f) : 0);
	const auto tangent = Geometry::TranslatePoint(Vector3::Zero, tangentAngle, 1.0f);
	const auto movement = Geometry::TranslatePoint(Vector3::Zero, signedMovementAngle, 1.0f);
	const float direction = tangent.Dot(movement) >= 0.0f ? 1.0f : -1.0f;
	return abs(requestedDistance) * direction;
}

static std::optional<AttractorCollisionData> FindIntersectingHangAttractor(ItemInfo& item, float requestedPathDistance)
{
	constexpr auto TRANSFER_RADIUS = BLOCK(1.0f / 32.0f);
	const auto& attachment = GetLaraInfo(item).Context.Attractor;
	auto* current = attachment.Attractor;
	if (current == nullptr)
		return std::nullopt;

	const auto endpoint = current->GetCollision(requestedPathDistance, item.Pose.Orientation.y);
	const auto currentCollision = current->GetCollision(attachment.PathDistance, item.Pose.Orientation.y);
	auto collisions = GetAttractorCollisions(endpoint.Intersection, TRANSFER_RADIUS,
		endpoint.RoomNumber, endpoint.HeadingAngle);
	std::optional<AttractorCollisionData> best;
	for (const auto& collision : collisions)
	{
		const auto headingDelta = abs(Geometry::GetShortestAngle(currentCollision.HeadingAngle, collision.HeadingAngle));
		if (collision.Attractor == current || !IsHangAttractor(collision.Attractor) ||
			collision.Distance3D > TRANSFER_RADIUS ||
			abs(collision.SlopeAngle) >= DEFAULT_STEEP_FLOOR_SLOPE_ANGLE ||
			headingDelta >= ANGLE(135.0f))
			continue;

		if (!best || collision.Distance3D < best->Distance3D)
			best = collision;
	}

	return best;
}

static bool SetHangAttractorCornerDestination(ItemInfo& item, const AttractorCollisionData& collision, bool isGoingRight)
{
	const short deltaHeadingAngle = Geometry::GetShortestAngle(item.Pose.Orientation.y, collision.HeadingAngle);
	if (abs(deltaHeadingAngle) < ANGLE(35.0f) || abs(deltaHeadingAngle) >= ANGLE(135.0f))
		return false;

	auto& player = GetLaraInfo(item);
	const auto orientation = EulerAngles(0, collision.HeadingAngle, 0);
	const auto relPosOffset = Vector3(0.0f, 0.0f, -LARA_RADIUS);
	const auto position = collision.Intersection + Vector3::Transform(relPosOffset, orientation.ToRotationMatrix());
	const auto destination = Pose(position, orientation);
	player.Context.NextCornerPos.Position = destination.Position;
	player.Context.NextCornerPos.Orientation = destination.Orientation;

	const bool isOuter = deltaHeadingAngle >= 0;
	if (isGoingRight)
		item.Animation.TargetState = isOuter ? LS_SHIMMY_OUTER_RIGHT : LS_SHIMMY_INNER_RIGHT;
	else
		item.Animation.TargetState = isOuter ? LS_SHIMMY_OUTER_LEFT : LS_SHIMMY_INNER_LEFT;

	return true;
}

static bool TransferToIntersectingHangAttractor(ItemInfo& item, float requestedPathDistance,
	bool isGoingRight, bool& isCornerTransition)
{
	const auto collision = FindIntersectingHangAttractor(item, requestedPathDistance);
	if (!collision)
		return false;

	isCornerTransition = SetHangAttractorCornerDestination(item, *collision, isGoingRight);
	AttachToHangAttractor(item, *collision, !isCornerTransition);
	return true;
}

static bool AdvanceHangAttractor(ItemInfo& item, bool isGoingRight)
{
	auto& attachment = GetLaraInfo(item).Context.Attractor;
	if (!IsHangAttractor(attachment.Attractor))
		return false;

	const float pathDelta = GetAttractorShimmyDistance(item, item.Animation.Velocity.z,
		GetLaraInfo(item).Control.MoveAngle);
	const float requestedPathDistance = attachment.PathDistance + pathDelta;
	const bool isPathOutOfBounds = !attachment.Attractor->IsLoop() &&
		(requestedPathDistance < 0.0f || requestedPathDistance > attachment.Attractor->GetLength());
	bool isCornerTransition = false;
	if (TransferToIntersectingHangAttractor(item, requestedPathDistance, isGoingRight, isCornerTransition))
	{
		if (isCornerTransition)
			return true;

		FollowHangAttractor(item);
		GetLaraInfo(item).Control.MoveAngle = item.Pose.Orientation.y + (isGoingRight ? ANGLE(90.0f) : -ANGLE(90.0f));
		return true;
	}
	if (isPathOutOfBounds)
	{
		return false;
	}
	const auto nextCollision = attachment.Attractor->GetCollision(requestedPathDistance, item.Pose.Orientation.y);
	const auto currentCollision = attachment.Attractor->GetCollision(attachment.PathDistance, item.Pose.Orientation.y);
	const auto pathHeadingDelta = abs(Geometry::GetShortestAngle(currentCollision.HeadingAngle, nextCollision.HeadingAngle));
	if (pathHeadingDelta >= ANGLE(35.0f) && SetHangAttractorCornerDestination(item, nextCollision, isGoingRight))
	{
		attachment.PathDistance = nextCollision.PathDistance;
		return true;
	}

	attachment.PathDistance = nextCollision.PathDistance;

	FollowHangAttractor(item);
	GetLaraInfo(item).Control.MoveAngle = item.Pose.Orientation.y + (isGoingRight ? ANGLE(90.0f) : -ANGLE(90.0f));
	return true;
}

static bool CanShimmyAlongAttractor(ItemInfo& item, bool isGoingRight)
{
	auto& player = GetLaraInfo(item);
	auto& attachment = player.Context.Attractor;
	if (!IsHangAttractor(attachment.Attractor))
		return false;

	player.Control.MoveAngle = item.Pose.Orientation.y + (isGoingRight ? ANGLE(90.0f) : -ANGLE(90.0f));
	const float requestedPathDistance = attachment.PathDistance + GetAttractorShimmyDistance(item, 16.0f,
		player.Control.MoveAngle);
	if (FindIntersectingHangAttractor(item, requestedPathDistance))
		return true;

	if (attachment.Attractor->IsLoop() ||
		(requestedPathDistance >= 0.0f && requestedPathDistance <= attachment.Attractor->GetLength()))
		return true;

	return false;
}

// -----------------------------
// LEDGE HANG
// Control & Collision Functions
// -----------------------------

// State:		LS_HANG (10)
// Collision:	lara_col_hang()
void lara_as_hang(ItemInfo* item, CollisionInfo* coll)
{
	auto* lara = GetLaraInfo(item);

	lara->Control.Look.Mode = LookMode::Free;
	lara->Control.IsClimbingLadder = false;

	if (item->HitPoints <= 0)
	{
		lara->Context.Attractor.Detach(*item);
		item->Animation.TargetState = LS_IDLE;
		return;
	}

	coll->Setup.EnableObjectPush = false;
	coll->Setup.EnableSpasm = false;
	coll->Setup.Mode = CollisionProbeMode::FreeFlat;
	Camera.targetAngle = 0;
	Camera.targetElevation = -ANGLE(45.0f);
}

// State:		LS_HANG (10)
// Control:		lara_as_hang()
void lara_col_hang(ItemInfo* item, CollisionInfo* coll)
{
	auto* lara = GetLaraInfo(item);
	if (lara->Context.Attractor.Attractor != nullptr)
		FollowHangAttractor(*item);

	item->Animation.IsAirborne = false;
	item->Animation.Velocity.y = 0;

	if (item->Animation.AnimNumber == LA_REACH_TO_HANG ||
		item->Animation.AnimNumber == LA_HANG_IDLE)
	{
		if (IsHeld(In::Left) || IsHeld(In::StepLeft))
		{
			if (lara->Context.Attractor.Attractor != nullptr ? CanShimmyAlongAttractor(*item, false) :
				TestLaraHangSideways(item, coll, -ANGLE(90.0f)))
			{
				item->Animation.TargetState = LS_SHIMMY_LEFT;
				return;
			}

			if (lara->Context.Attractor.Attractor == nullptr)
			{
				switch (TestLaraHangCorner(item, coll, -90.0f))
				{
				case CornerType::Inner:
					item->Animation.TargetState = LS_SHIMMY_INNER_LEFT;
					return;

				case CornerType::Outer:
					item->Animation.TargetState = LS_SHIMMY_OUTER_LEFT;
					return;

				default:
					break;
				}

				switch (TestLaraHangCorner(item, coll, -45.0f))
				{
				case CornerType::Inner:
					item->Animation.TargetState = LS_SHIMMY_45_INNER_LEFT;
					return;

				case CornerType::Outer:
					item->Animation.TargetState = LS_SHIMMY_45_OUTER_LEFT;
					return;

				default:
					break;
				}
			}
		}

		if (IsHeld(In::Right) || IsHeld(In::StepRight))
		{
			if (lara->Context.Attractor.Attractor != nullptr ? CanShimmyAlongAttractor(*item, true) :
				TestLaraHangSideways(item, coll, ANGLE(90.0f)))
			{
				item->Animation.TargetState = LS_SHIMMY_RIGHT;
				return;
			}

			if (lara->Context.Attractor.Attractor == nullptr)
			{
				switch (TestLaraHangCorner(item, coll, 90.0f))
				{
				case CornerType::Inner:
					item->Animation.TargetState = LS_SHIMMY_INNER_RIGHT;
					return;

				case CornerType::Outer:
					item->Animation.TargetState = LS_SHIMMY_OUTER_RIGHT;
					return;

				default:
					break;
				}

				switch (TestLaraHangCorner(item, coll, 45.0f))
				{
				case CornerType::Inner:
					item->Animation.TargetState = LS_SHIMMY_45_INNER_RIGHT;
					return;

				case CornerType::Outer:
					item->Animation.TargetState = LS_SHIMMY_45_OUTER_RIGHT;
					return;

				default:
					break;
				}
			}
		}

		// TODO: Allow direction locking just like with standing jumps. Needs new ledge jump prepare state? -- Sezz 24.10.2022
		if (IsHeld(In::Jump) && CanPerformLedgeJump(*item, *coll))
		{
			lara->Context.Attractor.Detach(*item);
			if (IsHeld(In::Back))
				item->Animation.TargetState = LS_JUMP_FORWARD;
			else
				item->Animation.TargetState = LS_JUMP_UP;
		}
	}

	lara->Control.MoveAngle = item->Pose.Orientation.y;

	if (lara->Context.Attractor.Attractor == nullptr || !IsHeld(In::Action) || item->HitPoints <= 0)
	{
		lara->Context.Attractor.Detach(*item);
		const bool canAttach = IsHeld(In::Action) && item->HitPoints > 0 &&
			(item->Animation.AnimNumber == LA_REACH_TO_HANG || item->Animation.AnimNumber == LA_HANG_IDLE);
		if (!canAttach || !TryAttachToHangAttractor(*item))
		{
			TestLaraHang(item, coll);
			if (canAttach &&
				(item->Animation.AnimNumber == LA_REACH_TO_HANG || item->Animation.AnimNumber == LA_HANG_IDLE))
				TryAttachToHangAttractor(*item);
		}
	}
	else
		FollowHangAttractor(*item);

	if (item->Animation.AnimNumber == LA_REACH_TO_HANG ||
		item->Animation.AnimNumber == LA_HANG_IDLE)
	{
		if (IsHeld(In::Forward))
		{
			TestForObjectOnLedge(item, coll);

			if (coll->Front.Floor > -(CLICK(3.5f) - 46) &&
				TestValidLedge(item, coll) && !coll->HitStatic)
			{
				if (coll->Front.Floor < -(CLICK(2.5f) + 10) &&
					coll->Front.Floor >= coll->Front.Ceiling &&
					coll->FrontLeft.Floor >= coll->FrontLeft.Ceiling &&
					coll->FrontRight.Floor >= coll->FrontRight.Ceiling)
				{
					if (IsHeld(In::Walk))
						item->Animation.TargetState = LS_HANDSTAND;
					else if (IsHeld(In::Crouch))
					{
						item->Animation.TargetState = LS_HANG_TO_CRAWL;
						item->Animation.RequiredState = LS_CROUCH_IDLE;
					}
					else
						item->Animation.TargetState = LS_GRABBING;
					lara->Context.Attractor.Detach(*item);

					return;
				}

				if (coll->Front.Floor < -(CLICK(2.5f) + 10) &&
					coll->Front.Floor - coll->Front.Ceiling >= -CLICK(1) &&
					coll->FrontLeft.Floor - coll->FrontLeft.Ceiling >= -CLICK(1) &&
					coll->FrontRight.Floor - coll->FrontRight.Ceiling >= -CLICK(1))
				{
					item->Animation.TargetState = LS_HANG_TO_CRAWL;
					item->Animation.RequiredState = LS_CROUCH_IDLE;
					lara->Context.Attractor.Detach(*item);
					return;
				}
			}

			if (lara->Control.CanClimbLadder &&
				coll->Middle.Ceiling <= -CLICK(1) &&
				abs(coll->FrontLeft.Ceiling - coll->FrontRight.Ceiling) < SLOPE_DIFFERENCE)
			{
				if (TestLaraClimbIdle(item, coll))
				{
					item->Animation.TargetState = LS_WALL_CLIMB_IDLE;
					lara->Context.Attractor.Detach(*item);
				}
				else if (TestLastFrame(*item))
				{
					lara->Context.Attractor.Detach(*item);
					SetAnimation(item, LA_WALL_CLIMB_SHIMMY_UP);
				}
			}

			return;
		}

		if (IsHeld(In::Back) && lara->Control.CanClimbLadder &&
			coll->Middle.Floor > (CLICK(1.5f) - 40) &&
			(item->Animation.AnimNumber == LA_REACH_TO_HANG ||
				item->Animation.AnimNumber == LA_HANG_IDLE))
		{
			if (TestLaraClimbIdle(item, coll))
			{
				item->Animation.TargetState = LS_WALL_CLIMB_IDLE;
				lara->Context.Attractor.Detach(*item);
			}
			else if (TestLastFrame(*item))
			{
				lara->Context.Attractor.Detach(*item);
				SetAnimation(item, LA_WALL_CLIMB_SHIMMY_DOWN);
			}
		}
	}
}

// State:		LS_SHIMMY_LEFT (30)
// Collision:	lara_col_shimmy_left()
void lara_as_shimmy_left(ItemInfo* item, CollisionInfo* coll)
{
	auto* lara = GetLaraInfo(item);

	lara->Control.Look.Mode = LookMode::Vertical;
	coll->Setup.Mode = CollisionProbeMode::FreeFlat;
	coll->Setup.EnableObjectPush = false;
	coll->Setup.EnableSpasm = false;
	Camera.targetAngle = 0;
	Camera.targetElevation = -ANGLE(45.0f);

	if (!(IsHeld(In::Left) || IsHeld(In::StepLeft)))
		item->Animation.TargetState = LS_HANG;
}

// State:		LS_SHIMMY_LEFT (30)
// Control:		lara_as_shimmy_left()
void lara_col_shimmy_left(ItemInfo* item, CollisionInfo* coll)
{
	auto& player = GetLaraInfo(*item);

	player.Control.MoveAngle = item->Pose.Orientation.y - ANGLE(90.0f);
	coll->Setup.Radius = LARA_RADIUS;
	if (player.Context.Attractor.Attractor != nullptr)
	{
		if (!IsHeld(In::Action) || item->HitPoints <= 0)
			player.Context.Attractor.Detach(*item);
		else
		{
			if ((IsHeld(In::Left) || IsHeld(In::StepLeft)) && AdvanceHangAttractor(*item, false))
				return;

			item->Animation.TargetState = LS_HANG;
			FollowHangAttractor(*item);
			return;
		}
	}

	TestLaraHang(item, coll);
	player.Control.MoveAngle = item->Pose.Orientation.y - ANGLE(90.0f);
}

// State:		LS_SHIMMY_RIGHT (31)
// Collision:	lara_col_shimmy_right()
void lara_as_shimmy_right(ItemInfo* item, CollisionInfo* coll)
{
	auto& player = GetLaraInfo(*item);

	player.Control.Look.Mode = LookMode::Vertical;
	coll->Setup.EnableObjectPush = false;
	coll->Setup.EnableSpasm = false;
	coll->Setup.Mode = CollisionProbeMode::FreeFlat;
	Camera.targetAngle = 0;
	Camera.targetElevation = -ANGLE(45.0f);

	if (!(IsHeld(In::Right) || IsHeld(In::StepRight)))
		item->Animation.TargetState = LS_HANG;
}

// State:		LS_SHIMMY_RIGHT (31)
// Control:		lara_as_shimmy_right()
void lara_col_shimmy_right(ItemInfo* item, CollisionInfo* coll)
{
	auto* lara = GetLaraInfo(item);

	lara->Control.MoveAngle = item->Pose.Orientation.y + ANGLE(90.0f);
	coll->Setup.Radius = LARA_RADIUS;
	if (lara->Context.Attractor.Attractor != nullptr)
	{
		if (!IsHeld(In::Action) || item->HitPoints <= 0)
			lara->Context.Attractor.Detach(*item);
		else
		{
			if ((IsHeld(In::Right) || IsHeld(In::StepRight)) && AdvanceHangAttractor(*item, true))
				return;

			item->Animation.TargetState = LS_HANG;
			FollowHangAttractor(*item);
			return;
		}
	}
	TestLaraHang(item, coll);
	lara->Control.MoveAngle = item->Pose.Orientation.y + ANGLE(90.0f);
}

// State:		LS_SHIMMY_OUTER_LEFT (107), LS_SHIMMY_OUTER_RIGHT (108), LS_SHIMMY_INNER_LEFT (109), LS_SHIMMY_INNER_RIGHT (110),
// Collision:	lara_default_col()
void lara_as_shimmy_corner(ItemInfo* item, CollisionInfo* coll)
{
	Camera.targetAngle = 0;
	Camera.targetElevation = -ANGLE(33.0f);
	Camera.laraNode = LM_TORSO;

	SetLaraCornerAnimation(item, coll, TestLastFrame(*item));
}

// State:		LS_HANDSTAND (54)
// Collision:	lara_default_col()
void lara_as_handstand(ItemInfo* item, CollisionInfo* coll)
{
	coll->Setup.EnableObjectPush = false;
	coll->Setup.EnableSpasm = false;
}

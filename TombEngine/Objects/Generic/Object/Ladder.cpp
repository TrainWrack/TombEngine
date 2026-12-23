#include "framework.h"
#include "Objects/Generic/Object/Ladder.h"

#include "Game/collision/collide_item.h"
#include "Game/collision/collide_room.h"
#include "Game/collision/Interaction.h"
#include "Game/collision/sphere.h"
#include "Game/control/box.h"
#include "Game/control/control.h"
#include "Game/control/lot.h"
#include "Game/Hud/Hud.h"
#include "Game/items.h"
#include "Game/Lara/lara.h"
#include "Game/Lara/lara_helpers.h"
#include "Game/Lara/lara_struct.h"
#include "Game/Lara/lara_tests.h"
#include "Game/room.h"
#include "Math/Math.h"
#include "Objects/game_object_ids.h"
#include "Renderer/Renderer.h"
#include "Specific/Input/Input.h"
#include "Specific/level.h"
#include "Specific/trutils.h"

using namespace TEN::Collision::Interaction;
using namespace TEN::Collision::Sphere;
using namespace TEN::Input;
using namespace TEN::Math;
using namespace TEN::Renderer;
using namespace TEN::Utils;

namespace TEN::Entities::Generic
{
	constexpr auto LADDER_STEP_HEIGHT = CLICK(0.5f);
	constexpr auto PLAYER_MOUNT_LEAN_ANGLE_THRESHOLD = LARA_LEAN_MAX;

	// Largest vertical offset an air grab may apply.
	constexpr auto AIR_GRAB_SNAP_DIST_MAX = CLICK(1);

	// Sentinel state for a mount row that accepts any player state.
	constexpr auto ANY_PLAYER_STATE = -1;

	enum class LadderMountContext
	{
		Air,
		Ground,
		Water
	};

	// The face the player is standing on. Front is the ladder's local +Z side.
	enum class LadderFace
	{
		Front,
		Back
	};

	// Mount shapes are authored for the ladder's front face; the back face is derived by mirroring.
	enum class LadderMountShape
	{
		Front,
		Left,
		Right,
		TopFront,
		TopBack
	};

	enum class LadderAttachHeight
	{
		PlayerOrigin, 	// Keep the player's current height.
		StackTop, 		// Top of the ladder stack.
		Rung 			// Snap to the rung nearest the player.
	};

	const auto LadderMountedPlayerStates = std::vector<int>
	{
		LS_LADDER_IDLE,
		LS_LADDER_UP,
		LS_LADDER_DOWN,
		LS_LADDER_SWITCH_SIDE_LEFT,
		LS_LADDER_SWITCH_SIDE_RIGHT,
		LS_LADDER_HANG,
		LS_LADDER_HANG_UP,
		LS_LADDER_HANG_DOWN
	};
	const auto LadderRelatedPlayerStates = std::vector<int>
	{
		LS_LADDER_IDLE,
		LS_LADDER_UP,
		LS_LADDER_DOWN,
		LS_LADDER_SWITCH_SIDE_LEFT,
		LS_LADDER_SWITCH_SIDE_RIGHT,
		LS_LADDER_HANG,
		LS_LADDER_HANG_UP,
		LS_LADDER_HANG_DOWN,
		LS_LADDER_DISMOUNT_LEFT,
		LS_LADDER_DISMOUNT_RIGHT,
		LS_LADDER_DISMOUNT_TOP,
		LS_LADDER_DISMOUNT_BACK
	};
	const auto LadderGroundedMountPlayerStates = std::vector<int>
	{
		LS_IDLE,
		LS_TURN_LEFT_SLOW,
		LS_TURN_RIGHT_SLOW,
		LS_TURN_LEFT_FAST,
		LS_TURN_RIGHT_FAST,
		LS_WALK_FORWARD,
		LS_RUN_FORWARD
	};
	const auto LadderAirborneMountPlayerStates = std::vector<int>
	{
		LS_REACH,
		LS_JUMP_UP
	};
	const auto LadderWaterMountPlayerStates = std::vector<int>
	{
		LS_ONWATER_IDLE,
		LS_ONWATER_FORWARD,
		LS_ONWATER_BACK,
		LS_ONWATER_LEFT,
		LS_ONWATER_RIGHT
	};

	const auto LadderMountedOffset2D = Vector3i(0, 0, -LARA_RADIUS * 1.5f);

	const auto LadderMountedOffsetTopFront2D = Vector3i(0, 0, 137.0f);
	const auto LadderMountedOffsetTopBack2D = Vector3i(0, 0, 165.0f);
	const auto LadderInteractBounds2D = GameBoundingBox(
		-BLOCK(0.25f), BLOCK(0.25f),
		0, 0,
		-BLOCK(3 / 8.0f), BLOCK(3 / 8.0f));
	const auto LadderInteractBox2D = LadderInteractBounds2D.ToBoundingOrientedBox(Pose::Zero);

	// Side mount interaction box. Sits beside the ladder (local +X).
	const auto LadderInteractRightBounds2D = GameBoundingBox(
		BLOCK(0.25f), BLOCK(0.75f),
		-CLICK(2), -CLICK(1),
		-BLOCK(3 / 8.0f), 0);
	const auto LadderInteractRightBox2D = LadderInteractRightBounds2D.ToBoundingOrientedBox(Pose::Zero);

	// Side mount interaction box. Sits beside the ladder (local -X).
	const auto LadderInteractLeftBounds2D = GameBoundingBox(
		-BLOCK(0.75f), -BLOCK(0.25f),
		-CLICK(2), -CLICK(1),
		-BLOCK(3 / 8.0f), 0);
	const auto LadderInteractLeftBox2D = LadderInteractLeftBounds2D.ToBoundingOrientedBox(Pose::Zero);

	struct LadderMountShapeDef
	{
		Vector3i PosOffset;
		short FacingYaw;
		BoundingOrientedBox Box;
	};

	static LadderMountShapeDef GetLadderMountShapeDef(LadderMountShape shape)
	{
		switch (shape)
		{
		default:
		case LadderMountShape::Front:
			return LadderMountShapeDef{ LadderMountedOffset2D, 0, LadderInteractBox2D };

		case LadderMountShape::Left:
			return LadderMountShapeDef{ LadderMountedOffset2D + Vector3i(-BLOCK(0.25f), 0, 0), ANGLE(90.0f), LadderInteractLeftBox2D };

		case LadderMountShape::Right:
			return LadderMountShapeDef{ LadderMountedOffset2D + Vector3i(BLOCK(0.25f), 0, 0), ANGLE(-90.0f), LadderInteractRightBox2D };

		case LadderMountShape::TopFront:
			return LadderMountShapeDef{ LadderMountedOffsetTopFront2D, ANGLE(180.0f), LadderInteractBox2D };

		case LadderMountShape::TopBack:
			return LadderMountShapeDef{ LadderMountedOffsetTopBack2D, 0, LadderInteractBox2D };
		}
	}

	// A back-face basis is the front-face basis rotated 180 degrees about Y.
	static InteractionBasis MakeLadderMountBasis(LadderMountShape shape, LadderFace face)
	{
		auto def = GetLadderMountShapeDef(shape);

		if (face == LadderFace::Back)
		{
			def.PosOffset.x = -def.PosOffset.x;
			def.PosOffset.z = -def.PosOffset.z;
			def.Box.Center.x = -def.Box.Center.x;
			def.Box.Center.z = -def.Box.Center.z;
			def.FacingYaw = (short)(def.FacingYaw + ANGLE(180.0f));
		}

		auto yawMin = (short)(def.FacingYaw - LARA_GRAB_THRESHOLD);
		auto yawMax = (short)(def.FacingYaw + LARA_GRAB_THRESHOLD);

		return InteractionBasis(
			def.PosOffset,
			EulerAngles(0, def.FacingYaw, 0),
			def.Box,
			std::pair(
				EulerAngles(-PLAYER_MOUNT_LEAN_ANGLE_THRESHOLD, yawMin, -PLAYER_MOUNT_LEAN_ANGLE_THRESHOLD),
				EulerAngles(PLAYER_MOUNT_LEAN_ANGLE_THRESHOLD, yawMax, PLAYER_MOUNT_LEAN_ANGLE_THRESHOLD)));
	}

	// Bounds must be queried from the object rather than the item.
	static GameBoundingBox GetLadderBounds(const ItemInfo& ladderItem)
	{
		return GameBoundingBox(ladderItem.ObjectNumber);
	}

	static bool IsLadderItem(const ItemInfo& item)
	{
		return (item.ObjectNumber == ID_LADDER_ONE_SIDED ||
				item.ObjectNumber == ID_LADDER_DOUBLE_SIDED);
	}

	LadderObject::LadderObject(int itemNumber)
	{
		auto& ladderItem = g_Level.Items[itemNumber];
		auto bounds = GetLadderBounds(ladderItem);

		// A ladder attractor is a vertical segment through the centre of its bounding box.
		auto points = std::vector<Vector3>
		{
			Vector3(0.0f, (float)bounds.Y1, 0.0f),
			Vector3(0.0f, (float)bounds.Y2, 0.0f)
		};

		auto type = (ladderItem.ObjectNumber == ID_LADDER_DOUBLE_SIDED) ?
			AttractorType::LadderDoubleSided : AttractorType::Ladder;

		_attractor = AttractorObject(type, ladderItem.Pose.Position.ToVector3(), ladderItem.RoomNumber, ladderItem.Pose.Orientation.ToQuaternion(), points);
	}

	const AttractorObject& LadderObject::GetAttractor() const
	{
		return _attractor;
	}

	AttractorObject& LadderObject::GetAttractor()
	{
		return _attractor;
	}

	bool LadderObject::IsDoubleSided() const
	{
		return _attractor.IsLadderDoubleSided();
	}

	int LadderObject::GetHeight() const
	{
		return (int)round(_attractor.GetLength());
	}

	Vector3i LadderObject::GetBasePosition() const
	{
		return Vector3i(_attractor.GetIntersectionAtPathDistance(_attractor.GetLength()));
	}

	Vector3i LadderObject::GetTopPosition() const
	{
		return Vector3i(_attractor.GetIntersectionAtPathDistance(0.0f));
	}

	int LadderObject::GetAttachmentHeight(int positionY, int topOffset) const
	{
		constexpr int STEP = (int)LADDER_STEP_HEIGHT;

		// Never grab above the height where the top dismount can fire.
		int topGrabY = GetTopPosition().y + topOffset;
		int targetY = std::max(positionY, topGrabY);

		// Re-anchor the result to the grid.
		int output = (int)RoundToStep((float)targetY, (float)STEP);

		// Rounding can land above the permitted top (Y grows down), so clamp to the first grid step at or below it.
		int topStepY = (int)CeilToStep((float)topGrabY, (float)STEP);
		output = std::max(output, topStepY);

		// Global height. Callers convert it to the ladder item's space via (result - itemY).
		return output;
	}

	bool LadderObject::IsHeightWithin(int positionY) const
	{
		int topY = GetTopPosition().y;
		int baseY = GetBasePosition().y;

		return (positionY >= topY && positionY <= baseY);
	}

	float LadderObject::GetPathDistance(int positionY) const
	{
		int topY = GetTopPosition().y;
		return std::clamp((float)(positionY - topY), 0.0f, _attractor.GetLength());
	}

	int LadderObject::GetPositionY(float pathDist) const
	{
		return (int)round(_attractor.GetIntersectionAtPathDistance(pathDist).y);
	}

	LadderObject& GetLadderObject(const ItemInfo& item)
	{
		return (LadderObject&)item.Data;
	}

	void InitializeLadder(short itemNumber)
	{
		auto& ladderItem = g_Level.Items[itemNumber];

		ladderItem.Data = LadderObject(itemNumber);

		AddActiveItem(itemNumber);
	}

	static void DrawLadderDebug(ItemInfo& ladderItem)
	{
		auto bounds = GetLadderBounds(ladderItem);
		auto box = bounds.ToBoundingOrientedBox(ladderItem.Pose);
		g_Renderer.AddDebugBox(box, Vector4(0, 1, 0, 1), RendererDebugPage::None);
	}

	static void AttachPlayerToLadder(ItemInfo& interactor, ItemInfo& interactable, LadderMountContext context, LadderFace face,
		LadderAttachHeight height, int rungReach, const Vector3i& posOffset, const EulerAngles& orientOffset);

	static InteractionRoutine MakeLadderMountRoutine(int animNumber, LadderMountContext context, LadderFace face,
		LadderAttachHeight height, int rungReach, const Vector3i& posOffset, const EulerAngles& orientOffset, bool leavesWater, int blendFrameCount = 0)
	{
		return [animNumber, context, face, height, rungReach, posOffset, orientOffset, leavesWater, blendFrameCount](ItemInfo& interactor, ItemInfo& interactable)
		{
			SetAnimation(interactor, animNumber, 0, blendFrameCount);
			interactor.Animation.IsAirborne = false;

			// Attach to the ladder attractor only when the mount actually starts.
			AttachPlayerToLadder(interactor, interactable, context, face, height, rungReach, posOffset, orientOffset);

			// She is leaving the water to grab the ladder.
			if (leavesWater)
				GetLaraInfo(interactor).Control.WaterStatus = WaterStatus::Dry;
		};
	}

	struct LadderMountDef
	{
		LadderMountContext Context;
		LadderFace Face;
		int RequiredState;
		InteractionBasis Basis;
		InteractionRoutine Routine;
		InteractionType BasisType;
		LadderAttachHeight Height;
		int RungReach;
	};

	struct LadderMountParams
	{
		int RungReach = 0;
		int RequiredState = ANY_PLAYER_STATE;
		bool LeavesWater = false;
		int BlendFrameCount = 0;
	};

	static LadderMountDef Mount(LadderMountContext context, LadderMountShape shape, LadderFace face, int animNumber,
		InteractionType basisType, LadderAttachHeight height, const LadderMountParams& params = {})
	{
		auto basis = MakeLadderMountBasis(shape, face);
		auto orientOffset = basis.OrientOffset.value_or(EulerAngles::Identity);

		return LadderMountDef
		{
			context, face, params.RequiredState,
			basis,
			MakeLadderMountRoutine(animNumber, context, face, height, params.RungReach, basis.PosOffset, orientOffset, params.LeavesWater, params.BlendFrameCount),
			basisType, height, params.RungReach
		};
	}

	// Every ladder mount. Within a context, the first row whose interaction box contains the player wins.
	static const auto LadderMounts = []()
	{
		constexpr auto AIR_REACH = (int)(LARA_HEIGHT_STRETCH + LADDER_STEP_HEIGHT);
		constexpr auto WATER_REACH = (int)(LADDER_STEP_HEIGHT * 4);

		auto mounts = std::vector<LadderMountDef>{};

		// Air. Jump up and jump reach are told apart by player state.
		for (auto face : { LadderFace::Front, LadderFace::Back })
		{
			mounts.push_back(Mount(LadderMountContext::Air, LadderMountShape::Front, face,
				LA_LADDER_MOUNT_JUMP_UP, InteractionType::Latch, LadderAttachHeight::Rung,
				{ AIR_REACH, LS_JUMP_UP, false, 4 }));
			mounts.push_back(Mount(LadderMountContext::Air, LadderMountShape::Front, face,
				LA_LADDER_MOUNT_JUMP_REACH, InteractionType::Latch, LadderAttachHeight::Rung,
				{ AIR_REACH, LS_REACH }));
		}

		// Water.
		for (auto face : { LadderFace::Front, LadderFace::Back })
		{
			mounts.push_back(Mount(LadderMountContext::Water, LadderMountShape::Front, face,
				LA_LADDER_MOUNT_WATER, InteractionType::Latch, LadderAttachHeight::Rung,
				{ WATER_REACH, ANY_PLAYER_STATE, true }));
		}

		// Ground, over the top. Face is the face the player is standing on.
		for (auto face : { LadderFace::Front, LadderFace::Back })
		{
			mounts.push_back(Mount(LadderMountContext::Ground, LadderMountShape::TopFront, face,
				LA_LADDER_MOUNT_TOP_FRONT, InteractionType::Latch, LadderAttachHeight::StackTop));
			mounts.push_back(Mount(LadderMountContext::Ground, LadderMountShape::TopBack, face,
				LA_LADDER_MOUNT_TOP_BACK, InteractionType::Latch, LadderAttachHeight::StackTop));
		}

		// Ground, regular mounts.
		for (auto face : { LadderFace::Front, LadderFace::Back })
		{
			mounts.push_back(Mount(LadderMountContext::Ground, LadderMountShape::Front, face,
				LA_LADDER_MOUNT_FRONT, InteractionType::Smooth, LadderAttachHeight::PlayerOrigin));
		}

		for (auto face : { LadderFace::Front, LadderFace::Back })
		{
			mounts.push_back(Mount(LadderMountContext::Ground, LadderMountShape::Left, face,
				LA_LADDER_MOUNT_LEFT, InteractionType::Latch, LadderAttachHeight::Rung));
			mounts.push_back(Mount(LadderMountContext::Ground, LadderMountShape::Right, face,
				LA_LADDER_MOUNT_RIGHT, InteractionType::Latch, LadderAttachHeight::Rung));
		}

		return mounts;
	}();

	static bool TestLadderMount(const ItemInfo& ladderItem, const ItemInfo& playerItem, LadderMountContext context)
	{
		const auto& player = GetLaraInfo(playerItem);

		// 1) Check ladder usability.
		if (ladderItem.Flags & IFLAG_INVISIBLE)
			return false;

		// 2) Check hand status.
		if (player.Control.HandStatus != HandStatus::Free)
			return false;

		// 3) Test active player state for the requested mount context.
		switch (context)
		{
		default:
		case LadderMountContext::Ground:
			if (!TestState(playerItem.Animation.ActiveState, LadderGroundedMountPlayerStates))
				return false;
			break;

		case LadderMountContext::Air:
			if (!playerItem.Animation.IsAirborne ||
				!TestState(playerItem.Animation.ActiveState, LadderAirborneMountPlayerStates))
			{
				return false;
			}
			break;

		case LadderMountContext::Water:
			if (player.Control.WaterStatus != WaterStatus::TreadWater ||
				!TestState(playerItem.Animation.ActiveState, LadderWaterMountPlayerStates) ||
				!GetLadderObject(ladderItem).IsHeightWithin(playerItem.Pose.Position.y))
			{
				return false;
			}
			break;
		}

		// 4) Test for input action.
		bool isInteracting = (context == LadderMountContext::Ground &&
			player.Control.IsMoving && player.Context.InteractedItem == ladderItem.Index);
		if (!isInteracting)
		{
			bool hasInput = (context == LadderMountContext::Air) ? IsHeld(In::Action) : IsClicked(In::Action);
			if (!hasInput)
				return false;
		}

		return true;
	}

	// The air grab snaps her onto the rung resolved by GetAttachmentHeight.
	static bool TestLadderAirGrabReach(const LadderObject& ladder, const ItemInfo& playerItem)
	{
		int attachmentY = ladder.GetAttachmentHeight(playerItem.Pose.Position.y, LARA_HEIGHT_STRETCH + LADDER_STEP_HEIGHT);

		return (abs(attachmentY - playerItem.Pose.Position.y) <= AIR_GRAB_SNAP_DIST_MAX);
	}

	// Front is the ladder's local +Z side. A one-sided ladder can only be mounted from the front.
	static LadderFace GetPlayerFace(const ItemInfo& ladderItem, const ItemInfo& playerItem)
	{
		if (!GetLadderObject(ladderItem).IsDoubleSided())
			return LadderFace::Front;

		auto deltaPos = (playerItem.Pose.Position - ladderItem.Pose.Position).ToVector3();
		auto invRotMatrix = ladderItem.Pose.Orientation.ToRotationMatrix().Invert();
		auto relPos = Vector3::Transform(deltaPos, invRotMatrix);

		return (relPos.z > 0.0f) ? LadderFace::Front : LadderFace::Back;
	}

	static const LadderMountDef* FindLadderMountInContext(const ItemInfo& ladderItem, const ItemInfo& playerItem,
		LadderMountContext context)
	{
		auto bounds = GameBoundingBox(&ladderItem);

		// A hang grab holds the lowest rung with her hands while her feet dangle a full stretch height.
		int extensionY2 = (context == LadderMountContext::Air) ?
			(int)(bounds.Y2 + LARA_HEIGHT_STRETCH - LADDER_STEP_HEIGHT) :
			(int)(bounds.Y2 + LADDER_STEP_HEIGHT);
		auto extensionBox = GameBoundingBox(0, 0, bounds.Y1, extensionY2, 0, 0).ToBoundingOrientedBox(Pose::Zero);

		auto& ladder = GetLadderObject(ladderItem);

		if (context == LadderMountContext::Air && !TestLadderAirGrabReach(ladder, playerItem))
			return nullptr;

		bool isDoubleSided = ladder.IsDoubleSided();
		bool isNearTop = (abs(playerItem.Pose.Position.y - ladder.GetTopPosition().y) <= LADDER_STEP_HEIGHT);
		auto playerFace = GetPlayerFace(ladderItem, playerItem);

		for (const auto& mount : LadderMounts)
		{
			if (mount.Context != context)
				continue;

			if (mount.Face == LadderFace::Back && !isDoubleSided)
				continue;

			if (mount.RequiredState != ANY_PLAYER_STATE &&
				mount.RequiredState != playerItem.Animation.ActiveState)
			{
				continue;
			}

			// Top mounts only apply near the top, from the face the player is standing on.
			if (mount.Height == LadderAttachHeight::StackTop &&
				(!isNearTop || mount.Face != playerFace))
			{
				continue;
			}

			if (TestInteraction(playerItem, ladderItem, mount.Basis, extensionBox))
				return &mount;
		}

		return nullptr;
	}

	// The first context the player qualifies for is the only one considered.
	static const LadderMountDef* FindLadderMount(const ItemInfo& ladderItem, const ItemInfo& playerItem)
	{
		for (auto context : { LadderMountContext::Air, LadderMountContext::Water, LadderMountContext::Ground })
		{
			if (!TestLadderMount(ladderItem, playerItem, context))
				continue;

			// A jump may catch a rung while still rising, but a falling grab must be descending.
			if (context == LadderMountContext::Air && playerItem.Animation.Velocity.y <= 0.0f)
				return nullptr;

			return FindLadderMountInContext(ladderItem, playerItem, context);
		}

		return nullptr;
	}

	// Resolve the vertical attach offset in the ladder item's space.
	static std::optional<int> GetLadderMountOffsetY(const LadderObject& ladder, const ItemInfo& ladderItem,
		const ItemInfo& playerItem, LadderMountContext context, LadderAttachHeight height, int rungReach)
	{
		switch (height)
		{
		case LadderAttachHeight::PlayerOrigin:
			return (playerItem.Pose.Position.y - ladderItem.Pose.Position.y);

		case LadderAttachHeight::StackTop:
			return (ladder.GetTopPosition().y - ladderItem.Pose.Position.y);

		case LadderAttachHeight::Rung:
		{
			int attachmentY = ladder.GetAttachmentHeight(playerItem.Pose.Position.y, rungReach);

			// Water mounts must not push the player below the surface.
			if (context == LadderMountContext::Water && attachmentY > playerItem.Pose.Position.y)
				return std::nullopt;

			return (attachmentY - ladderItem.Pose.Position.y);
		}
		}

		return std::nullopt;
	}

	static void AttachPlayerToLadder(ItemInfo& interactor, ItemInfo& interactable, LadderMountContext context, LadderFace face,
		LadderAttachHeight height, int rungReach, const Vector3i& posOffset, const EulerAngles& orientOffset)
	{
		auto& player = GetLaraInfo(interactor);
		auto& ladder = GetLadderObject(interactable);
		auto& attrac = ladder.GetAttractor();

		auto offsetY = GetLadderMountOffsetY(ladder, interactable, interactor, context, height, rungReach);
		if (!offsetY.has_value())
			return;

		auto bounds = GameBoundingBox(&interactable);
		int offsetZ = (face == LadderFace::Front) ? bounds.Z1 : bounds.Z2;

		int worldY = interactable.Pose.Position.y + *offsetY;
		float pathDist = ladder.GetPathDistance(worldY);
		auto relPosOffset = Vector3((float)posOffset.x, 0.0f, (float)(posOffset.z + offsetZ));

		// Preserve the current pose offset relative to the attractor target so the mount is seamless.
		auto target = GetAttractorTargetPose(attrac, pathDist, relPosOffset, orientOffset);
		auto targetRotMatrix = target.Orientation.ToRotationMatrix();
		auto relDeltaPos = Vector3::Transform(interactor.Pose.Position.ToVector3() - target.Position.ToVector3(), targetRotMatrix.Invert());
		auto relDeltaOrient = interactor.Pose.Orientation - target.Orientation;

		player.Context.Attractor.Attach(interactor, attrac, pathDist, relPosOffset, orientOffset, relDeltaPos, relDeltaOrient);
		interactor.OffsetBlend.Clear();
		player.Context.InteractedItem = interactable.Index;
	}

	static bool IsLadderNearPlayer(const ItemInfo& playerItem, const ItemInfo& ladderItem)
	{
		if (ladderItem.RoomNumber == playerItem.RoomNumber)
			return true;

		const auto& room = g_Level.Rooms[playerItem.RoomNumber];
		return (std::find(room.NeighborRoomNumbers.begin(), room.NeighborRoomNumbers.end(), (int)ladderItem.RoomNumber) != room.NeighborRoomNumbers.end());
	}

	bool FindLadderAttractor(const ItemInfo& playerItem, LadderAttractorCandidate& candidate)
	{
		auto bestDistSq = FLT_MAX;
		auto found = false;
		auto playerPos = playerItem.Pose.Position.ToVector3();
		auto& room = g_Level.Rooms[playerItem.RoomNumber];

		auto testItem = [&](int itemNumber)
		{
			if (itemNumber < 0 || itemNumber >= (int)g_Level.Items.size())
				return;

			auto& item = g_Level.Items[itemNumber];
			if (!IsLadderItem(item) || (item.Flags & IFLAG_INVISIBLE))
				return;

			if (!IsLadderNearPlayer(playerItem, item))
				return;

			if (FindLadderMount(item, playerItem) == nullptr)
				return;

			auto& attrac = GetLadderObject(item).GetAttractor();
			auto closestPos = attrac.GetIntersectionAtPathDistance(attrac.GetPathDistance(playerPos));
			float distSq = Vector3::DistanceSquared(playerPos, closestPos);

			if (distSq < bestDistSq)
			{
				bestDistSq = distSq;
				candidate.Item = &item;
				candidate.Attractor = &attrac;
				found = true;
			}
		};

		for (int itemNumber : room.itemNumbers)
			testItem(itemNumber);

		for (int neighborRoomNumber : room.NeighborRoomNumbers)
		{
			if (neighborRoomNumber < 0 || neighborRoomNumber >= (int)g_Level.Rooms.size())
				continue;

			for (int itemNumber : g_Level.Rooms[neighborRoomNumber].itemNumbers)
				testItem(itemNumber);
		}

		return found;
	}

	static bool ApplyLadderMount(ItemInfo& ladderItem, ItemInfo& playerItem, const LadderMountDef& mount)
	{
		auto& player = *GetLaraInfo(&playerItem);

		// Avoid interference if already interacting.
		if (playerItem.OffsetBlend.IsActive)
			player.Context.InteractedItem = ladderItem.Index;

		auto offsetY = GetLadderMountOffsetY(GetLadderObject(ladderItem), ladderItem, playerItem, mount.Context, mount.Height, mount.RungReach);
		if (!offsetY.has_value())
			return false;

		auto bounds = GameBoundingBox(&ladderItem);
		int offsetZ = (mount.Face == LadderFace::Front) ? bounds.Z1 : bounds.Z2;

		auto extraPosOffset = Vector3i(0, *offsetY, offsetZ);
		SetInteraction(playerItem, ladderItem, mount.Basis, mount.Routine, mount.BasisType, extraPosOffset);

		player.Control.IsMoving = false;
		player.Control.HandStatus = HandStatus::Busy;

		return true;
	}

	static ItemInfo* FindLadderItemByAttractor(const AttractorObject& attrac)
	{
		for (int i = 0; i < (int)g_Level.Items.size(); i++)
		{
			auto& item = g_Level.Items[i];
			if (!IsLadderItem(item))
				continue;

			if (&GetLadderObject(item).GetAttractor() == &attrac)
				return &item;
		}

		return nullptr;
	}

	static ItemInfo* FindAdjacentLadder(const ItemInfo& currentItem, bool isAbove)
	{
		constexpr auto ALIGN_XZ_TOLERANCE = BLOCK(0.25f);
		constexpr auto ALIGN_YAW_TOLERANCE = ANGLE(5.0f);
		constexpr auto ALIGN_END_Y_TOLERANCE = (int)BLOCK(0.05f);

		const auto& currentLadder = GetLadderObject(currentItem);
		int currentEndY = isAbove ? currentLadder.GetTopPosition().y : currentLadder.GetBasePosition().y;
		auto& room = g_Level.Rooms[currentItem.RoomNumber];

		auto testItem = [&](int itemNumber) -> ItemInfo*
		{
			if (itemNumber < 0 || itemNumber >= (int)g_Level.Items.size())
				return nullptr;

			auto& item = g_Level.Items[itemNumber];
			if (item.Index == currentItem.Index || !IsLadderItem(item))
				return nullptr;

			int relX = item.Pose.Position.x - currentItem.Pose.Position.x;
			int relZ = item.Pose.Position.z - currentItem.Pose.Position.z;
			if (abs(relX) > ALIGN_XZ_TOLERANCE || abs(relZ) > ALIGN_XZ_TOLERANCE)
				return nullptr;

			bool isDoubleSidedPair = (item.ObjectNumber == ID_LADDER_DOUBLE_SIDED &&
				currentItem.ObjectNumber == ID_LADDER_DOUBLE_SIDED);
			int relYaw = Geometry::GetShortestAngle(item.Pose.Orientation.y, currentItem.Pose.Orientation.y);
			short flippedYaw = (short)(item.Pose.Orientation.y + ANGLE(180.0f));
			bool isYawAligned = (abs(relYaw) <= ALIGN_YAW_TOLERANCE ||
				(isDoubleSidedPair &&
					abs(Geometry::GetShortestAngle(flippedYaw, currentItem.Pose.Orientation.y)) <= ALIGN_YAW_TOLERANCE));
			if (!isYawAligned)
				return nullptr;

			const auto& ladder = GetLadderObject(item);
			int candidateEndY = isAbove ? ladder.GetBasePosition().y : ladder.GetTopPosition().y;
			if (abs(candidateEndY - currentEndY) <= ALIGN_END_Y_TOLERANCE)
				return &item;

			return nullptr;
		};

		for (int itemNumber : room.itemNumbers)
		{
			if (auto* item = testItem(itemNumber))
				return item;
		}

		for (int neighborRoomNumber : room.NeighborRoomNumbers)
		{
			if (neighborRoomNumber < 0 || neighborRoomNumber >= (int)g_Level.Rooms.size())
				continue;

			for (int itemNumber : g_Level.Rooms[neighborRoomNumber].itemNumbers)
			{
				if (auto* item = testItem(itemNumber))
					return item;
			}
		}

		return nullptr;
	}

	static void SyncLadderAttractorFace(ItemInfo& playerItem, AttractorObject& attrac, float pathDist)
	{
		constexpr auto SETTLE_DIST_SQ_MAX = 1.0f;

		if (!attrac.IsLadderDoubleSided())
			return;

		auto& attracData = GetLaraInfo(playerItem).Context.Attractor;

		// Only update the face once the mount has settled on the attractor.
		if (attracData.RelDeltaPos.LengthSquared() > SETTLE_DIST_SQ_MAX)
			return;

		auto attracPos = attrac.GetIntersectionAtPathDistance(pathDist);
		auto invRotMatrix = Matrix::CreateFromQuaternion(attrac.GetOrientation()).Invert();
		auto localPos = Vector3::Transform(playerItem.Pose.Position.ToVector3() - attracPos, invRotMatrix);

		if ((localPos.z > 0.0f) == (attracData.RelPosOffset.z > 0.0f))
			return;

		// Mirror the offset and facing to the other face of the ladder.
		attracData.RelPosOffset.x = -attracData.RelPosOffset.x;
		attracData.RelPosOffset.z = -attracData.RelPosOffset.z;
		attracData.RelOrientOffset.y = (short)(attracData.RelOrientOffset.y + ANGLE(180.0f));
		attracData.RelDeltaPos = Vector3::Zero;
		attracData.RelDeltaOrient = EulerAngles::Identity;
	}

	void UpdateLadderAttractor(ItemInfo& playerItem)
	{
		constexpr auto DELTA_LERP_ALPHA = 0.25f;

		auto& player = GetLaraInfo(playerItem);
		auto& attracData = player.Context.Attractor;

		if (attracData.Attractor == nullptr || !attracData.Attractor->IsLadder())
			return;

		// Transfer to an adjacent ladder attractor when crossing a segment boundary.
		auto& currentAttrac = *attracData.Attractor;
		int topY = (int)round(currentAttrac.GetIntersectionAtPathDistance(0.0f).y);
		int bottomY = (int)round(currentAttrac.GetIntersectionAtPathDistance(currentAttrac.GetLength()).y);
		int playerY = playerItem.Pose.Position.y;

		bool isAboveTop = (playerY < topY);
		bool isBelowBottom = (playerY > bottomY);

		if (isAboveTop || isBelowBottom)
		{
			auto* currentItem = FindLadderItemByAttractor(currentAttrac);
			if (currentItem != nullptr)
			{
				auto* adjacentItem = FindAdjacentLadder(*currentItem, isAboveTop);
				if (adjacentItem != nullptr)
				{
					auto& adjacentLadder = GetLadderObject(*adjacentItem);
					auto& adjacentAttrac = adjacentLadder.GetAttractor();
					float newPathDist = adjacentLadder.GetPathDistance(playerY);
					auto relPosOffset = attracData.RelPosOffset;
					auto relOrientOffset = attracData.RelOrientOffset;

					// Double-sided segments may be mirrored 180 degrees between stacked items.
					int relYaw = Geometry::GetShortestAngle(adjacentItem->Pose.Orientation.y, currentItem->Pose.Orientation.y);
					if (abs(relYaw) > ANGLE(90.0f))
					{
						relPosOffset.x = -relPosOffset.x;
						relPosOffset.z = -relPosOffset.z;
						relOrientOffset.y = (short)(relOrientOffset.y + ANGLE(180.0f));
					}

					attracData.Update(playerItem, adjacentAttrac, newPathDist, relPosOffset, relOrientOffset);
					player.Context.InteractedItem = adjacentItem->Index;
				}
			}
		}

		if (attracData.Attractor == nullptr)
			return;

		// Path distance follows the animated player height; the attractor resolves horizontal placement and orientation.
		auto& attrac = *attracData.Attractor;
		attracData.PathDistance = std::clamp(attrac.GetPathDistance(playerItem.Pose.Position.ToVector3()), 0.0f, attrac.GetLength());

		if (playerItem.Animation.ActiveState == LS_LADDER_IDLE ||
			playerItem.Animation.ActiveState == LS_LADDER_HANG)
		{
			SyncLadderAttractorFace(playerItem, attrac, attracData.PathDistance);
		}

		// Decay the residual mount offset.
		attracData.RelDeltaPos = Vector3::Lerp(attracData.RelDeltaPos, Vector3::Zero, DELTA_LERP_ALPHA);
		attracData.RelDeltaOrient = EulerAngles::Lerp(attracData.RelDeltaOrient, EulerAngles::Identity, DELTA_LERP_ALPHA);

		auto target = GetAttractorTargetPose(attrac, attracData.PathDistance, attracData.RelPosOffset, attracData.RelOrientOffset);
		auto deltaPos = Vector3::Transform(attracData.RelDeltaPos, target.Orientation.ToRotationMatrix());
		playerItem.Pose.Position = target.Position + Vector3i(deltaPos);
		playerItem.Pose.Orientation = target.Orientation + attracData.RelDeltaOrient;
		UpdateLaraRoom(&playerItem, 0);
	}

	void HandlePlayerLadderAttractor(ItemInfo& playerItem)
	{
		auto& player = GetLaraInfo(playerItem);
		auto& attracData = player.Context.Attractor;

		if (attracData.Attractor == nullptr || !attracData.Attractor->IsLadder())
			return;

		if (!TestState(playerItem.Animation.ActiveState, LadderRelatedPlayerStates))
			attracData.Detach(playerItem);
	}

	void RestoreLadderAttractor(ItemInfo& playerItem)
	{
		auto& player = GetLaraInfo(playerItem);

		if (!TestState(playerItem.Animation.ActiveState, LadderMountedPlayerStates))
			return;

		int itemNumber = player.Context.InteractedItem;
		if (itemNumber < 0 || itemNumber >= (int)g_Level.Items.size())
			return;

		auto& ladderItem = g_Level.Items[itemNumber];
		if (!IsLadderItem(ladderItem))
			return;

		auto& ladder = GetLadderObject(ladderItem);
		auto& attrac = ladder.GetAttractor();

		auto face = GetPlayerFace(ladderItem, playerItem);
		float pathDist = ladder.GetPathDistance(playerItem.Pose.Position.y);

		// Preserve the current local offset and facing relative to the ladder attractor.
		auto attracPos = attrac.GetIntersectionAtPathDistance(pathDist);
		auto invRotMatrix = Matrix::CreateFromQuaternion(attrac.GetOrientation()).Invert();
		auto localPos = Vector3::Transform(playerItem.Pose.Position.ToVector3() - attracPos, invRotMatrix);
		auto relPosOffset = Vector3(localPos.x, 0.0f, localPos.z);
		auto relOrientOffset = EulerAngles(0, (face == LadderFace::Front) ? 0 : ANGLE(180.0f), 0);

		player.Context.Attractor.Attach(playerItem, attrac, pathDist, relPosOffset, relOrientOffset, Vector3::Zero, EulerAngles::Identity);
	}

	void CollideLadder(short itemNumber, ItemInfo* playerItem, CollisionInfo* coll)
	{
		auto& ladderItem = g_Level.Items[itemNumber];

		if (g_Renderer.GetDebugPage() == RendererDebugPage::CollisionStats)
			DrawLadderDebug(ladderItem);

		g_Hud.InteractionHighlighter.Test(*playerItem, ladderItem);

		// Ladder states skip regular object collision.
		if (TestState(playerItem->Animation.ActiveState, LadderMountedPlayerStates) ||
			playerItem->Animation.ActiveState == LS_JUMP_BACK)
		{
			return;
		}

		// Find the nearest ladder attractor that matches a player mount.
		auto candidate = LadderAttractorCandidate{};
		if (FindLadderAttractor(*playerItem, candidate) && candidate.Item != nullptr)
		{
			auto mount = FindLadderMount(*candidate.Item, *playerItem);
			if (mount != nullptr)
			{
				candidate.Item->Data = LadderObject(candidate.Item->Index);

				if (ApplyLadderMount(*candidate.Item, *playerItem, *mount))
					return;
			}
		}

		// Player is not mounting the ladder; do regular object collision.
		ObjectCollision(itemNumber, playerItem, coll);
	}
}
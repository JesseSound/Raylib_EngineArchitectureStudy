#include "raylib.h"
#include "raymath.h"
#include "raygui.h"
#include <algorithm>
#include <vector>
#include <iostream>
#include <map>


#define MAX_WINDOW_HEIGHT 800
#define MAX_WINDOW_WIDTH 800    
#define MAX_FPS 60
#define MAX_BULLETS 30
#define MAX_ENTITIES 128
#define TESTING false	
constexpr float BALL_RADIUS = 25.0f;
constexpr Vector2 GRAVITY = { 0.0f, 19.6f };


enum BulletShape: int {
	NONE_BULLET,
	CIRCLE_BULLET,
	BOX_BULLET,
	CAPSULE_BULLET,
	PLANE_BULLET //LMFAO. The problem with extending a code base once a week is forgetting why something exists
};
enum EntityType {
	NONE_ENTITY,
	BULLET,
	TARGET,
	PILL,
	PLANE
};
enum Collider: int {
	NONE_SHAPE,
	CIRCLE,
	BOX,
	CAPSULE,
	FLAT_PLANE//breaking naming norm for peace of mind
};
struct Entity {
	Vector2 position{};
	Vector2 start_pos{};
	Vector2 end_pos{};
	Vector2 velocity{};
	
	float radius = 0.0f; // For circle entities, 0 init for safety
	Color color{};
	bool isActive = false;
	EntityType entity_type = NONE_ENTITY;
	Collider entity_collider_type = NONE_SHAPE;
	Vector2 size = {}; 
	Vector2 direction{};
	float capsule_half_length{};
	float capsule_length{};
	bool follows_mouse = false;
	std::string name{};
	bool apply_mtv = false;


  

};



// Game state enumeration for state machines
enum GameState {
	MAIN,
	GAME_WIN,
	GAME_LOSS
};

enum WeaponType {
	TARGETSHOT,
	WIDESHOT,
	
};

void SetupCalls() {
	// Setup any necessary calls or initializations here
    InitWindow(MAX_WINDOW_WIDTH, MAX_WINDOW_HEIGHT, "Made By Ur Mom");
    InitAudioDevice();
    SetTargetFPS(MAX_FPS);
}


RMAPI Vector2 Vector2ProjectPointLine(Vector2 point, Vector2 A, Vector2 B)
{
	Vector2 AB = (B - A);
	float t = Vector2DotProduct((point - A), AB) / Vector2DotProduct(AB, AB);
	return A + (AB * Clamp(t, 0.0f, 1.0f));
}
void NearestPointsOnLines(Vector2 bot1, Vector2 top1, Vector2 bot2, Vector2 top2, Vector2* nearestPoint1, Vector2* nearestPoint2) {

	

	{
		Vector2 A = Vector2ProjectPointLine(top1, bot2, top2);
		Vector2 B = Vector2ProjectPointLine(bot1, bot2, top2);
		Vector2 C = Vector2ProjectPointLine(A, bot1, top1);
		Vector2 D = Vector2ProjectPointLine(B, bot1, top1);
		*nearestPoint1 = Vector2LengthSqr(A - C) < Vector2LengthSqr(B - D) ? C : D; //Point on line 1 nearest to line 2
	}


	{
		Vector2 A = Vector2ProjectPointLine(top2, bot1, top1);
		Vector2 B = Vector2ProjectPointLine(bot2, bot1, top1);
		Vector2 C = Vector2ProjectPointLine(A, bot2, top2);
		Vector2 D = Vector2ProjectPointLine(B, bot2, top2);
		*nearestPoint2 = Vector2LengthSqr(A - C) < Vector2LengthSqr(B - D) ? C : D; //Point on line 2 nearest to line 1
	}

	if (TESTING) {
		DrawLineEx(*nearestPoint1, *nearestPoint2, 2.0f, RED);
		DrawCircleV(*nearestPoint1, 5.0f, GREEN);
		DrawCircleV(*nearestPoint2, 5.0f, BLUE);
	}
	

}
//save typing time by making code reusable 
Rectangle BoxBoundsMath(Entity& boxEntity) {
	return { boxEntity.position.x - boxEntity.size.x / 2, boxEntity.position.y - boxEntity.size.y / 2, boxEntity.size.x, boxEntity.size.y };
}


void NearestVerticesOnBoxToCapsule(Entity& boxEntity, Entity& capsuleEntity, Vector2* nearestVertex, Vector2* nearestPointOnCapsule) {
	// Calculate the top and bottom points of the capsule
	Vector2 top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;
	Vector2 bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;
	// Get the box bounds
	Rectangle boxBounds = BoxBoundsMath(boxEntity);
	// Find the nearest point on the capsule to the box
	Vector2 closestPointOnCapsule = Vector2ProjectPointLine(boxEntity.position, bottom, top);
	//Give me some vertices to work with
	Vector2 vertices[4] = {
	  { boxBounds.x, boxBounds.y },
	  { boxBounds.x + boxBounds.width, boxBounds.y },
	  { boxBounds.x + boxBounds.width, boxBounds.y + boxBounds.height },
	  { boxBounds.x, boxBounds.y + boxBounds.height }
	};

	float nearestDistanceSquared = FLT_MAX;

	for (int i = 0; i < 4; i++) {

		Vector2 projectedPoint =
			Vector2ProjectPointLine(vertices[i], bottom, top);

		float distanceSquared =
			Vector2DistanceSqr(vertices[i], projectedPoint);

		if (distanceSquared < nearestDistanceSquared) {
			nearestDistanceSquared = distanceSquared;
			*nearestVertex = vertices[i];
			*nearestPointOnCapsule = projectedPoint;
		}
	}

}

//seperated due to length
bool CheckCapsuleBox(Entity& capsuleEntity, Entity& boxEntity) {

	Vector2 top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;

	Vector2 bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;

	Rectangle box = BoxBoundsMath(boxEntity);

	Vector2 boxMin = { box.x, box.y };
	Vector2 boxMax = { box.x + box.width, box.y + box.height };

	Vector2 nearestVertex;
	Vector2 nearestCapsulePoint;

	NearestVerticesOnBoxToCapsule(boxEntity,capsuleEntity,&nearestVertex,&nearestCapsulePoint);

	float minDistanceSquared = Vector2DistanceSqr(nearestVertex, nearestCapsulePoint);

	
	Vector2 closestTop = Vector2Clamp(top, boxMin, boxMax);
	Vector2 closestBottom = Vector2Clamp(bottom, boxMin, boxMax);

	minDistanceSquared = std::min(minDistanceSquared,Vector2DistanceSqr(top, closestTop));

	minDistanceSquared = std::min(minDistanceSquared,Vector2DistanceSqr(bottom, closestBottom));

	
	if (CheckCollisionPointRec(top, box) ||CheckCollisionPointRec(bottom, box)) {
		return true;
	}

	Vector2 corners[4] = {
		{ box.x, box.y },
		{ box.x + box.width, box.y },
		{ box.x + box.width, box.y + box.height },
		{ box.x, box.y + box.height }
	};

	for (int i = 0; i < 4; i++) {
		Vector2 intersection;

		if (CheckCollisionLines(bottom, top,corners[i], corners[(i + 1) % 4],&intersection)) {
			return true;
		}
	}

	
	return minDistanceSquared <=capsuleEntity.radius * capsuleEntity.radius;
}


bool CollideWithGround(const Vector2& position, const Rectangle& ground) {
	return (position.y + BALL_RADIUS >= ground.y);
}


// Setting Up Function Tables. I 

void CircleBoxCollision(Entity& circleEntity, Entity& boxEntity, Vector2* mtv) {

	if (!circleEntity.apply_mtv && !boxEntity.apply_mtv) {
		circleEntity.isActive = false;
		boxEntity.isActive = false;
		return;
	}
	// Box positions represent their centers.
	Rectangle box = BoxBoundsMath(boxEntity);

	Vector2 boxMin = { box.x, box.y };
	Vector2 boxMax = { box.x + box.width, box.y + box.height };

	Vector2 closestPoint = Vector2Clamp(
		circleEntity.position, boxMin, boxMax
	);

	Vector2 difference = Vector2Subtract(
		circleEntity.position, closestPoint
	);

	float distanceSquared = Vector2LengthSqr(difference);
	float radius = circleEntity.radius;

	if (distanceSquared > radius * radius) {
		return;
	}



	Vector2 direction{};
	float overlap = 0.0f;

	if (distanceSquared > 0.0f) {
		float distance = sqrtf(distanceSquared);
		direction = Vector2Scale(difference, 1.0f / distance);
		overlap = radius - distance;
	}
	else {

		float nearestFace = circleEntity.position.x - boxMin.x;
		direction = { -1.0f, 0.0f };

		float right = boxMax.x - circleEntity.position.x;
		if (right < nearestFace) {
			nearestFace = right;
			direction = { 1.0f, 0.0f };
		}

		float top = circleEntity.position.y - boxMin.y;
		if (top < nearestFace) {
			nearestFace = top;
			direction = { 0.0f, -1.0f };
		}

		float bottom = boxMax.y - circleEntity.position.y;
		if (bottom < nearestFace) {
			nearestFace = bottom;
			direction = { 0.0f, 1.0f };
		}

		overlap = nearestFace + radius;
	}

	Vector2 correction = Vector2Scale(direction, overlap);

	if (mtv != nullptr) {
		*mtv = correction;
	}

	bool moveBoth = circleEntity.apply_mtv && boxEntity.apply_mtv;
	Vector2 movement = Vector2Scale(correction,  1.0f);

	if (circleEntity.apply_mtv) {
		circleEntity.position = circleEntity.position + movement; 
		circleEntity.velocity *= 1;
	}

	if (boxEntity.apply_mtv) {
		boxEntity.position = boxEntity.position - movement;
		circleEntity.velocity *= 1;
	}
}
void CircleCircleCollision(Entity& circleEntityA, Entity& circleEntityB, Vector2* mtv) {
	if (!circleEntityA.apply_mtv && !circleEntityB.apply_mtv) {
		
		if (CheckCollisionCircles(circleEntityA.position, circleEntityA.radius, circleEntityB.position, circleEntityB.radius)) {
			circleEntityA.isActive = false;
			circleEntityB.isActive = false;
		}
		
	} else{ 
		float distance = Vector2Distance(circleEntityA.position, circleEntityB.position);
		float radiiSum = circleEntityA.radius + circleEntityB.radius;
		Vector2 mtv_direction = Vector2Subtract(circleEntityA.position, circleEntityB.position);
		if (Vector2Length(mtv_direction) > 0) {
			mtv_direction = Vector2Normalize(mtv_direction);
		}
		float magnitude = radiiSum - distance;
		bool collision = distance < radiiSum;
		if (collision && mtv != nullptr) {
			*mtv = Vector2Scale(mtv_direction, magnitude);
			circleEntityA.position = circleEntityA.position + *mtv;
			circleEntityB.position = circleEntityB.position - *mtv;
			circleEntityA.velocity *= -1;
			circleEntityB.velocity *= -1;
		}
	}
}
void BoxBoxCollision(Entity& boxEntityA, Entity& boxEntityB, Vector2* mtv) {

	if (CheckCollisionRecs(BoxBoundsMath(boxEntityA), BoxBoundsMath(boxEntityB))) {
		if (!boxEntityA.apply_mtv && !boxEntityB.apply_mtv) {
			boxEntityA.isActive = false;
			boxEntityB.isActive = false;
		}
		else {
			Vector2 difference = Vector2Subtract(boxEntityA.position, boxEntityB.position);

			float overlapX = (boxEntityA.size.x + boxEntityB.size.x) * 0.5f - fabsf(difference.x);
			float overlapY = (boxEntityA.size.y + boxEntityB.size.y) * 0.5f - fabsf(difference.y);

			Vector2 correction{};

			if (overlapX < overlapY) {
				correction.x = difference.x < 0.0f ? -overlapX : overlapX;
			}
			else {
				correction.y = difference.y < 0.0f ? -overlapY : overlapY;
			}

			if (mtv != nullptr) {
				*mtv = correction;
			}
			Vector2 movement = Vector2Scale(correction, 1.0f);
			boxEntityA.position = boxEntityA.position + movement;
			boxEntityB.position = boxEntityB.position- movement;
			boxEntityA.velocity *= -1;
			boxEntityB.velocity *= -1;
		}
	}
}

void CapsuleCapsuleCollision(Entity& capsuleEntityA, Entity& capsuleEntityB, Vector2* mtv) {

	Vector2 topA = capsuleEntityA.position + capsuleEntityA.direction * capsuleEntityA.capsule_half_length;
	Vector2 bottomA = capsuleEntityA.position - capsuleEntityA.direction * capsuleEntityA.capsule_half_length;
	Vector2 topB = capsuleEntityB.position + capsuleEntityB.direction * capsuleEntityB.capsule_half_length;
	Vector2 bottomB = capsuleEntityB.position - capsuleEntityB.direction * capsuleEntityB.capsule_half_length;
	Vector2 np1 = capsuleEntityA.position;
	Vector2 np2 = capsuleEntityB.position;
	NearestPointsOnLines(bottomA, topA, bottomB, topB, &np1, &np2);
	
	if (CheckCollisionCircles(np1, capsuleEntityA.radius, np2, capsuleEntityB.radius)) {
		if (capsuleEntityA.apply_mtv && capsuleEntityB.apply_mtv && mtv != nullptr) {
			Vector2 mtv_direction = np1 - np2;
			if (Vector2Length(mtv_direction) > 0) {
				mtv_direction = Vector2Normalize(mtv_direction);
			}
			float distance = Vector2Distance(np1, np2);
			float radiiSum = capsuleEntityA.radius + capsuleEntityB.radius;
			float magnitude = radiiSum - distance;
			*mtv = Vector2Scale(mtv_direction, magnitude);
			capsuleEntityA.position = capsuleEntityA.position + *mtv;
			capsuleEntityB.position = capsuleEntityB.position- *mtv;
			capsuleEntityA.velocity *= -1;
			capsuleEntityB.velocity *= -1;
		}
		else {
			capsuleEntityA.isActive = false;
			capsuleEntityB.isActive = false;
		}
	}
}



void CapsuleBoxCollision(Entity& capsuleEntity, Entity& boxEntity, Vector2* mtv) {

	
	if (CheckCapsuleBox(capsuleEntity, boxEntity)) {
		if (!capsuleEntity.apply_mtv && !boxEntity.apply_mtv) {
			capsuleEntity.isActive = false;
			boxEntity.isActive = false;
			return;
		}
		else {
			Vector2 top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;
			Vector2 bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;

			Rectangle box = BoxBoundsMath(boxEntity);
			Vector2 boxMin = { box.x, box.y };
			Vector2 boxMax = { box.x + box.width, box.y + box.height };

			bool insideBox = CheckCollisionPointRec(top, box) || CheckCollisionPointRec(bottom, box);

			Vector2 corners[4] = {
				{ boxMin.x, boxMin.y },
				{ boxMax.x, boxMin.y },
				{ boxMax.x, boxMax.y },
				{ boxMin.x, boxMax.y }
			};

			for (int i = 0; i < 4; i++) {
				Vector2 intersection{};

				if (CheckCollisionLines(bottom, top, corners[i], corners[(i + 1) % 4], &intersection)) {
					insideBox = true;
					break;
				}
			}

			Vector2 correction{};

			if (insideBox) {
				// Find the outside edges of the capsule.
				float capsuleLeft = std::min(top.x, bottom.x) - capsuleEntity.radius;
				float capsuleRight = std::max(top.x, bottom.x) + capsuleEntity.radius;
				float capsuleTop = std::min(top.y, bottom.y) - capsuleEntity.radius;
				float capsuleBottom = std::max(top.y, bottom.y) + capsuleEntity.radius;

				// Find the shortest push out through a box side.
				float overlap = capsuleRight - boxMin.x;
				Vector2 direction = { -1.0f, 0.0f };

				float right = boxMax.x - capsuleLeft;
				if (right < overlap) {
					overlap = right;
					direction = { 1.0f, 0.0f };
				}

				float up = capsuleBottom - boxMin.y;
				if (up < overlap) {
					overlap = up;
					direction = { 0.0f, -1.0f };
				}

				float down = boxMax.y - capsuleTop;
				if (down < overlap) {
					overlap = down;
					direction = { 0.0f, 1.0f };
				}

				correction = Vector2Scale(direction, overlap);
			}
			else {
				Vector2 nearestBoxPoint{};
				Vector2 nearestCapsulePoint{};

				NearestVerticesOnBoxToCapsule(boxEntity, capsuleEntity, &nearestBoxPoint, &nearestCapsulePoint);

				float minDistanceSqrd = Vector2DistanceSqr(nearestBoxPoint, nearestCapsulePoint);

				// Compare the top against the box
				Vector2 closestTop = Vector2Clamp(top, boxMin, boxMax);
				float topDistanceSquared = Vector2DistanceSqr(top, closestTop);

				if (topDistanceSquared < minDistanceSqrd) {
					minDistanceSqrd = topDistanceSquared;
					nearestBoxPoint = closestTop;
					nearestCapsulePoint = top;
				}

				// Compare the bottom against the box
				Vector2 closestBottom = Vector2Clamp(bottom, boxMin, boxMax);
				float bottomDistanceSquared = Vector2DistanceSqr(bottom, closestBottom);

				if (bottomDistanceSquared < minDistanceSqrd) {
					minDistanceSqrd = bottomDistanceSquared;
					nearestBoxPoint = closestBottom;
					nearestCapsulePoint = bottom;
				}

				if (minDistanceSqrd <= 0.0f) {
					return;
				}

				float distance = sqrtf(minDistanceSqrd);
				float overlap = capsuleEntity.radius - distance;

				if (overlap <= 0.0f) {
					return;
				}

				Vector2 direction = Vector2Scale(nearestCapsulePoint - nearestBoxPoint, 1.0f / distance);
				correction = Vector2Scale(direction, overlap);
			}

			//if i dont wrap it I get a "de-referencing nullptr" error??? 
			//wrap it before you tap it
			if (mtv != nullptr) {
				*mtv = correction;
			}
				Vector2 movement = Vector2Scale(correction, 0.5f);
				capsuleEntity.position = capsuleEntity.position + movement;
				capsuleEntity.velocity *= -1;
				boxEntity.position = boxEntity.position - movement;
				boxEntity.velocity *= -1;
		}
	}
}

void BoxCapsuleCollision(Entity& boxEntity, Entity& capsuleEntity, Vector2* mtv) {
	CapsuleBoxCollision(capsuleEntity, boxEntity, mtv);
}
void CircleCapsuleCollision(Entity& circleEntity, Entity& capsuleEntity, Vector2* mtv) {
	//1)
	Vector2 top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;
	//2)
	Vector2 bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;

	Vector2 closestPoint = Vector2ProjectPointLine(circleEntity.position, bottom, top);
	float distanceSquared = Vector2DistanceSqr(circleEntity.position, closestPoint);
	float radiiSum = circleEntity.radius + capsuleEntity.radius;
	if (distanceSquared <= radiiSum * radiiSum){



		float distance = sqrtf(distanceSquared);
		float overlap = radiiSum - distance;
		Vector2 mtv_direction = Vector2Normalize(Vector2Subtract(circleEntity.position, closestPoint));
		if (!capsuleEntity.apply_mtv && !circleEntity.apply_mtv) {
			circleEntity.isActive = false;
			capsuleEntity.isActive = false;
		}
		else
		{
			*mtv = Vector2Scale(mtv_direction, overlap);
			capsuleEntity.position = capsuleEntity.position - *mtv;
			circleEntity.position = circleEntity.position+ *mtv;
			capsuleEntity.velocity *= -1;
			circleEntity.velocity *= -1;
		}
	}
}
void CapsuleCircleCollision(Entity& capsuleEntity, Entity& circleEntity, Vector2* mtv) {
	CircleCapsuleCollision(circleEntity, capsuleEntity, mtv);
}
void BoxCircleCollision(Entity& boxEntity, Entity& circleEntity, Vector2* mtv) {
	CircleBoxCollision(circleEntity, boxEntity, mtv);
}
void HitTestNone(Entity& entityA, Entity& entityB, Vector2* mtv) {
	// No collision logic for NONE shape
	
}
void PlaneCircleCollision(Entity& planeEntity, Entity& circleEntity, Vector2* mtv) {
	// Implement collision logic between a plane and a circle here

	Vector2 AB = circleEntity.position - planeEntity.position;
	planeEntity.direction = Vector2Normalize(planeEntity.end_pos - planeEntity.start_pos);
	Vector2 plane_normal = { -planeEntity.direction.y, planeEntity.direction.x };
	float distance = Vector2DotProduct(AB, plane_normal);
	float magnitude = circleEntity.radius - distance;
	Vector2 mtv_direction = plane_normal * magnitude;
	if (distance < circleEntity.radius) {
		if (mtv != nullptr) {
			*mtv = mtv_direction;
		}
		if (circleEntity.apply_mtv) {

			circleEntity.position += mtv_direction;
			circleEntity.velocity *= -1.0f;
		}
	}
}

void PlaneBoxCollision(Entity& planeEntity, Entity& boxEntity, Vector2* mtv) {
	// Implement collision logic between a plane and a box here
	planeEntity.direction = Vector2Normalize(planeEntity.end_pos - planeEntity.start_pos);
	Vector2 plane_normal = { -planeEntity.direction.y, planeEntity.direction.x };

	Vector2 halfExtents = boxEntity.size * 0.5f;
	Vector2 P = plane_normal * Vector2LengthSqr(halfExtents);
	Vector2 point = boxEntity.position - P;

	Rectangle bounds = BoxBoundsMath(boxEntity);
	Vector2 boxMin = { bounds.x, bounds.y };
	Vector2 boxMax = {
		bounds.x + bounds.width,
		bounds.y + bounds.height
	};

	Vector2 proj = Vector2Clamp(point, boxMin, boxMax);

	Entity projectionCircle{}; //make circle collision entity to use existing circle-plane collision funcs
	projectionCircle.position = proj;
	projectionCircle.radius = 1.0f;
	projectionCircle.apply_mtv = false;
	Vector2 correction{};

	PlaneCircleCollision(planeEntity, projectionCircle, &correction);

	if (mtv != nullptr) {
		*mtv = correction;
	}

	if (boxEntity.apply_mtv && Vector2LengthSqr(correction) > 0.0f) {
		boxEntity.position += correction;
		boxEntity.velocity *= -1.0f;
	}
}
void PlaneCapsuleCollision(Entity& planeEntity, Entity& capsuleEntity, Vector2* mtv) {
	// Implement collision logic between a plane and a capsule here
	planeEntity.direction = Vector2Normalize(planeEntity.end_pos - planeEntity.start_pos);
	Vector2 plane_normal = { -planeEntity.direction.y, planeEntity.direction.x };
	Vector2 capsule_top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;
	Vector2 capsule_bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;
	float ma = Vector2DotProduct(capsule_top - planeEntity.position, plane_normal
	);

	float mb = Vector2DotProduct(capsule_bottom - planeEntity.position, plane_normal);
	float m = ma < mb ? ma : mb;
	
	
	float magnitude = capsuleEntity.radius - m;
	Vector2 mtv_direction = plane_normal * magnitude;
	if (m < capsuleEntity.radius) {
		if (mtv != nullptr) {
			*mtv = mtv_direction;
		}
		if (capsuleEntity.apply_mtv) {

			capsuleEntity.position += mtv_direction;
			capsuleEntity.velocity *= -1.0f;
		}
	}

}
void PlanePlaneCollision(Entity& planeEntity1, Entity& planeEntity2, Vector2* mtv) {
	// no need for this yet.
}
void CapsulePlaneCollision(Entity& capsuleEntity, Entity& planeEntity, Vector2* mtv) {
	PlaneCapsuleCollision(planeEntity, capsuleEntity, mtv);
}
void CirclePlaneCollision(Entity& circleEntity, Entity& planeEntity, Vector2* mtv) {
	PlaneCircleCollision(planeEntity, circleEntity, mtv);
}
void BoxPlaneCollision(Entity& boxEntity, Entity& planeEntity, Vector2* mtv) {
	PlaneBoxCollision(planeEntity, boxEntity, mtv);
}
using CollisionFunc = void(*)(Entity&, Entity&, Vector2* mtv);

CollisionFunc collisionFunctionTable[5][5] = {
	// NONE     CIRCLE                  BOX                  CAPSULE         PLANE
	{ HitTestNone, HitTestNone,          HitTestNone,       HitTestNone,               HitTestNone },       
	{ HitTestNone, CircleCircleCollision,  CircleBoxCollision,  CircleCapsuleCollision, CirclePlaneCollision }, // CIRCLE
	{ HitTestNone, BoxCircleCollision,     BoxBoxCollision,     BoxCapsuleCollision,    BoxPlaneCollision },    // BOX
	{ HitTestNone, CapsuleCircleCollision, CapsuleBoxCollision, CapsuleCapsuleCollision, CapsulePlaneCollision }, // CAPSULE
	{ HitTestNone, PlaneCircleCollision, PlaneBoxCollision, PlaneCapsuleCollision, PlanePlaneCollision } // PLANE
};

//Drawing functions for different entity shapes

void DrawNone(Entity& entity) {
	// No drawing logic for NONE shape
}

void DrawCircleEntity(Entity& entity) {
	DrawCircleV(entity.position, entity.radius, entity.color);
}

void DrawBoxEntity(Entity& entity) {
	DrawRectangleV(entity.position - entity.size / 2, entity.size, entity.color);
}
void DrawCapsuleEntity(Entity& entity) {
	

	float rotation_angle = Vector2Angle(Vector2UnitX, entity.direction) * RAD2DEG;

	Vector2 top = entity.position + entity.direction * entity.capsule_half_length;
	Vector2 bottom = entity.position - entity.direction * entity.capsule_half_length;
	
	

	Rectangle rec;
	rec.x = entity.position.x;
	rec.y = entity.position.y;
	rec.width = entity.capsule_half_length * 2.0f;
	rec.height = entity.radius * 2.0f;



	DrawRectanglePro(rec, { entity.capsule_half_length, entity.radius }, rotation_angle, entity.color);
	DrawCircleV(top, entity.radius, entity.color);
	DrawCircleV(bottom, entity.radius, entity.color);

	if (TESTING) {
		DrawLineEx(entity.position, top, entity.capsule_half_length *0.1f, BLACK);
		DrawLineEx(top, top + Vector2Rotate(entity.direction, 45.0f * DEG2RAD) * entity.radius, entity.radius * 0.1f, SKYBLUE);
		DrawCircleV(top, entity.radius * 0.25f, BLUE);
		DrawCircleV(bottom, entity.radius * 0.25f, BLUE);
	}

}
void DrawPlaneEntity(Entity& entity) {
	if (entity.follows_mouse) {
		entity.start_pos = entity.position - Vector2{ 800.0f, 0.0f };
		entity.end_pos = entity.position + Vector2{ 800.0f, 0.0f };
	}
	DrawLineEx(entity.start_pos, entity.end_pos, 2.0f, entity.color);
}


using DrawFunc = void(*)(Entity&);
DrawFunc drawFunctionTable[5] = {
	DrawNone,          // NONE
	DrawCircleEntity,  // CIRCLE
	DrawBoxEntity,     // BOX
	DrawCapsuleEntity, // CAPSULE
	DrawPlaneEntity    // PLANE
};





void SetUpTargets(std::vector<Entity>& targets, int max_targets,int remaining_targets = 0) {
	for (int i = remaining_targets; i < max_targets; i++) {
		Entity new_target;
		new_target.position = { static_cast<float>(GetRandomValue(200, MAX_WINDOW_WIDTH - 50)), static_cast<float>(GetRandomValue(50, 600)) };
		if (i < 5) {
			new_target.radius = GetRandomValue(20.0f, 40.0f);
			new_target.color = RED;
			new_target.entity_collider_type = CIRCLE;
		}
		else {
			new_target.size = { static_cast<float>(GetRandomValue(30, 60)), static_cast<float>(GetRandomValue(30, 60)) };
			new_target.color = BLUE;
			new_target.entity_collider_type = BOX;
		}
		new_target.entity_type = TARGET;
		new_target.isActive = true;
		targets.push_back(new_target);
	}
}


void SwapTestEntity(Entity& test_entity, Collider new_collider = NONE_SHAPE) { //auto define as none_shape so we never face issues lol

	/*if (new_collider == NONE_SHAPE) {
		std::cout << "Not a valid Option";
	}
	else {*/
		test_entity.entity_collider_type = new_collider;
		std::cout << test_entity.entity_collider_type;
	//}

}


struct GUIButtons {
	std::string button_text{};
	float width{};
	float height{};
	int array_pointer{};
	Vector2 size{};
	Vector2 position{};
	Rectangle box{};
	Collider collider_to_use{}; //assignment 1 specific but will be using some elite ball knowledge in a moment
	int gui_state = 0; // based on rayGUI
};

/*typedef enum {
	STATE_NORMAL = 0,
	STATE_FOCUSED,
	STATE_PRESSED,
	STATE_DISABLED
} GuiState;*/

//Spawn ball Pit

void SpawnBall(std::vector<Entity>& ballpit) {

	float rand_angle = GetRandomValue(0, 359) * DEG2RAD;


	Entity newEntity;
	newEntity.apply_mtv = true;
	newEntity.entity_collider_type = CIRCLE;
	newEntity.color = BLACK;
	newEntity.radius = 10.0f;
	newEntity.position = { GetScreenWidth() * 0.5f + cosf(rand_angle) * 50.0f, GetScreenHeight() * 0.5f + sinf(rand_angle) };
	newEntity.isActive = true;

	newEntity.velocity = { cosf(rand_angle) * 150.0f, sinf(rand_angle) * 150.0f}; 

	ballpit.push_back(newEntity);
	
}






int main()
{
	SetupCalls();


    
	std::vector<std::string> names = {
	"Alex",
	"Jordan",
	"Taylor",
	"Morgan",
	"Casey",
	"Riley",
	"Cameron",
	"Dylan",
	"Avery",
	"Logan",
	"Parker",
	"Quinn",
	"Blake",
	"Reese",
	"Jamie",
	"Skyler",
	"Charlie",
	"Dakota",
	"Rowan",
	"Finley"
	};



	// map because Elite Ball Knowledge
	//That Ball knowledge being how much you hate maps
	std::map<Collider, std::string> collider_to_map = { {NONE_SHAPE, "None"}, {CIRCLE, "Circle"}, {BOX, "Box"}, { CAPSULE, "Capsule" }, { FLAT_PLANE, "Plane" } };


	std::vector<Entity> all_entities;
	



	//GameState
	GameState game_state = MAIN;



	
	Entity user_test_entity;
		user_test_entity.position = { 400.0f, 400.0f };
		user_test_entity.radius = 20.0f;
		user_test_entity.color = GREEN;
		user_test_entity.entity_collider_type = NONE_SHAPE;
		user_test_entity.entity_type = BULLET;
		user_test_entity.isActive = true;
		user_test_entity.follows_mouse = true;
		user_test_entity.apply_mtv = true;
		user_test_entity.direction = Vector2Normalize({ 1.0f, 1.0f });
		user_test_entity.capsule_half_length = 30.0f;
		user_test_entity.capsule_length = 60.0f;
		user_test_entity.size = { 40.0f, 40.0f };
		user_test_entity.name = "SmileyUser";
		

	Entity in_place_entity;
	in_place_entity.position = { 100.0f, 30.0f };
	in_place_entity.radius = 25.0f;
	in_place_entity.color = RED;
	in_place_entity.entity_collider_type = CIRCLE;
	in_place_entity.entity_type = BULLET;
	in_place_entity.isActive = true;
	in_place_entity.follows_mouse = false;
	in_place_entity.apply_mtv = true;
	in_place_entity.direction = Vector2Normalize({ 1.0f, 1.0f });
	in_place_entity.capsule_half_length = 30.0f;
	in_place_entity.capsule_length = 60.0f;
	in_place_entity.size = { 40.0f, 40.0f };
	in_place_entity.name = "InPlaceObject";
	in_place_entity.start_pos = in_place_entity.position - Vector2{ 800.0f, 0.0f };
	in_place_entity.end_pos = in_place_entity.position + Vector2{ 800.0f, 0.0f };
	all_entities.push_back(user_test_entity);
	

	//all_entities.push_back(in_place_entity);
	all_entities.push_back(in_place_entity);




	//lets make some WALLS Baby
	// 
	Entity LeftWall;
	LeftWall.start_pos = { 5.0f, (float)GetScreenHeight() };
	LeftWall.end_pos = { 5.0f, 0.0f};
	LeftWall.color = BLACK;
	LeftWall.entity_collider_type = FLAT_PLANE;
	LeftWall.apply_mtv = false;
	LeftWall.isActive = true;
	LeftWall.name = "LeftWall";
	LeftWall.entity_type = PLANE;

	Entity RightWall;
	RightWall.start_pos = { (float)GetScreenWidth() - 5.0f, 0.0f };
	RightWall.end_pos = { (float)GetScreenWidth() - 5.0f, (float)GetScreenHeight() };
	RightWall.color = BLACK;
	RightWall.entity_collider_type = FLAT_PLANE;
	RightWall.apply_mtv = false;
	RightWall.isActive = true;
	RightWall.name = "RightWall";
	RightWall.entity_type = PLANE;
	Entity TopWall;
	TopWall.start_pos = { 0.0f, 5.0f };
	TopWall.end_pos = { (float)GetScreenWidth(), 5.0f };
	TopWall.color = BLACK;
	TopWall.entity_collider_type = FLAT_PLANE;
	TopWall.apply_mtv = false;
	TopWall.isActive = true;
	TopWall.name = "TopWall";
	TopWall.entity_type = PLANE;
	Entity BottomWall;	
	BottomWall.start_pos = { (float)GetScreenWidth(), (float)GetScreenHeight() - 5.0f };
	BottomWall.end_pos = { 0.0f, (float)GetScreenHeight() - 5.0f };
	BottomWall.color = BLACK;
	BottomWall.entity_collider_type = FLAT_PLANE;
	BottomWall.apply_mtv = false;
	BottomWall.isActive = true;
	BottomWall.name = "BottomWall";
	BottomWall.entity_type = PLANE;


	TopWall.position = (TopWall.start_pos + TopWall.end_pos) * 0.5f;
	BottomWall.position = (BottomWall.start_pos + BottomWall.end_pos) * 0.5f;
	LeftWall.position = (LeftWall.start_pos + LeftWall.end_pos) * 0.5f;
	RightWall.position = (RightWall.start_pos + RightWall.end_pos) * 0.5f;



	all_entities.push_back(TopWall);
	all_entities.push_back(BottomWall);
	all_entities.push_back(LeftWall);
	all_entities.push_back(RightWall);


	int user_test_entity_arrInd{};
	int inplace_test_entity_arrInd{};

	std::vector<GUIButtons> all_buttons;
	std::vector<GUIButtons> top_row;
	std::vector<GUIButtons> bot_row;
	all_buttons.resize(10);

	for (int i = 0; i < all_buttons.size(); i++) {
		GUIButtons& newButton = all_buttons[i];
		std::string append_letter{};
		newButton.height = 80.0f;
		newButton.width = 120.0f;
		if (i < 5) {
			newButton.position = { 50.0f + (i * 160), 20.0f };
			newButton.collider_to_use = (Collider)i;
			append_letter = " A";
			top_row.push_back(newButton);
		}
		else {
			newButton.position = { 50.0f + ((i-5) * 160), 100.0f };
			newButton.collider_to_use = (Collider)(i-5);
			append_letter = " B";
		}
		newButton.button_text = collider_to_map[newButton.collider_to_use] + append_letter;
		
		newButton.size = { newButton.width, newButton.height };
		newButton.box = { newButton.position.x,newButton.position.y, newButton.size.x, newButton.size.y };
		newButton.array_pointer = i; //I might use this later, not sure
		if (i < 5) { //bad coding but last minute decision
			top_row.push_back(newButton);
		}
		else {
			bot_row.push_back(newButton);
		}
	}


	float task_2_timer = 0.5f;



    while (!WindowShouldClose())
    {
		float dt = GetFrameTime();

	



		Vector2 mtv = Vector2Zeros;
		CollisionFunc collisionFunc = collisionFunctionTable[in_place_entity.entity_collider_type][all_entities[0].entity_collider_type];
		switch (game_state)
		{
		case MAIN:
			
			
			if (task_2_timer >= 0.0f) {
				task_2_timer -= dt;
				
			}
			if (task_2_timer <= 0.0f) {
				if (all_entities.size() <= MAX_ENTITIES) {
					SpawnBall(all_entities);
				
				}
				else {
					all_entities.erase(all_entities.begin() + 2); //THIS TECHNICALLY ERASES THE FIRST CREATED BALL IN THE BALL PiT WITHOUT DELETING THE USERTEST OBJECT
					SpawnBall(all_entities);
				}
				task_2_timer = 0.5f;
			}

			



			BeginDrawing();
			ClearBackground(WHITE);
			





			
			//mousePos needs to be done before collisions to avoid clipping

			for (Entity& entity : all_entities) {

				if (!entity.isActive)
					continue;

				if (entity.follows_mouse) {
					entity.position = GetMousePosition(); 
					continue;
				}
				else {
					entity.position += entity.velocity * dt;

					if (entity.position.x >= MAX_WINDOW_WIDTH || entity.position.x <= 0.0f) {
						entity.velocity.x *= -1;
					}

					if (entity.position.y >= MAX_WINDOW_HEIGHT || entity.position.y <= 0.0f) {
						entity.velocity.y *= -1;
					}
				}
				
			}


		//collision checking from previous labs but i use now
		for (int i = 0; i < all_entities.size(); ++i) {
			Entity& entityA = all_entities[i];
			if (!entityA.isActive) continue;
			for (int j = i + 1; j < all_entities.size(); ++j) {
				Entity& entityB = all_entities[j];
				if (!entityB.isActive) continue;
				Vector2 mtv = Vector2Zeros;
				CollisionFunc collisionFunc = collisionFunctionTable[entityA.entity_collider_type][entityB.entity_collider_type];
				if (collisionFunc) {
					collisionFunc(entityA, entityB, &mtv);
					
				}

				if (!entityA.isActive) break;
			}
		}


		




		//handleDrawing of entities using the draw function table
		for ( Entity& entity : all_entities){
			if (entity.isActive ) {
				drawFunctionTable[entity.entity_collider_type](entity);
				DrawText(TextFormat("%s", entity.name.c_str()), entity.position.x - 20, entity.position.y - 20, 10, BLACK);
			}
		}


		//tried to figure this out without nesting loops?
		//dock me marks see if i fight it 
		// they say AI can replace us but I'd love to see AI code like a monkey in heat getting dragged through broken glass and lemon juice
		drawFunctionTable[in_place_entity.entity_collider_type](in_place_entity);
 
		
		if (in_place_entity.isActive && all_entities[0].isActive && collisionFunc) {
			collisionFunc(in_place_entity, all_entities[0], &mtv);
		}





		//starting to feel less like elite ball knowledge
		for (GUIButtons& buttons : top_row) {
			GuiSetState(buttons.gui_state);
			if (GuiButton(buttons.box, buttons.button_text.c_str())) {
				//I call it "other" but really im just resetting everything lol
				for (GUIButtons& other : top_row) { 
					other.gui_state = STATE_NORMAL;
				}
				buttons.gui_state = STATE_PRESSED;
				SwapTestEntity(all_entities[0], buttons.collider_to_use); //Just have to pray to god that the user entity is ALWAYS the first thing in the array... which I guess it always will be. or create a separate array just for it... nah
				SwapTestEntity(user_test_entity, buttons.collider_to_use);
			};
		}
		for (GUIButtons& buttons : bot_row) {
			GuiSetState(buttons.gui_state);
			if (GuiButton(buttons.box, buttons.button_text.c_str())) {
				for (GUIButtons& other : bot_row) {
					other.gui_state = STATE_NORMAL;
				}
				buttons.gui_state = STATE_PRESSED;
				SwapTestEntity(in_place_entity, buttons.collider_to_use); //same prayers as before
				SwapTestEntity(all_entities[1], buttons.collider_to_use);
			};
		}



		std::erase_if(all_entities, [](const Entity& e) { return !e.isActive; });

		

        EndDrawing();


		break;

		//Main Game Loop End^^

		case GAME_WIN:
			BeginDrawing();

			
			EndDrawing();
			break;
		case GAME_LOSS:
			BeginDrawing();
			ClearBackground(WHITE);
			
			EndDrawing();
			break;
		default:
			break;
		}
    }

    CloseAudioDevice();
    CloseWindow();
    return 0;
}

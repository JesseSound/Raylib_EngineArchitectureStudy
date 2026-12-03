#include "raylib.h"
#include "raymath.h"
#include "raygui.h"
#include <algorithm>
#include <cassert>
#include <cfloat>
#include <cmath>
#include <string>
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


enum BulletShape : int {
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
enum Collider : int {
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
	float mass{};
	float inverse_mass{};
	float gravity_scale{};


	float restitution{}; // Coefficient of restitution for collision response
	float friction{}; // Coefficient of friction for collision response
};

struct EntityHit {
	Entity* a = nullptr;
	Entity* b = nullptr;
	Vector2 mtv = Vector2Zeros;
};
inline bool EntityIsMassInfinite(const Entity& entity) {
	return entity.inverse_mass <= EPSILON;
}

float CalculateInverseMass(float mass) {
	if (mass == 0.0f) {
		return 0.0f;
	}
	return 1.0f / mass;
} //stolen from https://github.com/gszauer/GamePhysicsCookbook/blob/master/Code/RigidbodyVolume.cpp
// Game state enumeration for state machines
enum GameState {
	MAIN,
	GAME_WIN,
	GAME_LOSS,
	FORCES
};

enum WeaponType {
	TARGETSHOT,
	WIDESHOT,

};

void SetupCalls() {
	// Setup any necessary calls or initializations here
	InitWindow(MAX_WINDOW_WIDTH, MAX_WINDOW_HEIGHT, "I apologize for one big code file AGAIN");
	InitAudioDevice();
	SetTargetFPS(MAX_FPS);
}


RMAPI Vector2 Vector2ProjectPointLine(Vector2 point, Vector2 A, Vector2 B)
{
	Vector2 AB = (B - A);
	float lengthSquared = Vector2DotProduct(AB, AB);
	if (lengthSquared == 0.0f) return A;
	float t = Vector2DotProduct((point - A), AB) / lengthSquared;
	return A + (AB * Clamp(t, 0.0f, 1.0f));
}
RMAPI Vector2 Vector2Tangent(Vector2 velocity, Vector2 normal)
{
	float proj = Vector2DotProduct(velocity, normal);
	return velocity - normal * proj;
}

void ApplyCollisionImpulse(Entity& a, Entity& b, Vector2 mtv) {
	// Slides 31-32: project the relative velocity onto the MTV direction.
	float inv_mass_sum = a.inverse_mass + b.inverse_mass;
	assert(inv_mass_sum > EPSILON);
	Vector2 n = Vector2Normalize(mtv);
	Vector2 vr = a.velocity - b.velocity;
	float proj_vn = Vector2DotProduct(vr, n);
	if (proj_vn > 0.0f) return;

	// Slide 33: normal impulse (bounce).
	float e = std::min(a.restitution, b.restitution);
	float j = -(1.0f + e) * proj_vn / inv_mass_sum;
	Vector2 impulse = n * j;
	a.velocity += impulse * a.inverse_mass;
	b.velocity -= impulse * b.inverse_mass;

	// Slides 35-37: friction uses the part of vr along the surface.
	Vector2 tangent = Vector2Tangent(vr, n);
	if (Vector2LengthSqr(tangent) <= EPSILON * EPSILON) return;
	tangent = Vector2Normalize(tangent);
	float jt = -Vector2DotProduct(vr, tangent) / inv_mass_sum;
	float f = sqrtf(a.friction * b.friction);
	jt = Clamp(jt, -j * f, j * f);
	Vector2 ti = tangent * jt;
	a.velocity += ti * a.inverse_mass;
	b.velocity -= ti * b.inverse_mass;
}

void ApplyCollisionMtv(Entity& a, Entity& b, Vector2 mtv) {
	// A is dynamic. Slide 16 gives it the full MTV against a static B.
	if (EntityIsMassInfinite(b)) {
		a.position += mtv;
	}
	else {
		a.position += mtv * 0.5f;
		b.position -= mtv * 0.5f;
	}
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
Rectangle BoxBoundsMath(const Entity& boxEntity) {
	return { boxEntity.position.x - boxEntity.size.x / 2, boxEntity.position.y - boxEntity.size.y / 2, boxEntity.size.x, boxEntity.size.y };
}


void NearestVerticesOnBoxToCapsule(const Entity& boxEntity, const Entity& capsuleEntity, Vector2* nearestVertex, Vector2* nearestPointOnCapsule) {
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
bool CheckCapsuleBox(const Entity& capsuleEntity, const Entity& boxEntity) {

	Vector2 top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;

	Vector2 bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;

	Rectangle box = BoxBoundsMath(boxEntity);

	Vector2 boxMin = { box.x, box.y };
	Vector2 boxMax = { box.x + box.width, box.y + box.height };

	Vector2 nearestVertex;
	Vector2 nearestCapsulePoint;

	NearestVerticesOnBoxToCapsule(boxEntity, capsuleEntity, &nearestVertex, &nearestCapsulePoint);

	float minDistanceSquared = Vector2DistanceSqr(nearestVertex, nearestCapsulePoint);


	Vector2 closestTop = Vector2Clamp(top, boxMin, boxMax);
	Vector2 closestBottom = Vector2Clamp(bottom, boxMin, boxMax);

	minDistanceSquared = std::min(minDistanceSquared, Vector2DistanceSqr(top, closestTop));

	minDistanceSquared = std::min(minDistanceSquared, Vector2DistanceSqr(bottom, closestBottom));


	if (CheckCollisionPointRec(top, box) || CheckCollisionPointRec(bottom, box)) {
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

		if (CheckCollisionLines(bottom, top, corners[i], corners[(i + 1) % 4], &intersection)) {
			return true;
		}
	}


	return minDistanceSquared <= capsuleEntity.radius * capsuleEntity.radius;
}


bool CollideWithGround(const Vector2& position, const Rectangle& ground) {
	return (position.y + BALL_RADIUS >= ground.y);
}


// Setting Up Function Tables. I 

// The table reports overlap and writes the MTV that moves its first entity out of the second.
bool CircleBoxCollision(const Entity& circleEntity, const Entity& boxEntity, Vector2& mtv) {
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
		return false;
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

	mtv = Vector2Scale(direction, overlap);
	return true;
}
bool CircleCircleCollision(const Entity& a, const Entity& b, Vector2& mtv) {
	Vector2 difference = a.position - b.position;
	float distance = Vector2Length(difference);
	float overlap = a.radius + b.radius - distance;
	if (overlap < 0.0f) return false;

	Vector2 direction = distance > 0.0f ? Vector2Normalize(difference) : Vector2UnitX;
	mtv = direction * overlap;
	return true;
}

bool BoxBoxCollision(const Entity& boxEntityA, const Entity& boxEntityB, Vector2& mtv) {
	if (!CheckCollisionRecs(BoxBoundsMath(boxEntityA), BoxBoundsMath(boxEntityB))) return false;
	Vector2 difference = Vector2Subtract(boxEntityA.position, boxEntityB.position);

	float overlapX = (boxEntityA.size.x + boxEntityB.size.x) * 0.5f - fabsf(difference.x);
	float overlapY = (boxEntityA.size.y + boxEntityB.size.y) * 0.5f - fabsf(difference.y);

	mtv = {};

	if (overlapX < overlapY) {
		mtv.x = difference.x < 0.0f ? -overlapX : overlapX;
	}
	else {
		mtv.y = difference.y < 0.0f ? -overlapY : overlapY;
	}

	return true;
}

bool CapsuleCapsuleCollision(const Entity& capsuleEntityA, const Entity& capsuleEntityB, Vector2& mtv) {
	Vector2 topA = capsuleEntityA.position + capsuleEntityA.direction * capsuleEntityA.capsule_half_length;
	Vector2 bottomA = capsuleEntityA.position - capsuleEntityA.direction * capsuleEntityA.capsule_half_length;
	Vector2 topB = capsuleEntityB.position + capsuleEntityB.direction * capsuleEntityB.capsule_half_length;
	Vector2 bottomB = capsuleEntityB.position - capsuleEntityB.direction * capsuleEntityB.capsule_half_length;
	Vector2 np1 = capsuleEntityA.position;
	Vector2 np2 = capsuleEntityB.position;
	NearestPointsOnLines(bottomA, topA, bottomB, topB, &np1, &np2);

	Vector2 difference = np1 - np2;
	float distance = Vector2Length(difference);
	float overlap = capsuleEntityA.radius + capsuleEntityB.radius - distance;
	if (overlap < 0.0f) return false;
	Vector2 direction = distance > 0.0f ? Vector2Normalize(difference) : Vector2UnitX;
	mtv = direction * overlap;
	return true;
}

bool CapsuleBoxCollision(const Entity& capsuleEntity, const Entity& boxEntity, Vector2& mtv) {
	if (!CheckCapsuleBox(capsuleEntity, boxEntity)) return false;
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

		mtv = Vector2Scale(direction, overlap);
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
			return false;
		}

		float distance = sqrtf(minDistanceSqrd);
		float overlap = capsuleEntity.radius - distance;

		if (overlap <= 0.0f) {
			return false;
		}

		Vector2 direction = Vector2Scale(nearestCapsulePoint - nearestBoxPoint, 1.0f / distance);
		mtv = Vector2Scale(direction, overlap);
	}

	return true;
}

bool CircleCapsuleCollision(const Entity& circleEntity, const Entity& capsuleEntity, Vector2& mtv) {
	Vector2 top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;
	Vector2 bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;
	Vector2 closestPoint = Vector2ProjectPointLine(circleEntity.position, bottom, top);
	Vector2 difference = circleEntity.position - closestPoint;
	float distance = Vector2Length(difference);
	float overlap = circleEntity.radius + capsuleEntity.radius - distance;
	if (overlap < 0.0f) return false;
	Vector2 direction = distance > 0.0f ? Vector2Normalize(difference)
		: Vector2Rotate(capsuleEntity.direction, PI * 0.5f);
	if (Vector2LengthSqr(direction) == 0.0f) direction = Vector2UnitX;
	mtv = direction * overlap;
	return true;
}
bool CirclePlaneCollision(const Entity& circleEntity, const Entity& planeEntity, Vector2& mtv) {
	Vector2 AB = circleEntity.position - planeEntity.position;
	Vector2 direction = Vector2Normalize(planeEntity.end_pos - planeEntity.start_pos);
	Vector2 plane_normal = { -direction.y, direction.x };
	float distance = Vector2DotProduct(AB, plane_normal);
	if (distance >= circleEntity.radius) return false;

	mtv = plane_normal * (circleEntity.radius - distance);
	return true;
}

bool BoxPlaneCollision(const Entity& boxEntity, const Entity& planeEntity, Vector2& mtv) {
	Vector2 direction = Vector2Normalize(planeEntity.end_pos - planeEntity.start_pos);
	Vector2 plane_normal = { -direction.y, direction.x };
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
	return CirclePlaneCollision(projectionCircle, planeEntity, mtv);
}

bool CapsulePlaneCollision(const Entity& capsuleEntity, const Entity& planeEntity, Vector2& mtv) {
	Vector2 direction = Vector2Normalize(planeEntity.end_pos - planeEntity.start_pos);
	Vector2 plane_normal = { -direction.y, direction.x };
	Vector2 top = capsuleEntity.position + capsuleEntity.direction * capsuleEntity.capsule_half_length;
	Vector2 bottom = capsuleEntity.position - capsuleEntity.direction * capsuleEntity.capsule_half_length;
	float ma = Vector2DotProduct(top - planeEntity.position, plane_normal);
	float mb = Vector2DotProduct(bottom - planeEntity.position, plane_normal);
	float distance = std::min(ma, mb);
	if (distance >= capsuleEntity.radius) return false;
	mtv = plane_normal * (capsuleEntity.radius - distance);
	return true;
}

using CollisionFunc = bool(*)(const Entity&, const Entity&, Vector2& mtv);

// Reuse the same shape math in the opposite table cell. The MTV changes sign when A and B swap.
template<CollisionFunc detect>
bool ReverseCollision(const Entity& a, const Entity& b, Vector2& mtv) {
	if (!detect(b, a, mtv)) return false;
	mtv *= -1.0f;
	return true;
}

bool HitTestNone(const Entity&, const Entity&, Vector2&) {
	return false;
}

CollisionFunc collisionFunctionTable[5][5] = {
	// Columns: NONE, CIRCLE, BOX, CAPSULE, PLANE
	{ HitTestNone, HitTestNone, HitTestNone, HitTestNone, HitTestNone },
	{ HitTestNone, CircleCircleCollision, CircleBoxCollision, CircleCapsuleCollision, CirclePlaneCollision }, // CIRCLE
	{ HitTestNone, ReverseCollision<CircleBoxCollision>, BoxBoxCollision, ReverseCollision<CapsuleBoxCollision>, BoxPlaneCollision }, // BOX
	{ HitTestNone, ReverseCollision<CircleCapsuleCollision>, CapsuleBoxCollision, CapsuleCapsuleCollision, CapsulePlaneCollision }, // CAPSULE
	{ HitTestNone, ReverseCollision<CirclePlaneCollision>, ReverseCollision<BoxPlaneCollision>, ReverseCollision<CapsulePlaneCollision>, HitTestNone } // PLANE
};

// MAIN keeps the previous labs' per-shape reactions. FORCES uses the slide 26 response.
void ResolveMainCollision(Entity& a, Entity& b) {
	Collider first = a.entity_collider_type;
	Collider second = b.entity_collider_type;
	Vector2 mtv{};
	CollisionFunc detect = collisionFunctionTable[first][second];
	if (!detect(a, b, mtv)) return;

	if (first == FLAT_PLANE || second == FLAT_PLANE) {
		Entity& body = first == FLAT_PLANE ? b : a;
		if (body.apply_mtv) {
			body.position += (first == FLAT_PLANE ? mtv * -1.0f : mtv);
			body.velocity *= -1.0f;
		}
		return;
	}

	if ((!a.apply_mtv && !b.apply_mtv) ||
		(first == CAPSULE && second == CAPSULE && (!a.apply_mtv || !b.apply_mtv))) {
		a.isActive = false;
		b.isActive = false;
		return;
	}

	if (first == CIRCLE && second == CIRCLE && Vector2LengthSqr(mtv) == 0.0f) return;
	if ((first == CIRCLE && second == BOX) || (first == BOX && second == CIRCLE)) {
		if (a.apply_mtv) a.position += mtv;
		if (b.apply_mtv) b.position -= mtv;
		return;
	}
	if ((first == CAPSULE && second == BOX) || (first == BOX && second == CAPSULE)) {
		mtv *= 0.5f;
	}
	a.position += mtv;
	b.position -= mtv;
	a.velocity *= -1.0f;
	b.velocity *= -1.0f;
}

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
		DrawLineEx(entity.position, top, entity.capsule_half_length * 0.1f, BLACK);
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





void SetUpTargets(std::vector<Entity>& targets, int max_targets, int remaining_targets = 0) {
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

	newEntity.velocity = { cosf(rand_angle) * 150.0f, sinf(rand_angle) * 150.0f };

	ballpit.push_back(newEntity);

}






// Reset the lab entities to their initial state, moved here from orevious lab code for better organization and clarity.
void ResetLabEntities(std::vector<Entity>& entities) {
	entities.clear();

	Entity force_plane;
	force_plane.position = { 400.0f, 600.0f };
	force_plane.start_pos = force_plane.position + Vector2{ 800.0f, 0.0f };
	force_plane.end_pos = force_plane.position - Vector2{ 800.0f, 0.0f };
	force_plane.entity_collider_type = FLAT_PLANE;
	force_plane.isActive = true;
	force_plane.color = BLACK;
	force_plane.inverse_mass = 0.0f;
	force_plane.restitution = 1.0f;
	force_plane.friction = 1.0f;
	entities.push_back(force_plane);

	Color colors[3] = { PURPLE, BLUE, RED };
	for (int i = 0; i < 3; ++i) {
		Entity ball;
		ball.entity_collider_type = CIRCLE;
		ball.isActive = true;
		ball.radius = BALL_RADIUS;
		ball.color = colors[i];
		ball.mass = 1.0f;
		ball.inverse_mass = CalculateInverseMass(ball.mass);
		ball.gravity_scale = 1.0f;
		entities.push_back(ball);
	}
}

void StartRestitutionTest(std::vector<Entity>& entities) {
	ResetLabEntities(entities);
	const float coefficients[3] = { 0.0f, 0.5f, 1.0f };
	for (int i = 0; i < 3; ++i) {
		Entity& ball = entities[i + 1];
		ball.position = { 200.0f + i * 200.0f, 300.0f };
		ball.velocity = { 0.0f, 50.0f };
		ball.restitution = coefficients[i];
		ball.name = TextFormat("e = %.1f", ball.restitution);
	}
}
//elite -- ball  -- knowleedge lmfao
void StartFrictionTest(std::vector<Entity>& entities) {
	ResetLabEntities(entities);
	const float coefficients[3] = { 0.0f, 2.0f, 5.0f };
	for (int i = 0; i < 3; ++i) {
		Entity& ball = entities[i + 1];

		ball.position = { 260.0f - i * 95.0f, entities[0].position.y - ball.radius };
		ball.velocity = { 150.0f, 0.0f };
		ball.friction = coefficients[i];
		ball.name = TextFormat("f = %.1f", ball.friction);
	}
}

void DetectLabCollisions(std::vector<Entity>& entities, std::vector<EntityHit>& hits) {
	hits.clear();
	for (size_t i = 0; i < entities.size(); ++i) {
		if (!entities[i].isActive) continue;
		for (size_t j = i + 1; j < entities.size(); ++j) {
			if (!entities[j].isActive) continue;
			EntityHit hit{ &entities[i], &entities[j] };
			if (EntityIsMassInfinite(*hit.a) && EntityIsMassInfinite(*hit.b)) continue;
			if (EntityIsMassInfinite(*hit.a)) std::swap(hit.a, hit.b);

			CollisionFunc collisionFunc = collisionFunctionTable[hit.a->entity_collider_type][hit.b->entity_collider_type];
			if (collisionFunc(*hit.a, *hit.b, hit.mtv) && Vector2LengthSqr(hit.mtv) > 0.0f) {
				hits.push_back(hit);
			}
		}
	}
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
	GameState game_state = FORCES;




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
	LeftWall.end_pos = { 5.0f, 0.0f };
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
		}
		else {
			newButton.position = { 50.0f + ((i - 5) * 160), 100.0f };
			newButton.collider_to_use = (Collider)(i - 5);
			append_letter = " B";
		}
		newButton.button_text = collider_to_map[newButton.collider_to_use] + append_letter;

		newButton.size = { newButton.width, newButton.height };
		newButton.box = { newButton.position.x,newButton.position.y, newButton.size.x, newButton.size.y };
		newButton.array_pointer = i;
	}
	auto first_bottom = std::partition(all_buttons.begin(), all_buttons.end(), [](const GUIButtons& button) {
		return button.array_pointer < 5;
		});
	top_row.assign(all_buttons.begin(), first_bottom);
	bot_row.assign(first_bottom, all_buttons.end());


	float task_2_timer = 0.5f;

	std::vector<Entity> force_entities;
	std::vector<EntityHit> hits;
	float plane_angle = 0.0f;
	StartRestitutionTest(force_entities);

	while (!WindowShouldClose())
	{
		float dt = GetFrameTime();

		if (IsKeyPressed(KEY_TAB)) {
			game_state = game_state == FORCES ? MAIN : FORCES;
		}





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
					ResolveMainCollision(entityA, entityB);

					if (!entityA.isActive) break;
				}
			}







			//handleDrawing of entities using the draw function table
			for (Entity& entity : all_entities) {
				if (entity.isActive) {
					drawFunctionTable[entity.entity_collider_type](entity);
					DrawText(TextFormat("%s", entity.name.c_str()), entity.position.x - 20, entity.position.y - 20, 10, BLACK);
				}
			}


			//tried to figure this out without nesting loops?
			//dock me marks see if i fight it 
			// they say AI can replace us but I'd love to see AI code like a monkey in heat getting dragged through broken glass and lemon juice
			drawFunctionTable[in_place_entity.entity_collider_type](in_place_entity);


			if (in_place_entity.isActive && all_entities[0].isActive) {
				ResolveMainCollision(in_place_entity, all_entities[0]);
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

		case FORCES: {
			if (IsKeyDown(KEY_Q)) plane_angle -= 60.0f * DEG2RAD * dt;
			if (IsKeyDown(KEY_E)) plane_angle += 60.0f * DEG2RAD * dt;
			Entity& force_plane = force_entities[0];
			Vector2 half_plane = Vector2Rotate({ 800.0f, 0.0f }, plane_angle);
			force_plane.start_pos = force_plane.position + half_plane;
			force_plane.end_pos = force_plane.position - half_plane;

			for (Entity& entity : force_entities) {
				if (!entity.isActive || EntityIsMassInfinite(entity)) continue;
				Vector2 gravity_force = GRAVITY * entity.mass * entity.gravity_scale;
				entity.velocity += (gravity_force / entity.mass) * dt;
				entity.position += entity.velocity * dt;
			}


			DetectLabCollisions(force_entities, hits);
			for (const EntityHit& hit : hits) {
				ApplyCollisionImpulse(*hit.a, *hit.b, hit.mtv);
				ApplyCollisionMtv(*hit.a, *hit.b, hit.mtv);
			}

			BeginDrawing();
			ClearBackground(WHITE);
			for (Entity& entity : force_entities) {
				drawFunctionTable[entity.entity_collider_type](entity);
				if (entity.entity_collider_type == CIRCLE) {
					DrawText(entity.name.c_str(), (int)(entity.position.x - entity.radius),
						(int)(entity.position.y - entity.radius - 20.0f), 16, entity.color);
				}
			}

			GuiSetState(STATE_NORMAL);
			if (GuiButton({ 20, 20, 150, 36 }, "Restitution Test")) {
				StartRestitutionTest(force_entities);
				plane_angle = 0.0f;
			}
			if (GuiButton({ 180, 20, 150, 36 }, "Friction Test")) {
				StartFrictionTest(force_entities);
				plane_angle = 0.0f;
			}
			EndDrawing();
			break;
		}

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

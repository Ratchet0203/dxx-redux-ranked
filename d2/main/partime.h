#ifndef PARTIME_H
#define PARTIME_H
#include "wall.h"
#include "fuelcen.h"

extern void calculateParTime();

#define MAX_OBJECTIVES 350 + MAX_WALLS // The highest number of par time objectives a level can have: 350 objects and 254 walls. Theoretically a Redux exclusive level could start with up to 1000 objects, but this would be impractical.

typedef struct
{
	int type;
	int ID;
	// What walls do we have to pass through to get to this? This is to make sure 2-opt doesn't make illegal swaps.
	ubyte prerequisites[MAX_WALLS / 2]; // We only need half the wall slots, since they're two sided and we only go one way.
	int num_prerequisites;
} partime_objective;

typedef struct parTime {
	double movementTime;
	double omittedMovementTime;
	partime_objective toDoList[MAX_OBJECTIVES];
	int toDoListSize;
	partime_objective doneList[MAX_OBJECTIVES];
	partime_objective secondaryDoneList[MAX_OBJECTIVES]; // A side list to keep track of blastable walls and ammo pickups, that doesn't interfere with Algo's path.
	int doneListSize;
	int doneListIndex;
	int secondaryDoneListSize;
	vms_vector lastPosition; // Tracks the last place algo went to within the same segment.

	// Matcen stuff.
	int matcenLives[MAX_ROBOT_CENTERS]; // We need to track how many times we trip matcens, since each one can only be tripped three times.
	double matcenLastTriggered[MAX_ROBOT_CENTERS]; // So Algo respects the cooldown matcens have.
	double matcenLastInteracted[MAX_ROBOT_CENTERS]; // How long since a matcen was last in range.
	double matcenQueuedBots[MAX_ROBOT_CENTERS]; // The amount of bots that are ready to spawn in this matcen (double to prevent loss of partial spawn window waits).
	double matcenSpawnedBots[MAX_ROBOT_CENTERS]; // The amount of bots already spawned and ready to fight.
	double matcenTime; // Total time spent clearing matcens for the level, for debug purposes.

	double energyTime;
	double simulatedEnergy; // What it sounds like.
	fix vulcanAmmo; // Also what it sounds like.
	double combatTime;
	// Info about the weapon algo currently has equipped.
	double energy_usage;
	double ammo_usage;
	double heldWeapons[36]; // Which weapons algo has.
	int laser_level; // It's possible to make things work without this, but just tracking laser level directly makes things a lot easier.
	double hasQuads;
	int segnum; // What segment Algo is in.
	bool isSegmentAccessible[MAX_SEGMENTS];
	// To make the following array fit within the stack limit, we need to squeeze values into ushorts, limiting their precision to 1/256 of a second and capping their length below 4:16, which should be plenty of both.
	float objectiveDistances[MAX_OBJECTIVES][MAX_OBJECTIVES]; // [from][to] - For caching distances between every pair of objectives in a level, so 2-opt can work.
	int loops; // Which stage of the par time calculation process are we on?
	int typeThreeWalls[MAX_WALLS];
	int numTypeThreeWalls;
	int typeThreeUnlockIDs[MAX_WALLS];
	bool shipFitsThroughSide[MAX_SEGMENTS][MAX_SIDES_PER_SEGMENT]; // So we can cache this and avoid having millions upon millions of vm_vec_dist calls in par time.
	int warpBackPoint;
	int missingKeys; // Tells Algo which keys are missing from a level, allowing it to go through cooresponding colored doors to prevent softlocks.
	int objectives; // Keeps track of how many things we've gotten so far.
	int energy_gained_per_pickup;
	double objectiveEnergies[MAX_OBJECTIVES]; // For use in energy time calculation, which uses energy after each objective on a node graph.
	double objectiveFuelcenTripTimes[MAX_OBJECTIVES]; // Gathers distance to nearest accessible fuelcen (if any) throughout the run for use in energy time.
	double energyUsed;
	double energyGained;
	ubyte thiefKeys;
	double speed; // For movement time calculation.
	double hasAfterburner;
	double lastCombatTime; // Also for movement time calculation.
	double lastMovementTime; // For time spent switching weapons.
	int lastWeapon; // Also for time spent switching weapons.
} __pack__ parTime;

extern parTime ParTime;
#endif /*PARTIME_H*/
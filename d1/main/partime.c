// This file contains the entire algorithm for calculating the par time in a level, which is a feature from the dxx-redux-ranked mod created by Ratchet0203 in 2024-2026.
// It's triggered by a call to calculateParTime() upon starting a new level, which updates the variable Ranking.parTime.
// It also updates Ranking.maxScore, as well as Ranking.num_hostages, because a simple level object scan is inefficient for judging accessibility.
// The par time is meant to be the goal of a casual 100% speedrun (all non-matcen robots, hostages, 1ups in optimal order with no tech like trichording or quadclipping).
// For future reference, "Algo" is a nickname for the algorithm itself. Think of it as a simulated player.

#include "partime.h"
#include "ranks.h"
#include "math.h"
#include "weapon.h"
#include "laser.h"
#include "powerup.h"
#include "switch.h"
#include "cntrlcen.h"
#include "scores.h"
#include "ai.h"
#include "bm.h"
#include "effects.h"
#include "gameseq.h"

// Account for custom ship properties.
#define SHIP_MOVE_SPEED (((double)Player_ship->max_thrust / ((double)Player_ship->mass * (double)Player_ship->drag) * (1 - (double)Player_ship->drag / (double)f1_0)) * pow(f1_0, 2))
// 2500 ammo. There may already be an existing macro related to the ammo cap but I couldn't find one.
#define STARTING_VULCAN_AMMO 2500 * f1_0
#define OBJECTIVE_TYPE_INVALID 0
#define OBJECTIVE_TYPE_OBJECT 1
#define OBJECTIVE_TYPE_TRIGGER 2
#define OBJECTIVE_TYPE_WALL 3
#define PROB_THRESHOLD 0.0625 // The chance of not having a given weapon or item where we round it down and say Algo has it.

int find_connecting_side(int from, int to) // Sirius' function, but I made it take ints instead of point segs for easier use (also the old '94 function "find_connect_side" already did it with point segs anyway).
{
	for (int side = 0; side < MAX_SIDES_PER_SEGMENT; side++)
		if (Segments[from].children[side] == to)
			return side;
	// This shouldn't happen if consecutive nodes from a valid path were passed in
	Int3();
	return -1;
}

void changeAlgosEnergy(double amount)
{
	if (ParTime.simulatedEnergy + amount > 200) // Make sure this can't push energy past 200.
		amount = 200 - ParTime.simulatedEnergy;
	ParTime.simulatedEnergy += amount;
	if (amount > 0)
		ParTime.energyGained += amount;
	else
		ParTime.energyUsed -= amount;
}

double calculate_combat_time_wall(int wall_num, int pathFinal) // Tell algo to use the weapon that's fastest for the destructible wall in the way.
{ // I was originally gonna ignore this since hostage doors added negligible time, but then thanks to Devil's Heart, I learned that they can have absurd HP! :D
	double thisWeaponCombatTime = -1; // How much time does this wall take to destroy with the current weapon?
	double lowestCombatTime = -1; // Track the time of the fastest weapon so far.
	double energyUsed = 0;
	double ammoUsed = 0;
	int topWeapon; // So when depleting energy/ammo, the right one is depleted. Also so the console shows the right weapon.
	double damage;
	double fire_rate;
	double energy_usage;
	double ammo_usage;
	double splash_radius;
	double wall_health;
	for (int n = 0; n < 21; n++)
		if (!ParTime.heldWeapons[n]) {
			double gunpoints = 2;
			if (!(n > LASER_ID_L4) && !ParTime.hasQuads)
				gunpoints = 4;
			if (n == VULCAN_ID)
				gunpoints = 1;
			if (n == SPREADFIRE_ID)
				gunpoints = 3;
			damage = f2fl(Weapon_info[n].strength[Difficulty_level]) * gunpoints;
			if (n == SPREADFIRE_ID) // Spread uses a different slot for energy and speed in D1 because Yes.
				damage = f2fl(Weapon_info[XSPREADFIRE_ID].strength[Difficulty_level]) * gunpoints;
			fire_rate = (double)f1_0 / Weapon_info[n].fire_wait;
			energy_usage = f2fl(Weapon_info[n].energy_usage);
			if (!(n > LASER_ID_L4)) { // For some reason, the game always uses laser 1's weapon data, even though other levels have a different fire rate and energy usage in theirs.
				fire_rate = (double)f1_0 / Weapon_info[0].fire_wait;
				energy_usage = f2fl(Weapon_info[0].energy_usage);
			}
			if (Difficulty_level < 2)
				energy_usage *= 0.5 + Difficulty_level * 0.25; // Energy usage is 50% on Trainee and 75% on Rookie.
			if (n == FUSION_ID)
				energy_usage += 2; // Fusion always uses 2 energy, on top of whatever its energy usage field says.
			ammo_usage = Weapon_info[n].ammo_usage * 12.7554168701171875; // To scale with the ammo counter. SaladBadger found out this was the real multiplier after fixed point errors(?), not 13.
			splash_radius = f2fl(Weapon_info[n].damage_radius);
			wall_health = f2fl(Walls[wall_num].hps + 1) - WallAnims[Walls[wall_num].clip_num].num_frames; // For some reason the "real" health of a wall is its hps minus its frame count. Refer to the last line of dxx-redux-ranked commit cb1d724's description.
			if (wall_health < f2fl(1)) // So wall health isn't considered negative after subtracting frames.
				wall_health = f2fl(1);
			// Assume accuracy is always 100% for walls. They're big and don't move lol.
			int shots = ceil(wall_health / damage); // Split time into shots to reflect how players really fire. A 30 HP robot will take two laser 1 shots to kill, not one and a half.
			if (f2fl(ParTime.vulcanAmmo) >= shots * ammo_usage) // Make sure we have enough ammo for this wall before using vulcan.
				// Factor energy and ammo usage in to which weapon Algo picks (won't contribute to final combat time of course).
				// This will be based off of how long it would take to regenerate the amount used in a fuelcen (25 energy/sec).
				thisWeaponCombatTime = shots / fire_rate + (shots * energy_usage) / 25;
			else
				thisWeaponCombatTime = INFINITY; // Make vulcan's time infinite so algo won't use it without ammo.
			if (thisWeaponCombatTime <= lowestCombatTime || lowestCombatTime == -1) { // If it should be used, update algo's weapon stats to the new one's for use in combat time calculation.
				lowestCombatTime = thisWeaponCombatTime;
				energyUsed = shots * energy_usage;
				ammoUsed = shots * ammo_usage;
				topWeapon = n;
			}
		}
	lowestCombatTime -= energyUsed / 25;
	if (pathFinal) { // Only announce we destroyed the wall (or drain energy/ammo) if we actually did, and aren't just simulating doing so when picking a path.
		changeAlgosEnergy(-energyUsed);
		ParTime.vulcanAmmo -= ammoUsed * f1_0;
		if (!(topWeapon > LASER_ID_L4)) {
			if (!ParTime.hasQuads)
				printf("Took %.3fs to fight wall %i with quad laser %i; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime + 1, wall_num, topWeapon + 1, ParTime.simulatedEnergy, f2fl(ParTime.vulcanAmmo));
			else
				printf("Took %.3fs to fight wall %i with laser %i; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime + 1, wall_num, topWeapon + 1, ParTime.simulatedEnergy, f2fl(ParTime.vulcanAmmo));
		}
		if (topWeapon == FLARE_ID)
			printf("Took %.3fs to fight wall %i with flares; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime + 1, wall_num, ParTime.simulatedEnergy, f2fl(ParTime.vulcanAmmo));
		if (topWeapon == VULCAN_ID)
			printf("Took %.3fs to fight wall %i with vulcan; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime + 1, wall_num, ParTime.simulatedEnergy, f2fl(ParTime.vulcanAmmo));
		if (topWeapon == SPREADFIRE_ID)
			printf("Took %.3fs to fight wall %i with spreadfire; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime + 1, wall_num, ParTime.simulatedEnergy, f2fl(ParTime.vulcanAmmo));
		if (topWeapon == PLASMA_ID)
			printf("Took %.3fs to fight wall %i with plasma; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime + 1, wall_num, ParTime.simulatedEnergy, f2fl(ParTime.vulcanAmmo));
		if (topWeapon == FUSION_ID)
			printf("Took %.3fs to fight wall %i with fusion; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime + 1, wall_num, ParTime.simulatedEnergy, f2fl(ParTime.vulcanAmmo));
	}
	return lowestCombatTime + 1; // Give an extra second per wall to wait for the explosion to go down. Flying through it causes great damage.
}

double calculateMovementTime(double distance, int isCombat) // The ship's move speed is gradual, not constant, so we account for it gradually speeding up to prevent movement times being rigged against the player.
{ // This detail does more than you think. Without it, Algo would unfairly gain up to ~0.4s on the player per move by default (for reference, many levels have over 100 moves).
	// This will account for custom ship attributes as well.
	//return distance / SHIP_MOVE_SPEED; // Just in case I want to reverse this.
	distance = f2fl(distance); // Convert to actual unit amount.
	double curDistance = 0;
	int i;
	if (!isCombat) {
		ParTime.speed *= pow(1 - f2fl(Player_ship->drag), ParTime.lastCombatTime * 64);
		for (i = 0; curDistance < distance; i++) { // Track number of physics ticks it takes to move the given distance. One tick = 1/64 of a second.
			ParTime.speed += (double)Player_ship->max_thrust / Player_ship->mass;
			ParTime.speed *= 1 - f2fl(Player_ship->drag);
			curDistance += ParTime.speed / 64;
		}
	}
	else { // Use a local variable for combat, since this is a separate speed than the move speed we've been tracking thus far.
		double speed = 0;
		for (i = 0; curDistance < distance; i++) { // Track number of physics ticks it takes to move the given distance. One tick = 1/64 of a second.
			speed += (double)Player_ship->max_thrust / Player_ship->mass;
			speed *= 1 - f2fl(Player_ship->drag);
			curDistance += speed / 64;
		}
	}
	return i / 64.0;
}

double calculate_weapon_accuracy(weapon_info* weapon_info, int weapon_id, object* obj, robot_info* robInfo, int isObject)
{
	// Here we use various aspects of the combat situation to estimate what percentage of shots the player will hit.
	// First initialize weapon and enemy stuff. This is gonna be a long section.
	// Everything will be doubles due to the variables' involvement in division equations.

	double projectile_speed = f2fl(Weapon_info[weapon_id].speed[Difficulty_level]);
	if (weapon_id == SPREADFIRE_ID)// Spread uses a different slot for energy and speed in D1 because Yes.
		projectile_speed = f2fl(Weapon_info[XSPREADFIRE_ID].speed[Difficulty_level]);
	double player_size = f2fl(ConsoleObject->size);
	double projectile_size = 1;
	if (weapon_info->render_type)
		if (weapon_info->render_type == 2)
			projectile_size = f2fl(Polygon_models[weapon_info->model_num].rad) / f2fl(weapon_info->po_len_to_width_ratio);
		else
			projectile_size = f2fl(weapon_info->blob_size);
	bool enemy_runs = 0;
	double enemy_health = f2fl(robInfo->strength);
	double enemy_max_speed = f2fl(robInfo->max_speed[Difficulty_level]);
	if (isObject) {
		if (obj->ctype.ai_info.behavior == AIB_RUN_FROM)
			enemy_runs = 1;
		if (obj->type == OBJ_CNTRLCEN) // For some reason reactors have a speed of 120??? They don't actually move tho so mark it down as 0.
			enemy_max_speed = 0;
	}
	double enemy_size = f2fl(Polygon_models[robInfo->model_num].rad);
	double enemy_weapon_speed = f2fl(Weapon_info[robInfo->weapon_type].speed[Difficulty_level]);
	double enemy_weapon_size = 1;
	if (Weapon_info[robInfo->weapon_type].render_type)
		if (Weapon_info[robInfo->weapon_type].render_type == 2)
			enemy_weapon_size = f2fl(Polygon_models[Weapon_info[robInfo->weapon_type].model_num].rad) / f2fl(Weapon_info[robInfo->weapon_type].po_len_to_width_ratio);
		else
			enemy_weapon_size = f2fl(Weapon_info[robInfo->weapon_type].blob_size);
	double enemy_attack_type = robInfo->attack_type;
	// Technically doing player splash radius and adding that to dodge_distance later would be consistent, but it would be unfair to the player in certain cases which we don't want.
	double enemy_splash_radius = f2fl(Weapon_info[robInfo->weapon_type].damage_radius);
	double weapon_homing_flag = weapon_info->homing_flag;
	// Smart missiles have homing capabilities, but are significantly weaker than actual homing weapons. Running bots can't actually shoot homing things at you, even if the weapon they would've had otherwise is.
	double enemy_weapon_homing_flag = (Weapon_info[robInfo->weapon_type].homing_flag && !enemy_runs && !enemy_attack_type);

	// Next, find the "optimal distance" for fighting the given enemy with the given weapon. This is the distance where the enemy's fire can be dodged off of pure reaction time, without any prediction.
	// Once the player's ship can start moving 250ms (avg human reaction time) after the enemy shoots, and get far enough out of the way for the enemy's shots to miss, it's at the optimal distance.
	// Any closer, and the player is put in too much danger. Any further, and the player faces potential accuracy loss due to the enemy having more time to dodge themselves.
	double optimal_distance = 0;
	double player_dodge_distance;
	if (enemy_attack_type) { // In the case of melee enemies, the optimal distance depends on them instead of their weapon, since they use themselves to attack you.
		player_dodge_distance = player_size + enemy_size;
		// Account for robot acceleration, since we're not measuring shots anymore here. Luckily mass isn't an element so it's simpler than player acceleration calculations.
		optimal_distance = 0;
		int num_frames = (calculateMovementTime(player_dodge_distance * F1_0, 1) + 0.25) * 64;
		double speed = 0;
		for (int i = 0; i < num_frames; i++) { // Step through how far the robot will move in the number of physics ticks it takes the player to move out of its way (the bot would actually turn to account for this but blegh simplification).
			speed += (Difficulty_level + 5) / 4.0;
			speed *= 1.0 - f2fl(robInfo->drag);
			if (speed > enemy_max_speed)
				speed = enemy_max_speed;
			optimal_distance += speed / 64;
		}
	}
	else if (!enemy_runs) {
		player_dodge_distance = player_size + enemy_weapon_size; // Stay further away from bots with splash attacks.
		if (player_dodge_distance < enemy_splash_radius)
			player_dodge_distance = enemy_splash_radius;
		optimal_distance = (calculateMovementTime(player_dodge_distance * F1_0, 1) + 0.25) * enemy_weapon_speed;
	}
	optimal_distance = optimal_distance > Weapon_info[weapon_id].damage_radius ? optimal_distance : Weapon_info[weapon_id].damage_radius; // Don't stay close enough to get damaged by our own weapon!
	optimal_distance = optimal_distance > f2fl(ConsoleObject->size) + enemy_size ? optimal_distance : f2fl(ConsoleObject->size) + enemy_size; // Player and robot cannot be inside each other!
	if (enemy_runs)
		optimal_distance = enemy_max_speed;
	if (optimal_distance > 200)
		optimal_distance = 200; // Due to Descent being Descent, robots can't shoot at you from any further than 200 units. We'll use this as a cap to prevent things from getting too crazy.

	// Next, figure out how well the enemy will dodge a player attack of this weapon coming from the optimal distance away, then base accuracy off of that.
	// For simplicity, we assume enemies face longways and dodge sideways relative to player rotation, and that the player is shooting at the middle of the target from directly ahead.
	// The amount of distance required to move is based off of hard coded gunpoints on the ship, as well as the radius of the player projectile, so we'll have to set values per weapon ID.
	// For spreading weapons, the offset technically depends on which projectile we're talking about, but we'll set it to that of the middle one's starting point for now, then account for decreasing accuracy over distance later.
	double projectile_offsets[21] = { 2.2, 2.2, 2.2, 2.2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.2, 2.2, 0, 0, 0, 0, 0, 0 };
	// Quad lasers have a wider offset, making them a little harder to dodge. Account for this.
	// This makes their accuracy worse against small enemies than reality due to the offset of the inner lasers being ignored, but this is a rare occurence.
	if (!ParTime.hasQuads) {
		projectile_offsets[LASER_ID_L1] *= 1.5;
		projectile_offsets[LASER_ID_L2] *= 1.5;
		projectile_offsets[LASER_ID_L3] *= 1.5;
		projectile_offsets[LASER_ID_L4] *= 1.5;
	}

	double dodge_requirement = projectile_offsets[weapon_id] + projectile_size + enemy_size;
	double dodge_time = optimal_distance / projectile_speed;
	double dodge_distance = 0;
	// For running bots, we use a simple multiplication, but for everyone else, we have to account for how they dodge. They start at their evade speed, then slow down over time. Always using evade speed as a flat rate causes Algo to underestimate, and always using max speed does the opposite.
	double drag_multiplier = 1 - f2fl(robInfo->drag);
	double enemy_evade_speed = (robInfo->evade_speed[Difficulty_level] + 0.5) * 32; // The + 0.5 comes from move_around_player, where HP percentage is added to evade_speed. HP is assumed to degrade linearly here, so we add the average of all HP values: 0.5.
	if (!robInfo->evade_speed)
		enemy_evade_speed = 0; // Undo the + 0.5 if the initial value was 0, as per move_around_player.
	if (robInfo->mass > 0) // Avoid div 0 errors with stuff like reactors.
		enemy_evade_speed += (projectile_speed * f2fl(Weapon_info[weapon_id].mass)) / f2fl(robInfo->mass); // Factor in the amount the robot will move from the force of being hit.
	enemy_evade_speed /= 64; // We want speed per physics tick, not per second.
	if (enemy_runs) // These bots keep moving instead of just dodging.
		dodge_distance = enemy_max_speed * dodge_time;
	else {
		int num_frames = dodge_time * 64;
		for (int i = 0; i <= num_frames; i++) {
			dodge_distance += enemy_evade_speed;
			enemy_evade_speed *= drag_multiplier;
			if (enemy_evade_speed > enemy_max_speed / 64) // Robots traveling faster than their max speed receive an additional drag. This is crucial to prevent underestimation.
				enemy_evade_speed *= 0.75;
		}
	}

	// Now we reduce accuracy over distance for spreading weapons. Since that's also hard coded, we can just apply enemy size based multipliers per weapon ID.
	// At a certain distance, projectiles for Vulcan and Spreadfire will start missing from drifting so far off course.
	// For Vulcan we scale accuracy by the probability of a shot landing at a given distance (since the spread is random), and for Spreadfire/Helix we use a binary outcome.
	double accuracy_multiplier = 1;
	if (weapon_id == VULCAN_ID)
		if (optimal_distance / 32 > enemy_size + projectile_size) // This is the distance where Vulcan's accuracy dropoff starts.
			accuracy_multiplier *= (enemy_size + projectile_size) / (optimal_distance / 32);
	if (weapon_id == SPREADFIRE_ID)
		if (optimal_distance / 16 > enemy_size + projectile_size) // Divisor is gotten because Spreadfire projectiles move one unit outward for every 16 units forward.
			accuracy_multiplier /= 3;
	if (ParTime.loops > 1) { // The ship rocks during self destruct. Add an additional accuracy nerf for this after reactor is blown. This is mainly for countdown levels.
		if (Difficulty_level) { // 24 is gotten by taking the ship's average rotational offset per physics tick as per do_countdown_frame in cntrlcen.c.
			if (optimal_distance / 24 > enemy_size + projectile_size)
				accuracy_multiplier *= (enemy_size + projectile_size) / (optimal_distance / 24);
		}
		else { // Rocking is 25% as strong on Trainee.
			if (optimal_distance / 96 > enemy_size + projectile_size)
				accuracy_multiplier *= (enemy_size + projectile_size) / (optimal_distance / 96);
		}
		// It should be kept in mind that when the countdown timer drops below 16 seconds, the rocking begins to get more and more severe.
		// We will not be accounting for this, as that would mean different shots would have different accuracies. This is good enough.
	}
	// If the enemy is small enough to fit between projectiles, only one can hit at a time, so halve accuracy.
	// This makes Algo unlikely to use something like lasers against sidearm modula, which is good because it obeys real world expectations.
	if (enemy_size < projectile_offsets[weapon_id] - projectile_size)
		accuracy_multiplier *= 0.5;

	double accuracy = dodge_requirement / dodge_distance; // Estimated accuracy will be the factor by which a robot successfully dodges a player attack in the above simulation, with the homing adjustments and multiplier slapped on top.
	if (accuracy > 1) // Do this first so homing enemies always give a substantial time increase.
		accuracy = 1; // Accuracy can't be greater than 100%.
	if (accuracy < 0.1)
		accuracy = 0.1; // Cap accuracy at 10% (5% with enemy homing) so doing things like increasing a robot's weapon speed to 10000 won't make the par time hours.
	if (weapon_homing_flag)
		accuracy = accuracy / 2 + 0.5; // Buff player accuracy if their weapon has homing. Average of acc and 100 is good enough since enemies are kinda stupid when it comes to dodging homing stuff.
	if (enemy_weapon_homing_flag) // We want the enemy's check to be last so both having homing still has a net negative effect. Homing enemies are hard to avoid and take extra time to kill.
		accuracy /= 2; // Conversely, do the opposite if the enemy's weapon has homing: Average of acc and 0.
	return accuracy * accuracy_multiplier;
}

double calculate_combat_time(object* obj, robot_info* robInfo, int isObject, int numRobots) // Tell algo to use the weapon that's fastest for the current enemy.
{
	double thisWeaponCombatTime; // How much time does this enemy take to kill with the current weapon?
	double lowestCombatTime = -1; // Track the time of the fastest weapon so far.
	double energyUsed = 0;
	double ammoUsed = 0;
	int topWeapon = -1; // So when depleting energy/ammo, the right one is depleted. Also so the console shows the right weapon.
	double offspringHealth; // So multipliers done to offspring don't bleed into their parents' values.
	double accuracy; // Players are NOT perfect, and it's usually not their fault. We need to account for this if we want all par times to be reachable.
	double topAccuracy; // The percentage shown on the debug console.
	double adjustedRobotHealthNoAccuracy;
	// Weapon values converted to a format human beings in 2024 can understand.
	for (int n = 0; n < 21; n++) {
		if (!ParTime.heldWeapons[n]) {
			if (n != ParTime.lastWeapon)
				thisWeaponCombatTime = max(1 - ParTime.lastMovementTime, 0);
			else
				thisWeaponCombatTime = 0;
			weapon_info* weapon_info = &Weapon_info[n];
			double gunpoints = 2;
			if (!(n > LASER_ID_L4) && !ParTime.hasQuads) // Account for increased damage of quads.
				gunpoints = 4;
			if (n == VULCAN_ID)
				gunpoints = 1;
			if (n == SPREADFIRE_ID)
				gunpoints = 3;
			double damage = f2fl(weapon_info->strength[Difficulty_level]) * gunpoints;
			if (n == SPREADFIRE_ID) // Spread uses a different slot for energy and speed in D1 because Yes.
				damage = f2fl(Weapon_info[XSPREADFIRE_ID].strength[Difficulty_level]) * gunpoints;
			double fire_rate = (double)f1_0 / weapon_info->fire_wait;
			double energy_usage = f2fl(weapon_info->energy_usage);
			double ammo_usage = weapon_info->ammo_usage * 12.7554168701171875; // To scale with the ammo counter. SaladBadger found out this was the real multiplier after fixed point errors(?), not 13.
			double splash_radius = f2fl(weapon_info->damage_radius);
			double enemy_health = f2fl(robInfo->strength + 1); // We do +1 to account for robots still being alive at exactly 0 HP.
			double enemy_size = f2fl(Polygon_models[robInfo->model_num].rad);
			if (!(n > LASER_ID_L4)) { // For some reason, the game always uses laser 1's weapon data, even though other levels have a different fire rate and energy usage in theirs.
				fire_rate = (double)f1_0 / Weapon_info[0].fire_wait;
				energy_usage = f2fl(Weapon_info[0].energy_usage);
			}
			if (Difficulty_level < 2)
				energy_usage *= 0.5 + Difficulty_level * 0.25; // Energy usage is 50% on Trainee and 75% on Rookie.
			if (n == FUSION_ID)
				energy_usage += 2; // Fusion always uses 2 energy, on top of whatever its energy usage field says.
			if (isObject)
				if (obj->type == OBJ_CNTRLCEN) {
					if (n == FUSION_ID)
						damage *= 2; // Fusion's damage is doubled against reactors in Redux.
					enemy_health = f2fl(obj->shields + 1);
					enemy_size = f2fl(obj->size);
				}
			double adjustedRobotHealth = enemy_health;
			adjustedRobotHealth /= (splash_radius - enemy_size) / splash_radius >= 0 ? 1 + (splash_radius - enemy_size) / splash_radius : 1; // Divide the health value of the enemy instead of increasing damage when accounting for splash damage, since we'll potentially have multiple damage values.
			adjustedRobotHealthNoAccuracy = adjustedRobotHealth;
			adjustedRobotHealth /= calculate_weapon_accuracy(weapon_info, n, obj, robInfo, isObject);
			accuracy = adjustedRobotHealthNoAccuracy / adjustedRobotHealth;
			int shots = round(ceil(adjustedRobotHealthNoAccuracy / damage) / accuracy); // Split time into shots to reflect how players really fire. A 30 HP robot will take two laser 1 shots to kill, not one and a half.
			if (f2fl(ParTime.vulcanAmmo) >= shots * ammo_usage) { // Make sure we have enough ammo for this robot before using vulcan.
				// Factor energy and ammo usage in to which weapon Algo picks (won't contribute to final combat time of course).
				// This will be based off of how long it would take to regenerate the amount used in a fuelcen (25 energy/sec).
				thisWeaponCombatTime += shots / fire_rate + (shots * energy_usage) / 25;
				if (!(weapon_info->persistent)) // Only consider one robot with piercing weapons (AKA fusion), as blobs of spawned bots will all be killed at once.
					thisWeaponCombatTime *= numRobots;
			}
			else {
				thisWeaponCombatTime = INFINITY; // Make vulcan's/gauss' time infinite so algo won't use it without ammo.
			}
			if (thisWeaponCombatTime <= lowestCombatTime || lowestCombatTime == -1) { // If it should be used, update algo's weapon stats to the new one's for use in combat time calculation.
				lowestCombatTime = thisWeaponCombatTime;
				ParTime.energy_usage = shots * energy_usage;
				ParTime.ammo_usage = shots * ammo_usage;
				energyUsed = energy_usage * shots;
				ammoUsed = ammo_usage * shots;
				topWeapon = n;
				topAccuracy = accuracy * 100;
			}
		}
	}
	lowestCombatTime -= energyUsed / 25;
	if (isObject) {
		changeAlgosEnergy(-energyUsed);
		ParTime.vulcanAmmo -= ammoUsed * f1_0;
		if (!(topWeapon > LASER_ID_L4)) {
			if (!ParTime.hasQuads)
				printf("Took %.3fs to fight robot type %i with quad laser %i, %.2f accuracy; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime, obj->id, topWeapon + 1, topAccuracy, ParTime.simulatedEnergy, f2fl((int)ParTime.vulcanAmmo));
			else
				printf("Took %.3fs to fight robot type %i with laser %i, %.2f accuracy; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime, obj->id, topWeapon + 1, topAccuracy, ParTime.simulatedEnergy, f2fl((int)ParTime.vulcanAmmo));
		}
		if (topWeapon == FLARE_ID)
			printf("Took %.3fs to fight robot type %i with flares, %.2f accuracy; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime, obj->id, topAccuracy, ParTime.simulatedEnergy, f2fl((int)ParTime.vulcanAmmo));
		if (topWeapon == VULCAN_ID)
			printf("Took %.3fs to fight robot type %i with vulcan, %.2f accuracy; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime, obj->id, topAccuracy, ParTime.simulatedEnergy, f2fl((int)ParTime.vulcanAmmo));
		if (topWeapon == SPREADFIRE_ID)
			printf("Took %.3fs to fight robot type %i with spreadfire, %.2f accuracy; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime, obj->id, topAccuracy, ParTime.simulatedEnergy, f2fl((int)ParTime.vulcanAmmo));
		if (topWeapon == PLASMA_ID)
			printf("Took %.3fs to fight robot type %i with plasma, %.2f accuracy; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime, obj->id, topAccuracy, ParTime.simulatedEnergy, f2fl((int)ParTime.vulcanAmmo));
		if (topWeapon == FUSION_ID)
			printf("Took %.3fs to fight robot type %i with fusion, %.2f accuracy; Energy: %.3f, Ammo: %.0f\n", lowestCombatTime, obj->id, topAccuracy, ParTime.simulatedEnergy, f2fl((int)ParTime.vulcanAmmo));
	}
	ParTime.lastCombatTime = lowestCombatTime;
	ParTime.lastWeapon = topWeapon;
	return lowestCombatTime;
}

int getObjectiveSegnum(partime_objective objective)
{
	if (objective.type == OBJECTIVE_TYPE_OBJECT)
		return Objects[objective.ID].segnum;
	if (objective.type == OBJECTIVE_TYPE_TRIGGER || objective.type == OBJECTIVE_TYPE_WALL)
		return Walls[objective.ID].segnum;
	printf("Warning: Par time is going to an undefined segment!\n");
	return -1;
}

vms_vector getObjectivePosition(partime_objective objective)
{
	if (objective.type == OBJECTIVE_TYPE_OBJECT)
		return Objects[objective.ID].pos;
	vms_vector segmentCenter;
	compute_segment_center(&segmentCenter, &Segments[getObjectiveSegnum(objective)]);
	return segmentCenter;
}

int robotHasKey(object* obj) // Should cover all the shinanegans level authors can do with key holders, in one neat convenient spot.
{
	//if (obj->type == OBJ_ROBOT && obj->contains_type == OBJ_POWERUP && (obj->contains_id == POW_KEY_BLUE || obj->contains_id == POW_KEY_GOLD || obj->contains_id == POW_KEY_RED))
		//return obj->contains_id; // This specific robot contains a key.
	//if (obj->type == OBJ_ROBOT && obj->contains_type == -1 && Robot_info[obj->id].contains_type == OBJ_POWERUP && (Robot_info[obj->id].contains_id == POW_KEY_BLUE || Robot_info[obj->id].contains_id == POW_KEY_GOLD || Robot_info[obj->id].contains_id == POW_KEY_RED))
		//return Robot_info[obj->id].contains_id; // This robot type is hard coded to contain a key, and this specific robot contains nothing different.
	//if (obj->contains_type == OBJ_ROBOT && Robot_info[obj->contains_id].contains_type == OBJ_POWERUP && (Robot_info[obj->contains_id].contains_id == POW_KEY_BLUE || Robot_info[obj->contains_id].contains_id == POW_KEY_GOLD || Robot_info[obj->contains_id].contains_id == POW_KEY_RED))
		//return Robot_info[obj->contains_id].contains_id; // This specific robot contains a robot whose type is hard coded to contain a key.
	return 0; // This robot does not contain a key.
}

void robotHasPowerup(int robotID, double weight) {
	// The weight parameter is to determine how much of this probability should influence the total.
	// Since matcens are calculated by the average of all its robots, we have to account for the fact that there's only a certain chance to get the odds from that given one.
	robot_info* robInfo = &Robot_info[robotID];
	int weapon_id;
	int i;
	if (robInfo->contains_type == OBJ_POWERUP) {
		weapon_id = 0;
		if (robInfo->contains_id == POW_VULCAN_WEAPON)
			weapon_id = VULCAN_ID;
		if (robInfo->contains_id == POW_SPREADFIRE_WEAPON)
			weapon_id = SPREADFIRE_ID;
		if (robInfo->contains_id == POW_PLASMA_WEAPON)
			weapon_id = PLASMA_ID;
		if (robInfo->contains_id == POW_FUSION_WEAPON)
			weapon_id = FUSION_ID;
		if (weapon_id) {
			ParTime.heldWeapons[weapon_id] *= (1 - weight) + (pow(1 - ((double)robInfo->contains_prob / 16), robInfo->contains_count) * weight);
			if (ParTime.heldWeapons[weapon_id] <= PROB_THRESHOLD) {
				if (weapon_id == VULCAN_ID) {
					if (ParTime.heldWeapons[weapon_id])
						ParTime.vulcanAmmo += STARTING_VULCAN_AMMO;
					else
						ParTime.vulcanAmmo += STARTING_VULCAN_AMMO / 2;
				}
				if (ParTime.heldWeapons[weapon_id] && weapon_id != VULCAN_ID)
					changeAlgosEnergy(ParTime.energy_gained_per_pickup);
				ParTime.heldWeapons[weapon_id] = 0;
			}
		}
		else {
			if (robInfo->contains_id == POW_LASER) {
				for (i = 0; i < round(robInfo->contains_count * (robInfo->contains_prob / 16.0) * weight); i++) {
					if (ParTime.laser_level < LASER_ID_L4)
						ParTime.laser_level++;
					else
						changeAlgosEnergy(ParTime.energy_gained_per_pickup * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight);
					ParTime.heldWeapons[ParTime.laser_level] = 0;
				}
			}
			if (robInfo->contains_id == POW_QUAD_FIRE) {
				if (!ParTime.hasQuads)
					changeAlgosEnergy(ParTime.energy_gained_per_pickup * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight);
				ParTime.hasQuads *= (1 - weight) + (pow(1 - ((double)robInfo->contains_prob / 16), robInfo->contains_count) * weight);
				if (ParTime.hasQuads <= PROB_THRESHOLD)
					ParTime.hasQuads = 0;
			}
			if (robInfo->contains_id == POW_ENERGY)
				changeAlgosEnergy(ParTime.energy_gained_per_pickup * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight);
			if (robInfo->contains_id == POW_VULCAN_AMMO)
				ParTime.vulcanAmmo += (STARTING_VULCAN_AMMO / 2) * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight;
		}
	}
	if (robInfo->contains_type == OBJ_ROBOT) {
		robInfo = &Robot_info[Robot_info[robotID].contains_id];
		weapon_id = 0;
		if (robInfo->contains_id == POW_VULCAN_WEAPON)
			weapon_id = VULCAN_ID;
		if (robInfo->contains_id == POW_SPREADFIRE_WEAPON)
			weapon_id = SPREADFIRE_ID;
		if (robInfo->contains_id == POW_PLASMA_WEAPON)
			weapon_id = PLASMA_ID;
		if (robInfo->contains_id == POW_FUSION_WEAPON)
			weapon_id = FUSION_ID;
		if (weapon_id) {
			ParTime.heldWeapons[weapon_id] *= (1 - weight) + (pow(1 - ((double)robInfo->contains_prob / 16), robInfo->contains_count) * weight);
			if (ParTime.heldWeapons[weapon_id] <= PROB_THRESHOLD) {
				if (weapon_id == VULCAN_ID) {
					if (ParTime.heldWeapons[weapon_id])
						ParTime.vulcanAmmo += STARTING_VULCAN_AMMO;
					else
						ParTime.vulcanAmmo += STARTING_VULCAN_AMMO / 2;
				}
				if (ParTime.heldWeapons[weapon_id] && weapon_id != VULCAN_ID)
					changeAlgosEnergy(ParTime.energy_gained_per_pickup);
				ParTime.heldWeapons[weapon_id] = 0;
			}
		}
		else {
			if (robInfo->contains_id == POW_LASER) {
				for (i = 0; i < round(robInfo->contains_count * (robInfo->contains_prob / 16.0) * weight); i++) {
					if (ParTime.laser_level < LASER_ID_L4)
						ParTime.laser_level++;
					else
						changeAlgosEnergy(ParTime.energy_gained_per_pickup * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight);
					ParTime.heldWeapons[ParTime.laser_level] = 0;
				}
			}
			if (robInfo->contains_id == POW_QUAD_FIRE) {
				if (!ParTime.hasQuads)
					changeAlgosEnergy(ParTime.energy_gained_per_pickup * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight);
				ParTime.hasQuads *= (1 - weight) + (pow(1 - ((double)robInfo->contains_prob / 16), robInfo->contains_count) * weight);
				if (ParTime.hasQuads <= PROB_THRESHOLD)
					ParTime.hasQuads = 0;
			}
			if (robInfo->contains_id == POW_ENERGY)
				changeAlgosEnergy(ParTime.energy_gained_per_pickup * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight);
			if (robInfo->contains_id == POW_VULCAN_AMMO)
				ParTime.vulcanAmmo += (STARTING_VULCAN_AMMO / 2) * (robInfo->contains_count * (robInfo->contains_prob / 16.0)) * weight;
		}
	}
}

// Find a path from a start segment to an objective.
// A lot of this is copied from the mark_player_path_to_segment function in game.c.
short create_path_partime(int start_seg, int target_seg, partime_objective objective, int allowPhasing, int index)
{
	object* objp = ConsoleObject;
	short player_path_length = 0;

	if (allowPhasing) {
		if (ParTime.isSegmentAccessible[target_seg])
			create_path_points(objp, start_seg, target_seg, Point_segs_free_ptr, &player_path_length, MAX_POINT_SEGS, 0, 0, -1, objective.type, objective.ID, 0, index);
		else
			create_path_points(objp, start_seg, target_seg, Point_segs_free_ptr, &player_path_length, MAX_POINT_SEGS, 0, 0, -1, objective.type, objective.ID, 1, index);
	}
	else {
		if (ParTime.isSegmentAccessible[target_seg])
			create_path_points(objp, start_seg, target_seg, Point_segs_free_ptr, &player_path_length, MAX_POINT_SEGS, 0, 0, -1, -1, -1, 0, index);
		else
			create_path_points(objp, start_seg, target_seg, Point_segs_free_ptr, &player_path_length, MAX_POINT_SEGS, 0, 0, -1, objective.type, objective.ID, 1, index);
	};

	if (Point_segs[player_path_length - 1].segnum != target_seg)
		return 0;

	return player_path_length;
}

void addObjectiveToList(partime_objective objective, int isDoneList, int index)
{
	int i;
	if (isDoneList) {
		// Don't add it if it's already in there.
		for (i = 0; i < ParTime.doneListSize; i++)
			if (ParTime.doneList[i].type == objective.type && ParTime.doneList[i].ID == objective.ID)
				return;
		// Now move everything at or later than the reserved spot down one.
		for (i = ParTime.doneListSize; i >= index; i--) {
			ParTime.doneList[i + 1].type = ParTime.doneList[i].type;
			ParTime.doneList[i + 1].ID = ParTime.doneList[i].ID;
			for (int n = 0; n < ParTime.doneList[i].num_prerequisites; n++)
				ParTime.doneList[i + 1].prerequisites[n] = ParTime.doneList[i].prerequisites[n];
			ParTime.doneList[i + 1].num_prerequisites = ParTime.doneList[i].num_prerequisites;
		}
		// Add the thing in at the reserved spot.
		ParTime.doneList[index].type = objective.type;
		ParTime.doneList[index].ID = objective.ID;
		for (int n = 0; n < objective.num_prerequisites; n++)
			ParTime.doneList[index].prerequisites[n] = objective.prerequisites[n];
		ParTime.doneList[index].num_prerequisites = objective.num_prerequisites;
		ParTime.doneListSize++;
	}
	else {
		// Don't add it if it's already in there.
		for (i = 0; i < ParTime.toDoListSize; i++)
			if (ParTime.toDoList[i].type == objective.type && ParTime.toDoList[i].ID == objective.ID)
				return;
		ParTime.toDoList[ParTime.toDoListSize].type = objective.type;
		ParTime.toDoList[ParTime.toDoListSize].ID = objective.ID;
		// Populate the list of wall unlocks needed to reach this objective.
		// This is so 2-opt doesn't move anything to before something that unlocks it, potentially making a path impossible for a player to replicate.
		int oldLoops = ParTime.loops;
		ParTime.loops = 2; // Reactor stuff. See line 3308.
		short player_path_length = create_path_partime(ConsoleObject->segnum, getObjectiveSegnum(objective), objective, 1, ParTime.doneListSize);
		int prereqs = 0; // So we don't have to make a spaghetti line.
		int objectiveSegnum = getObjectiveSegnum(objective);
		for (i = 0; i < player_path_length - 1; i++) {
			int wall_num = Segments[Point_segs[i].segnum].sides[find_connecting_side(Point_segs[i].segnum, Point_segs[i + 1].segnum)].wall_num;
			if (wall_num != -1 && (Walls[wall_num].type == WALL_DOOR || Walls[wall_num].type == WALL_CLOSED)) {
				if (!thisWallUnlocked(wall_num, objective.type, objective.ID, 0, 0)) {
					ParTime.toDoList[ParTime.toDoListSize].prerequisites[prereqs] = wall_num;
					prereqs++;
				}
			}
		}
		ParTime.toDoList[ParTime.toDoListSize].num_prerequisites = prereqs;
		// Now, let's go through and remove all the prerequisites that don't actually have to be there.
		// Algo just did a basic unrestricted pathfind and added any locked walls along the fastest route, but those locked walls might just reveal shortcuts, not actually be required.
		// If we force Algo to avoid these walls one at a time, we can tell if they're required based on whether it still makes it to the objective, and remove them promptly.
		// This saves processing time later on, and allows 2-opt to swap objectives to the fullest extent, rather than forcing them to be later than needed.
		//for (i = 0; i < ParTime.toDoList[ParTime.toDoListSize].num_prerequisites; i++) {
			//create_path_points(ConsoleObject, ConsoleObject->segnum, objectiveSegnum, Point_segs_free_ptr, &player_path_length, MAX_POINT_SEGS, 0, Walls[ParTime.toDoList[ParTime.toDoListSize].prerequisites[i]].segnum, -1, -1, -1, 0, ParTime.doneListSize);
			//if (Point_segs[player_path_length - 1].segnum == objectiveSegnum) {
				// Algo ended up where it needed to be, so we know this isn't actually a prerequisite. Remove it.
				//for (int n = i; n < ParTime.toDoList[ParTime.toDoListSize].num_prerequisites; n++)
					//ParTime.toDoList[ParTime.toDoListSize].prerequisites[n] = ParTime.toDoList[ParTime.toDoListSize].prerequisites[n + 1];
				//ParTime.toDoList[ParTime.toDoListSize].num_prerequisites--;
			//}
		//}
		ParTime.toDoListSize++;
		ParTime.loops = oldLoops;
	}
}

int findKeyObjectID(int keyType, int addingToDoneList, int unlockCheck, int index)
{
	int powerupID;
	int foundKey = 0;
	switch (keyType)
	{
	case KEY_BLUE:
		powerupID = POW_KEY_BLUE;
		break;
	case KEY_GOLD:
		powerupID = POW_KEY_GOLD;
		break;
	case KEY_RED:
		powerupID = POW_KEY_RED;
		break;
	default:
		// That's not a key!
		Int3();
		return 0;
	}
	for (int i = 0; i <= Highest_object_index; i++) {
		if ((Objects[i].type == OBJ_POWERUP && Objects[i].id == powerupID) || robotHasKey(&Objects[i]) == powerupID) {
			partime_objective objective = { OBJECTIVE_TYPE_OBJECT, i };
			if (unlockCheck) {
				for (int n = 0; n < index; n++) {
					if (ParTime.doneList[n].type == OBJECTIVE_TYPE_OBJECT && ParTime.doneList[n].ID == i) {
						foundKey = 1;
						break;
					}
				}
			}
			else {
				if (addingToDoneList || ParTime.isSegmentAccessible[Objects[i].segnum]) { // Make sure the key or the robot that contains it can be physically flown to by the player.
					foundKey = 1;
					if (addingToDoneList)
						addObjectiveToList(objective, 1, ParTime.doneListSize);
					else
						addObjectiveToList(objective, 0, 0);
				}
			}
		}
	}
	return foundKey;
}

int findConnectedWallNum(int wall_num)
{
	wall* wall = &Walls[wall_num];
	segment* connectedSegment = &Segments[Segments[wall->segnum].children[wall->sidenum]];
	if (connectedSegment == NULL)
		return -1;

	int connectedSide = find_connect_side(&Segments[wall->segnum], connectedSegment);
	if (connectedSide >= 0)
		return connectedSegment->sides[connectedSide].wall_num;

	return -1;
}

void removeObjectiveFromList(partime_objective objective)
{
	for (int i = 0; i < ParTime.toDoListSize; i++)
		if (ParTime.toDoList[i].type == objective.type && ParTime.toDoList[i].ID == objective.ID) {
			for (int n = i; n < ParTime.toDoListSize; n++)
				ParTime.toDoList[n] = ParTime.toDoList[n + 1];
			break;
		}
	ParTime.toDoListSize--;
}

void initLockedWalls(int removeUnlockableWalls)
{
	int i;
	int foundUnlock;
	ParTime.numTypeThreeWalls = 0;
	for (i = 0; i < Num_walls; i++) {
		foundUnlock = 0;
		// Is it opened by a key?
		if (Walls[i].type == WALL_DOOR && Walls[i].keys > 1)
			foundUnlock = findKeyObjectID(Walls[i].keys, removeUnlockableWalls, 0, ParTime.doneListSize);
		if ((Walls[i].type == WALL_DOOR && Walls[i].flags & WALL_DOOR_LOCKED) || Walls[i].type == WALL_CLOSED) {
			// ...or is it opened by a trigger?
			for (int t = 0; t < Num_triggers; t++) {
				if (Triggers[t].flags & TRIGGER_CONTROL_DOORS) {
					partime_objective objective;
					int connectedWallNum = findConnectedWallNum(i);
					for (int l = 0; l < Triggers[t].num_links; l++) {
						if ((Triggers[t].seg[l] == Walls[i].segnum && Triggers[t].side[l] == Walls[i].sidenum) || (Triggers[t].seg[l] == Walls[connectedWallNum].segnum && Triggers[t].side[l] == Walls[connectedWallNum].sidenum)) {
							objective.type = OBJECTIVE_TYPE_TRIGGER;
							for (int w = 0; w < Num_walls; w++)
								if (Walls[w].trigger == t) {
									objective.ID = w;
									break;
								}
							if (removeUnlockableWalls)
								addObjectiveToList(objective, 1, ParTime.doneListSize);
							else
								addObjectiveToList(objective, 0, 0);
							foundUnlock = 1;
							break;
						}
					}
				}
			}
		}
		// Now see if we have to add the other side of this wall as an unlock objective for this wall (for D1 S2 "shoot the unlocked side" type puzzles).
		// We do need to specify doors for this upcoming section, because unlike the previous ones, things CAN break otherwise.
		if (Walls[i].type == WALL_DOOR && (Walls[i].keys > 1 || Walls[i].flags & WALL_DOOR_LOCKED)) {// && !foundUnlock) { // Only locked walls we didn't find anything for are eligible for having this put on their other side.
			int foundConnectedUnlock = 0;
			for (int t = 0; t < ControlCenterTriggers.num_links; t++)
				if (ControlCenterTriggers.seg[t] == Walls[i].segnum && ControlCenterTriggers.side[t] == Walls[i].sidenum)
					foundConnectedUnlock = 1;
			if (foundConnectedUnlock)
				continue; // Don't add these objectives on the back sides of reactor walls either.
			int connectedWallNum = findConnectedWallNum(i);
			if (Walls[connectedWallNum].keys > 1)
				findKeyObjectID(Walls[i].keys, removeUnlockableWalls, 0, ParTime.doneListSize);
			if (Walls[connectedWallNum].flags & WALL_DOOR_LOCKED)
				for (int t = 0; t < Num_triggers; t++)
					if (Triggers[t].flags & TRIGGER_CONTROL_DOORS)
						for (int l = 0; l < Triggers[t].num_links; l++)
							if (Triggers[t].seg[l] == Walls[connectedWallNum].segnum && Triggers[t].side[l] == Walls[connectedWallNum].sidenum)
								foundConnectedUnlock = 1;
			if (!(Walls[connectedWallNum].keys > 1 || Walls[connectedWallNum].flags & WALL_DOOR_LOCKED) || foundConnectedUnlock) {
				partime_objective objective = { OBJECTIVE_TYPE_WALL, connectedWallNum };
				ParTime.typeThreeWalls[ParTime.numTypeThreeWalls] = i;
				ParTime.typeThreeUnlockIDs[ParTime.numTypeThreeWalls] = connectedWallNum;
				ParTime.numTypeThreeWalls++;
				if (removeUnlockableWalls)
					addObjectiveToList(objective, 1, ParTime.doneListSize);
				else
					addObjectiveToList(objective, 0, 0);
			}
		}
	}
}

double calculate_path_length_partime(short path_count, partime_objective objective)
{
	// Find length of path in units and return it.
	// Note: technically we should be using f2fl on the result of vm_vec_dist, but since the
	// multipliers are baked into the constants in calculateParTime already, maybe it's better to
	// leave it for now.
	double pathLength = 0;
	if (path_count > 1) {
		for (int i = 0; i < path_count - 1; i++)
			pathLength += vm_vec_dist(&Point_segs[i].point, &Point_segs[i + 1].point);
		// For objects, once we reach the target segment we move to the object to "pick it up".
		// Note: For now, this applies to robots, too
		if (objective.type == OBJECTIVE_TYPE_OBJECT)
			pathLength += vm_vec_dist(&Point_segs[path_count - 1].point, &Objects[objective.ID].pos);
	}
	else if (objective.type == OBJECTIVE_TYPE_OBJECT) // Objective is in the same segment as the player. If it's an object, we still move to it.
		pathLength = vm_vec_dist(&ParTime.lastPosition, &Objects[objective.ID].pos);
	return pathLength; // We still need pathLength, despite now adding to movementTime directly, because individual paths need compared.
}

int phasingAllowed(partime_objective objective) { // Because constantly having to sort through this mess of criteria is exhausting.
	// If something is the side of a door, a reactor or a boss, Algo can phase through walls when getting to it.
	if (objective.type == OBJECTIVE_TYPE_OBJECT && (Objects[objective.ID].type == OBJ_CNTRLCEN || (Objects[objective.ID].type == OBJ_ROBOT && Robot_info[Objects[objective.ID].id].boss_flag)))
		return 1;
	if (objective.type == OBJECTIVE_TYPE_WALL)
		return 1;
	return 0;
}

int thisWallUnlocked(int wall_num, int currentObjectiveType, int currentObjectiveID, int warpBackPointCheck, int index) // Does what the name says.
{
	ParTime.thisWallUnlockedCalls++;
	int unlocked = 1;
	if (Walls[wall_num].type == WALL_DOOR && Walls[wall_num].keys > 1) {
		unlocked = findKeyObjectID(Walls[wall_num].keys, 0, 1, index);
		if (unlocked)
			return 1;
	}
	if ((Walls[wall_num].type == WALL_DOOR && Walls[wall_num].flags & WALL_DOOR_LOCKED) || Walls[wall_num].type == WALL_CLOSED) {
		unlocked = 0;
		if (index) { // We know nothing conclusive will happen if we don't have done list items to check.
			for (int t = 0; t < Num_triggers; t++) {
				if (Triggers[t].flags & TRIGGER_CONTROL_DOORS) {
					partime_objective objective;
					objective.type = OBJECTIVE_TYPE_INVALID;
					int connectedWallNum = findConnectedWallNum(wall_num);
					for (int l = 0; l < Triggers[t].num_links; l++) {
						if ((Triggers[t].seg[l] == Walls[wall_num].segnum && Triggers[t].side[l] == Walls[wall_num].sidenum) || (Triggers[t].seg[l] == Walls[connectedWallNum].segnum && Triggers[t].side[l] == Walls[connectedWallNum].sidenum)) {
							for (int w = 0; w < Num_walls; w++)
								if (Walls[w].trigger == t) {
									objective.type = OBJECTIVE_TYPE_TRIGGER;
									objective.ID = w;
									break;
								}
							if (!objective.type)
								break; // No wall was found. We have an orphaned trigger, skip it. (Obsidian 4 fix)
							for (int n = 0; n < index; n++)
								if (ParTime.doneList[n].type == objective.type && ParTime.doneList[n].ID == objective.ID)
									return 1;
						}
					}
				}
			}
		}
	}
	for (int i = 0; i < ParTime.numTypeThreeWalls; i++) {
		if (ParTime.typeThreeWalls[i] == wall_num) {
			unlocked = 0;
			for (int n = 0; n < index; n++)
				if (ParTime.doneList[n].type == OBJECTIVE_TYPE_WALL && ParTime.doneList[n].ID == ParTime.typeThreeUnlockIDs[i])
					return 1;
		}
	}
	if (Walls[wall_num].type == WALL_DOOR && Walls[wall_num].flags & WALL_DOOR_LOCKED) {
		int connectedWallNum = findConnectedWallNum(wall_num);
		for (int i = 0; i < ControlCenterTriggers.num_links; i++)
			if ((ControlCenterTriggers.seg[i] == Walls[wall_num].segnum && ControlCenterTriggers.side[i] == Walls[wall_num].sidenum) || (ControlCenterTriggers.seg[i] == Walls[connectedWallNum].segnum && ControlCenterTriggers.side[i] == Walls[connectedWallNum].sidenum))
				unlocked = (ParTime.loops > 1 && index);
	}
	if (!(unlocked || warpBackPointCheck)) { // Let Algo through anyway if the wall is transparent and we're headed toward an unlock we don't have to go directly to (EG shooting through grate at unlocked side of door like S2).
		partime_objective objective;
		objective.type = currentObjectiveType;
		objective.ID = currentObjectiveID;
		unlocked = phasingAllowed(objective) && check_transparency_partime(&Segments[Walls[wall_num].segnum], Walls[wall_num].sidenum);
	}
	return unlocked;
}

int check_gap_size(int seg, int side) // Returns 1 if the gap can be fit through by the player, else returns 0.
{
	if (ParTime.shipFitsThroughSide[seg][side])
		return 1;

	// Each side has five adjacent sides: Above, below, left, right, and across. The only one we don't wanna check is the one directly across, as it's not connected to the original.
	// Since sidenums are always laid out the same, we know which one that is based on the original side.
	int skipSides[MAX_SIDES_PER_SEGMENT] = { 2, 3, 0, 1, 5, 4 };
	int skip = skipSides[side];
	int num_closed = 0;
	for (int i = 0; i < MAX_SIDES_PER_SEGMENT; i++)
		if (i != side && i != skip && Segments[seg].children[i] == -1) // Also skip the original side.
			num_closed++;
	return (num_closed < 4);
}

int getMatcenSegnum(int matcen_num)
{
	for (int i = 0; i < Highest_segment_index; i++)
		if (Segments[i].matcen_num == matcen_num)
			return i;
}

void examine_path_partime(int path_count)
{
	int wall_num;
	int side_num;
	int adjacent_wall_num;
	// Find out if we have to fight a blastable wall on the way.
	int thisWallDestroyed = 0;
	for (int i = 0; i < path_count - 1; i++) {
		if (Segments[Point_segs[i].segnum].special == SEGMENT_IS_FUELCEN && ParTime.simulatedEnergy < 100)
			changeAlgosEnergy(100 - ParTime.simulatedEnergy);
		side_num = find_connecting_side(Point_segs[i].segnum, Point_segs[i + 1].segnum); // Find the side both segments share.
		wall_num = Segments[Point_segs[i].segnum].sides[side_num].wall_num;
		adjacent_wall_num = Segments[Point_segs[i + 1].segnum].sides[find_connecting_side(Point_segs[i + 1].segnum, Point_segs[i].segnum)].wall_num;
		if (wall_num > -1) {
			if (Walls[wall_num].type == WALL_BLASTABLE) {
				for (int n = 0; n < ParTime.secondaryDoneListSize; n++) {
					if (ParTime.secondaryDoneList[n].type == OBJECTIVE_TYPE_WALL && ParTime.secondaryDoneList[n].ID == wall_num) {
						thisWallDestroyed = 1;
						break; // If algo's already destroyed this wall, don't destroy it again.
					}
				}
				if (!thisWallDestroyed) {
					ParTime.combatTime += calculate_combat_time_wall(wall_num, 1);
					partime_objective objective = { OBJECTIVE_TYPE_WALL, wall_num };
					partime_objective adjacentObjective = { OBJECTIVE_TYPE_WALL, adjacent_wall_num };
					ParTime.secondaryDoneList[ParTime.secondaryDoneListSize] = objective;
					ParTime.secondaryDoneListSize++;
					// Mark the other side of the wall as done too, before algo gets to it. Only the hps of the side we're coming from applies, and it destroys both sides.
					ParTime.secondaryDoneList[ParTime.secondaryDoneListSize] = adjacentObjective;
					ParTime.secondaryDoneListSize++;
				}
			}
		}

		// Accounting for the energy spent shooting doors is a waste of time since it would usually take at least 250 doors to add one 5s increment to par.

		// How much time, energy and ammo does it take to handle any matcens along the way? Let's find out!
		if (Num_robot_centers > 0) { // Don't bother constantly scanning the path for matcens on levels with no matcens.
			int botsPerWave = Difficulty_level + 3; // 3, 4, 5, 6, 7 bots spawned per wave by difficulty.
			double currentTime = ParTime.movementTime + ParTime.combatTime;
			if (wall_num > -1) { // If that wall number is valid...
				if (Walls[wall_num].trigger > -1) { // If this wall has a trigger...
					if (Triggers[Walls[wall_num].trigger].flags & TRIGGER_MATCEN) { // If this trigger is a matcen type...
						for (int c = 0; c < Triggers[Walls[wall_num].trigger].num_links; c++) { // Repeat this loop for every segment linked to this trigger.
							if (Segments[Triggers[Walls[wall_num].trigger].seg[c]].special == SEGMENT_IS_ROBOTMAKER) { // Check them to see if they're matcens. 
								segment* segp = &Segments[Triggers[Walls[wall_num].trigger].seg[c]]; // Whenever one is, set this variable as a shortcut so we don't have to put that long string of text every time.
								// If the matcen has robots in it, and isn't drained or on cooldown, consider it triggered...
								if (RobotCenters[segp->matcen_num].robot_flags[0] > 0 && ParTime.matcenLives[segp->matcen_num] > 0 && currentTime >= ParTime.matcenLastTriggered[segp->matcen_num] + (30 - 2 * Difficulty_level)) {
									ParTime.matcenLastTriggered[segp->matcen_num] = currentTime; // Do this before matcen time calculation, so the time fighting it is considered after it's triggered.
									ParTime.matcenLastInteracted[segp->matcen_num] = currentTime; // Update this too, so we don't have to use the triggered time in the fighting code.
									ParTime.matcenLives[segp->matcen_num]--;
									ParTime.matcenQueuedBots[segp->matcen_num] += botsPerWave;
								}
							}
						}
					}
				}
			}
			// Check which matcens we're within range of.
			for (int n = 0; n < Num_robot_centers; n++) {
				// If we're less than 200 units away, we're in range of it This is because robots can't shoot from further.
				// Ideally we should be in eyeshot too, but that's too computationally demanding to track.
				vms_vector segmentCenter;
				compute_segment_center(&segmentCenter, &Segments[RobotCenters[n].segnum]);
				vms_vector matcenLocation = segmentCenter;
				compute_segment_center(&segmentCenter, &Segments[Point_segs[i + 1].segnum]);
				vms_vector algoLocation = segmentCenter;
				double matcenDistance = f2fl(sqrt(pow(algoLocation.x - matcenLocation.x, 2) + pow(algoLocation.y - matcenLocation.y, 2) + pow(algoLocation.z - matcenLocation.z, 2)));
				if (matcenDistance < 200) {
					double matcenTime = 0;
					if (ParTime.matcenQueuedBots[n] > botsPerWave) {
						ParTime.matcenSpawnedBots[n] += ParTime.matcenQueuedBots[n] - botsPerWave;
						ParTime.matcenQueuedBots[n] = botsPerWave;
					}
					double botsToSpawn = (currentTime - ParTime.matcenLastInteracted[n]) / 3.5; // 3.5s between spawns.
					if (botsToSpawn > ParTime.matcenQueuedBots[n])
						botsToSpawn = ParTime.matcenQueuedBots[n];
					ParTime.matcenQueuedBots[n] -= botsToSpawn;
					ParTime.matcenSpawnedBots[n] += botsToSpawn;
					int botsToFight = ParTime.matcenSpawnedBots[n];

					if (botsToFight) { // Don't waste time calculating combat time if we're not gonna fight bots.
						uint	flags;
						sbyte	legal_types[32];
						int	num_types, robot_index;
						robot_index = 0;
						num_types = 0;
						flags = RobotCenters[n].robot_flags[0];
						while (flags) {
							if (flags & 1)
								legal_types[num_types++] = robot_index;
							flags >>= 1;
							robot_index++;
						}
						// Find the average fight time for the robots in this matcen and multiply that by the number of bots currently spawned.
						double totalRobotTime = 0;
						double totalEnergyUsage = 0;
						double totalAmmoUsage = 0;
						double averageRobotTime = 0;
						for (int c = 0; c < num_types; c++) {
							robot_info* robInfo = &Robot_info[legal_types[c]];
							totalRobotTime += calculate_combat_time(NULL, robInfo, 0, 1);
							if (robInfo->contains_type == OBJ_ROBOT && robInfo->contains_count > 0) {
								totalRobotTime += calculate_combat_time(NULL, &Robot_info[robInfo->contains_id], 0, round((robInfo->contains_count * (robInfo->contains_prob / 16.0))));
								robotHasPowerup(robInfo->contains_id, 1.0 / num_types);
							}
							else
								robotHasPowerup(legal_types[c], 1.0 / num_types);
							totalEnergyUsage += ParTime.energy_usage;
							totalAmmoUsage += ParTime.ammo_usage;
						}
						averageRobotTime = totalRobotTime / num_types;
						matcenTime += averageRobotTime * botsToFight;
						changeAlgosEnergy(-(totalEnergyUsage / num_types) * botsToFight);
						ParTime.vulcanAmmo -= (totalAmmoUsage / num_types) * botsToFight;
						if (ParTime.vulcanAmmo > STARTING_VULCAN_AMMO * 8) // Vulcan ammo can exceed 32768 and overflow if not capped properly. Prevent this from happening.
							ParTime.vulcanAmmo = STARTING_VULCAN_AMMO * 8;
						if (ParTime.vulcanAmmo < 0) // Just cap vulcan ammo at 0 if it goes negative here. This isn't the right way to handle things, but doing it right would get very complex.
							ParTime.vulcanAmmo = 0;
						if (matcenTime)
							printf("Spent %.3fs fighting %i bots from matcen %i at segment %i\n", matcenTime, botsToFight, n, getMatcenSegnum(n));
						ParTime.matcenSpawnedBots[n] -= botsToFight;
					}
					ParTime.matcenLastInteracted[n] = currentTime;
					ParTime.combatTime += matcenTime;
					ParTime.matcenTime += matcenTime;
				}
			}
		}
		// If there's ammo in this segment, collect it.
		// Technically this will be a little inaccurate when Algo hits the ammo cap, because ammo powerups in D2 have a "capicity" that gets used partially until it's gone, to prevent being wasted.
		// I don't mind this though, as Algo hitting the ammo cap typically means the level has far more than plenty to last it the entire time.
		for (int objNum = 0; objNum <= Highest_object_index; objNum++) {
			if (Objects[objNum].type == OBJ_POWERUP && (Objects[objNum].id == POW_VULCAN_AMMO || Objects[objNum].id == POW_ENERGY || (Objects[objNum].id == POW_VULCAN_WEAPON && !ParTime.heldWeapons[VULCAN_ID])) && Objects[objNum].segnum == Point_segs[i].segnum) {
				// ...make sure we didn't already get this one
				int thisSourceCollected = 0;
				for (int j = 0; j < ParTime.secondaryDoneListSize; j++)
					if (ParTime.secondaryDoneList[j].type == OBJECTIVE_TYPE_OBJECT && ParTime.secondaryDoneList[j].ID == objNum) {
						thisSourceCollected = 1;
						break;
					}
				if (!thisSourceCollected) {
					if (Objects[objNum].id == POW_ENERGY)
						changeAlgosEnergy(ParTime.energy_gained_per_pickup);
					else
						ParTime.vulcanAmmo += STARTING_VULCAN_AMMO / 2;
					partime_objective ammoObjective = { OBJECTIVE_TYPE_OBJECT, objNum };
					ParTime.secondaryDoneList[ParTime.secondaryDoneListSize] = ammoObjective;
					ParTime.secondaryDoneListSize++;
				}
			}
		}
	}
}

void respond_to_objective_partime(partime_objective objective, int index)
{
	int weapon_id;
	int i;
	if (objective.type == OBJECTIVE_TYPE_OBJECT) { // We don't fight triggers.
		object* obj = &Objects[objective.ID];
		if (obj->type == OBJ_HOSTAGE) {
			Ranking.maxScore += HOSTAGE_SCORE;
			Ranking.num_hostages++;
		}
		if (obj->type == OBJ_POWERUP) {
			weapon_id = 0;
			if (obj->id == POW_VULCAN_WEAPON)
				weapon_id = VULCAN_ID;
			if (obj->id == POW_SPREADFIRE_WEAPON)
				weapon_id = SPREADFIRE_ID;
			if (obj->id == POW_PLASMA_WEAPON)
				weapon_id = PLASMA_ID;
			if (obj->id == POW_FUSION_WEAPON)
				weapon_id = FUSION_ID;
			if (weapon_id) { // If the powerup we got is a weapon, sets Algo's chance of not having it to 0.
				if (weapon_id == VULCAN_ID) {
					if (ParTime.heldWeapons[weapon_id])
						ParTime.vulcanAmmo += STARTING_VULCAN_AMMO;
					else
						ParTime.vulcanAmmo += STARTING_VULCAN_AMMO / 2;
				}
				ParTime.heldWeapons[weapon_id] = 0;
			}
			else {
				if (obj->id == POW_LASER) {
					if (ParTime.laser_level < LASER_ID_L4)
						ParTime.laser_level++;
					ParTime.heldWeapons[ParTime.laser_level] = 0;
				}
				if (obj->id == POW_QUAD_FIRE)
					ParTime.hasQuads = 0;
				if (obj->id == POW_EXTRA_LIFE)
					Ranking.maxScore += EXTRA_LIFE_SCORE;
			}
		}
		if (obj->type == OBJ_ROBOT || obj->type == OBJ_CNTRLCEN) { // We don't fight keys, hostages or weapons.
			robot_info* robInfo = &Robot_info[obj->id];
			double combatTime = 0;
			double fightTime;
			if (obj->type == OBJ_CNTRLCEN) {
				combatTime += calculate_combat_time(obj, robInfo, 1, 1);
				Ranking.maxScore += CONTROL_CEN_SCORE;
			}
			else {
				combatTime += calculate_combat_time(obj, robInfo, 1, 1);
				Ranking.maxScore += robInfo->score_value;
				double teleportDistance = 0;
				double teleportTime = 0;
				short Boss_path_length = 0;
				if (robInfo->boss_flag > 0) { // Bosses have special abilities that take additional time to counteract. Boss levels are unfair without this.
					int num_teleports = combatTime / 2; // Bosses teleport two seconds after you start damaging them, meaning you can only get two seconds of damage in at a time before they move away.
					for (i = 0; i < Num_boss_teleport_segs; i++) { // Now we measure the distance between every possible pair of points the boss can teleport between.
						for (int n = 0; n < Num_boss_teleport_segs; n++) {
							teleportDistance = 0;
							create_path_points(obj, Boss_teleport_segs[i], Boss_teleport_segs[n], Point_segs_free_ptr, &Boss_path_length, MAX_POINT_SEGS, 0, 0, -1, 0, obj->id, 1, index); // Assume inaccesibility here so invalid paths don't get super long and drive up teleport time.
							for (int c = 0; c < Boss_path_length - 1; c++)
								teleportDistance += vm_vec_dist(&Point_segs[c].point, &Point_segs[c + 1].point);
							teleportTime += calculateMovementTime(teleportDistance, 0);
						}
					}
					teleportTime /= pow(Num_boss_teleport_segs, 2); // Account for the average teleport distance, not highest.
					teleportTime *= num_teleports;
					ParTime.movementTime += teleportTime;
					printf("Teleport time: %.3fs\n", teleportTime);
				}
				ParTime.lastMovementTime = 0; // We don't move between robots and their offspring.
				if (obj->contains_type == OBJ_ROBOT && obj->contains_count > 0) {
					robInfo = &Robot_info[obj->contains_id];
					fightTime = calculate_combat_time(obj, robInfo, 0, obj->contains_count);
					combatTime += fightTime;
					Ranking.maxScore += robInfo->score_value * obj->contains_count;
					printf("Took %.3fs to fight %i of robot type %i\n", fightTime, obj->contains_count, obj->contains_id);
				}
				else if (robInfo->contains_type == OBJ_ROBOT && robInfo->contains_count > 0) {
					if (robInfo->contains_prob == 16) // 100% drop chance, effectively fixed.
						Ranking.maxScore += robInfo->score_value * robInfo->contains_count;
					int assumedOffSpringCount = round(((double)robInfo->contains_count * ((double)robInfo->contains_prob / 16)));
					fightTime = calculate_combat_time(obj, &Robot_info[robInfo->contains_id], 0, assumedOffSpringCount);
					combatTime += fightTime;
					printf("Took %.3fs to fight %i of robot type %i\n", fightTime, assumedOffSpringCount, robInfo->contains_id);
				}
			}
			ParTime.combatTime += combatTime;
			if (ParTime.warpBackPoint == -1) { // Don't get stuff from a robot if you have kill it from a distance (fixes Hydro 17 being unfair).
				if (obj->contains_type == OBJ_POWERUP && obj->contains_count > 0) {
					weapon_id = 0;
					if (obj->contains_id == POW_VULCAN_WEAPON)
						weapon_id = VULCAN_ID;
					if (obj->contains_id == POW_SPREADFIRE_WEAPON)
						weapon_id = SPREADFIRE_ID;
					if (obj->contains_id == POW_PLASMA_WEAPON)
						weapon_id = PLASMA_ID;
					if (obj->contains_id == POW_FUSION_WEAPON)
						weapon_id = FUSION_ID;
					if (weapon_id) { // If the powerup we got is a weapon, sets Algo's chance of not having it to 0.
						if (weapon_id == VULCAN_ID) {
							if (ParTime.heldWeapons[weapon_id])
								ParTime.vulcanAmmo += STARTING_VULCAN_AMMO;
							else
								ParTime.vulcanAmmo += STARTING_VULCAN_AMMO / 2;
						}
						if (ParTime.heldWeapons[weapon_id] && weapon_id != VULCAN_ID)
							changeAlgosEnergy(ParTime.energy_gained_per_pickup);
						ParTime.heldWeapons[weapon_id] = 0;
					}
					else {
						if (obj->contains_id == POW_LASER) {
							for (i = 0; i < obj->contains_count; i++) {
								if (ParTime.laser_level < LASER_ID_L4)
									ParTime.laser_level++;
								else
									changeAlgosEnergy(ParTime.energy_gained_per_pickup * obj->contains_count);
								ParTime.heldWeapons[ParTime.laser_level] = 0;
							}
						}
						if (obj->contains_id == POW_QUAD_FIRE) {
							if (!ParTime.hasQuads)
								changeAlgosEnergy(ParTime.energy_gained_per_pickup * obj->contains_count);
							ParTime.hasQuads = 0;
						}
						if (obj->contains_id == POW_ENERGY)
							changeAlgosEnergy(ParTime.energy_gained_per_pickup * obj->contains_count);
						if (obj->contains_id == POW_VULCAN_AMMO)
							ParTime.vulcanAmmo += (STARTING_VULCAN_AMMO / 2) * obj->contains_count;
						if (obj->contains_id == POW_EXTRA_LIFE)
							Ranking.maxScore += EXTRA_LIFE_SCORE * obj->contains_count;
					}
				}
				else if (robInfo->contains_count > 0)
					robotHasPowerup(obj->id, 1);
			}
		}
	}
}

int getParTimeWeaponID(int index)
{
	int weaponIDs[5] = { 0, VULCAN_ID, SPREADFIRE_ID, PLASMA_ID, FUSION_ID };
	weaponIDs[0] = Players[Player_num].laser_level;
	return weaponIDs[index];
}

int determineSegmentAccessibility(int segnum)
{
	short player_path_length = 0;
	create_path_points(ConsoleObject, ConsoleObject->segnum, segnum, Point_segs_free_ptr, &player_path_length, MAX_POINT_SEGS, 0, 0, -1, -1, 0, 0, ParTime.doneListSize);
	if (Point_segs[player_path_length - 1].segnum != segnum) // The segment is inaccessible if Algo doesn't end up at it when given the rules established by initLockedWalls.
		return 0;
	return 1;
}

void updateAlgosPosition(partime_objective objective, short player_path_length, int objectiveSegnum, int index)
{
	// This function determines the warp back point, and moves Algo to it if applicable.
	int wall_num;
	int side_num;
	for (int i = 0; i < player_path_length - 1; i++) {
		side_num = find_connecting_side(Point_segs[i].segnum, Point_segs[i + 1].segnum);
		wall_num = Segments[Point_segs[i].segnum].sides[side_num].wall_num;
		if (!ParTime.isSegmentAccessible[Point_segs[i + 1].segnum])
			ParTime.warpBackPoint = Point_segs[i].segnum;
		if (!thisWallUnlocked(wall_num, objective.type, objective.ID, 1, index) && phasingAllowed(objective) && check_transparency_partime(&Segments[Walls[wall_num].segnum], Walls[wall_num].sidenum) && ParTime.warpBackPoint == -1)
			ParTime.warpBackPoint = Walls[wall_num].segnum;
		side_num = find_connecting_side(Point_segs[i + 1].segnum, Point_segs[i].segnum);
		if (!check_gap_size(Point_segs[i + 1].segnum, side_num) && (phasingAllowed(objective) || !ParTime.isSegmentAccessible[objectiveSegnum]) && ParTime.warpBackPoint == -1)
			ParTime.warpBackPoint = Point_segs[i].segnum;
		if (ParTime.warpBackPoint > -1)
			break; // We found where to put Algo. No need to go further.
	}
	if (ParTime.warpBackPoint == -1) {
		ParTime.segnum = objectiveSegnum;
		ParTime.lastPosition = getObjectivePosition(objective);
	}
	else {
		ParTime.segnum = ParTime.warpBackPoint;
		vms_vector segmentCenter;
		compute_segment_center(&segmentCenter, &Segments[ParTime.segnum]);
		ParTime.lastPosition = segmentCenter;
	}
}

void swap_objectives(int i, int j)
{
	int c, n;
	int isLegal;
	partime_objective temp;
	i++;
	while (i < j) {
		// Swap the objectives.
		temp = ParTime.doneList[i];
		ParTime.doneList[i] = ParTime.doneList[j];
		ParTime.doneList[j] = temp;
		// Before we finalize it, let's make sure it's a legal swap.
		// To do this, make sure all the locked walls between spawn and the objective in question are satisfied by what comes before its new position.
		// We need to do this for every objective between the objective we're moving forward's old and new location, including at the old one.
		isLegal = 1;
		for (c = i; c < j; c++) {
			for (n = 0; n < ParTime.doneList[c].num_prerequisites; n++) {
				if (!thisWallUnlocked(ParTime.doneList[c].prerequisites[n], ParTime.doneList[c].type, ParTime.doneList[c].ID, 0, c)) {
					isLegal = 0;
					break;
				}
			}
			if (!isLegal) {
				// If the swap wasn't legal, undo it and stop. We don't need to go any further.
				temp = ParTime.doneList[i];
				ParTime.doneList[i] = ParTime.doneList[j];
				ParTime.doneList[j] = temp;
				break;
			}
		}
		i++;
		j--;
	}
}

double findEnergyTime()
{
	// As cool as this is, I can't bring myself to put it in the final product. Algo's accuracy with assessing energy use is too poor for it to work.
	// There is a multitude of things working for the player that makes it too uncertain whether they will actually need a fuelcen.
	// Players have missiles, energy and ammo picked up off-path, good RNG from enemy drops, and potentially better weapon accuracy than Algo estimates.
	// Most importantly of all, they have perfect routing. Skilled ones can also chord/AB in the event they have to make up time spent refilling.
	// At the end of the day, as much as I want Algo to reliably give time for necessary pit stops, that is simply impossible without overnerfing many levels.
	// I have no choice but to make par time possibility depend on level authors giving enough energy for high difficulty completion without stopping.
	// What I can do is give the refilling portion of the time, as without the unreliable travelling portion, it doesn't actually get too badly inflated.
	// That is the part left uncommented and actually used in the final calculations, but the old code and its comments still remain just in case.

	//return 0; // For if I ever want to disable this.

	// To get estimated time travelling to and from fuelcens, we'll take a weighted average of distance from the nearest accessible fuelcen at any time, then multiply that by an estimated number of fuelcen trips based on energy efficiency.
	// Trust me, I tried getting actual minimum fuelcen time the proper way... so many times. It's not feasible within an acceptable timeframe.
	//double sum = 0;
	//double realSum = 0;
	//int count = 0;
	//double div = 0;
	double energyDebt = 0;
	//double confidence;
	int i;

	for (i = 0; i < Num_triggers; i++) {
		if (Triggers[i].flags == TRIGGER_ENERGY_DRAIN)
			return 0; // Energy drain triggers can give energy too, with no limit, so just don't give energy time for levels that have them.
	}

	for (i = 0; i < Num_fuelcenters; i++) {
		if (Station[i].Type == SEGMENT_IS_FUELCEN) { // Only give energy time if a fuelcen actually exists.
			for (i = 1; i <= ParTime.objectives; i++) {
				if (ParTime.objectiveEnergies[i] < 0) { // Any amount of energy used below zero will be counted as energy debt. We can't just use the lowest energy value or this would ignore any overusage that doesn't push it to new lows.
					if (ParTime.objectiveEnergies[i - 1] >= 0)
						energyDebt += -ParTime.objectiveEnergies[i];
					else
						energyDebt += ParTime.objectiveEnergies[i - 1] - ParTime.objectiveEnergies[i] < 0 ? 0 : ParTime.objectiveEnergies[i - 1] - ParTime.objectiveEnergies[i];
				}
			}
			break;
		}
	}

	return energyDebt / 25; // 25/s energy recharge rate in fuelcens.

	/* Sort trip times least to greatest, bringing their attached energies with them. Bubble sort is fine since the list will never be greater than 604 objectives.
	for (i = 0; i < ParTime.objectives - 1; i++) {
		for (int n = 0; n < ParTime.objectives - i - 1; n++) {
			if (ParTime.objectiveFuelcenTripTimes[n] > ParTime.objectiveFuelcenTripTimes[n + 1]) {
				double tempTime = ParTime.objectiveFuelcenTripTimes[n];
				double tempEnergy = ParTime.objectiveEnergies[n];
				ParTime.objectiveFuelcenTripTimes[n] = ParTime.objectiveFuelcenTripTimes[n + 1];
				ParTime.objectiveEnergies[n] = ParTime.objectiveEnergies[n + 1];
				ParTime.objectiveFuelcenTripTimes[n + 1] = tempTime;
				ParTime.objectiveEnergies[n + 1] = tempEnergy;
			}
		}
	}

	for (i = 0; i <= ParTime.objectives; i++) {
		if (ParTime.objectiveFuelcenTripTimes[i] >= 0) { // Don't count objectives where the fuelcen isn't accessible yet towards the average. We can't go there then.
			count++;
			realSum += ParTime.objectiveFuelcenTripTimes[i];
			// How confident are we that we will actually fill from this specific point? We don't want to inflate energy times by considering places where Algo doesn't need it.
			// If we have 100+ energy here, we know for a fact we won't, because we can't. If we have <=0 energy, we know for a fact we will, because we must.
			// Anything between this will be a linear confidence trend. Multiply this objective's contribution to the weighted average distance by the confidence level.
			confidence = ParTime.objectiveEnergies[i] < 100 ? (100 - ParTime.objectiveEnergies[i]) / 100 : 0;
			if (confidence > 1)
				confidence = 1;
			sum += ParTime.objectiveFuelcenTripTimes[i] / (pow(count, 2) / confidence);
			div += 1.0 / (pow(count, 2) / confidence);
		}
	}
	if (!count) {
		printf("No accessible fuelcens found.\n");
		return 0;
	}

	// Objectives are weighted in a way that creates a significant bias towards the closest ones.
	double realAvg = realSum / count; // This and realSum are for debug purposes.
	double avgDist = sum / div; // Players trying to beat par times won't refuel from just anywhere. They're gonna try to spend as little time as possible detouring, which is why the average is weighted.
	printf("Avg fuelcen trip: %.3fs. ", realAvg);

	// It's time to estimate refill count. Use energy debt to determine how much used energy is being regained. Using this allows us to return 0 naturally for low difficulties or short levels.
	// Using this gain/loss ratio allows us to determine how much energy gets used before a refill is needed (every net 100 usage), then just use how many times that occurs in the total usage amount.
	// We'll use a decimal for smoother values. Treat the decimal as the chance of another one happening. (EG: 3.5 refills = 3 refills with a 50% chance of a fourth one)
	// Subtract 100 from energy usage in calculations because the player is guaranteed not to have run out until 100 is used.
	double refillTime = energyDebt / 25;
	double estimatedRefills;
	if (ParTime.energyUsed > 100)
		estimatedRefills = (ParTime.energyUsed - 100) / (100 / (energyDebt / (ParTime.energyUsed - 100)));
	else {
		printf("Player est: %.3fs (%.2f%%), Estimated refills: 0.000, Refill time: %.3fs\n", avgDist, (avgDist / realAvg) * 100, refillTime);
		return 0;
	}
	printf("Player est: %.3fs (%.2f%%), Estimated refills: %.3f, Refill time: %.3fs\n", avgDist, (avgDist / realAvg) * 100, estimatedRefills, refillTime);
	// Add time spent recharging energy debt in fuelcens, which if you recall from the combat time functions, is 25 energy per second. Source: Fuelcen_give_amount in fuelcen.c.
	return ((avgDist * estimatedRefills) + refillTime); */
}

void calculateParTime() // Here is where we have an algorithm run a simulated path through a level to determine how long the player should take, both flying around and fighting robots.
{ // January 2024 me would crap himself if he saw this actually working lol.
	// We'll call the par time algorithm Algo for short.
	fix64 start_timer_value, end_timer_value; // For tracking how long this algorithm takes to run.
	partime_objective lastObjective; // This is declared here so its value is maintained between loops.
	ParTime.movementTime = 0; // Variable to track how much distance it's travelled.
	ParTime.combatTime = 0; // Variable to track how much fighting it's done.
	ParTime.omittedMovementTime = 0; // Variable to track how much distance it didn't actually need to travel.
	// Now clear its checklists.
	ParTime.toDoListSize = 0;
	ParTime.doneListSize = 0;
	ParTime.doneListIndex = 0;
	ParTime.secondaryDoneListSize = 0;
	ParTime.segnum = ConsoleObject->segnum; // Start Algo off where the player spawns.
	ParTime.lastPosition = ConsoleObject->pos; // Both in segnum and in coordinates. (Shoutout to Maximum level 17's quads being at spawn for letting me catch this.)
	ParTime.warpBackPoint = -1; // So the first level loaded in a game session doesn't bug out.
	int lastSegnum = ConsoleObject->segnum; // So the printf showing paths to and from segments works.
	int i;
	int j;
	double pathLength; // Store create_path_partime's result in pathLength to compare to current shortest.
	point_seg* path_start; // The current path we are looking at (this is a pointer into somewhere in Point_segs).
	int path_count; // The number of segments in the path we're looking at.
	// The values for each held weapon go by weapon ID, and are set based on how likely it is Algo doesn't have the weapon. It's only allowed to use a certain ID's weapon if its index is 0.
	// They start at 1, getting influenced by robot drop chances (automatically set to 0 if a weapon is picked up directly). Once it reaches a certain decimal value (1/16 chance), it automatically sets to 0.
	ParTime.heldWeapons[0] = 0;
	for (i = 1; i < 21; i++)
		ParTime.heldWeapons[i] = 1;
	ParTime.heldWeapons[FLARE_ID] = 0;
	// Quads work the same.
	ParTime.hasQuads = 1;
	ParTime.laser_level = 0;
	ParTime.simulatedEnergy = 100;
	ParTime.vulcanAmmo = 0;
	ParTime.matcenTime = 0;
	ParTime.objectives = 0;
	ParTime.energy_gained_per_pickup = 18 - Difficulty_level * 3;
	Ranking.num_hostages = 0;
	ParTime.objectiveEnergies[0] = 100;
	ParTime.objectiveFuelcenTripTimes[0] = -1; // We will never refill at the start because our energy is 100. Don't even bother doing the pathfinds here.
	ParTime.energyUsed = 0;
	ParTime.energyGained = 0;
	ParTime.speed = 0;
	ParTime.lastCombatTime = 0;
	ParTime.lastWeapon = -1;
	for (i = 0; i < MAX_OBJECTIVES; i++) {
		for (j = 0; j < MAX_OBJECTIVES; j++)
			ParTime.objectiveDistances[i][j] = -1;
	}
	Ranking.maxScore = 0;
	ParTime.thisWallUnlockedCalls = 0;
	double totalPathLength = 0;

	// Calculate start time.
	timer_update();
	start_timer_value = timer_query();

	ParTime.loops = 2; // So the accessibility check doesn't trip up on reactor stuff.
	// Populate the locked walls list.
	initLockedWalls(1);

	for (i = 0; i <= Highest_segment_index; i++) { // Iterate through every side of every segment, measuring their sizes.
		for (int s = 0; s < MAX_SIDES_PER_SEGMENT; s++) {
			if (Segments[i].children[s] > -1) { // Don't measure closed sides. We can't go through them anyway.
				double size;
				// Measure the distance between all of that side's verts to determine whether we can fit. ai_door_is_openable will use them later to disallow passage if we can't.
				int a = vm_vec_dist(&Vertices[Segments[i].verts[Side_to_verts[s][0]]], &Vertices[Segments[i].verts[Side_to_verts[s][1]]]);
				int b = vm_vec_dist(&Vertices[Segments[i].verts[Side_to_verts[s][1]]], &Vertices[Segments[i].verts[Side_to_verts[s][2]]]);
				int c = vm_vec_dist(&Vertices[Segments[i].verts[Side_to_verts[s][2]]], &Vertices[Segments[i].verts[Side_to_verts[s][3]]]);
				int d = vm_vec_dist(&Vertices[Segments[i].verts[Side_to_verts[s][3]]], &Vertices[Segments[i].verts[Side_to_verts[s][0]]]);
				int min_x = max(a, c);
				int min_y = max(b, d);
				size = min(min_x, min_y);
				ParTime.shipFitsThroughSide[i][s] = (size >= ConsoleObject->size * 2); // Thanks to ProxyOne for helping with the calculations.
			}
			else
				ParTime.shipFitsThroughSide[i][s] = 1; // If a side is closed, mark it down as big enough.
		}
	}
	for (i = 0; i <= Highest_segment_index; i++) // Lay out the map for where the "inaccessible" territory is so we can mark objectives within it as such.
		ParTime.isSegmentAccessible[i] = determineSegmentAccessibility(i);

	ParTime.loops = 0; // How many times the pathmaking process has repeated. This determines what toDoList is populated with, to make sure things are gone to in the right order.

	// Initialize all matcens to 3 lives and no cooldown.
	for (i = 0; i < Num_robot_centers; i++) {
		ParTime.matcenLives[i] = 3;
		ParTime.matcenLastTriggered[i] = -(30 - 2 * Difficulty_level); // 0 would mean matcens can't be triggered for up to 30 seconds into Algo's run.
		ParTime.matcenLastInteracted[i] = 0;
		ParTime.matcenQueuedBots[i] = 0;
		ParTime.matcenSpawnedBots[i] = 0;
	}

	while (ParTime.loops < 4) {
		// Collect our objectives at this stage...
		if (ParTime.loops == 0) {
			partime_objective objective;
			objective.type = OBJECTIVE_TYPE_OBJECT;
			objective.ID = 0;
			objective.num_prerequisites = 0;
			addObjectiveToList(objective, 0, 0);
			for (i = 0; i <= Highest_object_index; i++) { // Populate the to-do list with all robots, hostages, weapons, and laser powerups. Ignore robots not worth over zero, as the player isn't gonna go for those. This should never happen, but it's just a failsafe.
				if ((Objects[i].type == OBJ_ROBOT && !Robot_info[Objects[i].id].boss_flag) || Objects[i].type == OBJ_HOSTAGE || (Objects[i].type == OBJ_POWERUP && (Objects[i].id == POW_EXTRA_LIFE || Objects[i].id == POW_LASER || Objects[i].id == POW_QUAD_FIRE || Objects[i].id == POW_VULCAN_WEAPON || Objects[i].id == POW_SPREADFIRE_WEAPON || Objects[i].id == POW_PLASMA_WEAPON || Objects[i].id == POW_FUSION_WEAPON))) {
					objective.type = OBJECTIVE_TYPE_OBJECT;
					objective.ID = i;
					addObjectiveToList(objective, 0, 0);
				}
			}
		}
		if (ParTime.loops == 1) {
			int levelHasReactor = 0;
			for (i = 0; i <= Highest_object_index; i++) { // Populate the to-do list with all reactors and bosses.
				if (Objects[i].type == OBJ_CNTRLCEN) {
					partime_objective objective = { OBJECTIVE_TYPE_OBJECT, i };
					addObjectiveToList(objective, 0, 0);
					levelHasReactor = 1;
				}
			}
			if (!levelHasReactor) {
				int bossScore;
				int highestBossScore = 0;
				int targetedBossID = -1;
				for (i = 0; i <= Highest_object_index; i++) {
					robot_info* robInfo = &Robot_info[Objects[i].id];
					if (Objects[i].type == OBJ_ROBOT && robInfo->boss_flag) { // Look at every boss, adding only the highest point value.
						// Killing any boss in levels with multiple kills ALL of them, only giving points for the one directly killed, so the player needs to target the highest-scoring one for the best rank. Give them the time needed for that one.
						// This means players may have to replay levels a bunch to find which boss gives most out of custom bosses/values, but I don't think that's a cause for great concern.
						bossScore = robInfo->score_value;
						if (Objects[i].contains_count > 0) { // Shoutout to the creator of Chaos At Bay 32 from LOTW for making a heavy driller contain -61 extra lives and breaking the mod. I'm at a loss for words man...
							if (Objects[i].contains_type == OBJ_ROBOT)
								bossScore += Robot_info[Objects[i].contains_id].score_value * Objects[i].contains_count;
							if (Objects[i].contains_type == OBJ_POWERUP && Objects[i].contains_id == POW_EXTRA_LIFE)
								bossScore += Objects[i].contains_count * EXTRA_LIFE_SCORE;
						}
						else if (robInfo->contains_count > 0) {
							if (robInfo->contains_type == OBJ_ROBOT)
								bossScore += Robot_info[Objects[i].contains_id].score_value * Objects[i].contains_count;
							if (robInfo->contains_type == OBJ_POWERUP && robInfo->contains_id == POW_EXTRA_LIFE)
								bossScore += robInfo->contains_count * EXTRA_LIFE_SCORE;
						}
						ParTime.combatTime += 6; // Each boss has its own deathroll that lasts six seconds one at a time.
						if (bossScore > highestBossScore) {
							highestBossScore = bossScore;
							targetedBossID = i;
						}
					}
				}
				for (int n = 0; n < ParTime.doneListSize; n++) // Don't get the boss if we already had to get him due to key stuff (LOTW The Pit).
					if (ParTime.doneList[n].type == OBJECTIVE_TYPE_OBJECT && ParTime.doneList[n].ID == targetedBossID)
						targetedBossID = -1;
				if (targetedBossID > -1) { // If a level doesn't have a reactor OR boss, don't add the non-existent boss to the to-do list.
					partime_objective objective = { OBJECTIVE_TYPE_OBJECT, targetedBossID };
					addObjectiveToList(objective, 0, 0);
					// Let's hope no one makes a boss be worth negative points.
				}
			}
		}
		if (ParTime.loops == 3) // Put the exit on the list.
			for (i = 0; i <= Num_triggers; i++)
				if (Triggers[i].flags == TRIGGER_EXIT || Triggers[i].flags == TRIGGER_SECRET_EXIT)
					for (j = 0; j < Num_walls; j++)
						if (Walls[j].trigger == i && Walls[j].type != WALL_CLOSED) { // Ignore exit triggers attached to walls we can't pass through.
							partime_objective objective;
							if (findConnectedWallNum(j) != -1) {
								objective.type = OBJECTIVE_TYPE_TRIGGER;
								objective.ID = findConnectedWallNum(j);
							}
							else {
								objective.type = OBJECTIVE_TYPE_TRIGGER;
								objective.ID = j;
							}
							addObjectiveToList(objective, 0, 0);
						}

		int foundValidObjective;
		short player_path_length;
		int objectiveSegnum;
		partime_objective objective;
		partime_objective nearestObjective;
		double pathLength;
		double shortestPathLength;
		int isLegal;

		// Cache all objective pair distances here.
		int oldLoops = ParTime.loops;
		ParTime.loops = 2; // So stuff with reactors works right... again. thisWallUnlocked should just check for reactors in doneList instead of checking ParTime.loops, but having for loops in there sucks!
		partime_objective fromObjective;
		partime_objective toObjective;
		int startingSegnum;
		// We need to cache stuff from both lists so path lengths are accurate, so make which one them index based.
		// We can't just add unlocks to the to do list regardless, or it breaks prereq detection.
		for (i = 0; i < ParTime.toDoListSize + ParTime.doneListSize; i++) {
			if (i < ParTime.toDoListSize) {
				fromObjective.type = ParTime.toDoList[i].type;
				fromObjective.ID = ParTime.toDoList[i].ID;
			}
			else {
				fromObjective.type = ParTime.doneList[i - ParTime.toDoListSize].type;
				fromObjective.ID = ParTime.doneList[i - ParTime.toDoListSize].ID;
			}
			startingSegnum = getObjectiveSegnum(fromObjective);
			for (j = 0; j < ParTime.toDoListSize + ParTime.doneListSize; j++) {
				if (j < ParTime.toDoListSize) {
					toObjective.type = ParTime.toDoList[j].type;
					toObjective.ID = ParTime.toDoList[j].ID;
				}
				else {
					toObjective.type = ParTime.doneList[j - ParTime.toDoListSize].type;
					toObjective.ID = ParTime.doneList[j - ParTime.toDoListSize].ID;
				}
				int fromIndex = fromObjective.ID + (fromObjective.type > 1) * 350;
				int toIndex = toObjective.ID + (toObjective.type > 1) * 350;
				if (i == j) { // Equal indicies (given objective to itself) will always have 0 path length, so skip the work in this case.
					ParTime.objectiveDistances[fromIndex][toIndex] = 0;
				}
				else if (ParTime.objectiveDistances[fromIndex][toIndex] == -1) { // Don't repeat indices.
					objectiveSegnum = getObjectiveSegnum(toObjective);
					player_path_length = create_path_partime(startingSegnum, objectiveSegnum, toObjective, 1, ParTime.doneListSize);
					if (player_path_length == 1)
						ParTime.lastPosition = getObjectivePosition(fromObjective); // So paths within one segment give accurate lengths.
					pathLength = calculate_path_length_partime(player_path_length, toObjective) / SHIP_MOVE_SPEED;
					ParTime.objectiveDistances[fromIndex][toIndex] = pathLength;
					// Put the same value in the swapped indices.
					ParTime.objectiveDistances[toIndex][fromIndex] = pathLength;
				}
			}
		}
		ParTime.loops = oldLoops;

		// Time to create an initial path. We'll do nearest neighbor with the cached path lengths.
		// We still have to worry about optimization, since 2-opt is gonna make igmprovements based on this path.
		// It doesn't have to be exact. Just good enough for 2-opt to have a ood starting basis.
		// We'll be doing n(n + 1)/2 + n + segments pathfinds, which will take a few seconds on the largest levels.
		if (!ParTime.loops) {
			initLockedWalls(0);
			ParTime.doneListSize = 0; // So locked walls can be detected correctly.

			// First, add the player to the done list. The player object is always ID 0. We add this to the list so the future loops have something to start from.
			objective.type = OBJECTIVE_TYPE_OBJECT;
			objective.ID = 0;
			objective.num_prerequisites = 0;
			removeObjectiveFromList(objective);
			addObjectiveToList(objective, 1, 0);
			lastObjective = objective;
			ParTime.lastPosition = ConsoleObject->pos; // Reset position after path length caching used it.
		}
		while (ParTime.toDoListSize) {
			// Start at the point we left off at the end of the previous par time loop, so illegal orders aren't established (EG exit not being placed last).
			foundValidObjective = 0;
			shortestPathLength = -1;
			for (j = 0; j < ParTime.toDoListSize; j++) {
				objective = ParTime.toDoList[j];
				pathLength = ParTime.objectiveDistances[lastObjective.ID + (lastObjective.type > 1) * 350][objective.ID + (objective.type > 1) * 350];
				if (pathLength >= shortestPathLength && shortestPathLength > -1)
					continue; // The rest of the process doesn't matter, as this objective isn't getting picked right now because it's not closest valid.
				isLegal = 1;
				for (int n = 0; n < objective.num_prerequisites; n++) {
					if (!thisWallUnlocked(objective.prerequisites[n], objective.type, objective.ID, 0, ParTime.doneListSize)) {
						isLegal = 0;
						break;
					}
				}
				// Make sure it's legal, and that if it's a type three wall, it's not locked itself.
				if (isLegal && (!(objective.type == OBJECTIVE_TYPE_WALL && !thisWallUnlocked(objective.ID, OBJECTIVE_TYPE_WALL, objective.ID, 1, ParTime.doneListSize)))) {
					nearestObjective = objective;
					shortestPathLength = pathLength;
				}
			}
			if (shortestPathLength > -1) {
				objectiveSegnum = getObjectiveSegnum(nearestObjective);
				// Draw a path as far as we can to the objective, avoiding areas the ship can't currently get to.
				// For certain objective types, ignore any closed walls or small gaps. This is primarily for shooting through them, as some objectives can be gotten remotely.
				player_path_length = create_path_partime(ParTime.segnum, objectiveSegnum, nearestObjective, 1, ParTime.doneListSize);
				foundValidObjective = 1;
				addObjectiveToList(nearestObjective, 1, ParTime.doneListSize);
				removeObjectiveFromList(nearestObjective);
				updateAlgosPosition(nearestObjective, player_path_length, objectiveSegnum, ParTime.doneListSize);
				lastObjective = nearestObjective;
				i--;
				printf("Inserted objective at segment %i.\n", objectiveSegnum);
				totalPathLength += shortestPathLength;
			}
			if (!foundValidObjective) // If all objectives were skipped earlier, stop instead of going through the list again. No objectives are reachable, so we must follow the path and go to the next loop.
				break;
		}

		// Do the required valid 2-opt swaps here.
		int pathImproved = 1;
		int a, b, n;
		// First get length of initial path. Doing it when objectives are inserted causes incorrect values.
		double curLength = 0;
		for (n = 0; n < ParTime.doneListSize - 1; n++) {
			a = ParTime.doneList[n].ID + (ParTime.doneList[n].type > 1) * 350;
			b = ParTime.doneList[n + 1].ID + (ParTime.doneList[n + 1].type > 1) * 350;
			curLength += ParTime.objectiveDistances[a][b];
		}
		double newLength;
		partime_objective tempDoneList[MAX_OBJECTIVES];
		for (n = 0; n < ParTime.doneListSize; n++)
			tempDoneList[n] = ParTime.doneList[n];
		while (!pathImproved) {
			pathImproved = 0;
			// We SHOULD start at i = 1 because we always want to start at spawn, but consequences for not doing so are negligible, and consequences for doing so can be severe.
			// We are at least certain that the starting point used won't be inacessible with starting locked walls.
			for (i = ParTime.doneListIndex; i < ParTime.doneListSize - 1; i++) {
				for (j = i + 2; j < ParTime.doneListSize - 1; j++) {
					swap_objectives(i, j);
					// Measure new path length. We can't take shortcuts here with a formula, because actual length changed varies based on which swaps were legal.
					// If there was an improvement, make the swap official by updating doneList with the temp one.
					newLength = 0;
					for (n = 0; n < ParTime.doneListSize - 1; n++) {
						a = ParTime.doneList[n].ID + (ParTime.doneList[n].type > 1) * 350;
						b = ParTime.doneList[n + 1].ID + (ParTime.doneList[n + 1].type > 1) * 350;
						newLength += ParTime.objectiveDistances[a][b];
						assert(ParTime.objectiveDistances[a][b] > -1);
					}
					if (newLength < curLength) {
						pathImproved = 1;
						printf("Improved movement time by %.3fs!\n", curLength - newLength);
						curLength = newLength;
						for (n = 0; n < ParTime.doneListSize; n++)
							tempDoneList[n] = ParTime.doneList[n];
					}
					else { // Undo the changes swap_objectives made if we didn't improve the route, so we can use it again for the next call.
						for (n = 0; n < ParTime.doneListSize; n++)
							ParTime.doneList[n] = tempDoneList[n];
					}
				}
			}
		}

		// Lastly, we travel through the objective list we just made, having Algo respond accordingly to them (collecting weapons, fighting robots, etc.).
		// First, update Algo's position.
		ParTime.segnum = lastSegnum;
		vms_vector segmentCenter;
		compute_segment_center(&segmentCenter, &Segments[lastSegnum]);
		ParTime.lastPosition = segmentCenter;

		for (int index = ParTime.doneListIndex; index < ParTime.doneListSize; index++) {
			objective.type = ParTime.doneList[index].type;
			objective.ID = ParTime.doneList[index].ID;
			ParTime.warpBackPoint = -1;
			objectiveSegnum = getObjectiveSegnum(objective);
			player_path_length = create_path_partime(ParTime.segnum, objectiveSegnum, objective, 1, index);
			//Assert(player_path_length); // If Algo makes any illegal moves on the final path, this will trip.
			pathLength = calculate_path_length_partime(player_path_length, objective);
			// Now we need to find out where to place Algo for accessible objectives.
			// In the case of phasing through locked walls to get certain objectives, set it before the first transparent one. In the case of going into places that are too small, set it before that.
			updateAlgosPosition(objective, player_path_length, objectiveSegnum, index);

			// Track resource consumption and robot combat.
			// If there's no path and we're doing straight line distance, we have no idea what we'd be crossing through, so tracking resources for the path would be meaningless.
			// We can still check the objective itself, though
			int hasThisObjective = 0; // If the next object is a weapon/laser level/quads, and algo already has it/is maxed out, skip it. We don't wanna waste time getting redundant powerups.
			int key; // For thief key stuff.
			if (objective.type == OBJECTIVE_TYPE_OBJECT && Objects[objective.ID].type == OBJ_POWERUP) { // I'm splitting up the if conditions this time.
				if (!ParTime.isSegmentAccessible[Objects[objective.ID].segnum]) // Don't go to a powerup that's inaccessible. We have to touch powerups directly to collect them.
					hasThisObjective = 1;
				int weaponIDs[5] = { 0, VULCAN_ID, SPREADFIRE_ID, PLASMA_ID, FUSION_ID };
				int objectIDs[5] = { 0, POW_VULCAN_WEAPON, POW_SPREADFIRE_WEAPON, POW_PLASMA_WEAPON, POW_FUSION_WEAPON };
				for (int n = 1; n < 5; n++)
					if (Objects[objective.ID].id == objectIDs[n] && !ParTime.heldWeapons[weaponIDs[n]])
						hasThisObjective = 1;
				if (Objects[objective.ID].id == POW_LASER && !ParTime.heldWeapons[LASER_ID_L4])
					hasThisObjective = 1;
				if (Objects[objective.ID].id == POW_QUAD_FIRE && !ParTime.hasQuads)
					hasThisObjective = 1;
				if (((Objects[objective.ID].id == POW_VULCAN_WEAPON && !ParTime.heldWeapons[VULCAN_ID])) && ParTime.vulcanAmmo == STARTING_VULCAN_AMMO * 4)
					hasThisObjective = 1;
			}
			if (!hasThisObjective) {
				double movementTimeIncrease = calculateMovementTime(pathLength, 0);
				ParTime.lastMovementTime = movementTimeIncrease;
				int nearestObjectiveSegnum = getObjectiveSegnum(objective);
				printf("Path from segment %i to %i: %.3fs\n", lastSegnum, nearestObjectiveSegnum, movementTimeIncrease);
				respond_to_objective_partime(objective, index);
				examine_path_partime(player_path_length);
				// Cap algo's energy and ammo like the player's.
				if (ParTime.vulcanAmmo > STARTING_VULCAN_AMMO * 4)
					ParTime.vulcanAmmo = STARTING_VULCAN_AMMO * 4;
				// Now move ourselves to the objective for the next pathfinding iteration, unless the objective wasn't reachable with just flight, in which case move ourselves as far as we COULD fly.	
				ParTime.movementTime += movementTimeIncrease;
				lastSegnum = ParTime.segnum;
			}
			else {
				ParTime.segnum = lastSegnum; // find_next_objective_partime just tried to set Algo's segnum to something, but it shouldn't be in this case, so force it back.
				compute_segment_center(&segmentCenter, &Segments[ParTime.segnum]);
				ParTime.lastPosition = segmentCenter;
			}
			if (ParTime.loops == 3) {
				int wall_num = findConnectedWallNum(objective.ID);
				if (wall_num == -1)
					wall_num = objective.ID;
				break; // Automatically break after one objective during the exits loop. We only wanna get the nearest accessible exit.
			}
			/*double shortestPathLength = -1;
			for (i = 0; i < Num_fuelcenters; i++) {
				if (Station[i].Type == SEGMENT_IS_FUELCEN) {
					create_path_points(ConsoleObject, ParTime.segnum, Station[i].segnum, Point_segs_free_ptr, &player_path_length, MAX_POINT_SEGS, 0, 0, -1, -1, 0, 0, index);
					if (player_path_length) {
						pathLength = calculate_path_length_partime(player_path_length, objective);
						if (pathLength < shortestPathLength || shortestPathLength == -1)
							shortestPathLength = pathLength;
					}
				}
			}*/
			ParTime.objectives++;
			ParTime.objectiveEnergies[ParTime.objectives] = ParTime.simulatedEnergy;
			//ParTime.objectiveFuelcenTripTimes[ParTime.objectives] = (shortestPathLength / SHIP_MOVE_SPEED) * 2; // Do *2 because it's a round trip.
		}
		ParTime.doneListIndex = ParTime.doneListSize;
		ParTime.loops++;
	}

	// To account for time and skill bonuses being equal to this, as well as hostage bonus.
	Ranking.maxScore += Ranking.num_hostages * HOSTAGE_BONUS;
	Ranking.maxScore *= 3;

	ParTime.energyTime = findEnergyTime();

	// Calculate end time.
	timer_update();
	end_timer_value = timer_query();
	printf("Estimated nearest neighbor movement time: %.3fs\n", totalPathLength);
	printf("Par time: %.3fs (%.3f movement, %.3f combat); Energy time: %.3fs, Matcen time: %.3fs\nCalculation time: %.3fs\n",
		ParTime.movementTime + ParTime.combatTime - ParTime.omittedMovementTime,
		ParTime.movementTime - ParTime.omittedMovementTime,
		ParTime.combatTime,
		ParTime.energyTime,
		ParTime.matcenTime,
		f2fl(end_timer_value - start_timer_value));

	// Par time is rounded up to the nearest five seconds so it looks better / legible on the result screen, leaves room for the time bonus, and looks like a human set it.
	Ranking.parTime = 5 * (1 + (int)(ParTime.movementTime + ParTime.combatTime - ParTime.omittedMovementTime + ParTime.energyTime) / 5);
	// Also because Doom did five second increments.
	// Par time will vary based on difficulty, so the player will always have to go fast for a high time bonus, even on lower difficulties.
}
// This file contains everything created for the dxx-redux-ranked mod created by Ratchet0203 in 2024-2026.

#include "ranks.h"
#include "object.h"
#include "gameseq.h"
#include "menu.h"
#include "gauges.h"
#include "math.h"
#include "text.h"
#include "mission.h"
#include "config.h"
#include "state.h"
#include "gamefont.h"
#include "pngfile.h"
#include "playsave.h"
#include "args.h"
#ifdef OGL
#include "ogl_init.h"
#endif

extern int Missile_gun;
extern fix StartingShields;
extern unsigned char decodebuf[1024 * 1024];
extern int First_secret_visit;
extern int Omega_charge;

// The penalty for dying/loading should scale with the level's par time, so longer levels are more forgiving and vice versa.
// This is the average of all official levels' par times across all difficulties, rounded up to the nearest five seconds.
#define DEATH_PENALTY_LENGTH_FACTOR 360 // This value is out of date, and will be changed right before 1.1.2's release.

void updateMissedRngSpawn(object* obj)
{
	if (obj->matcen_creator || obj->flags & OF_OBJECT_DROPPED) {
		if (Current_level_num > 0) {
			Ranking.excludePoints += Robot_info[obj->id].score_value;
			if (!obj->matcen_creator && (obj->flags & OF_OBJECT_DROPPED))
				Ranking.missedRngSpawn += Robot_info[obj->id].score_value;
		}
		else {
			Ranking.secretExcludePoints += Robot_info[obj->id].score_value;
			if (!obj->matcen_creator && (obj->flags & OF_OBJECT_DROPPED))
				Ranking.secretMissedRngSpawn += Robot_info[obj->id].score_value;
		}
	}
}

void getLevelNameFromRankFile(int level_num, char* buffer)
{
	char filename[256];
	sprintf(filename, "ranks/%s/%s/level%d.hi", Players[Player_num].callsign, Current_mission->filename, level_num); // Find file for the requested level.
	// Secret levels are detected and handled differently for this function, to make the code in do_best_ranks_menu() neater.
	if (level_num > Current_mission->last_level)
		sprintf(filename, "ranks/%s/%s/levelS%d.hi", Players[Player_num].callsign, Current_mission->filename, level_num - Current_mission->last_level);
	PHYSFS_file* fp = PHYSFS_openRead(filename);
	if (fp == NULL)
		sprintf(buffer, "???");
	else {
		for (int i = 0; i < 10; i++)
			PHYSFSX_fgets(buffer, 256, fp); // Get a line ten times because the tenth line has the level name.
	}
	PHYSFS_close(fp);
}

void resetSecretRankedStuff()
{
	Ranking.secretDeathCount = 0;
	Ranking.secretLoadCount = 0;
	Ranking.secretlevel_time = 0;
	Ranking.secretExcludePoints = 0;
	Ranking.secretRankScore = 0;
	Ranking.secretMissedRngSpawn = 0;
	Ranking.secret_hostages_on_board = 0;
	Ranking.secretNoDamage = 1;
	First_secret_visit = 1;
}

void UpdateRestartStuff(int is_secret)
{
	// This function needs a flag for secret levels instead of using Current_level_num.
	// This is because the secret level's call happens before Current_level_num becomes negative.
	if (is_secret) {
		RestartLevel.secret_primary_weapon = Players[Player_num].primary_weapon;
		RestartLevel.secret_secondary_weapon = Players[Player_num].secondary_weapon;
		RestartLevel.secret_flags = Players[Player_num].flags;
		RestartLevel.secret_energy = Players[Player_num].energy;
		RestartLevel.secret_shields = Players[Player_num].shields;
		RestartLevel.secret_lives = Players[Player_num].lives;
		RestartLevel.secret_laser_level = Players[Player_num].laser_level;
		RestartLevel.secret_primary_weapon_flags = Players[Player_num].primary_weapon_flags;
		RestartLevel.secret_secondary_weapon_flags = Players[Player_num].secondary_weapon_flags;
		for (int i = 0; i < MAX_PRIMARY_WEAPONS; i++)
			RestartLevel.secret_primary_ammo[i] = Players[Player_num].primary_ammo[i];
		for (int i = 0; i < MAX_SECONDARY_WEAPONS; i++)
			RestartLevel.secret_secondary_ammo[i] = Players[Player_num].secondary_ammo[i];
		RestartLevel.secret_afterburner_charge = Players[Player_num].afterburner_charge;
		RestartLevel.secret_omega_charge = Omega_charge;
		RestartLevel.secret_Missile_gun = Missile_gun;
		RestartLevel.excludePoints = Ranking.excludePoints;
		RestartLevel.deathCount = Ranking.deathCount;
	}
	else {
		RestartLevel.primary_weapon = Players[Player_num].primary_weapon;
		RestartLevel.secondary_weapon = Players[Player_num].secondary_weapon;
		RestartLevel.flags = Players[Player_num].flags;
		RestartLevel.energy = Players[Player_num].energy;
		RestartLevel.shields = Players[Player_num].shields;
		RestartLevel.lives = Players[Player_num].lives;
		RestartLevel.laser_level = Players[Player_num].laser_level;
		RestartLevel.primary_weapon_flags = Players[Player_num].primary_weapon_flags;
		RestartLevel.secondary_weapon_flags = Players[Player_num].secondary_weapon_flags;
		for (int i = 0; i < MAX_PRIMARY_WEAPONS; i++)
			RestartLevel.primary_ammo[i] = Players[Player_num].primary_ammo[i];
		for (int i = 0; i < MAX_SECONDARY_WEAPONS; i++)
			RestartLevel.secondary_ammo[i] = Players[Player_num].secondary_ammo[i];
		RestartLevel.afterburner_charge = Players[Player_num].afterburner_charge;
		RestartLevel.omega_charge = Omega_charge;
		RestartLevel.Missile_gun = Missile_gun;
		RestartLevel.secretExcludePoints = Ranking.secretExcludePoints;
		RestartLevel.secretlevel_time = Ranking.secretlevel_time;
		RestartLevel.secretlast_score = Ranking.secretlast_score;
		RestartLevel.secret_hostages_on_board = Ranking.secret_hostages_on_board;
		RestartLevel.secretDeathCount = Ranking.secretDeathCount;
		RestartLevel.secretModDisabled = Ranking.secretModDisabled;
		RestartLevel.secretMissedRngSpawn = Ranking.secretMissedRngSpawn;
		RestartLevel.secretNoDamage = Ranking.secretNoDamage;
	}
}

// Populate any missing record files in the current mission, and populate the current level's name.
// level_num is used to ensure entering a level, leaving it, then deleting its record will clear its name as well.
void initRankFiles(int level_num)
{
	PHYSFS_file* fp;
	char filename[256];
	char buffer[256];
	int i = Current_mission->last_secret_level;
	sprintf(buffer, "ranks/%s/%s", Players[Player_num].callsign, Current_mission->filename);
	PHYSFS_mkdir(buffer);
	while (i <= Current_mission->last_level) {
		if (!i) { // There is no level 0.
			i++;
			continue;
		}
		if (i > 0) // Positive becomes levelx, negative becomes levelSx. We want this since secret levels are negative.
			sprintf(filename, "ranks/%s/%s/level%d.hi", Players[Player_num].callsign, Current_mission->filename, i);
		else
			sprintf(filename, "ranks/%s/%s/levelS%d.hi", Players[Player_num].callsign, Current_mission->filename, -i);
		fp = PHYSFS_openRead(filename);
		if (fp == NULL) {
			fp = PHYSFS_openWrite(filename);
			PHYSFSX_printf(fp, "-1\n");
			for (int n = 0; n < 8; n++)
				PHYSFSX_printf(fp, "\n");
			if (i == level_num)
				PHYSFSX_printf(fp, Current_level_name);
			else
				PHYSFSX_printf(fp, "???");
		}
		else if (i == level_num) {
			PHYSFSX_fgets(buffer, 256, fp);
			PHYSFS_close(fp);
			if (!stricmp(buffer, "-1")) {
				fp = PHYSFS_openWrite(filename);
				PHYSFSX_printf(fp, "-1\n");
				for (int n = 0; n < 8; n++)
					PHYSFSX_printf(fp, "\n");
				PHYSFSX_printf(fp, Current_level_name);
			}
		}
		PHYSFS_close(fp);
		i++;
	}
}

// Mode = 1: Removes the +/- off ranks if the setting to have them is off.
// Mode = 2: Converts ranks to values that are suitable for aggregate calculation, rather than the icon array.
// Mode = 3: Undoes mode 2's conversion so they can be represented with an icon again.
int adjustRanks(int value, int mode)
{
	switch (mode)
	{
	case 1:
		if (!PlayerCfg.RankShowPlusMinus && value > 1 && value < 14)
			return ((value + 1) / 3) * 3;
		return value;
	case 2:
		if (value == 1)
			return 1;
		if (value == 14)
			return 16;
		if (value == 15)
			return 19;
		return PlayerCfg.RankShowPlusMinus ? value + 2 : ((value + 1) / 3) * 3 + 1;
	case 3:
		if (!value)
			return 0;
		if (value < 4)
			return 1;
		if (value < 16)
			return PlayerCfg.RankShowPlusMinus ? value - 2 : ((value - 1) / 3) * 3;
		if (value < 19)
			return 14;
		return 15;
	}
}

// Arne's code, except for the image pos/size and fromBestRanksButton stuff.
int endlevel_current_rank;
grs_bitmap transparent;
int endlevel_handler(newmenu* menu, d_event* event, void* userdata) {
	if (!((Current_level_num > 0 && Ranking.modDisabled) || (Current_level_num < 0 && Ranking.secretModDisabled))) {
		switch (event->type) {
		case EVENT_WINDOW_DRAW:
			gr_palette_load(gr_palette);
			show_fullscr(&menu->background);
			grs_bitmap* bm = RankBitmaps[endlevel_current_rank];
			int x = grd_curscreen->sc_w * 0.4;
			int y = grd_curscreen->sc_h * 0.675;
			int h = grd_curscreen->sc_h * 0.1125;
			if (!endlevel_current_rank || endlevel_current_rank == 14)
				h *= 1.0806; // Make E-rank bigger to compensate for the tilt, and X too because it's just small lol.
			int w = 3 * h;
			if (!endlevel_current_rank || endlevel_current_rank == 2 || endlevel_current_rank == 5 || endlevel_current_rank == 8 || endlevel_current_rank == 11 || endlevel_current_rank == 13 || endlevel_current_rank == 14)
				x += w * 0.138888889; // Push the image right if it doesn't have a plus or minus, otherwise it won't be centered.
			ogl_ubitmapm_cs(x, y, w, h, bm, -1, F1_0);
			grs_bitmap oldbackground = menu->background;
			menu->background = transparent;
			int newmenu_draw(window * wind, newmenu * menu);
			int ret = newmenu_draw(newmenu_get_window(menu), menu);
			transparent = menu->background;
			menu->background = oldbackground;
			return ret;
		case EVENT_NEWMENU_SELECTED:
			if (Ranking.fromBestRanksButton == 1) {
				if (Ranking.startingLevel < 0) {
					nm_messagebox(NULL, 1, "Ok", "Can't start on secret level!\nTry saving before teleporter.");
					return 1;
				}
				else {
					if (!do_difficulty_menu())
						return 1;
					StartNewGame(Ranking.startingLevel);
				}
				break;
			}
		}
	}
	return 0;
}

// This function, previously called doEndLevelScoreGlitz, is in charge of calculating the score and rank of a run or record.
// mode = 0: Shows the result screen at the end of levels, using Ranking struct data that was being tracked throughout the level.
// mode = 1: Reads a record file to determine whether a score is a new record, whether a level is already beaten, or the numbers/icons to show on the best ranks menu.
// mode = 2: For viewing records in detail on the best ranks menu. Shows a result screen like mode 0, but reads from a file like mode 1.
int doScoreResult(int mode, int update_warm_start_status, int level_num, char* mission_filename)
{
	int level_points, skill_points, shield_points, energy_points, hostage_points, all_hostage_points = 0, endgame_points = 0;
#define N_GLITZITEMS 12
	char				m_str[N_GLITZITEMS][256];
	newmenu_item	m[N_GLITZITEMS + 1];
	int				i, c = 0;
	char				title[128];
	char filename[256];
	char levelName[256];
	sprintf(levelName, Current_level_name);
	char timeOfScore[256];

	level_points = Players[Player_num].score - Players[Player_num].last_score;
	// First, do vanilla bonus calculations. Skip if a secret level.
	if (level_num > 0 && !mode) { // !mode condition is to prevent points adding on the main menu and making extra life noises lol.
		//	Compute level player is on, deal with secret levels (negative numbers)
		int mine_level = Players[Player_num].level;
		if (mine_level < 0)
			mine_level *= -(Last_level / N_secret_levels);
		skill_points = 0;
		if (Difficulty_level > 1)
			skill_points = level_points * (Difficulty_level / 4);
		skill_points -= skill_points % 100;
		shield_points = f2i(Players[Player_num].shields) * 5 * mine_level;
		shield_points -= shield_points % 50;
		energy_points = f2i(Players[Player_num].energy) * 2 * mine_level;
		energy_points -= energy_points % 50;
		hostage_points = Players[Player_num].hostages_on_board * 500 * (Difficulty_level + 1);
		if (Players[Player_num].hostages_on_board == Players[Player_num].hostages_level)
			all_hostage_points = Players[Player_num].hostages_on_board * 1000 * (Difficulty_level + 1);
		int	is_last_level;
		if (!cheats.enabled && !(Game_mode & GM_MULTI) && (Players[Player_num].lives) && (level_num == Last_level)) {		//player has finished the game!
			endgame_points = Players[Player_num].lives * 10000;
			is_last_level = 1;
		}
		else
			endgame_points = is_last_level = 0;
		if (!cheats.enabled)
			add_bonus_points_to_score(shield_points + energy_points + skill_points + hostage_points + all_hostage_points + endgame_points);
		RestartLevel.isResults = 1;
		updateSgrFile(2, -1); // For if the player loads back into the level.
	}
	else {
		Ranking.modDisabled = 0; // Set this to 0 so the rank image loads if the player loaded an unsupported save on their last played level.
		Ranking.secretModDisabled = 0; // Same thing but secret level.
		level_points = Players[Player_num].score - Ranking.secretlast_score; // We still need this, even if above condition failed.
	}

	int modDisabled = level_num > 0 ? Ranking.modDisabled : Ranking.secretModDisabled;
	if (modDisabled) { // Only print the modded result screen if the mod is enabled. Print the vanilla one otherwise, because loading unsupported saves causes missing crucial mod info.
		if (cheats.enabled) { // Zero out all the bonuses when cheating while the mod's off.
			shield_points = 0;
			energy_points = 0;
			hostage_points = 0;
			skill_points = 0;
			all_hostage_points = 0;
			endgame_points = 0;
		}
		sprintf(m_str[c++], "%s%i", TXT_SHIELD_BONUS, shield_points);
		sprintf(m_str[c++], "%s%i", TXT_ENERGY_BONUS, energy_points);
		sprintf(m_str[c++], "%s%i", TXT_HOSTAGE_BONUS, hostage_points);
		sprintf(m_str[c++], "%s%i\n", TXT_SKILL_BONUS, skill_points);
		if (!cheats.enabled && (Players[Player_num].hostages_on_board == Players[Player_num].hostages_level))
			sprintf(m_str[c++], "%s%i\n", TXT_FULL_RESCUE_BONUS, all_hostage_points);
		if (!cheats.enabled && !(Game_mode & GM_MULTI) && (Players[Player_num].lives) && (level_num == Last_level))		//player has finished the game!
			sprintf(m_str[c++], "%s%i\n", TXT_SHIP_BONUS, endgame_points);
		sprintf(m_str[c++], "%s%i\n", TXT_TOTAL_BONUS, shield_points + energy_points + hostage_points + skill_points + all_hostage_points + endgame_points);
		sprintf(m_str[c++], "%s%i", TXT_TOTAL_SCORE, Players[Player_num].score);
	}
	else {
		if (level_num > 0) {
			if (Ranking.level_time == 0)
				Ranking.level_time = Players[Player_num].hours_level * 3600 + f2fl(Players[Player_num].time_level); // Failsafe for if this isn't updated.
			RestartLevel.restartsCache = RestartLevel.restarts;
			RestartLevel.restarts = 0;
		}
		else {
			RestartLevel.secretRestartsCache = RestartLevel.secretRestarts;
			RestartLevel.secretRestarts = 0;
		}
		// Now, do the mod scoring.
		int levelHostages = Ranking.num_hostages;
		int levelPoints = (Ranking.maxScore / 3) - Ranking.num_hostages * 5000;
		int parTime = Ranking.parTime;
		int playerPoints = level_points - Ranking.excludePoints;;
		double playerTime = Ranking.level_time;
		int playerHostages = Players[Player_num].hostages_on_board;
		int deathCount = Ranking.noDamage ? -1 : Ranking.deathCount;
		int loadCount = Ranking.loadCount;
		int missedRngSpawn = Ranking.missedRngSpawn;
		int maxScore = Ranking.maxScore;
		int warmStart = Ranking.warmStart;
		int difficulty = Difficulty_level;
		char buffer[256];
		if (mode) {
			sprintf(filename, "ranks/%s/%s/level%d.hi", Players[Player_num].callsign, mission_filename, level_num); // Find file for the requested level.
			if (level_num < 0)
				sprintf(filename, "ranks/%s/%s/levelS%d.hi", Players[Player_num].callsign, mission_filename, -level_num);
			PHYSFS_file* fp = PHYSFS_openRead(filename);
			if (fp == NULL) {
				Ranking.rank = -1;
				PHYSFS_close(fp);
				return -1;
			}
			else {
				PHYSFSX_fgets(buffer, 256, fp); // Fetch level data starting here. If a parameter isn't present in the file, it'll default to 0 in calculation.
				levelHostages = atoi(buffer);
				if (levelHostages < 0) { // If level is unplayed, we know because the first (and only) value in the file will be -1, which is impossible for the hostage count.
					Ranking.rank = 0;
					PHYSFS_close(fp);
					return 0;
				}
				else {
					PHYSFSX_fgets(buffer, 256, fp);
					levelPoints = atoi(buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					parTime = atoi(buffer);
					PHYSFSX_fgets(buffer, 256, fp); // Fetch player data starting here.
					playerPoints = atoi(buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					playerTime = atof(buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					playerHostages = atoi(buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					difficulty = atoi(buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					deathCount = atoi(buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					missedRngSpawn = atoi(buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					sprintf(levelName, buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					sprintf(timeOfScore, buffer);
					PHYSFSX_fgets(buffer, 256, fp);
					warmStart = atoi(buffer);
					if (update_warm_start_status)
						Ranking.warmStart = warmStart;
					PHYSFSX_fgets(buffer, 256, fp);
					loadCount = atoi(buffer);
					maxScore = (levelPoints + levelHostages * 5000) * 3;
				}
			}
			PHYSFS_close(fp);
		}
		else if (level_num < 0) {
			levelHostages = Ranking.secret_num_hostages;
			levelPoints = (Ranking.secretMaxScore / 3) - Ranking.secret_num_hostages * 5000;
			parTime = Ranking.secretParTime;
			playerPoints = level_points - Ranking.secretExcludePoints;
			playerTime = f2fl(Ranking.secretlevel_time);
			playerHostages = Ranking.secret_hostages_on_board;
			deathCount = Ranking.secretNoDamage ? -1 : Ranking.secretDeathCount;
			loadCount = Ranking.secretLoadCount;
			missedRngSpawn = Ranking.secretMissedRngSpawn;
			maxScore = Ranking.secretMaxScore;
			warmStart = 0;
		}

		// Level points are self explanatory. They work exactly like in vanilla, except bots spawned by matcens or bosses give nothing. Thieves are extra credit.
		// Energy, shield and ship bonuses have been removed due to being unreliable indicators of player performance. To make up for missing ship bonus, extra life powerups now give 10000 level score.
		// Any points from randomly dropped bots that aren't killed go in a separate penalty to keep the score requirements for levels consistent no matter what bots drop.
		// Time bonus starts at twice the max level + hostage scores, and has a half life of the par time.
		// Hostage points are the same as they were in vanilla, with full rescue bonus being merged into it, except the difficulty multiplier is 8/9/10/11/12 out of 12, rather than 1/2/3/4/5 out of 5.
		// Skill bonus is the same as vanilla, except both games have Descent 2's difficulty multiplier, but Rookie's has half of Hotshot's instead of 0, to incentivize playing all five difficulties.
		// It's also based on time and hostage points as well, not just level points. The difficulty multiplier is 0/0.125/0.25/0.375/0.5.
		// All above ensures that 100% level+hostage points at par with no deaths will always give you exactly enough for B+/A-/A/A+/S (unless no damage).
		// In this case, level+hostage points and time points are always weighted 50-50, meaning what you do is just as important as how fast you do it.
		// any% playstyle should be equally viable as 100% on average, however, as any missed level/hostage points will be made up by the time bonus gained from skipping them.
		// NOTE: Vanilla score is still tracked in the background to increment lives and submit to the high scores board as normal. It's just hidden most of the time.
		int timePoints = (maxScore / 1.5) / pow(2, playerTime / parTime);
		int hostagePoints = playerHostages * 5000;
		if (playerHostages < levelHostages)
			hostagePoints /= 3;
		int skillPoints = ceil(((playerPoints + timePoints + hostagePoints) * (difficulty / 8.0)));
		missedRngSpawn = min(floor(missedRngSpawn * ((difficulty + 8) / 8.0)), 0); // Add skill bonus multiplier here instead of in the record file at results, in case we wanna change the multiplier.
		int deathLoadPoints = 0;
		double effectiveDeathLoadCount = max(0, deathCount) + loadCount; // A load, in terms of score, is equivalent to a death.
		if (effectiveDeathLoadCount) {
			effectiveDeathLoadCount /= ((double)parTime / DEATH_PENALTY_LENGTH_FACTOR); // Longer level = more forgiving penalty.
			if (levelPoints)
				effectiveDeathLoadCount /= (double)playerPoints / levelPoints; // Less completion = harsher penalty to avoid rewarding early suicides on countdown levels.
			if (playerPoints)
				deathLoadPoints = -(maxScore * 0.5 - maxScore * (0.5 / pow(2, effectiveDeathLoadCount / 2))); // Every two effectiveDeathLoadCount = half the score loss of the previous two, meaning a max penalty of -2 letter ranks.
			else if (deathCount + loadCount)
				deathLoadPoints = -maxScore * 0.5; // Player got no level points, max out penalty to avoid div 0 error.
		}
		if (deathCount == -1 && levelPoints) // No damage = +1 rank letter, which on Insane is enough to achieve the secret X-rank as long as the above criteria is also met.
			deathLoadPoints += ceil(((double)maxScore / 4) * ((double)playerPoints / levelPoints)); // Round up instead of down for no damage bonus so score can't fall a point short and miss a rank.
		int score = playerPoints + skillPoints + timePoints + missedRngSpawn + hostagePoints + deathLoadPoints;

		// Calculate rank based on how much of the max score the player achieved.
		// X >= 125%, S = 100-124%, A = 75-99%, B = 50-74%, C = 25-49%, D = 0-24%, E < 0%
		// For ranks A-D, if RankShowPlusMinus is enabled, the lower third of the range gets a - and the upper third gets a +.
		// Higher ranks are designed to be hard, while lower ranks are still generous, to ensure players feel a sense of improvement no matter what skill level they are.
		int rankPoints = floor(((double)score / maxScore) * 12);
		int rank = 1;
		if (rankPoints >= 0)
			rank = rankPoints + 2;
		if (rankPoints > 11 && rankPoints < 15)
			rank = 14;
		if (rankPoints > 14 || maxScore == 0)
			rank = 15;

		if (mode == 1) {
			Ranking.calculatedScore = score;
			Ranking.rank = rank;
		}
		else {
			endlevel_current_rank = adjustRanks(rank, 1) - 1;

			int minutes = playerTime / 60;
			double seconds = playerTime - minutes * 60;
			int parMinutes = parTime / 60;
			int parSeconds = parTime % 60;
			char* diffnames[5] = { "Trainee", "Rookie", "Hotshot", "Ace", "Insane" };
			char timeText[256];
			char parTimeString[256];
			if (seconds < 10 || seconds == 60)
				sprintf(timeText, "%i:0%.3f", minutes, seconds);
			else
				sprintf(timeText, "%i:%.3f", minutes, seconds);
			if (parSeconds < 10)
				sprintf(parTimeString, "%i:0%i", parMinutes, parSeconds);
			else
				sprintf(parTimeString, "%i:%i", parMinutes, parSeconds);
			sprintf(m_str[c++], "Score: %i/%i\t%i", playerPoints, levelPoints, playerPoints);
			sprintf(m_str[c++], "Time: %s/%s\t%i", timeText, parTimeString, timePoints);
			sprintf(m_str[c++], "Hostages: %i/%i\t%i", playerHostages, levelHostages, hostagePoints);
			sprintf(m_str[c++], "Skill: %s\t%i", diffnames[difficulty], skillPoints);
			if (loadCount) {
				if (deathCount == -1)
					sprintf(m_str[c++], "No damage, Loads: %i\t%i", loadCount, deathLoadPoints);
				else
					sprintf(m_str[c++], "Deaths: %i, Loads: %i\t%i", deathCount, loadCount, deathLoadPoints);
			}
			else {
				if (deathCount == -1)
					sprintf(m_str[c++], "No damage\t%i", deathLoadPoints);
				else
					sprintf(m_str[c++], "Deaths: %i\t%i", deathCount, deathLoadPoints);
			}
			if (missedRngSpawn < 0)
				sprintf(m_str[c++], "Missed RNG spawn: \t%i\n", missedRngSpawn);
			else
				strcpy(m_str[c++], "\n");
			if (warmStart)
				sprintf(m_str[c++], "Total score\t* %i", score);
			else
				sprintf(m_str[c++], "Total score\t%i", score);

			int toNext = 0;
			if (rank == 1)
				toNext = -score;
			else if (rank < 15)
			{
				int rankDivisor = 4;
				if (rank < 14 && PlayerCfg.RankShowPlusMinus)
					rankDivisor = 12;
				toNext = (maxScore / rankDivisor) - (score % (maxScore / rankDivisor));
			}
			if (mode == 2) {
				Ranking.fromBestRanksButton = 1; // So exiting a level and immediately going back into one via best ranks menu doesn't cause a loop.
				strcpy(m_str[c++], "\n\n\n");
				sprintf(m_str[c++], "To next rank:\t%i", toNext);
				sprintf(m_str[c++], "Set on %s", timeOfScore);
			}
			else {
				if (Ranking.cheated) {
					strcpy(m_str[c++], "\n\n\n");
					sprintf(m_str[c++], "To next rank:\t%i", toNext);
					sprintf(m_str[c++], "   Cheated, score not saved!   "); // Don't show vanilla score when cheating, as players already know it'll always be zero.
				}
				else {
					PHYSFS_File* fp;
					PHYSFS_File* temp;
					char temp_filename[256];
					sprintf(filename, "ranks/%s/%s/level%i.hi", Players[Player_num].callsign, mission_filename, Current_level_num);
					if (Current_level_num < 0)
						sprintf(filename, "ranks/%s/%s/levelS%i.hi", Players[Player_num].callsign, mission_filename, Current_level_num * -1);
					sprintf(temp_filename, "ranks/%s/%s/temp.hi", Players[Player_num].callsign, mission_filename);
					fp = PHYSFS_openRead(filename);
					if (fp != NULL) {
						if (Current_level_num > 0)
							doScoreResult(1, 0, Current_level_num, mission_filename);
						else
							doScoreResult(1, 0, Current_level_num, mission_filename);
						if (score > Ranking.calculatedScore || Ranking.rank < 1) {
							time_t timeOfScore = time(NULL);
							temp = PHYSFS_openWrite(temp_filename);
							PHYSFSX_printf(temp, "%i\n", levelHostages);
							PHYSFSX_printf(temp, "%i\n", levelPoints);
							PHYSFSX_printf(temp, "%i\n", parTime);
							PHYSFSX_printf(temp, "%i\n", playerPoints);
							PHYSFSX_printf(temp, "%.3f\n", playerTime);
							PHYSFSX_printf(temp, "%i\n", playerHostages);
							PHYSFSX_printf(temp, "%i\n", difficulty);
							PHYSFSX_printf(temp, "%i\n", deathCount);
							PHYSFSX_printf(temp, "%i\n", missedRngSpawn);
							PHYSFSX_printf(temp, "%s\n", levelName);
							PHYSFSX_printf(temp, "%s", ctime(&timeOfScore));
							PHYSFSX_printf(temp, "%i\n", warmStart);
							PHYSFSX_printf(temp, "%i", loadCount);
							PHYSFS_close(temp);
							PHYSFS_close(fp);
							PHYSFS_delete(filename);
							PHYSFSX_rename(temp_filename, filename);
						}
						PHYSFS_close(fp);
						if (score > Ranking.calculatedScore && Ranking.rank > 0)
							sprintf(m_str[c++], "New record!\n\n\n");
						else
							strcpy(m_str[c++], "\n\n\n");
					}
					else {
						sprintf(m_str[c++], "Saving error. Replay level.\n\n\n");
						PHYSFS_close(fp);
					}
					sprintf(m_str[c++], "To next rank:\t%i", toNext);
					sprintf(m_str[c++], "Vanilla score:\t      %i", Players[Player_num].score); // Show players' base game score at the end of each level, so they can still compete with it when using the mod.
				}
			}
		}

		for (i = 0; i < c; i++) {
			m[i].type = NM_TYPE_TEXT;
			m[i].text = m_str[i];
		}

		if (modDisabled) {
			if (Current_level_num < 0)
				sprintf(title, "%s %i %s\n %s %s \n", TXT_SECRET_LEVEL, -Current_level_num, TXT_COMPLETE, Current_level_name, TXT_DESTROYED);
			else
				sprintf(title, "%s %i %s\n%s %s \n", TXT_LEVEL, Current_level_num, TXT_COMPLETE, Current_level_name, TXT_DESTROYED);
		}
		else {
			if (mode == 2) {
				if (level_num > 0)
					sprintf(title, "%s on %s\nlevel %i: %s\nEnter plays, esc returns", Players[Player_num].callsign, Current_mission->mission_name, level_num, levelName);
				else
					sprintf(title, "%s on %s\nlevel S%i: %s\nEnter plays, esc returns", Players[Player_num].callsign, Current_mission->mission_name, -level_num, levelName);

				Ranking.startingLevel = level_num;
			}
			else {
				if (modDisabled)
					sprintf(title, "%s %i %s\n%s %s \n", TXT_LEVEL, level_num, TXT_COMPLETE, levelName, TXT_DESTROYED);
				else {
					if (Current_level_num < 0) {
						if (RestartLevel.secretLevelExitedYet)
							sprintf(title, "%s %i %s\n%s %s \n", TXT_SECRET_LEVEL, -level_num, TXT_COMPLETE, levelName, TXT_DESTROYED);
						else
							sprintf(title, "%s %i %s\n%s %s \nR restarts level", TXT_SECRET_LEVEL, -level_num, TXT_COMPLETE, levelName, TXT_DESTROYED);
					}
					else
						sprintf(title, "%s %i %s\n%s %s \nR restarts level", TXT_LEVEL, level_num, TXT_COMPLETE, levelName, TXT_DESTROYED);
				}
			}
		}

		Assert(c <= N_GLITZITEMS);

		if (mode != 1) {
			gr_init_bitmap_alloc(&transparent, BM_LINEAR, 0, 0, 1, 1, 1);
			transparent.bm_data[0] = 255;
			transparent.bm_flags |= BM_FLAG_TRANSPARENT;

			newmenu_do2(NULL, title, c, m, endlevel_handler, NULL, 0, STARS_BACKGROUND);
			newmenu_free_background();

			gr_free_bitmap_data(&transparent);
		}
	}

	return Ranking.rank;
}

void MakeRestartStuffCold()
{
	// Set restart stuff here so dying during self destruct correctly sets it for the next level. If this isn't done, the player can restart to get their "incinerated" stuff back.
	RestartLevel.primary_weapon = 0;
	RestartLevel.secondary_weapon = 0;
	RestartLevel.flags &= ~(PLAYER_FLAGS_QUAD_LASERS | PLAYER_FLAGS_CLOAKED | PLAYER_FLAGS_INVULNERABLE);
	RestartLevel.energy = INITIAL_ENERGY;
	RestartLevel.shields = StartingShields;
	RestartLevel.lives = Players[Player_num].lives;
	RestartLevel.laser_level = 0;
	RestartLevel.primary_weapon_flags = HAS_LASER_FLAG;
	RestartLevel.secondary_weapon_flags = HAS_CONCUSSION_FLAG;
	for (int i = 0; i < MAX_PRIMARY_WEAPONS; i++)
		RestartLevel.primary_ammo[i] = 0;
	for (int i = 0; i < MAX_SECONDARY_WEAPONS; i++)
		RestartLevel.secondary_ammo[i] = 0;
	RestartLevel.secondary_ammo[0] = 2 + NDL - Difficulty_level;
	RestartLevel.afterburner_charge = Players[Player_num].afterburner_charge;
	RestartLevel.omega_charge = Omega_charge;
	RestartLevel.Missile_gun = Missile_gun;
}

void InitiateRestart()
{
	if (Current_level_num > 0) {
		// Only change equipped weapon when restarting if it's one player didn't already have.
		if (!(RestartLevel.primary_weapon_flags & HAS_FLAG(Players[Player_num].primary_weapon)))
			Players[Player_num].primary_weapon = RestartLevel.primary_weapon;
		if (!(RestartLevel.secondary_weapon_flags & HAS_FLAG(Players[Player_num].secondary_weapon)))
			Players[Player_num].secondary_weapon = RestartLevel.secondary_weapon;
		Players[Player_num].score = Players[Player_num].last_score;
		Players[Player_num].flags = RestartLevel.flags;
		Players[Player_num].energy = RestartLevel.energy;
		Players[Player_num].shields = RestartLevel.shields;
		Players[Player_num].lives = RestartLevel.lives;
		Players[Player_num].laser_level = RestartLevel.laser_level;
		Players[Player_num].primary_weapon_flags = RestartLevel.primary_weapon_flags;
		Players[Player_num].secondary_weapon_flags = RestartLevel.secondary_weapon_flags;
		for (int i = 0; i < MAX_PRIMARY_WEAPONS; i++)
			Players[Player_num].primary_ammo[i] = RestartLevel.primary_ammo[i];
		for (int i = 0; i < MAX_SECONDARY_WEAPONS; i++)
			Players[Player_num].secondary_ammo[i] = RestartLevel.secondary_ammo[i];
		Players[Player_num].afterburner_charge = RestartLevel.afterburner_charge;
		Omega_charge = RestartLevel.omega_charge;
		Missile_gun = RestartLevel.Missile_gun;
		Ranking.secretExcludePoints = RestartLevel.secretExcludePoints;
		Ranking.secretlevel_time = RestartLevel.secretlevel_time;
		Ranking.secretlast_score = RestartLevel.secretlast_score;
		Ranking.secret_hostages_on_board = RestartLevel.secret_hostages_on_board;
		Ranking.secretDeathCount = RestartLevel.secretDeathCount;
		Ranking.secretModDisabled = RestartLevel.secretModDisabled;
		Ranking.secretMissedRngSpawn = RestartLevel.secretMissedRngSpawn;
		Ranking.secretNoDamage = RestartLevel.secretNoDamage;
		RestartLevel.restarts++;
	}
	else {
		if (!(RestartLevel.secret_primary_weapon_flags & HAS_FLAG(Players[Player_num].primary_weapon)))
			Players[Player_num].primary_weapon = RestartLevel.secret_primary_weapon;
		if (!(RestartLevel.secret_secondary_weapon_flags & HAS_FLAG(Players[Player_num].secondary_weapon)))
			Players[Player_num].secondary_weapon = RestartLevel.secret_secondary_weapon;
		Players[Player_num].score = Ranking.secretlast_score;
		Players[Player_num].flags = RestartLevel.secret_flags;
		Players[Player_num].energy = RestartLevel.secret_energy;
		Players[Player_num].shields = RestartLevel.secret_shields;
		Players[Player_num].lives = RestartLevel.secret_lives;
		Players[Player_num].laser_level = RestartLevel.secret_laser_level;
		Players[Player_num].primary_weapon_flags = RestartLevel.secret_primary_weapon_flags;
		Players[Player_num].secondary_weapon_flags = RestartLevel.secret_secondary_weapon_flags;
		for (int i = 0; i < MAX_PRIMARY_WEAPONS; i++)
			Players[Player_num].primary_ammo[i] = RestartLevel.secret_primary_ammo[i];
		for (int i = 0; i < MAX_SECONDARY_WEAPONS; i++)
			Players[Player_num].secondary_ammo[i] = RestartLevel.secret_secondary_ammo[i];
		Players[Player_num].afterburner_charge = RestartLevel.secret_afterburner_charge;
		Omega_charge = RestartLevel.secret_omega_charge;
		Missile_gun = RestartLevel.secret_Missile_gun;
		Ranking.excludePoints = RestartLevel.excludePoints;
		Ranking.deathCount = RestartLevel.deathCount;
		RestartLevel.secretRestarts++;
	}
}

int checkForWarmStart()
{
	// First, check for too much shields, energy, lives, concussion missiles, vulcan ammo or laser level. Also check for quads.
	if (f2fl(Players[Player_num].shields) > 100 || f2fl(Players[Player_num].energy) > 100 || Players[Player_num].lives > 3 || Players[Player_num].secondary_ammo[CONCUSSION_INDEX] > 7 - Difficulty_level || Players[Player_num].primary_ammo[VULCAN_INDEX] || Players[Player_num].laser_level || Players[Player_num].flags & PLAYER_FLAGS_QUAD_LASERS)
		return 1;
	// In D2, we have to check for accessories.
	if (Players[Player_num].flags & PLAYER_FLAGS_HEADLIGHT || Players[Player_num].flags & PLAYER_FLAGS_AMMO_RACK || Players[Player_num].flags & PLAYER_FLAGS_MAP_ALL || Players[Player_num].flags & PLAYER_FLAGS_CONVERTER || Players[Player_num].flags & PLAYER_FLAGS_AFTERBURNER)
		return 1;
	// Next, check for the presence of any weapon besides lasers.
	for (int i = 1; i < 10; i++)
		if (Players[Player_num].primary_weapon_flags & HAS_FLAG(i))
			return 1;
	// Does the player have a point advantage for the next life?
	if (Players[Player_num].score % 50000)
		return 1;
	// Last, check for the presence of any missiles besides concussions.
	for (int i = 1; i < 10; i++)
		if (Players[Player_num].secondary_ammo[i])
			return 1;
	return 0; // Didn't find anything, not a warm start.
}

// mode = 0: Saving
// mode = 1: Loading
// mode = 2: Updating times
void updateSgrFile(int mode, int slotNum)
{
	// The sgr (save game ranked) file is used to store information about each save file.
	// When a save is loaded, any file saved to on that run will have its load count incremented.
	// This is to ensure the player is always penalized appropriately for their loading, no matter what combination of slots they use.
	// We need a file for this because that data is context sensitive and easy to exploit by the player
	// including by closing the game, which means everyday volatile memory won't work this time.
	char filename[256];
	sprintf(filename, "%s.sgr", Players[Player_num].callsign);

	char buffer[256];
	int i;
	int loadCounts[NUM_SAVES];
	fix levelTimes[NUM_SAVES];
	int associatedSlots[NUM_SAVES];
	int secretLoadCounts[NUM_SAVES];
	PHYSFS_file* fp;

	// Make sure we have a file to get things from.
	// The player can delete this file mid run to cheat the load penalty
	// but we don't really care. Just edit your rank files at that point.
	if (!PHYSFSX_exists(filename, 0)) {
		// If we don't have the file, make one.
		fp = PHYSFS_openWrite(filename);
		for (int i = 0; i < NUM_SAVES * 4; i++)
			PHYSFSX_printf(fp, "0");
		PHYSFS_close(fp);
	}

	// Get data from file.
	fp = PHYSFS_openRead(filename);
	for (i = 0; i < NUM_SAVES; i++)
	{
		PHYSFSX_fgets(buffer, 256, fp);
		loadCounts[i] = atoi(buffer);
	}
	for (i = 0; i < NUM_SAVES; i++)
	{
		PHYSFSX_fgets(buffer, 256, fp);
		levelTimes[i] = atoi(buffer);
	}
	for (i = 0; i < NUM_SAVES; i++)
	{
		PHYSFSX_fgets(buffer, 256, fp);
		associatedSlots[i] = atoi(buffer);
	}
	for (i = 0; i < NUM_SAVES; i++)
	{
		PHYSFSX_fgets(buffer, 256, fp);
		secretLoadCounts[i] = atoi(buffer);
	}
	PHYSFS_close(fp);

	switch (mode)
	{
	case 0:
		// Mark this slot number as part of the run so its load count will be increased.
		// We have to use +1 for things involving runSaves because you can't use bitwise with 0.
		Ranking.runSaves |= 1 << slotNum;

		// Synchronize the (secret) load counts of every file relevant to this run.
		for (i = 0; i < NUM_SAVES; i++) {
			if (Ranking.runSaves & HAS_FLAG(i)) {
				loadCounts[i] = Ranking.loadCount;
				associatedSlots[i] = Ranking.runSaves;
				secretLoadCounts[i] = Ranking.secretLoadCount;
			}
			else {
				// Clarify that this file is no longer associated with the one we just saved to
				// so a different run's time doesn't carry over to this one.
				associatedSlots[i] &= ~(1 << slotNum);
			}
		}
		break;
	case 1:
		// Take note of the slots associated with the one we just loaded.
		Ranking.runSaves = associatedSlots[slotNum];

		// Add a load (and secret one where applicable) to every file relevant to this run.
		for (i = 0; i < NUM_SAVES; i++) {
			if (Ranking.runSaves & HAS_FLAG(i)) {
				loadCounts[i]++;
				if (Ranking.secretLevelPresent)
					secretLoadCounts[i]++;
			}
		}
		Ranking.loadCount = loadCounts[slotNum];
		Players[Player_num].time_level = levelTimes[slotNum];
		Ranking.secretLoadCount = secretLoadCounts[slotNum];
		break;
	case 2:
		for (i = 0; i < NUM_SAVES; i++) {
			if (Ranking.runSaves & HAS_FLAG(i))
				levelTimes[i] = Players[Player_num].time_level;
		}
		break;
	}

	// Repopulate the file with the updated values.
	fp = PHYSFS_openWrite(filename);
	for (i = 0; i < NUM_SAVES; i++)
		PHYSFSX_printf(fp, "%i\n", loadCounts[i]);
	for (i = 0; i < NUM_SAVES; i++)
		PHYSFSX_printf(fp, "%i\n", levelTimes[i]);
	for (i = 0; i < NUM_SAVES; i++)
		PHYSFSX_printf(fp, "%i\n", associatedSlots[i]);
	for (i = 0; i < NUM_SAVES; i++)
		PHYSFSX_printf(fp, "%i\n", secretLoadCounts[i]);
	PHYSFS_close(fp);
}

int drawSmallRankImages(int* ranksList, listbox* lb)
{
	int listbox_draw(window * wind, listbox * lb);
	int rval = listbox_draw(lb->wind, lb);

	for (int i = lb->first_item; i < lb->first_item + LB_ITEMS_ON_SCREEN && i < lb->nitems; i++) {
		int rank = adjustRanks(ranksList[i], 1);
		if (rank == 0)
			continue;
		grs_bitmap* bm = RankBitmaps[rank - 1];
		int x = lb->box_x + lb->box_w - FSPACX(25); // align to right of listbox
		int y = lb->box_y + (i - lb->first_item) * LINE_SPACING;
		int h = LINE_SPACING * 0.7;
		if (rank == 1 || rank == 15)
			h *= 1.0806; // Make the E-rank bigger to account for the tilt, and X too because it's just small lol.
		int w = h * 3;
		ogl_ubitmapm_cs(x, y, w, h, bm, -1, F1_0);
	}
	return rval;
}

int ranks_menu_handler(listbox* lb, d_event* event, void* userdata)
{
	char** list = listbox_get_items(lb);
	int citem = listbox_get_citem(lb);
	int* ranks = (int*)userdata;

	switch (event->type)
	{
	case EVENT_KEY_COMMAND:
		return ranks_menu_keycommand(lb, event);
		break;
	case EVENT_NEWMENU_SELECTED:
		Ranking.lastSelectedItem = citem;
		Players[Player_num].lives = 3;
		Difficulty_level = PlayerCfg.DefaultDifficulty;
		if (citem < Current_mission->last_level) {
			if (doScoreResult(1, 1, citem + 1, Current_mission->filename) > 0) {
				doScoreResult(2, 1, citem + 1, Current_mission->filename);
			}
			else {
				if (!do_difficulty_menu())
					return 1;
				StartNewGame(citem + 1);
			}
		}
		else {
			if (doScoreResult(1, 1, Current_mission->last_level - (citem + 1), Current_mission->filename) > 0) {
				doScoreResult(2, 1, Current_mission->last_level - (citem + 1), Current_mission->filename);
			}
			else {
				nm_messagebox(NULL, 1, "Ok", "Can't start on secret level!\nTry saving in front of teleporter.");
				return 1;
			}
		}
		break;
	case EVENT_WINDOW_CLOSE:
		break;
	case EVENT_WINDOW_DRAW:
		return drawSmallRankImages(ranks, lb);
	default:
		break;
	}

	return 0;
}

int do_best_ranks_menu()
{
	int numlines = Current_mission->last_level - Current_mission->last_secret_level;
	char** list = (char**)malloc(sizeof(char*) * numlines);
	char message[256];
	sprintf(message, "%s's %s records\nSelect views details, <Ctrl-D> deletes\n* = Warm start", Players[Player_num].callsign, Current_mission->mission_name);
	char filename[256];
	int* ranks = (int*)malloc(sizeof(int) * numlines);
	int i;
	for (i = 0; i < numlines; i++)
	{
		sprintf(filename, "ranks/%s/%s/level%i.hi", Players[Player_num].callsign, Current_mission->filename, i + 1);
		if (i >= Current_mission->last_level)
			sprintf(filename, "ranks/%s/%s/levelS%i.hi", Players[Player_num].callsign, Current_mission->filename, i - Current_mission->last_level + 1);
		PHYSFS_file* fp = PHYSFS_openRead(filename);
		list[i] = (char*)malloc(sizeof(char) * 64);
		if (fp == NULL) {
			if (i < Current_mission->last_level)
				snprintf(list[i], 64, "%i. ???\tN/A    ", i + 1);
			else
				snprintf(list[i], 64, "S%i. ???\tN/A    ", i - Current_mission->last_level + 1);
			ranks[i] = 0;
		}
		else {
			if (i < Current_mission->last_level)
				doScoreResult(1, 1, i + 1, Current_mission->filename);
			else
				doScoreResult(1, 1, Current_mission->last_level - (i + 1), Current_mission->filename);
			ranks[i] = Ranking.rank;
			char level_name[36];
			char buffer[LEVEL_NAME_LEN];
			getLevelNameFromRankFile(i + 1, buffer);
			snprintf(level_name, LEVEL_NAME_LEN, buffer);
			if (Ranking.rank > 0) {
				if (Ranking.warmStart) {
					if (i < Current_mission->last_level)
						snprintf(list[i], 64, "%i. %s\t* %i    ", i + 1, level_name, Ranking.calculatedScore);
					else
						snprintf(list[i], 64, "S%i. %s\t* %i    ", i - Current_mission->last_level + 1, level_name, Ranking.calculatedScore);
				}
				else {
					if (i < Current_mission->last_level)
						snprintf(list[i], 64, "%i. %s\t%i    ", i + 1, level_name, Ranking.calculatedScore);
					else
						snprintf(list[i], 64, "S%i. %s\t%i    ", i - Current_mission->last_level + 1, level_name, Ranking.calculatedScore);
				}
			}
			else {
				if (i < Current_mission->last_level)
					snprintf(list[i], 64, "%i. %s\tN/A    ", i + 1, level_name);
				else
					snprintf(list[i], 64, "S%i. %s\tN/A    ", i - Current_mission->last_level + 1, level_name);
			}
		}
		PHYSFS_close(fp);
	}
	if (Ranking.lastSelectedItem > numlines - 1)
		Ranking.lastSelectedItem = 0; // Reset this if the levels list is too short so the player can't be placed past the end of the listbox.
	listbox* lb = newmenu_listbox1(message, numlines, list, 1, Ranking.lastSelectedItem, (int (*)(listbox*, d_event*, void*))ranks_menu_handler, ranks);
	window* wind = listbox_get_window(lb);
	while (window_exists(wind))
		event_process();
	for (i = 0; i < numlines; i++)
	{
		free(list[i]);
	}
	free(list);
	free(ranks);
	return 1;	// exit mission listbox
}

int ranks_menu_keycommand(listbox* lb, d_event* event)
{
	char** items = listbox_get_items(lb);
	int citem = listbox_get_citem(lb);
	int delete;
	char filename[256];

	switch (event_key_get(event))
	{
	case KEY_CTRLED + KEY_D:
		delete = nm_messagebox(NULL, 2, TXT_NO, TXT_YES, "Delete record for this level?");
		if (delete > 0)
		{
			sprintf(filename, "ranks/%s/%s/level%d.hi", Players[Player_num].callsign, Current_mission->filename, citem + 1);
			if (citem >= Current_mission->last_level)
				sprintf(filename, "ranks/%s/%s/levelS%d.hi", Players[Player_num].callsign, Current_mission->filename, citem - Current_mission->last_level + 1);
			if (PHYSFS_exists(filename)) {
				PHYSFS_delete(filename);
				window* wind = window_get_front();
				window_close(wind);
				Ranking.lastSelectedItem = citem;
				initRankFiles(0); // Repopulate rank files so aggregate rank calculator doesn't incorrectly assume the mission ends at the deleted record's level.
				do_best_ranks_menu();
			}
		}
	}

	return 0;
}

void do_rso_menu()
{
	newmenu_item m[3];
	int i = 0;
	struct misc_menu_data misc_menu_data;

	ADD_CHECK(0, "Show +/- on rank letters", PlayerCfg.RankShowPlusMinus);
	ADD_CHECK(1, "Show speedometer below crosshair", PlayerCfg.Speedometer);
	ADD_CHECK(2, "Always cold start levels", PlayerCfg.ColdStart);

	m[0].type = NM_TYPE_CHECK;
	m[0].text = "Show +/- on rank letters";

	m[1].type = NM_TYPE_CHECK;
	m[1].text = "Show speedometer below crosshair";

	m[2].type = NM_TYPE_CHECK;
	m[2].text = "Always cold start levels";

	i = newmenu_do1(NULL, "d2x-redux-ranked options", SDL_arraysize(m), m, NULL, &misc_menu_data, i);

	PlayerCfg.RankShowPlusMinus = m[0].value;
	PlayerCfg.Speedometer = m[1].value;
	PlayerCfg.ColdStart = m[2].value;
}

void calculateAggregateRank(mle mission, int missionIndex)
{
	// Generate the ranks seen on the mission list.
	// E-ranks are worth 1 point, S-ranks are worth 16, and X-ranks are worth 19.
	// With +/- setting ON, D- through A+ are 4-15 points.
	// With +/- setting OFF, D-ranks are 4 points, C-ranks are 7, B-ranks are 10, and A-ranks are 13.
	// The total of all ranks in the mission is divided by the number of levels.
	// Whatever rank that rounds down to is the one that shows.
	// This system was designed with completionism in mind, to encourage leaving no level behind.
	// EG: Having all B- on a mission except one C+ will make the mission show a C+, and all levels are weighted evenly regardless of size.
	// Any level with no record will automatically make no rank show for that mission, except for secret levels, which will be skipped if they have no rank.
	// This is because secret levels aren't always designed to be beatable. Dummy secret level slots can be used to manipulate secret level music tracks.
	// For D2, some secret levels are merely loot stashes with no way to destroy them legitimately.
	int playerRankPoints = 0;
	int totalRankPoints = 0;
	int currentRank;
	// Look at level files until we find one that doesn't exist, then stop.
	for (int i = 1; i <= MAX_LEVELS_PER_MISSION; i++) {
		currentRank = doScoreResult(1, 1, i, mission.filename);
		if (currentRank == -1)
			break; // No more levels found.
		if (currentRank) {
			playerRankPoints += adjustRanks(currentRank, 2);
			totalRankPoints++;
		}
		else {
			totalRankPoints = 0;
			break; // We found an N/A somewhere, don't return an aggregate rank.
		}
	}
	// Repeat for secret levels if we haven't already deduced that an aggregate shouldn't be returned.
	if (totalRankPoints) {
		for (int i = -1; i <= MAX_SECRET_LEVELS_PER_MISSION; i--) {
			currentRank = doScoreResult(1, 1, i, mission.filename);
			if (currentRank == -1)
				break; // No more secret levels found.
			if (currentRank) {
				playerRankPoints += adjustRanks(currentRank, 2);
				totalRankPoints++;
			}
		}
	}
	// The aggregate rank, if applicable, is calculated here.
	Ranking.missionRanks[missionIndex] = totalRankPoints ? adjustRanks(playerRankPoints / totalRankPoints, 3) : 0;
}

void ogl_loadranktexture(grs_bitmap* bm, int texfilt, int filter_blueship_wing, int rank) // An alternate version of ogl_loadbmtexture_f that loads a rank image instead of a bitmap from the pig.
{
	unsigned char* buf;
	char* rankFilenames[15] = {
			"E",
			"D-",
			"D",
			"D+",
			"C-",
			"C",
			"C+",
			"B-",
			"B",
			"B+",
			"A-",
			"A",
			"A+",
			"S",
			"X"
	};
	const char* bitmapname = rankFilenames[rank];

	while (bm->bm_parent)
		bm = bm->bm_parent;
	if (bm->gltexture && bm->gltexture->handle > 0)
		return;
	buf = bm->bm_data;
#ifdef HAVE_LIBPNG
	if (ogl_allow_png() && bitmapname)
	{
		char filename[64];
		png_data pdata;

		sprintf(filename, "rankicons/%s.png", bitmapname);
		con_printf(CON_NORMAL, "Loading %s\n", filename);
		if (read_png(filename, &pdata))
		{
			con_printf(CON_DEBUG, "%s: %ux%ux%i p=%i(%i) c=%i a=%i chans=%i\n", filename, pdata.width, pdata.height, pdata.depth, pdata.paletted, pdata.num_palette, pdata.color, pdata.alpha, pdata.channels);
			if (pdata.depth == 8 && pdata.color)
			{
				if (bm->gltexture == NULL)
					ogl_init_texture(bm->gltexture = ogl_get_free_texture(), pdata.width, pdata.height, ((pdata.alpha || bm->bm_flags & BM_FLAG_TRANSPARENT) ? OGL_FLAG_ALPHA : 0));
				ogl_loadtexture(pdata.data, 0, 0, bm->gltexture, bm->bm_flags, pdata.paletted ? 0 : pdata.channels, texfilt);
#ifdef OGL_MERGE
				if (bm->bm_flags & BM_FLAG_SUPER_TRANSPARENT)
					ogl_loadpngmask(&pdata, bm, texfilt);
#endif
				free(pdata.data);
				if (pdata.palette)
					free(pdata.palette);
				bm->gltexture->is_png = 1;
				return;
			}
			else
			{
				con_printf(CON_DEBUG, "%s: unsupported texture format: must be rgb, rgba, or paletted, and depth 8\n", filename);
				free(pdata.data);
				if (pdata.palette)
					free(pdata.palette);
			}
		}
		else
			printf("Hey stupid, your rank images aren't working.\n");
	}
#endif
	if (bm->gltexture == NULL) {
		ogl_init_texture(bm->gltexture = ogl_get_free_texture(), bm->bm_w, bm->bm_h, ((bm->bm_flags & (BM_FLAG_TRANSPARENT | BM_FLAG_SUPER_TRANSPARENT)) ? OGL_FLAG_ALPHA : 0));
	}
	else {
		if (bm->gltexture->handle > 0)
			return;
		if (bm->gltexture->w == 0) {
			bm->gltexture->lw = bm->bm_w;
			bm->gltexture->w = bm->bm_w;
			bm->gltexture->h = bm->bm_h;
		}
	}

	if (bm->bm_flags & BM_FLAG_RLE) {
		unsigned char* dbits;
		unsigned char* sbits;
		int i, data_offset;

		data_offset = 1;
		if (bm->bm_flags & BM_FLAG_RLE_BIG)
			data_offset = 2;

		sbits = &bm->bm_data[4 + (bm->bm_h * data_offset)];
		dbits = decodebuf;

		for (i = 0; i < bm->bm_h; i++) {
			gr_rle_decode(sbits, dbits);
			if (bm->bm_flags & BM_FLAG_RLE_BIG)
				sbits += (int)INTEL_SHORT(*((short*)&(bm->bm_data[4 + (i * data_offset)])));
			else
				sbits += (int)bm->bm_data[4 + i];
			dbits += bm->bm_w;
		}
		buf = decodebuf;


		if (Game_mode & GM_MULTI && Netgame.BlackAndWhitePyros) {
			if (bm->bm_w == 64 && bm->bm_h == 64) {
				char is_purple_tex1 = bitmapname && !strcmp(bitmapname, "ship6-4");
				char is_purple_tex2 = bitmapname && !strcmp(bitmapname, "ship6-5");

				if (is_purple_tex1 || is_purple_tex2) {
					for (i = 0; i < bm->bm_h * bm->bm_w; i++) {
						ubyte r = gr_current_pal[buf[i] * 3];
						ubyte g = gr_current_pal[buf[i] * 3 + 1];
						ubyte b = gr_current_pal[buf[i] * 3 + 2];

						ubyte max = r;
						if (g > max) { max = g; }
						if (b > max) { max = b; }

						if ((r > g * 6 / 5) && (g > b * 2)) {
							int replace = gr_find_closest_color(max / 4, max / 10, max / 3);
							buf[i] = replace;
						}
					}
				}

				char is_white_tex1 = bitmapname && !strcmp(bitmapname, "ship7-4");
				char is_white_tex2 = bitmapname && !strcmp(bitmapname, "ship7-5");

				if (is_white_tex1 || is_white_tex2) {
					for (i = 0; i < bm->bm_h * bm->bm_w; i++) {
						ubyte r = gr_current_pal[buf[i] * 3];
						ubyte g = gr_current_pal[buf[i] * 3 + 1];
						ubyte b = gr_current_pal[buf[i] * 3 + 2];

						ubyte max = r;
						if (g > max) { max = g; }
						if (b > max) { max = b; }

						max = max * 4 / 3;
						if ((g > r * 4 / 3) && (g > b * 4 / 3)) {
							int replace = gr_find_closest_color(max, max, max);
							buf[i] = replace;
						}
					}
				}

				int lower_bound[24] = { 28,27,26,25,24,23,22,21,20,19,19,18,17,16,15,14,13,13,12,11,10,9,8 }; //bos
				int upper_bound[24] = { 57,55,54,52,50,49,48,47,45,44,42,41,39,38,36,35,33,32,30,29,27,25,23 }; // fos
				if (filter_blueship_wing && bm->bm_h == 64 && bm->bm_w == 64) {
					for (i = 0; i < bm->bm_h * bm->bm_w; i++) {
						int r = i / bm->bm_w;
						int c = i % bm->bm_w;

						int in_filter_area_1 = 0;
						int in_filter_area_2 = 0;

						if (r >= 2 && r <= 6) {
							in_filter_area_1 = 1;
						}

						if (r >= 36 && r <= 58) {
							if (lower_bound[r - 36] <= c && c <= upper_bound[r - 36]) {
								in_filter_area_2 = 1;
							}
						}

						if (in_filter_area_1) {
							ubyte b = gr_current_pal[buf[i] * 3 + 2];
							int replace = gr_find_closest_color(b / 2, b / 2, b);
							buf[i] = replace;
						}

						if (in_filter_area_2) {
							ubyte b = gr_current_pal[buf[i] * 3 + 2];
							int replace = gr_find_closest_color(b, b, b * 2);
							buf[i] = replace;
						}
					}
					filter_blueship_wing = 0;
				}
			}
		}
	}
	ogl_loadtexture(buf, 0, 0, bm->gltexture, bm->bm_flags, 0, texfilt);

#ifdef OGL_MERGE
	if (bm->bm_flags & BM_FLAG_SUPER_TRANSPARENT) {
		unsigned char* mask;
		int size = bm->bm_w * bm->bm_h;

		if (bm->gltexture_mask == NULL)
			ogl_init_texture(bm->gltexture_mask = ogl_get_free_texture(), bm->bm_w, bm->bm_h, OGL_FLAG_ALPHA);

		MALLOC(mask, unsigned char, size);
		for (int i = 0; i < size; i++)
			mask[i] = buf[i] == 254 ? 255 : 0;
		ogl_loadtexture(mask, 0, 0, bm->gltexture_mask, BM_FLAG_TRANSPARENT, 0, texfilt);
		d_free(mask);
	}
#endif
}

void loadRankImages()
{
	for (int i = 0; i < 15; i++) {
		RankBitmaps[i] = gr_create_bitmap(144, 48);
		ogl_loadranktexture(RankBitmaps[i], GameCfg.TexFilt, 0, i);
	}
}
#ifndef RANKS_H
#define RANKS_H
#include "menu.h"
#include "mission.h"
#include "weapon.h"
#include "object.h"

// Score thing.
void updateMissedRngPoints(object* obj);

// Calculate scores and ranks.
extern int doScoreResult(int mode, int update_warm_start_status, int level_num, char* mission_filename);
extern int adjustRanks(int value, int mode);
void calculateAggregateRank(mle mission, int missionIndex);
extern int calculateRankScore(int maxScore, double playerTime, int parTime, int playerHostages, int playerPoints, int difficulty, int levelPoints, int missedRngPoints, int deathCount, int loadCount);
extern int calculateRank(int score, int maxScore);

// Do stuff with ranked records.
extern void getLevelNameFromRankFile(int level_num, char* buffer);
extern void initRankFiles(int level_num);

// Do stuff with restarts.
void InitiateRestart();
void MakeRestartStuffCold();
int checkForWarmStart();
void UpdateRestartStuff();

// Mod related menus.
void do_rso_menu();
extern int do_best_ranks_menu();

// Load rank images.
extern void drawSolarmapRankImage(int rank);
extern int drawHudRankInfo();
extern int drawSmallRankImages(int* rankList, listbox* lb);
extern void loadRankImages();
grs_bitmap* RankBitmaps[45]; // Where the mod's rank image data is stored.

#define HOSTAGE_BONUS 2500

typedef struct ranking { // This struct contains variables for the ranking system mod. Most of them don't have to be doubles. It's either for math compatibility or consistency.
	int        deathCount;				   // Number of times the player died during the level.
	int		   loadCount;                  // Number of times a supported save has been loaded during the level.
	int        levelScore;                 // The version of score used for this mod, which keeps track of points earned from kills/rescues/1-ups in the current level.
	int        excludePoints;              // Number of points gotten from sources we still want to contribute to vanilla score, but not count toward rank calculation.
	int        maxScore;                   // The current level's S-rank score. Won't include hostage points until the result screen, to make calculation of other bonuses easier.
	double     level_time;                 // Time variable used in rank calculation. Updates to match Players[Player_num].time_level at specific points to protect players from being penalized for not skipping the exit cutscene.
	int		   modDisabled;				   // Whether the mod is disabled. Happens when player loads an unsupported save to prevent unintended side effects of data loss.
	int        parTime;                    // The algorithmically-generated required time for the current level.
	int        calculatedScore;            // Stores the score determined in doScoreResult.
	int        rank;                       // Stores the rank determined in doScoreResult.
	int        missedRngPoints;            // Tracks the points from randomly-dropped robots that were ignored by the player, so they're subtracted at the end.
	int        alreadyBeaten;              // Tracks whether the current level has been beaten before, so points remaining and par time HUD elements are not shown on a new level.
	int		   fromBestRanksButton;        // Tracks whether the mission list was accessed from the best ranks button for not, to know whether to show aggregate ranks and allow record deleting. 0 means no, 1 means yes.
	int        startingLevel;              // I hate making a ranking variable for this, but endlevel_handler doesn't support a level_num parameter due to the way it's called, so I have to use this for when levels are started from the record details screen.
	int        lastSelectedItem;           // So the best ranks listbox doesn't keep putting you back at level 1 when you're retrying stuff. (Edit: This was back when the restart level button didn't exist, so it's a lot less important now but still a bit useful.)
	int        missionRanks[MAX_MISSIONS]; // A struct for the aggregate ranks on the missions list because the userdata field for the list is already used by something.
	int        warmStart;                  // If the player enters a level with anything non-default, this becomes 1. If this is 1 when a new record is set, the score will be marked as warm started, and display an asterisk when viewed.
	int        freezeTimer;                // Tells levels' in-game timer whether it should be frozen or not (this is in D1 to keep par time text from turning red during the exit cutscene).
	int        noDamage;                   // A new bonus I had to add. Thanks Marvin... 4/22/2025
	int        num_hostages;               // The number of hostages that are actually reachable in the level.
	int        runSaves;                   // So the mod knows what save files to increment the load count of when loading one.
} __pack__ ranking;

typedef struct restartLevel { // Recreate and store certain info from player to be restored when the restart button is hit, so the player is properly reset.
	uint    flags;
	fix     energy;
	fix     shields;
	ubyte   lives;
	ubyte   laser_level;
	sbyte   primary_weapon;
	sbyte   secondary_weapon;
	ushort  primary_weapon_flags;
	ushort  secondary_weapon_flags;
	ushort  primary_ammo[MAX_PRIMARY_WEAPONS];
	ushort  secondary_ammo[MAX_SECONDARY_WEAPONS];
	int     Missile_gun;
	int     restarts; // Used for the restart counter, and whether to skip briefings or not.
	int     restartsCache; // Just one of the many hoops needed to keep the restart counter accurate when restarting at result screen.
	int     isResults; // So pressing R on a wide array of menus doesn't try to restart a level you aren't on.
	int     updateRestartStuff; // Self explanatory.
} __pack__ restartLevel;

extern ranking Ranking;
extern restartLevel RestartLevel;
#endif /*RANKS_H*/
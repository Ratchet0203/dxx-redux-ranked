/*
THE COMPUTER CODE CONTAINED HEREIN IS THE SOLE PROPERTY OF PARALLAX
SOFTWARE CORPORATION ("PARALLAX").  PARALLAX, IN DISTRIBUTING THE CODE TO
END-USERS, AND SUBJECT TO ALL OF THE TERMS AND CONDITIONS HEREIN, GRANTS A
ROYALTY-FREE, PERPETUAL LICENSE TO SUCH END-USERS FOR USE BY SUCH END-USERS
IN USING, DISPLAYING,  AND CREATING DERIVATIVE WORKS THEREOF, SO LONG AS
SUCH USE, DISPLAY OR CREATION IS FOR NON-COMMERCIAL, ROYALTY OR REVENUE
FREE PURPOSES.  IN NO EVENT SHALL THE END-USER USE THE COMPUTER CODE
CONTAINED HEREIN FOR REVENUE-BEARING PURPOSES.  THE END-USER UNDERSTANDS
AND AGREES TO THE TERMS HEREIN AND ACCEPTS THE SAME BY USE OF THIS FILE.
COPYRIGHT 1993-1999 PARALLAX SOFTWARE CORPORATION.  ALL RIGHTS RESERVED.
*/

/*
 *
 * Menu prototypes and variables
 *
 */

#ifndef _MENU_H
#define _MENU_H
#include "newmenu.h"	

extern int hide_menus(void);
extern void show_menus(void);

// called once at program startup to get the player's name
extern int RegisterPlayer();

// returns number of item chosen
extern int DoMenu();
extern void do_options_menu();
extern void d2x_options_menu();
extern int select_demo(void);

#define MENU_PCX_MAC_SHARE ("menub.pcx")
#define MENU_PCX_SHAREWARE ("menud.pcx")
#define MENU_PCX_OEM (HIRESMODE?"menuob.pcx":"menuo.pcx")
#define MENU_PCX_FULL (HIRESMODE?"menub.pcx":"menu.pcx")

// name of background bitmap
#define Menu_pcx_name (PHYSFSX_exists(MENU_PCX_FULL,1)?MENU_PCX_FULL:(PHYSFSX_exists(MENU_PCX_OEM,1)?MENU_PCX_OEM:PHYSFSX_exists(MENU_PCX_SHAREWARE,1)?MENU_PCX_SHAREWARE:MENU_PCX_MAC_SHARE))
#define STARS_BACKGROUND ((HIRESMODE && PHYSFSX_exists("starsb.pcx",1))?"starsb.pcx":PHYSFSX_exists("stars.pcx",1)?"stars.pcx":"starsb.pcx")

extern char *menu_difficulty_text[];
extern int Escort_view_enabled;
extern int Cockpit_rear_view;

extern void get_color_name(char* color_name, int color_name_length, int color_value, int use_alternate_colors);

extern int do_difficulty_menu();

struct misc_menu_data {
	char preferred_color[30];
	char missile_color[30];
	char my_team_color[30];
	char other_team_color[30];
};

struct listbox
{
	window* wind;
	char* title;
	int nitems;
	char** item;
	int allow_abort_flag;
	int (*listbox_callback)(listbox* lb, d_event* event, void* userdata);
	int citem, first_item;
	int marquee_maxchars, marquee_charpos, marquee_scrollback;
	fix64 marquee_lasttime; // to scroll text if string does not fit in box
	int box_w, height, box_x, box_y, title_height;
	short swidth, sheight; float fntscalex, fntscaley; // with these we check if
	int mouse_state;
	void* userdata;
};
#define LB_ITEMS_ON_SCREEN 8

#define ADD_CHECK(n,txt,v)  do { m[n].type=NM_TYPE_CHECK; m[n].text=txt; m[n].value=v;} while (0)

#endif /* _MENU_H */

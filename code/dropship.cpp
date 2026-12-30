/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "dropship.h"

#include "_alpha.h"
#include "_convert.h"
#include "_font.h"
#include "_keyboar.h"
#include "_mixfile.h"
#include "asset/assetmgr.h"
#include "asset/assetref.h"
#include "_palette.h"
#include "_surface.h"
#include "_zbuffer.h"
#include "armortype.h"
#include "bsurface.h"
#include "ccfile.h"
#include "ccrand.h"
#include "conquer.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "dialog.h"
#include "draw.h"
#include "dsurface.h"
#include "font.h"
#include "globals.h"
#include "house.h"
#include "infatype.h"
#include "keyboard.h"
#include "language/language.h"
#include "misc.h"
#include "mixfile.h"
#include "mouse.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "shapebtn.h"
#include "shapeset.h"
#include "stimer.h"
#include "techtype.h"
#include "unittype.h"
#include "weapon.h"
#include "zbuffer.h"
#include "drawercache.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include <unordered_map>
#include <memory>
#include <climits>
#include <cstring>

void Draw_Cost(int cost, int maxcost, Surface & surface, Point2D const & drawpoint, char const * title, bool center, ConvertClass & drawer, Blitter const * blitter);
void Draw_Unit_Info(Surface *surface, ConvertClass *drawer, TechnoTypeClass *techtype, bool allowed);


/// <summary>
/// Creates an empty dropship loadout.
/// </summary>
DropshipLoadoutClass::DropshipLoadoutClass(void) :
	EntryCount(0),
	Entries{},
	TotalCost(0)
{

}


/// <summary>
/// Destroys this dropship loadout.
/// </summary>
DropshipLoadoutClass::~DropshipLoadoutClass(void)
{
	//nothing
}


/// <summary>
/// Adds a unit to this dropship loadout.
/// The request is refused when the dropship is full or when the scenario has
/// already been given as many of that unit as it allows. On success the cost of
/// the unit is added to the loadout total and the scenario's tally of restricted
/// units is charged for it.
/// </summary>
/// <param name="ttype">The unit to load aboard.</param>
/// <returns>bool; Was the unit taken aboard?</returns>
bool DropshipLoadoutClass::Add(TechnoTypeClass * ttype)
{
	if (EntryCount < MAX_ENTRIES) {
		int usage_index;

		if (!Scen->AllowableUnits.Count()) {
			usage_index = -1;
		} else {
			usage_index = Get_Allowable_Index(ttype);
		}

		/// If not found in allowed units, or if over max count for that type, reject
		if (usage_index != -1 && Scen->AllowableUnitCounts[usage_index] >= Scen->AllowableUnitMaximums[usage_index]) {
			return(false);
		}

		Entries[EntryCount++] = ttype;
		TotalCost += ttype->Raw_Cost();

		if (usage_index != -1) {
			Scen->AllowableUnitCounts[usage_index]++;
		}
		return(true);
	}

	return(false);
}


/// <summary>
/// Removes a unit from this dropship loadout.
/// The cost of the unit is refunded to the loadout total and the scenario's tally
/// of restricted units is credited back. The remaining units close up so that the
/// loadout has no gaps in it.
/// </summary>
/// <param name="index">The loadout slot to empty.</param>
/// <returns>bool; Was a unit removed?</returns>
bool DropshipLoadoutClass::Remove(int index)
{
	if (EntryCount > 0 && index >= 0 && index < EntryCount) {
		int usage_index = Get_Allowable_Index(Entries[index]);

		if (usage_index != -1) {
			Scen->AllowableUnitCounts[usage_index]--;
		}
		TotalCost -= Entries[index]->Raw_Cost();

		/// Shift entries down if not removing the last one
		for (int i = index; i < EntryCount - 1; ++i) {
			Entries[i] = Entries[i + 1];
		}

		/*
		 * Null out the now-unused last slot
		 */
		EntryCount--;
		Entries[EntryCount] = NULL;

		return(true);
	}
	return(false);
}


/// <summary>
/// Empties this dropship loadout.
/// Every unit is removed one at a time, so the scenario's tally of restricted
/// units is credited back for each of them.
/// </summary>
void DropshipLoadoutClass::Clear(void)
{
	int count = EntryCount;
	while (count > 0) {
		Remove(0);
		count--;
	}
	EntryCount = 0;
	TotalCost = 0;
}


/// <summary>
/// Fetches one of the units in this loadout.
/// </summary>
/// <param name="index">The loadout slot to fetch.</param>
/// <returns>Returns with the unit in that slot, or NULL if the slot is empty.</returns>
/// <remarks>The index is not checked, so be sure it lies within the loadout.</remarks>
TechnoTypeClass * DropshipLoadoutClass::Fetch(int index)
{
	return(Entries[index]);
}


/// <summary>
/// Finds a unit's place in the scenario's allowable unit list.
/// This routine is used to reach the tally and the limit the scenario has set for
/// the unit. Units the scenario does not restrict have no place in the list.
/// </summary>
/// <param name="ttype">The unit to look up.</param>
/// <returns>Returns with the index into the allowable unit list, or -1 if the scenario
/// places no limit on this unit.</returns>
int DropshipLoadoutClass::Get_Allowable_Index(TechnoTypeClass * ttype)
{
	if (Scen->AllowableUnits.Count()) {
		for (int i = 0; i < Scen->AllowableUnits.Count(); ++i) {
			if (Scen->AllowableUnits[i] == ttype && Scen->AllowableUnitMaximums[i] != -1) {
				return(i);
			}
		}
	}
	return(-1);
}

struct ButtonFadeEffect
{
	unsigned int StartTime;
	int CandidateIndex;
	float Alpha;
	float Direction;
	bool StopAtLow;
};


/*
 * One cameo slot dissolving from one piece of art to another. The "from" art is
 * blitted over the slot as it is, then the "to" art is blitted on top of it through
 * the alpha buffer, whose level ramps up to 255 over the life of the effect. The
 * surfaces belong to the screen.
 */
struct CrossDissolveEffect
{
	Rect FromRect;
	Rect ToRect;
	Rect DestRect;
	BSurface * FromSurface;
	BSurface * ToSurface;
	Blitter const * FromBlitter;
	Blitter const * ToBlitter;
	unsigned int StartTime;
	int Alpha;
	bool WasDrawn;
};


// The pre-mission screen where the player fills the dropships. Everything it needs is
// loaded once, reused while it runs and released in one place.
struct DropshipScreen
{
	static constexpr int SLOTS = DropshipLoadoutClass::MAX_ENTRIES;
	static constexpr int MAX_SHIPS = 3;
	static constexpr int LIGHTS = 4;

	static constexpr int CAMEOS = 8;
	static constexpr int CAMEO_X = 491, CAMEO_Y = 25, CAMEO_W = 64, CAMEO_H = 48, CAMEO_GAP_X = 4, CAMEO_GAP_Y = 2;

	// Buttons are stored by index and report their index plus one.
	static constexpr int UP = 8, DOWN = 9, FIRST_SLOT = 10;

	static constexpr int FADE_RATE = 10, FADE_LOW = 63, FADE_SCALE = 70;
	static constexpr int DISSOLVE_RATE = 7, DISSOLVE_SCALE = 30;
	static constexpr int PILOT_DELAY = 5;

	// Art. Declared so that buttons can be released before what they draw with.
	static inline std::vector<AssetManager::Blob> Files;
	static inline ShapeSet * DropShape = nullptr;
	static inline ShapeSet * GreenShapes[LIGHTS] = {};
	static inline ShapeSet * LoadoutShape = nullptr;
	static inline ShapeSet * PilotShape = nullptr;
	static inline ShapeSet * NoCameoShape = nullptr;
	static inline std::unique_ptr<BSurface> Background;
	static inline std::unordered_map<ShapeSet const *, std::unique_ptr<BSurface>> CameoSurfaces;
	static inline ConvertClass* DropDrawer;
	static inline ConvertClass* DropAlphaDrawer;
	static inline ConvertClass* CameoAlphaDrawer;
	static inline std::vector<std::unique_ptr<ShapeButtonClass>> Buttons;

	// State
	static inline std::vector<TechnoTypeClass *> Candidates;
	static inline std::vector<TechnoTypeClass *> Selections;
	static inline std::vector<ButtonFadeEffect> Fades;
	static inline std::vector<CrossDissolveEffect> Dissolves;
	static inline Rect OldAlphaArea;
	static inline bool BuffersReplaced = false;
	static inline int Ships = 1;
	static inline int Left = 0, Top = 0;
	static inline int Money = 0;
	static inline unsigned int MoneyShown = 0;
	static inline unsigned int MoneyTime = 0;
	static inline unsigned int StartTime = 0;
	static inline unsigned int InputTime = 0;
	static inline int CameoTop = 0;
	static inline int LoadoutFrame = 0;
	static inline int PilotFrame = -1;
	static inline unsigned int PilotStart = 0;
	static inline CDTimerClass<SystemTimerClass> PilotTimer;
	static inline int LightFrame[LIGHTS] = {};
	static inline unsigned int LightStart[LIGHTS] = {};
	static inline TechnoTypeClass * HoverType = nullptr;
	static inline int HoverSlot = -1;
	static inline bool RecentClick = false;
	static inline bool Accepted = false;
	static inline bool Redraw = false;
	static inline bool LightsDirty = false;
	static inline bool InfoDirty = false;

	//------------------------------------------------------------------------
	// Entry
	//------------------------------------------------------------------------
	static void Run(void)
	{
		struct ReleaseOnExit { ~ReleaseOnExit(void) { DropshipScreen::Release(); } } const release;

		if (!Load()) {
			DebugString("Dropship_Screen: loadout art is missing, skipping the screen.\n");
			return;
		}

		Draw_All();
		while (!Accepted) {
			Frame();
		}
		Commit();
	}

	static void Frame(void)
	{
		Call_Back();
		Handle_Input();
		Animate_Scroll_Buttons();
		Animate_Lights();
		Animate_Fades();
		Animate_Dissolves();
		RecentClick = (::timeGetTime() - InputTime) < 300;
		Animate_Loadout();
		Animate_Money();
		Animate_Pilot();
		Update_Hover();
	}
	

	//------------------------------------------------------------------------
	// Lifetime
	//------------------------------------------------------------------------
	static bool Load(void)
	{
		Ships = std::clamp((int)Scen->StartingDropships, 1, MAX_SHIPS);
		if (!Load_Art()) {
			return(false);
		}

		Left = (HiddenSurface->Get_Width() - DropShape->Get_Width()) / 2;
		Top = (HiddenSurface->Get_Height() - DropShape->Get_Height()) / 2;
		Load_Drawers();
		HiddenSurface->Fill(0);

		Reset_State();
		Build_Candidates();
		Build_Buttons();
		Replace_Alpha_Buffer();

		LogicalSurface = HiddenSurface;
		Keyboard->Clear();
		return(true);
	}

	static bool Load_Art(void)
	{
		static char const * const drop_names[MAX_SHIPS] = { "DROP0001.SHP", "DROP0002.SHP", "DROP0003.SHP" };
		static char const * const green_names[LIGHTS] = { "DGREEN1.SHP", "DGREEN2.SHP", "DGREEN3.SHP", "DGREEN4.SHP" };

		auto from_file = [](char const * name) -> ShapeSet * {
			AssetManager::Blob blob = AssetManager::Load(name);
			if (blob == nullptr || blob->empty()) {
				return(nullptr);
			}
			Files.push_back(blob);
			return((ShapeSet *)const_cast<unsigned char *>(blob->data()));
		};
		auto from_mix = [](char const * name) { return((ShapeSet *)MFCD::Retrieve(name)); };

		DropShape = from_file(drop_names[Ships - 1]);
		bool present = DropShape != nullptr;
		for (int i = 0; i < LIGHTS; i++) {
			GreenShapes[i] = from_file(green_names[i]);
			present = present && GreenShapes[i] != nullptr;
		}

		LoadoutShape = from_mix("LOADOUT.SHP");
		PilotShape = from_mix("PILOTLIT.SHP");
		NoCameoShape = from_mix("XXICON.SHP");
		present = present && LoadoutShape != nullptr && PilotShape != nullptr && NoCameoShape != nullptr;
		present = present && MFCD::Retrieve("DROPSHIP.PAL") != NULL && MFCD::Retrieve("CAMEO.PAL") != NULL;

		if (present) {
			Background = std::make_unique<BSurface>(DropShape->Get_Width(), DropShape->Get_Height(), 1, DropShape->Get_Data(0));
		}
		return(present);
	}

	static void Load_Drawers(void)
	{
		auto palette_of = [](char const * name) {
			PaletteClass palette;
			AssetRef<PaletteClass>(name).Copy_To(palette);
			for (int i = 0; i < 256; ++i) {
				palette[i] = RGBClass(palette[i].Get_Red() * 4, palette[i].Get_Green() * 4, palette[i].Get_Blue() * 4);
			}
			return(palette);
		};

		PaletteClass palette_data;
		Load_Art_Palette("DROPSHIP.PAL", palette_data);
		PaletteClass cameo = palette_of("CAMEO.PAL");
		DropDrawer = Drawer_Cache().Acquire(palette_data, GamePalette, *VisibleSurface, 63);
		DropAlphaDrawer = Drawer_Cache().Acquire(palette_data, GamePalette, *VisibleSurface);
		Load_Art_Palette("CAMEO.PAL", palette_data);
		CameoAlphaDrawer = Drawer_Cache().Acquire(palette_data, GamePalette, *VisibleSurface);
	}

	static void Reset_State(void)
	{
		Money = PlayerPtr->Available_Money();
		MoneyShown = 0;
		MoneyTime = StartTime = ::timeGetTime();
		InputTime = 0;
		CameoTop = 0;
		LoadoutFrame = 0;
		PilotFrame = -1;
		PilotStart = 0;
		PilotTimer = PILOT_DELAY;
		HoverType = nullptr;
		HoverSlot = -1;
		RecentClick = Accepted = Redraw = LightsDirty = InfoDirty = false;
		for (int i = 0; i < LIGHTS; i++) {
			LightFrame[i] = -1;
			LightStart[i] = 0;
		}
	}

	static void Replace_Alpha_Buffer(void)
	{
		OldAlphaArea = AlphaBuffer->Get_Bounds();
		Hide_Mouse();
		delete AlphaBuffer;
		AlphaBuffer = NULL;
		AlphaBuffer = new ABuffer(Rect(0, 0, HiddenSurface->Get_Width(), HiddenSurface->Get_Height()));
		Show_Mouse();
		BuffersReplaced = true;
	}

	static void Release(void)
	{
		// The head of the gadget list goes first.
		for (auto & button : Buttons) {
			button.reset();
		}
		Buttons.clear();
		Dissolves.clear();
		Fades.clear();
		CameoSurfaces.clear();
		Background.reset();
		Candidates.clear();
		Selections.clear();
		Files.clear();
		
		Drawer_Cache().Release(DropDrawer);
		Drawer_Cache().Release(DropAlphaDrawer);
		Drawer_Cache().Release(CameoAlphaDrawer);
	
		if (!BuffersReplaced) {
			return;
		}
		BuffersReplaced = false;
		Hide_Mouse();
		delete AlphaBuffer;
		AlphaBuffer = NULL;
		AlphaBuffer = new ABuffer(OldAlphaArea);
		delete DepthBuffer;
		DepthBuffer = NULL;
		DepthBuffer = new ZBuffer(OldAlphaArea);
		Show_Mouse();
	}

	// The screen charged the scenario tallies to limit the choice, and Add charges them
	// again, so they are given back first.
	static void Commit(void)
	{
		for (TechnoTypeClass * type : Selections) {
			Charge(type, -1);
		}
		for (int i = 0; i < (int)Selections.size(); ++i) {
			PlayerPtr->DropshipLoadouts[i / SLOTS].Add(Selections[i]);
		}
	}

	//------------------------------------------------------------------------
	// Queries
	//------------------------------------------------------------------------
	static int Usage_Of(TechnoTypeClass * type)
	{
		return(DropshipLoadoutClass::Get_Allowable_Index(type));
	}

	static bool Allowed(TechnoTypeClass * type)
	{
		int const index = Usage_Of(type);
		return(index == -1 || Scen->AllowableUnitCounts[index] < Scen->AllowableUnitMaximums[index]);
	}

	static void Charge(TechnoTypeClass * type, int amount)
	{
		int const index = Usage_Of(type);
		if (index != -1) {
			Scen->AllowableUnitCounts[index] += amount;
		}
	}

	static ShapeSet const * Cameo_Of(TechnoTypeClass const * type)
	{
		ShapeSet const * cameo = (ShapeSet const *)type->Get_Cameo_Data();
		return(cameo != NULL ? cameo : NoCameoShape);
	}

	static ShapeSet const * Cameo_At(int candidate)
	{
		return(candidate < (int)Candidates.size() ? Cameo_Of(Candidates[candidate]) : NoCameoShape);
	}

	static BSurface * Surface_Of(ShapeSet const * shape)
	{
		auto & surface = CameoSurfaces[shape];
		if (surface == nullptr) {
			ShapeSet * art = const_cast<ShapeSet *>(shape);
			surface = std::make_unique<BSurface>(art->Get_Width(), art->Get_Height(), 1, art->Get_Data(0));
		}
		return(surface.get());
	}

	static Rect Cameo_Rect(int slot)
	{
		return(Rect(Left + CAMEO_X + (CAMEO_W + CAMEO_GAP_X) * (slot % 2), Top + CAMEO_Y + (CAMEO_H + CAMEO_GAP_Y) * (slot / 2), CAMEO_W, CAMEO_H));
	}

	static bool Can_Scroll_Up(void) { return(CameoTop > 0); }
	static bool Can_Scroll_Down(void) { return(CameoTop < (int)Candidates.size() - CAMEOS); }

	//------------------------------------------------------------------------
	// Setup
	//------------------------------------------------------------------------
	static void Build_Candidates(void)
	{
		unsigned int const ownable = 1 << HouseTypes.ID(PlayerPtr->Class);

		if (Scen->AllowableUnits.Count() > 0) {
			for (int i = 0; i < Scen->AllowableUnits.Count(); ++i) {
				TechnoTypeClass * type = Scen->AllowableUnits[i];
				if ((type->Ownable & ownable) && Scen->AllowableUnitMaximums[i] != 0) {
					Candidates.push_back(type);
				}
			}
			return;
		}

		auto consider = [ownable](TechnoTypeClass * type) {
			bool const civilian = type->Fetch_RTTI() == RTTI_INFANTRYTYPE && type->Category == CATEGORY_CIVILIAN;
			if (civilian || type->Level == -1 || (int)type->Level > PlayerPtr->Control.TechLevel) {
				return;
			}
			if (type->Raw_Cost() <= 10 || (type->Ownable & ownable) == 0) {
				return;
			}
			Candidates.push_back(type);
		};
		for (int i = 0; i < InfantryTypes.Count(); ++i) {
			consider(InfantryTypes[i]);
		}
		for (int i = 0; i < UnitTypes.Count(); ++i) {
			consider(UnitTypes[i]);
		}
	}

	static void Build_Buttons(void)
	{
		static int const slot_ys[MAX_SHIPS][MAX_SHIPS][SLOTS] = {
			{ {69,69,119,119,119}, {0,0,0,0,0}, {0,0,0,0,0} },
			{ {69,69,119,119,119}, {209,209,259,259,259}, {0,0,0,0,0} },
			{ {39,39,89,89,89}, {159,159,209,209,209}, {279,279,329,329,329} }
		};

		Buttons.resize(FIRST_SLOT + Ships * SLOTS);

		auto add = [](int index, ShapeSet const * shape, int x, int y, bool flag, ConvertClass * drawer) {
			auto button = std::make_unique<ShapeButtonClass>(index + 1, shape, x, y, 0, 0, flag);
			button->ShapeDrawer = drawer;
			if (index != 0) {
				button->Add(*Buttons[0]);
			}
			Buttons[index] = std::move(button);
		};

		for (int i = 0; i < CAMEOS; ++i) {
			Rect const at = Cameo_Rect(i);
			add(i, Cameo_At(i), at.X, at.Y, true, CameoDrawer);
		}

		add(UP, (ShapeSet *)MFCD::Retrieve("DROPUP.SHP"), Left + 527, Top + 229, false, DropDrawer);
		add(DOWN, (ShapeSet *)MFCD::Retrieve("DROPDOWN.SHP"), Left + 557, Top + 229, false, DropDrawer);
		Buttons[UP]->IsSticky = true;
		Buttons[DOWN]->IsSticky = true;

		for (int ship = 0; ship < Ships; ++ship) {
			for (int slot = 0; slot < SLOTS; ++slot) {
				int const column = slot < 2 ? slot : slot - 2;
				add(FIRST_SLOT + ship * SLOTS + slot, NULL, Left + 53 + column * 66, Top + slot_ys[Ships - 1][ship][slot], false, CameoDrawer);
			}
		}
		Buttons[0]->Turn_On();
	}

	static void Draw_All(void)
	{
		Redraw = true;
		Draw_Shape(*HiddenSurface, *DropDrawer, DropShape, 0, Point2D(0, 0), Rect(Left, Top, DropShape->Get_Width(), DropShape->Get_Height()), SHAPE_NORMAL);
		for (int i = 0; i < (int)Buttons.size(); ++i) {
			bool const dimmed = i < CAMEOS && i < (int)Candidates.size() && !Allowed(Candidates[i]);
			// Button positions are already in screen coordinates.
			AlphaBuffer->Fill(dimmed ? FADE_LOW : 127, Rect(Buttons[i]->X, Buttons[i]->Y, CAMEO_W, CAMEO_H));
			Buttons[i]->Draw_Me(0);
		}
	}

	//------------------------------------------------------------------------
	// Input
	//------------------------------------------------------------------------
	static void Handle_Input(void)
	{
		KeyNumType input = Buttons[0]->Input();
		if (RecentClick || (input & KN_BUTTON) == 0) {
			if (input == KN_SPACE) {
				Accepted = true;
			}
			return;
		}

		int const id = (int)(input & ~KN_BUTTON);
		InputTime = ::timeGetTime();

		if (id <= CAMEOS) {
			Pick(id - 1);
		} else if ((id == UP + 1 && Can_Scroll_Up()) || (id == DOWN + 1 && Can_Scroll_Down())) {
			Scroll(id - 1);
		} else if (id > FIRST_SLOT && id <= FIRST_SLOT + Ships * SLOTS) {
			Unpick(id - 1 - FIRST_SLOT);
		}
	}

	static void Pick(int slot)
	{
		int const candidate = CameoTop + slot;
		if (slot < 0 || candidate >= (int)Candidates.size() || (int)Selections.size() >= Ships * SLOTS) {
			return;
		}

		TechnoTypeClass * type = Candidates[candidate];
		if (Money < type->Raw_Cost() || !Allowed(type)) {
			return;
		}

		ShapeSet const * cameo = Cameo_Of(type);
		ShapeButtonClass & target = *Buttons[FIRST_SLOT + Selections.size()];
		target.Set_Shape(cameo, 0, 0);
		BSurface * art = Surface_Of(cameo);
		Dissolve(Rect(target.X - Left, target.Y - Top, target.Width, target.Height), Rect(0, 0, art->Get_Width(), art->Get_Height()),
			target, Background.get(), art, Drop_Blitter(), Cameo_Blitter());

		Charge(type, 1);
		Selections.push_back(type);
		Money -= type->Raw_Cost();
		Redraw = true;
		RecentClick = true;
		Start_Light(slot / 2);
		Start_Pick_Fade(candidate, !Allowed(type));
	}

	static void Unpick(int index)
	{
		if (index >= (int)Selections.size()) {
			return;
		}

		TechnoTypeClass * type = Selections[index];
		if (!Allowed(type)) {
			auto found = std::ranges::find(Candidates, type);
			if (found != Candidates.end()) {
				Fades.push_back({ (unsigned int)::timeGetTime(), (int)(found - Candidates.begin()), 63.0f, 1.0f, false });
			}
		}
		Charge(type, -1);
		Money += type->Raw_Cost();
		Selections.erase(Selections.begin() + index);
		Redraw = true;

		// Every later choice moves up one slot, and the last slot empties.
		for (int i = index; i < (int)Selections.size(); ++i) {
			ShapeButtonClass & to = *Buttons[FIRST_SLOT + i];
			BSurface * before = Surface_Of(to.Get_Shape_Data());
			to.Set_Shape(Buttons[FIRST_SLOT + i + 1]->Get_Shape_Data(), 0, 0);
			Rect const whole(0, 0, to.Width, to.Height);
			Dissolve(whole, whole, to, before, Surface_Of(to.Get_Shape_Data()), Cameo_Blitter(), Cameo_Blitter());
		}

		ShapeButtonClass & last = *Buttons[FIRST_SLOT + Selections.size()];
		BSurface * art = Surface_Of(last.Get_Shape_Data());
		Dissolve(Rect(0, 0, art->Get_Width(), art->Get_Height()), Rect(last.X - Left, last.Y - Top, last.Width, last.Height),
			last, art, Background.get(), Cameo_Blitter(), Drop_Blitter());
		last.Set_Shape(NULL, 0, 0);
	}

	static void Scroll(int button)
	{
		CameoTop += button == UP ? -2 : 2;
		for (int i = 0; i < CAMEOS; ++i) {
			int const candidate = CameoTop + i;
			Buttons[i]->Set_Shape(Cameo_At(candidate), 0, 0);
			bool const dimmed = candidate < (int)Candidates.size() && !Allowed(Candidates[candidate]);
			AlphaBuffer->Fill(dimmed ? FADE_LOW : 127, Rect(Buttons[i]->X, Buttons[i]->Y, CAMEO_W, CAMEO_H));
			Buttons[i]->Draw_Me(1);
		}
		Buttons[button]->IsPressed = false;
		Buttons[button]->Draw_Me(1);
		Redraw = true;
	}

	//------------------------------------------------------------------------
	// Effects
	//------------------------------------------------------------------------
	static Blitter const * Plain_Blitter(void) { return(DropDrawer->Blitter_From_Flags(SHAPE_NORMAL)); }
	static Blitter const * Drop_Blitter(void) { return(DropAlphaDrawer->Blitter_From_Flags(SHAPE_ALPHA_BLEND)); }
	static Blitter const * Cameo_Blitter(void) { return(CameoAlphaDrawer->Blitter_From_Flags(SHAPE_ALPHA_BLEND)); }

	static void Dissolve(Rect const & from_rect, Rect const & to_rect, ShapeButtonClass const & at,
		BSurface * from, BSurface * to, Blitter const * from_blitter, Blitter const * to_blitter)
	{
		Dissolves.push_back({ from_rect, to_rect, Rect(at.X, at.Y, at.Width, at.Height), from, to,
			from_blitter, to_blitter, (unsigned int)::timeGetTime(), 0, false });
	}

	static void Start_Light(int row)
	{
		if (LightFrame[row] == -1) {
			LightFrame[row] = 0;
			LightStart[row] = ::timeGetTime();
		}
		LightsDirty = true;
	}

	static void Start_Pick_Fade(int candidate, bool stop_at_low)
	{
		InfoDirty |= stop_at_low;
		if (std::ranges::any_of(Fades, [candidate](ButtonFadeEffect const & fade) { return(fade.CandidateIndex == candidate); })) {
			return;
		}
		Fades.push_back({ (unsigned int)::timeGetTime(), candidate, 127.0f, -1.0f, stop_at_low });
	}

	static void Animate_Scroll_Buttons(void)
	{
		auto held = [](int index, bool possible) {
			if (Buttons[index]->IsPressed && possible && !RecentClick) {
				Buttons[index]->Draw_Me(0);
				Redraw = true;
			}
		};
		held(UP, Can_Scroll_Up());
		held(DOWN, Can_Scroll_Down());
	}

	static void Animate_Lights(void)
	{
		static int const light_ys[LIGHTS] = { 10, 60, 110, 160 };

		for (int i = 0; i < LIGHTS; ++i) {
			if (LightFrame[i] == -1) {
				continue;
			}
			int const next = (timeGetTime() - LightStart[i]) / 100;
			if (next == LightFrame[i] && !LightsDirty) {
				continue;
			}

			ShapeSet * shape = GreenShapes[i];
			Rect const area(Left + 371, Top + light_ys[i], shape->Get_Width(), shape->Get_Height());
			if (next > shape->Get_Count()) {
				Blit_Block(*HiddenSurface, *DropDrawer, *Background, Rect(area.X - Left, area.Y - Top, area.Width, area.Height), Point2D(0, 0), area, NULL, Plain_Blitter());
				LightFrame[i] = -1;
			} else {
				Draw_Shape(*HiddenSurface, *DropDrawer, shape, LightFrame[i], Point2D(0, 0), area, SHAPE_NORMAL);
				LightFrame[i] = next;
			}
			Redraw = true;
		}
		LightsDirty = false;
	}

	static void Animate_Fades(void)
	{
		for (int i = (int)Fades.size() - 1; i >= 0; --i) {
			ButtonFadeEffect & fade = Fades[i];
			int alpha;
			if (fade.Direction < 0.0f) {
				alpha = 127 - (FADE_RATE * timeGetTime() - FADE_RATE * fade.StartTime) / FADE_SCALE;
				if (alpha < FADE_LOW) {
					alpha = FADE_LOW;
					fade.Direction = 1.0f;
					fade.StartTime = timeGetTime();
				}
			} else {
				alpha = (FADE_RATE * timeGetTime() - FADE_RATE * fade.StartTime) / FADE_SCALE + FADE_LOW;
				alpha = std::min(alpha, 127);
			}

			if ((float)alpha == fade.Alpha) {
				continue;
			}
			fade.Alpha = (float)alpha;

			int const slot = fade.CandidateIndex - CameoTop;
			if (slot >= 0 && slot < CAMEOS) {
				AlphaBuffer->Fill(alpha, Cameo_Rect(slot));
				Buttons[slot]->Draw_Me(1);
				Redraw = true;
			}
			if (alpha == 127 || (fade.StopAtLow && alpha == FADE_LOW)) {
				Fades.erase(Fades.begin() + i);
			}
		}
	}

	static void Animate_Dissolves(void)
	{
		for (size_t i = 0; i < Dissolves.size();) {
			CrossDissolveEffect & effect = Dissolves[i];
			bool overlap_drawn = false;
			bool draw_background = true;
			for (size_t j = 0; j < i; ++j) {
				if (Dissolves[j].DestRect == effect.DestRect) {
					draw_background = false;
					overlap_drawn |= Dissolves[j].WasDrawn;
				}
			}

			int const alpha = std::min<DWORD>(255, (DISSOLVE_RATE * timeGetTime() - DISSOLVE_RATE * effect.StartTime) / DISSOLVE_SCALE);
			if (alpha != effect.Alpha || overlap_drawn) {
				effect.Alpha = alpha;
				if (draw_background) {
					Blit_Block(*HiddenSurface, *DropDrawer, *effect.FromSurface, effect.FromRect, Point2D(0, 0), effect.DestRect, NULL, effect.FromBlitter);
				}
				AlphaBuffer->Fill(effect.Alpha, effect.DestRect);
				Blit_Block(*HiddenSurface, *CameoAlphaDrawer, *effect.ToSurface, effect.ToRect, Point2D(0, 0), effect.DestRect, NULL, effect.ToBlitter);
				effect.WasDrawn = true;
				Redraw = true;
			}

			if (alpha == 255) {
				Dissolves.erase(Dissolves.begin() + i);
			} else {
				++i;
			}
		}
	}

	static void Animate_Loadout(void)
	{
		int const frame = ((::timeGetTime() - StartTime) / 250) % LoadoutShape->Get_Count();
		if (frame == LoadoutFrame) {
			return;
		}
		LoadoutFrame = frame;
		Draw_Shape(*HiddenSurface, *DropDrawer, LoadoutShape, frame, Point2D(0, 0), Rect(Point2D(Left, Top) + Point2D(45, 0), LoadoutShape->Get_Width(), LoadoutShape->Get_Height()), SHAPE_NORMAL);
		Redraw = true;
	}

	static void Animate_Money(void)
	{
		unsigned int const now = ::timeGetTime();
		if ((unsigned int)Money == MoneyShown) {
			MoneyTime = now;
			return;
		}

		unsigned int const elapsed = now - MoneyTime;
		if (elapsed < 50) {
			return;
		}

		int const previous = MoneyShown;
		double const distance = (double)abs(Money - (int)MoneyShown);
		int delta = (int)std::min(std::sqrt(distance) * (double)elapsed * 0.04, distance);
		if (Money < (int)MoneyShown) {
			delta = -delta;
		}
		MoneyShown += delta;
		Draw_Cost(MoneyShown, previous, *Background, Point2D(Left + 500, Top + 385), Fetch_String(TXT_CREDITS_COLON), false, *DropDrawer, Plain_Blitter());
		MoneyTime = now;
		Redraw = true;
	}

	static void Animate_Pilot(void)
	{
		auto area = [] { return(Rect(Left + 284, Top + 151, PilotShape->Get_Width(), PilotShape->Get_Height())); };
		auto draw = [&area](int frame) {
			Draw_Shape(*HiddenSurface, *DropDrawer, PilotShape, frame, Point2D(0, 0), area(), SHAPE_NORMAL);
			Redraw = true;
		};

		if (PilotFrame < 0) {
			if (PilotTimer != 0) {
				return;
			}
			if (NonCriticalRandomNumber(0, INT_MAX - 1) / (double)(INT_MAX - 1) < 0.02f) {
				PilotFrame = 0;
				PilotStart = ::timeGetTime();
				draw(0);
			}
			PilotTimer = PILOT_DELAY;
			return;
		}

		int const next = (::timeGetTime() - PilotStart) / 150;
		if (next == PilotFrame) {
			return;
		}
		if (next < PilotShape->Get_Count()) {
			PilotFrame = next;
			draw(next);
			return;
		}
		PilotFrame = -1;
		Blit_Block(*HiddenSurface, *DropDrawer, *Background, Rect(284, 151, PilotShape->Get_Width(), PilotShape->Get_Height()), Point2D(0, 0), area(), NULL, Plain_Blitter());
		PilotTimer = TIMER_SECOND;
		Redraw = true;
	}

	//------------------------------------------------------------------------
	// Hover and present
	//------------------------------------------------------------------------
	static int Slot_Under_Mouse(void)
	{
		Point2D const mouse = MouseCursor->Get_Mouse_Point();
		for (int slot = 0; slot < CAMEOS && CameoTop + slot < (int)Candidates.size(); ++slot) {
			Rect const area = Cameo_Rect(slot);
			if (mouse.X >= area.X && mouse.X < area.X + area.Width && mouse.Y >= area.Y && mouse.Y < area.Y + area.Height) {
				return(slot);
			}
		}
		return(-1);
	}

	static void Update_Hover(void)
	{
		int const previous = HoverSlot;
		HoverSlot = Slot_Under_Mouse();
		TechnoTypeClass * type = HoverSlot != -1 ? Candidates[CameoTop + HoverSlot] : NULL;
		bool const allowed = Allowed(type);

		if (type != HoverType || InfoDirty) {
			HoverType = type;
			InfoDirty = false;
			Draw_Unit_Info(Background.get(), DropDrawer, type, allowed);
			Redraw = true;
		}

		if (!Redraw) {
			return;
		}
		if (HoverSlot != previous && previous != -1) {
			Buttons[previous]->Draw_Me(1);
		}
		if (HoverSlot != -1) {
			int const color = allowed ? DSurface::Build_Hicolor_Pixel(0, 255, 0) : DSurface::Build_Hicolor_Pixel(255, 0, 0);
			HiddenSurface->Draw_Rect(Cameo_Rect(HoverSlot), color);
		}
		Update_Visible_Surface(HiddenSurface, NULL);
		Redraw = false;
	}
};


/// <summary>
/// Runs the dropship loadout screen until the player accepts the loadout, then records
/// the chosen units in the player house's dropship loadouts.
/// </summary>
/// <remarks>The alpha and depth buffers are re-created around this screen, so anything
/// held in them beforehand is lost.</remarks>
void Dropship_Screen(void)
{
	DropshipScreen::Run();
}


/// <summary>
/// Draws a money readout on the dropship screen.
/// This routine restores the readout area from the clean background art before
/// printing, so that a shrinking number does not leave the tail of the previous
/// one behind.
/// </summary>
/// <param name="cost">The amount to print.</param>
/// <param name="maxcost">The largest amount that may ever be printed here. It decides how
/// much of the background has to be restored first.</param>
/// <param name="surface">The clean background art to restore the readout area from.</param>
/// <param name="title">The caption to print in front of the amount.</param>
/// <param name="center">Should the readout be centered about the draw point?</param>
void Draw_Cost(int cost, int maxcost, Surface & surface, Point2D const & drawpoint, char const * title, bool center, ConvertClass & drawer, Blitter const * blitter)
{
	static const int _width = 110;
	static const int _height = 15;

	static char cost_text[16];
	static char max_text[24];

	sprintf(cost_text, "%s%d", title, cost);
	sprintf(max_text, "%s%d", title, maxcost);

	int x1, x2;

	if (center) {
		x1 = drawpoint.X - GradFont6Ptr->String_Pixel_Width(cost_text) / 2;
		x2 = drawpoint.X - GradFont6Ptr->String_Pixel_Width(max_text) / 2;
	} else {
		x1 = drawpoint.X;
		x2 = drawpoint.X;
	}

	Rect source = Union(Rect(x1, drawpoint.Y, _width, _height), Rect(x2, drawpoint.Y, _width, _height));
	Rect clip = source;
	clip.X -= (HiddenSurface->Get_Width() - surface.Get_Width()) / 2;
	clip.Y -= (HiddenSurface->Get_Height() - surface.Get_Height()) / 2;
	Blit_Block(*HiddenSurface, drawer, surface, clip, Point2D(0, 0), source, NULL, blitter);

	TextPrintType type = TextPrintType(TPF_6PT_GRAD|TPF_FULLSHADOW);
	if (center) {
		type = TextPrintType(type|TPF_CENTER);
	}

	Fancy_Text_Print(cost_text, *HiddenSurface, HiddenSurface->Get_Rect(), drawpoint, Fetch_Scheme_By_Name("Yellow"), TBLACK, type);
}


/// <summary>
/// Draws the unit description panel on the dropship screen.
/// This routine restores the panel from the clean background art and then, if the
/// player is hovering over a unit, prints its name, armament, armor and cost. The
/// text is printed in green when the unit may be taken along and red when it may
/// not.
/// </summary>
/// <param name="surface">The clean background art to restore the panel from.</param>
/// <param name="techtype">The unit to describe, or NULL to just clear the panel.</param>
/// <param name="allowed">May the player take this unit along?</param>
void Draw_Unit_Info(Surface *surface, ConvertClass *drawer, TechnoTypeClass *techtype, bool allowed)
{
	static const int _xpos = 450;
	static const int _ypos = 300;
	static const int _width = 190;
	static const int _height = 80;
	static const int _offset = 15;

	Rect rect1 = Rect(_xpos, _ypos, _width, _height);
	Point2D point = Point2D((HiddenSurface->Get_Width() - surface->Get_Width()) / 2, (HiddenSurface->Get_Height() - surface->Get_Height()) / 2);

	Blit_Block(*HiddenSurface, *drawer, *surface, rect1, Point2D(0,0), Rect(_xpos, _ypos, _width, _height) + point, NULL, drawer->Blitter_From_Flags(SHAPE_NORMAL));

	if (techtype != NULL) {
		char name[40];
		char cost[20];
		char armament[40];
		char armor[32];

		sprintf(name, "Name: %s", techtype->GivenName.c_str());

		if (allowed) {
			sprintf(cost, "Cost: %d", techtype->Raw_Cost());
		} else {
			sprintf(cost, "Cost: N/A");
		}

		if (techtype->Get_Weapon(0)->Weapon != NULL) {
			sprintf(armament, "Armament: %s", techtype->Get_Weapon(0)->Weapon->GivenName.c_str());
		} else {
			sprintf(armament, "Armament: NONE");
		}

		snprintf(armor, sizeof(armor), "Armor: %s", ArmorTypes[techtype->Armor]->Name());

		ColorScheme *scheme;
		if (allowed) {
			scheme = Fetch_Scheme_By_Name("Green");
		} else {
			scheme = Fetch_Scheme_By_Name("Red");
		}

		Fancy_Text_Print(name, *HiddenSurface, HiddenSurface->Get_Rect(), Point2D(_xpos, _ypos) + point, scheme, TBLACK, TextPrintType(TPF_6PT_GRAD|TPF_FULLSHADOW));
		Fancy_Text_Print(armament, *HiddenSurface, HiddenSurface->Get_Rect(), Point2D(_xpos, _ypos + _offset) + point, scheme, TBLACK, TextPrintType(TPF_6PT_GRAD|TPF_FULLSHADOW));
		Fancy_Text_Print(armor, *HiddenSurface, HiddenSurface->Get_Rect(), Point2D(_xpos, _ypos + _offset * 2) + point, scheme, TBLACK, TextPrintType(TPF_6PT_GRAD|TPF_FULLSHADOW));
		Fancy_Text_Print(cost, *HiddenSurface, HiddenSurface->Get_Rect(), Point2D(_xpos, _ypos + _offset * 3) + point, scheme, TBLACK, TextPrintType(TPF_6PT_GRAD|TPF_FULLSHADOW));
	}

}

//
// TouchControlsTests.c
// Unit tests for TouchControls.c: direct-touch device filtering, the per-context
// layouts (Shootout, Target Practice, Stampede, Duel, menus), safe areas and wide
// screens, Off mode, the finger state machine (reveal-only first touch, same-frame
// taps, sliding between keys, pointer tracking, context switches, ghost fingers),
// and exact sprite-to-hitbox alignment.
//

#include "touch_controls.h"
#include "sobjtypes.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond)																\
	do {																		\
		if (!(cond)) {															\
			fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);		\
			exit(1);															\
		}																		\
	} while (0)

#define TOUCH_ID	((SDL_TouchID) 77)
#define DIRECT		SDL_TOUCH_DEVICE_DIRECT
#define SCREEN		"ELAN Touchscreen"

static const TouchConfig kAuto = { kTouchOverlayMode_Auto, kTouchOpacity_Medium, kTouchScale_Medium };
static const TouchConfig kOff = { kTouchOverlayMode_Off, kTouchOpacity_Medium, kTouchScale_Medium };
static const TouchSafeInsets kNoInsets = { 0, 0, 0, 0 };

static const TouchButtonSpec* FindButton(const TouchLayout* layout, TouchControlId ctrl)
{
	for (int i = 0; i < layout->numButtons; i++)
	{
		if (layout->buttons[i].control == ctrl)
			return &layout->buttons[i];
	}
	return NULL;
}

// Normalized window position of a logical point (inverse of NormToLogical).
static void LogicalToNorm(const TouchLayout* layout, float lx, float ly, float* nx, float* ny)
{
	*nx = (lx - layout->left) / layout->logicalWidth;
	*ny = ly / layout->logicalHeight;
}

static void Press(TouchControllerState* st, const TouchConfig* cfg, const TouchLayout* layout,
				  SDL_FingerID finger, float lx, float ly)
{
	float nx, ny;
	LogicalToNorm(layout, lx, ly, &nx, &ny);
	CHECK(TouchControls_HandleFingerDown(st, cfg, layout, TOUCH_ID, DIRECT, SCREEN, finger, nx, ny));
}

static void Move(TouchControllerState* st, const TouchLayout* layout, SDL_FingerID finger, float lx, float ly)
{
	float nx, ny;
	LogicalToNorm(layout, lx, ly, &nx, &ny);
	TouchControls_HandleFingerMotion(st, layout, TOUCH_ID, DIRECT, SCREEN, finger, nx, ny);
}

static void PressButton(TouchControllerState* st, const TouchConfig* cfg, const TouchLayout* layout,
						SDL_FingerID finger, TouchControlId ctrl)
{
	const TouchButtonSpec* b = FindButton(layout, ctrl);
	CHECK(b != NULL);
	Press(st, cfg, layout, finger, b->cx, b->cy);
}

static void Layout(TouchContext ctx, float lw, const TouchSafeInsets* insets,
				   bool canTurn, bool canContinue, const TouchConfig* cfg, TouchLayout* out)
{
	TouchLayoutFlags flags = { canTurn, canContinue };
	TouchControls_ComputeLayout(lw, 480.0f, insets, ctx, &flags, cfg, out);
}

static bool Overlaps(const TouchButtonSpec* a, const TouchButtonSpec* b)
{
	float dx = a->cx - b->cx;
	float dy = a->cy - b->cy;
	float r = 0.5f * (a->diameter + b->diameter);
	return dx * dx + dy * dy < r * r * 0.98f;		// tiny tolerance: diamond keys touch edge-to-edge
}

static void CheckInsideSafeArea(const TouchLayout* layout)
{
	for (int i = 0; i < layout->numButtons; i++)
	{
		const TouchButtonSpec* b = &layout->buttons[i];
		float r = 0.5f * b->diameter;
		CHECK(b->cx - r >= layout->safeLeft - 0.5f);
		CHECK(b->cx + r <= layout->safeRight + 0.5f);
		CHECK(b->cy - r >= layout->safeTop - 0.5f);
		CHECK(b->cy + r <= layout->safeBottom + 0.5f);
	}
}

static void CheckNoOverlaps(const TouchLayout* layout)
{
	for (int i = 0; i < layout->numButtons; i++)
		for (int j = i + 1; j < layout->numButtons; j++)
			CHECK(!Overlaps(&layout->buttons[i], &layout->buttons[j]));
}

#pragma mark - Device filtering

static void TestDeviceFiltering(void)
{
	// Real touchscreens, including Wayland's wl_touch and 2-in-1 Wacom finger digitizers
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(1, DIRECT, ""));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(2, DIRECT, NULL));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(3, DIRECT, "ELAN Touchscreen"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(4, DIRECT, "Goodix Capacitive TouchScreen"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(5, DIRECT, "Virtual core touch (seat0)"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(6, DIRECT, "Wacom HID 5266 Finger"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(7, DIRECT, "Wacom Pen and multitouch sensor Finger"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(8, DIRECT, "eGalax Inc. USB TouchController"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(9, DIRECT, "Open Pentablet Touch"));	// "pen" only as part of a word

	// Synthetic mouse/pen touches and invalid IDs
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(0, DIRECT, ""));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(SDL_MOUSE_TOUCHID, DIRECT, "mouse_input"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(SDL_PEN_TOUCHID, DIRECT, "pen_input"));

	// Indirect surfaces: trackpads, Siri Remote, controller touchpads
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(10, SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE, ""));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(11, SDL_TOUCH_DEVICE_INDIRECT_RELATIVE, ""));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(12, SDL_TOUCH_DEVICE_INVALID, ""));

	// Misreported controller / trackpad / pen nodes
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(20, DIRECT, "Valve Steam Controller"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(21, DIRECT, "Sony Interactive Entertainment DualSense Touchpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(22, DIRECT, "PlayStation DualShock 4 Touchpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(23, DIRECT, "ELAN1200 Chromebook Touchpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(24, DIRECT, "Apple Internal Keyboard / Trackpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(25, DIRECT, "Wacom Intuos Pen"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(26, DIRECT, "HID Stylus"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(27, DIRECT, "pen"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(28, DIRECT, "Wacom HID 5266 Pen"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(29, DIRECT, "Wacom Pen and multitouch sensor Pen"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(30, DIRECT, "Sony Wireless Controller"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(31, DIRECT, "Nintendo Switch Pro Controller"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(32, DIRECT, "Xbox Wireless Controller"));
}

#pragma mark - Settings helpers

static void TestSettingsHelpers(void)
{
	for (int level = 0; level < NUM_TOUCH_OPACITY_LEVELS; level++)
	{
		float idle = TouchControls_GetOpacityAlpha((uint8_t) level, false);
		float pressed = TouchControls_GetOpacityAlpha((uint8_t) level, true);
		CHECK(idle > 0.0f && idle <= 1.0f);
		CHECK(pressed > idle && pressed <= 1.0f);
		if (level > 0)
			CHECK(idle > TouchControls_GetOpacityAlpha((uint8_t) (level - 1), false));
	}
	CHECK(TouchControls_GetScaleMultiplier(kTouchScale_Small) < TouchControls_GetScaleMultiplier(kTouchScale_Medium));
	CHECK(TouchControls_GetScaleMultiplier(kTouchScale_Medium) < TouchControls_GetScaleMultiplier(kTouchScale_Large));
	CHECK(TouchControls_GetScaleMultiplier(kTouchScale_Medium) == 1.0f);
	CHECK(TouchControls_GetScaleMultiplier(250) == 1.0f);			// corrupt prefs fall back to Medium

	CHECK(TouchControls_ResolveDefaultScale(true, false) == kTouchScale_Large);		// phone
	CHECK(TouchControls_ResolveDefaultScale(true, true) == kTouchScale_Medium);		// tablet
	CHECK(TouchControls_ResolveDefaultScale(false, true) == kTouchScale_Medium);		// desktop
	uint8_t def = TouchControls_GetDefaultScale();
	CHECK(def < NUM_TOUCH_SCALE_LEVELS);

	CHECK(TouchControls_ContextUsesPointer(kTouchContext_Pointer));
	CHECK(TouchControls_ContextUsesPointer(kTouchContext_Shootout));
	CHECK(TouchControls_ContextUsesPointer(kTouchContext_TargetPractice));
	CHECK(!TouchControls_ContextUsesPointer(kTouchContext_Stampede));
	CHECK(!TouchControls_ContextUsesPointer(kTouchContext_Duel));
	CHECK(!TouchControls_ContextHasButtons(kTouchContext_Pointer));
	CHECK(TouchControls_ContextHasButtons(kTouchContext_Duel));
}

#pragma mark - Layouts

static void TestLayouts(void)
{
	static const float kWidths[] = { 640.0f, 720.0f, 853.333f, 1040.0f, 1120.0f };	// 4:3, 3:2, 16:9, 19.5:9, 21:9
	static const TouchSafeInsets kNotch = { 0.06f, 0.06f, 0.0f, 0.045f };

	for (size_t w = 0; w < sizeof(kWidths) / sizeof(kWidths[0]); w++)
	{
		for (int sc = 0; sc < NUM_TOUCH_SCALE_LEVELS; sc++)
		{
			for (int notch = 0; notch < 2; notch++)
			{
				TouchConfig cfg = kAuto;
				cfg.scale = (uint8_t) sc;
				const TouchSafeInsets* insets = notch ? &kNotch : &kNoInsets;
				TouchLayout L;

				// Menus: no buttons, every finger is the pointer
				Layout(kTouchContext_Pointer, kWidths[w], insets, false, false, &cfg, &L);
				CHECK(L.numButtons == 0);
				CHECK(L.pointerEnabled);
				CHECK(fabsf(L.left - (-0.5f * (kWidths[w] - 640.0f))) < 0.01f);

				// Shootout in battle mode with the stop point cleared: every key present
				Layout(kTouchContext_Shootout, kWidths[w], insets, true, true, &cfg, &L);
				CHECK(L.pointerEnabled);
				CHECK(L.numButtons == 5);
				const TouchButtonSpec* pause = FindButton(&L, kTouchControl_Pause);
				const TouchButtonSpec* duck = FindButton(&L, kTouchControl_Duck);
				const TouchButtonSpec* tl = FindButton(&L, kTouchControl_TurnLeft);
				const TouchButtonSpec* tr = FindButton(&L, kTouchControl_TurnRight);
				const TouchButtonSpec* cont = FindButton(&L, kTouchControl_Continue);
				CHECK(pause && duck && tl && tr && cont);
				CHECK(pause->spriteId == TOUCH_SObjType_Pause);
				CHECK(duck->spriteId == TOUCH_SObjType_Duck);
				CHECK(tl->spriteId == TOUCH_SObjType_TurnLeft && tr->spriteId == TOUCH_SObjType_TurnRight);
				CHECK(cont->spriteId == TOUCH_SObjType_Continue);
				CHECK(pause->cy < 160.0f && pause->cx > 320.0f);		// top right
				CHECK(duck->cy > 380.0f && duck->cx > 320.0f);			// bottom right
				CHECK(tl->cx < 320.0f && tr->cx > 320.0f);
				CHECK(fabsf(tl->cy - tr->cy) < 0.01f);
				CHECK(fabsf(cont->cx - 320.0f) < 0.01f);				// where the desktop key prompt is
				CHECK(cont->hitRadius < 0.5f * cont->diameter);			// don't swallow aimed shots
				CheckInsideSafeArea(&L);
				CheckNoOverlaps(&L);

				// Walking between stop points: no turn keys; stop point not cleared: no Walk On key
				Layout(kTouchContext_Shootout, kWidths[w], insets, false, false, &cfg, &L);
				CHECK(L.numButtons == 2);
				CHECK(!FindButton(&L, kTouchControl_TurnLeft) && !FindButton(&L, kTouchControl_Continue));

				// Target practice: just the pause key; touches aim
				Layout(kTouchContext_TargetPractice, kWidths[w], insets, false, false, &cfg, &L);
				CHECK(L.pointerEnabled);
				CHECK(L.numButtons == 1 && L.buttons[0].control == kTouchControl_Pause);
				CheckInsideSafeArea(&L);

				// Stampede: Left/Right bottom-left, Jump bottom-right, no pointer
				Layout(kTouchContext_Stampede, kWidths[w], insets, false, false, &cfg, &L);
				CHECK(!L.pointerEnabled);
				CHECK(L.numButtons == 4);
				const TouchButtonSpec* ml = FindButton(&L, kTouchControl_MoveLeft);
				const TouchButtonSpec* mr = FindButton(&L, kTouchControl_MoveRight);
				const TouchButtonSpec* jump = FindButton(&L, kTouchControl_Jump);
				CHECK(ml && mr && jump);
				CHECK(ml->cx < mr->cx && mr->cx < 320.0f && jump->cx > 320.0f);
				CHECK(fabsf(ml->cy - mr->cy) < 0.01f);
				CheckInsideSafeArea(&L);
				CheckNoOverlaps(&L);

				// Duel: arrow diamond on the right, clear of the pause key and the bottom stat bar
				Layout(kTouchContext_Duel, kWidths[w], insets, false, false, &cfg, &L);
				CHECK(!L.pointerEnabled);
				CHECK(L.numButtons == 5);
				const TouchButtonSpec* up = FindButton(&L, kTouchControl_ArrowUp);
				const TouchButtonSpec* right = FindButton(&L, kTouchControl_ArrowRight);
				const TouchButtonSpec* down = FindButton(&L, kTouchControl_ArrowDown);
				const TouchButtonSpec* left = FindButton(&L, kTouchControl_ArrowLeft);
				CHECK(up && right && down && left);
				CHECK(up->cy < left->cy && down->cy > left->cy);
				CHECK(fabsf(left->cy - right->cy) < 0.01f && fabsf(up->cx - down->cx) < 0.01f);
				CHECK(left->cx < up->cx && right->cx > up->cx);
				CHECK(down->cy + 0.5f * down->diameter <= 0.80f * 480.0f + 0.5f);
				CHECK(right->cx > 320.0f);
				CheckInsideSafeArea(&L);
				CheckNoOverlaps(&L);
			}
		}
	}

	// Insets move the keys inward by the inset amount
	{
		TouchLayout a, b;
		TouchSafeInsets side = { 0.05f, 0.05f, 0.0f, 0.0f };
		Layout(kTouchContext_Stampede, 853.333f, &kNoInsets, false, false, &kAuto, &a);
		Layout(kTouchContext_Stampede, 853.333f, &side, false, false, &kAuto, &b);
		CHECK(FindButton(&b, kTouchControl_MoveLeft)->cx > FindButton(&a, kTouchControl_MoveLeft)->cx + 40.0f);
		CHECK(FindButton(&b, kTouchControl_Jump)->cx < FindButton(&a, kTouchControl_Jump)->cx - 40.0f);
	}

	// Large keys really are larger
	{
		TouchLayout small, large;
		TouchConfig cs = kAuto, cl = kAuto;
		cs.scale = kTouchScale_Small;
		cl.scale = kTouchScale_Large;
		Layout(kTouchContext_Shootout, 853.333f, &kNoInsets, true, true, &cs, &small);
		Layout(kTouchContext_Shootout, 853.333f, &kNoInsets, true, true, &cl, &large);
		CHECK(FindButton(&large, kTouchControl_Duck)->diameter > FindButton(&small, kTouchControl_Duck)->diameter);
	}

	// Degenerate sizes and absurd insets still produce a sane layout
	{
		TouchLayout L;
		TouchSafeInsets huge = { 0.9f, 0.9f, 0.9f, 0.9f };
		TouchControls_ComputeLayout(0.0f, 0.0f, &huge, kTouchContext_Shootout, NULL, NULL, &L);
		CHECK(L.logicalWidth == 640.0f && L.logicalHeight == 480.0f);
		CHECK(L.safeRight > L.safeLeft && L.safeBottom > L.safeTop);
		CHECK(FindButton(&L, kTouchControl_TurnLeft) != NULL);		// NULL flags: turning allowed
		CHECK(FindButton(&L, kTouchControl_Continue) == NULL);
	}
}

#pragma mark - Finger state machine

static void TestRevealThenPress(void)
{
	TouchControllerState st;
	TouchLayout L;
	TouchControls_Reset(&st);
	Layout(kTouchContext_Stampede, 853.333f, &kNoInsets, false, false, &kAuto, &L);
	st.lastContext = kTouchContext_Stampede;

	// First touch on a hidden key only reveals the overlay
	PressButton(&st, &kAuto, &L, 1, kTouchControl_Jump);
	CHECK(st.visible);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.jump);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 1);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.jump);

	// Now visible: a same-frame tap (down+up before Evaluate) still registers once
	PressButton(&st, &kAuto, &L, 2, kTouchControl_Jump);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 2);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.jump);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.jump);

	// Holding a key keeps it pressed; sliding the thumb to the neighbor switches keys
	PressButton(&st, &kAuto, &L, 3, kTouchControl_MoveLeft);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.moveLeft && !st.output.moveRight);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.moveLeft);
	const TouchButtonSpec* mr = FindButton(&L, kTouchControl_MoveRight);
	Move(&st, &L, 3, mr->cx, mr->cy);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.moveLeft && st.output.moveRight);

	// Multi-touch: jump while steering
	PressButton(&st, &kAuto, &L, 4, kTouchControl_Jump);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.moveRight && st.output.jump);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 3);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 4);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.moveRight && !st.output.jump);

	// Stampede has no pointer: a touch away from the keys does nothing
	Press(&st, &kAuto, &L, 5, 320.0f, 200.0f);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.pointerActive);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 5);

	// Rejected devices never reveal or press anything
	TouchControls_Hide(&st);
	const TouchButtonSpec* jump = FindButton(&L, kTouchControl_Jump);
	float nx, ny;
	LogicalToNorm(&L, jump->cx, jump->cy, &nx, &ny);
	CHECK(!TouchControls_HandleFingerDown(&st, &kAuto, &L, SDL_MOUSE_TOUCHID, DIRECT, "", 9, nx, ny));
	CHECK(!TouchControls_HandleFingerDown(&st, &kAuto, &L, 8, SDL_TOUCH_DEVICE_INDIRECT_RELATIVE, "", 9, nx, ny));
	CHECK(!st.visible);
}

static void TestShootoutPointer(void)
{
	TouchControllerState st;
	TouchLayout L;
	TouchControls_Reset(&st);
	Layout(kTouchContext_Shootout, 853.333f, &kNoInsets, true, false, &kAuto, &L);
	st.lastContext = kTouchContext_Shootout;

	// Tap away from the keys: aims and fires at that spot, even on the revealing touch
	Press(&st, &kAuto, &L, 1, 200.0f, 220.0f);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 1);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.visible);
	CHECK(st.output.pointerActive);
	CHECK(st.output.pointerMoved);
	CHECK(fabsf(st.output.pointerX - 200.0f) < 0.01f && fabsf(st.output.pointerY - 220.0f) < 0.01f);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.pointerActive && !st.output.pointerMoved);
	CHECK(fabsf(st.output.pointerX - 200.0f) < 0.01f);			// crosshair stays put

	// Duck with one thumb while dragging the aim with the other finger
	PressButton(&st, &kAuto, &L, 2, kTouchControl_Duck);
	Press(&st, &kAuto, &L, 3, 300.0f, 200.0f);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.duck && st.output.pointerActive);
	Move(&st, &L, 3, 340.0f, 180.0f);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.duck && st.output.pointerActive && st.output.pointerMoved);
	CHECK(fabsf(st.output.pointerX - 340.0f) < 0.01f && fabsf(st.output.pointerY - 180.0f) < 0.01f);

	// A third finger doesn't steal the pointer
	Press(&st, &kAuto, &L, 4, 100.0f, 100.0f);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(fabsf(st.output.pointerX - 340.0f) < 0.01f);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 2);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 3);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 4);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.duck && !st.output.pointerActive);

	// Turn keys press, and a finger sliding off a key releases it
	PressButton(&st, &kAuto, &L, 5, kTouchControl_TurnLeft);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.turnLeft && !st.output.pointerActive);
	Move(&st, &L, 5, 320.0f, 240.0f);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.turnLeft && !st.output.pointerActive);	// button fingers never become the pointer
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 5);

	// The Walk On key appears once the stop point is cleared
	Layout(kTouchContext_Shootout, 853.333f, &kNoInsets, true, true, &kAuto, &L);
	PressButton(&st, &kAuto, &L, 6, kTouchControl_Continue);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 6);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.cont && !st.output.pointerActive);
}

static void TestOffMode(void)
{
	TouchControllerState st;
	TouchLayout L;
	TouchControls_Reset(&st);

	// Shootout, Off: no keys shown or pressed, but taps still aim and fire
	Layout(kTouchContext_Shootout, 853.333f, &kNoInsets, true, true, &kOff, &L);
	st.lastContext = kTouchContext_Shootout;
	const TouchButtonSpec* duck = FindButton(&L, kTouchControl_Duck);
	Press(&st, &kOff, &L, 1, duck->cx, duck->cy);
	TouchControls_Evaluate(&st, &kOff, &L);
	CHECK(!st.visible);
	CHECK(!st.output.duck);
	CHECK(st.output.pointerActive);
	CHECK(fabsf(st.output.pointerX - duck->cx) < 0.01f);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 1);

	// Stampede/Duel, Off: touches are not consumed at all
	Layout(kTouchContext_Duel, 853.333f, &kNoInsets, false, false, &kOff, &L);
	TouchControls_Evaluate(&st, &kOff, &L);
	const TouchButtonSpec* up = FindButton(&L, kTouchControl_ArrowUp);
	float nx, ny;
	LogicalToNorm(&L, up->cx, up->cy, &nx, &ny);
	CHECK(!TouchControls_HandleFingerDown(&st, &kOff, &L, TOUCH_ID, DIRECT, SCREEN, 2, nx, ny));
	TouchControls_Evaluate(&st, &kOff, &L);
	CHECK(!st.output.arrowUp && !st.visible);

	// Menus, Off: taps still click
	Layout(kTouchContext_Pointer, 853.333f, &kNoInsets, false, false, &kOff, &L);
	TouchControls_Evaluate(&st, &kOff, &L);
	Press(&st, &kOff, &L, 3, 320.0f, 240.0f);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 3);
	TouchControls_Evaluate(&st, &kOff, &L);
	CHECK(st.output.pointerActive);
}

static void TestDuelArrows(void)
{
	TouchControllerState st;
	TouchLayout L;
	TouchControls_Reset(&st);
	Layout(kTouchContext_Duel, 853.333f, &kNoInsets, false, false, &kAuto, &L);
	st.lastContext = kTouchContext_Duel;
	st.visible = true;

	static const TouchControlId kArrows[] = { kTouchControl_ArrowUp, kTouchControl_ArrowRight,
											  kTouchControl_ArrowDown, kTouchControl_ArrowLeft };
	for (int i = 0; i < 4; i++)
	{
		PressButton(&st, &kAuto, &L, 10 + i, kArrows[i]);
		TouchControls_HandleFingerUp(&st, TOUCH_ID, 10 + i);
		TouchControls_Evaluate(&st, &kAuto, &L);
		CHECK(st.output.arrowUp == (i == 0));
		CHECK(st.output.arrowRight == (i == 1));
		CHECK(st.output.arrowDown == (i == 2));
		CHECK(st.output.arrowLeft == (i == 3));
		CHECK(!st.output.pause && !st.output.pointerActive);
	}

	// The diamond's center (between the four keys) presses nothing
	const TouchButtonSpec* up = FindButton(&L, kTouchControl_ArrowUp);
	const TouchButtonSpec* left = FindButton(&L, kTouchControl_ArrowLeft);
	Press(&st, &kAuto, &L, 20, up->cx, left->cy);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(!st.output.arrowUp && !st.output.arrowRight && !st.output.arrowDown && !st.output.arrowLeft);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 20);

	// Pause key
	PressButton(&st, &kAuto, &L, 21, kTouchControl_Pause);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 21);
	TouchControls_Evaluate(&st, &kAuto, &L);
	CHECK(st.output.pause);
}

static void TestContextSwitchAndHiding(void)
{
	TouchControllerState st;
	TouchLayout game, menu;
	TouchControls_Reset(&st);
	Layout(kTouchContext_Stampede, 853.333f, &kNoInsets, false, false, &kAuto, &game);
	Layout(kTouchContext_Pointer, 853.333f, &kNoInsets, false, false, &kAuto, &menu);
	st.lastContext = kTouchContext_Stampede;
	st.visible = true;

	// A key held while the pause menu opens must not click into the menu
	PressButton(&st, &kAuto, &game, 1, kTouchControl_Jump);
	TouchControls_Evaluate(&st, &kAuto, &game);
	CHECK(st.output.jump);
	TouchControls_Evaluate(&st, &kAuto, &menu);
	CHECK(!st.output.jump && !st.output.pointerActive);
	CHECK(st.visible);

	// Menus: the first finger is the pointer, and the pending tap can skip a splash screen
	Press(&st, &kAuto, &menu, 2, 400.0f, 300.0f);
	CHECK(TouchControls_ConsumeFreshTap(&st));
	CHECK(!TouchControls_ConsumeFreshTap(&st));
	TouchControls_Evaluate(&st, &kAuto, &menu);
	CHECK(st.output.pointerActive);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 2);

	// Keyboard / gamepad / mouse click hides at once; small mouse jitter doesn't
	TouchControls_HandleOtherDeviceInput(&st);
	CHECK(!st.visible);
	st.visible = true;
	TouchControls_HandleMouseMotion(&st, 2.0f, 1.0f);
	CHECK(st.visible);
	TouchControls_HandleMouseMotion(&st, 6.0f, 3.0f);
	CHECK(!st.visible);

	// Ghost fingers (lost FINGER_UP) are dropped after the grace period
	Layout(kTouchContext_Stampede, 853.333f, &kNoInsets, false, false, &kAuto, &game);
	TouchControls_Evaluate(&st, &kAuto, &game);
	st.visible = true;
	PressButton(&st, &kAuto, &game, 3, kTouchControl_MoveLeft);
	TouchLiveFinger live = { TOUCH_ID, 3 };
	for (int i = 0; i < 20; i++)
		TouchControls_PruneMissingFingers(&st, &live, 1, 8);
	TouchControls_Evaluate(&st, &kAuto, &game);
	CHECK(st.output.moveLeft);
	for (int i = 0; i < 9; i++)
		TouchControls_PruneMissingFingers(&st, NULL, 0, 8);
	TouchControls_Evaluate(&st, &kAuto, &game);
	CHECK(!st.output.moveLeft);
}

// Opening the pause menu must not swallow a tap made in the menu's very first frame.
// Input.c syncs the context once the frame's layout is known and before its events.
static void TestTapInFirstMenuFrame(void)
{
	TouchControllerState st;
	TouchLayout game, menu;
	TouchControls_Reset(&st);
	Layout(kTouchContext_Stampede, 853.333f, &kNoInsets, false, false, &kAuto, &game);
	Layout(kTouchContext_Pointer, 853.333f, &kNoInsets, false, false, &kAuto, &menu);
	st.lastContext = kTouchContext_Stampede;
	st.visible = true;

	// Hold gameplay Pause; the game opens its menu for the next frame
	PressButton(&st, &kAuto, &game, 1, kTouchControl_Pause);
	TouchControls_Evaluate(&st, &kAuto, &game);
	CHECK(st.output.pause);

	// Next frame: menu layout, then events (Pause lifts, a quick tap on the menu), then evaluate
	TouchControls_SyncContext(&st, &kAuto, &menu);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 1);
	Press(&st, &kAuto, &menu, 2, 400.0f, 300.0f);
	TouchControls_HandleFingerUp(&st, TOUCH_ID, 2);
	TouchControls_Evaluate(&st, &kAuto, &menu);
	CHECK(st.output.pointerActive);
	CHECK(fabsf(st.output.pointerX - 400.0f) < 0.5f && fabsf(st.output.pointerY - 300.0f) < 0.5f);
	CHECK(!st.output.pause);

	// The tap is reported once
	TouchControls_Evaluate(&st, &kAuto, &menu);
	CHECK(!st.output.pointerActive);

	// A finger dropped by other input (a mouse click in the same frame) must not report
	// its last motion, or touch would take the pointer back from the mouse
	Press(&st, &kAuto, &menu, 3, 200.0f, 200.0f);
	TouchControls_Evaluate(&st, &kAuto, &menu);
	CHECK(st.output.pointerMoved);
	Move(&st, &menu, 3, 260.0f, 220.0f);
	TouchControls_HandleOtherDeviceInput(&st);
	TouchControls_Evaluate(&st, &kAuto, &menu);
	CHECK(!st.output.pointerMoved && !st.output.pointerActive);
}

static void TestHitboxMatchesSprite(void)
{
	// Every key presses when touched anywhere on its visible face (75% of its radius),
	// for every context, aspect ratio and size.
	static const TouchContext kContexts[] = { kTouchContext_Shootout, kTouchContext_TargetPractice,
											  kTouchContext_Stampede, kTouchContext_Duel };
	for (size_t c = 0; c < sizeof(kContexts) / sizeof(kContexts[0]); c++)
	{
		for (int sc = 0; sc < NUM_TOUCH_SCALE_LEVELS; sc++)
		{
			for (int w = 0; w < 3; w++)
			{
				float width = (w == 0) ? 640.0f : (w == 1) ? 853.333f : 1040.0f;
				TouchConfig cfg = kAuto;
				cfg.scale = (uint8_t) sc;
				TouchLayout L;
				Layout(kContexts[c], width, &kNoInsets, true, true, &cfg, &L);
				for (int b = 0; b < L.numButtons; b++)
				{
					const TouchButtonSpec* btn = &L.buttons[b];
					CHECK(btn->spriteId >= 0 && btn->spriteId < TOUCH_SObjType_COUNT);
					float reach = (btn->control == kTouchControl_Continue) ? 0.55f : 0.75f;
					for (int dir = 0; dir < 8; dir++)
					{
						float a = (float) dir * 0.785398f;
						float lx = btn->cx + cosf(a) * btn->diameter * 0.5f * reach;
						float ly = btn->cy + sinf(a) * btn->diameter * 0.5f * reach;

						TouchControllerState st;
						TouchControls_Reset(&st);
						st.lastContext = kContexts[c];
						st.visible = true;
						Press(&st, &cfg, &L, 1, lx, ly);
						TouchControls_HandleFingerUp(&st, TOUCH_ID, 1);
						TouchControls_Evaluate(&st, &cfg, &L);
						CHECK(st.controlPressed[btn->control]);
					}
				}
			}
		}
	}
}

int main(void)
{
	TestDeviceFiltering();
	TestSettingsHelpers();
	TestLayouts();
	TestRevealThenPress();
	TestShootoutPointer();
	TestOffMode();
	TestDuelArrows();
	TestContextSwitchAndHiding();
	TestTapInFirstMenuFrame();
	TestHitboxMatchesSprite();
	printf("touch_controls: all tests passed\n");
	return 0;
}

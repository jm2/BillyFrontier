// SDL INPUT
// (C) 2022 Iliyas Jorio
// This file is part of Billy Frontier. https://github.com/jorio/BillyFrontier
//
// Keyboard, mouse, gamepad and touch input. Touch and gamepad drive a "virtual pointer"
// that stands in for the mouse wherever the game aims or clicks, so menus, the big board,
// shootouts and target practice all work without a mouse; context-specific on-screen
// buttons (see TouchControls.c) cover the rest.

#include "game.h"
#include "touch_controls.h"
#include <SDL3/SDL.h>

extern SDL_Window* gSDLWindow;

/***************/
/* CONSTANTS   */
/***************/

InputBinding kDefaultBindings[NUM_CONTROL_NEEDS] =
{
	[kNeed_Shoot] =
	{
		.mouseButton = SDL_BUTTON_LEFT,
		.hardKey = {SDL_SCANCODE_SPACE},
		.hardPad = {{kInputTypeAxisPlus, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_SOUTH}},
	},

	[kNeed_Reload] =		// unused in final version of the game
	{
		.hardKey = {SDL_SCANCODE_R},
	},

	[kNeed_Duck] =
	{
		.mouseButton = SDL_BUTTON_RIGHT,
		.userKey = {SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL},
		.hardPad = {{kInputTypeAxisPlus, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_WEST}},			// also Play/Pause on the Siri Remote
	},

	[kNeed_Continue] =
	{
		.mouseButton = SDL_BUTTON_MIDDLE,
		.hardKey = {SDL_SCANCODE_RETURN},
#if __APPLE__
		.userKey = {SDL_SCANCODE_LGUI, SDL_SCANCODE_RGUI},
#else
		.userKey = {SDL_SCANCODE_LALT, SDL_SCANCODE_RALT},
#endif
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_NORTH}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_WEST}},			// Siri Remote has no Y button
	},

	[kNeed_Jump] =
	{
		.hardKey = {SDL_SCANCODE_SPACE},
#if __APPLE__
		.userKey = {SDL_SCANCODE_LGUI, SDL_SCANCODE_RGUI},
#else
		.userKey = {SDL_SCANCODE_LALT, SDL_SCANCODE_RALT},
#endif
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_SOUTH}},
		.userPad = {{kInputTypeAxisPlus, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}},
	},

	[kNeed_Left] =
	{
		.hardKey = {SDL_SCANCODE_LEFT},
		.userKey = {SDL_SCANCODE_A},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_DPAD_LEFT}},
		.userPad = {{kInputTypeAxisMinus, SDL_GAMEPAD_AXIS_LEFTX}},
	},

	[kNeed_Right] =
	{
		.hardKey = {SDL_SCANCODE_RIGHT},
		.userKey = {SDL_SCANCODE_D},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_DPAD_RIGHT}},
		.userPad = {{kInputTypeAxisPlus, SDL_GAMEPAD_AXIS_LEFTX}},
	},

	[kNeed_UIPause] =
	{
		.hardKey = {SDL_SCANCODE_ESCAPE},
		.userKey = {SDL_SCANCODE_AC_BACK},										// Android back button/gesture
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_START}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_EAST}},			// also Menu on the Siri Remote
	},

	[kNeed_UIBack] =
	{
		.hardKey = {SDL_SCANCODE_BACKSPACE},
		.userKey = {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_AC_BACK},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_BACK}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_EAST}},
	},

	[kNeed_UIConfirm] =
	{
		.hardKey = {SDL_SCANCODE_SPACE},
		.userKey = {SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_SOUTH}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_START}},
	},

	[kNeed_UIUp] =
	{
		.hardKey = {SDL_SCANCODE_UP},
		.userKey = {SDL_SCANCODE_W},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_DPAD_UP}},
		.userPad = {{kInputTypeAxisMinus, SDL_GAMEPAD_AXIS_LEFTY}},		// stick/Siri Remote swipes in the duel
	},

	[kNeed_UIDown] =
	{
		.hardKey = {SDL_SCANCODE_DOWN},
		.userKey = {SDL_SCANCODE_S},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_DPAD_DOWN}},
		.userPad = {{kInputTypeAxisPlus, SDL_GAMEPAD_AXIS_LEFTY}},
	},

	[kNeed_UILeft] =
	{
		.hardKey = {SDL_SCANCODE_LEFT},
		.userKey = {SDL_SCANCODE_A},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_DPAD_LEFT}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {kInputTypeAxisMinus, SDL_GAMEPAD_AXIS_LEFTX}},
	},

	[kNeed_UIRight] =
	{
		.hardKey = {SDL_SCANCODE_RIGHT},
		.userKey = {SDL_SCANCODE_D},
		.hardPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_DPAD_RIGHT}},
		.userPad = {{kInputTypeButton, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER}, {kInputTypeAxisPlus, SDL_GAMEPAD_AXIS_LEFTX}},
	},

};

enum
{
	KEYSTATE_ACTIVE_BIT		= 0b001,
	KEYSTATE_CHANGE_BIT		= 0b010,
	KEYSTATE_IGNORE_BIT		= 0b100,

	KEYSTATE_OFF			= 0b000,
	KEYSTATE_PRESSED		= KEYSTATE_ACTIVE_BIT | KEYSTATE_CHANGE_BIT,
	KEYSTATE_HELD			= KEYSTATE_ACTIVE_BIT,
	KEYSTATE_UP				= KEYSTATE_OFF | KEYSTATE_CHANGE_BIT,
	KEYSTATE_IGNOREHELD		= KEYSTATE_OFF | KEYSTATE_IGNORE_BIT,
};

#define kJoystickDeadZone				(33 * 32767 / 100)
#define kJoystickDeadZone_UI			(66 * 32767 / 100)
#define kJoystickDeadZoneFrac			(kJoystickDeadZone / 32767.0f)
#define kJoystickDeadZoneFracSquared	(kJoystickDeadZoneFrac * kJoystickDeadZoneFrac)

#define kPointerStickDeadZone			0.18f		// radial dead zone for the stick-driven pointer
#define kPointerStickMaxSpeed			620.0f		// logical px/sec at full deflection
#define kPointerStickMinSpeed			40.0f
#define kTouchGhostFrames				8			// frames a finger may be missing from SDL's list before we drop it

#define gNumLocalPlayers				1

#define MAX_SNAP_TARGETS				24

/**********************/
/*     PROTOTYPES     */
/**********************/

typedef uint8_t KeyState;

typedef struct Gamepad
{
	bool				open;
	bool				fallbackToKeyboard;
	SDL_Gamepad*		sdlGamepad;
	KeyState			needStates[NUM_CONTROL_NEEDS];
} Gamepad;

typedef enum
{
	kPointerSource_Mouse = 0,
	kPointerSource_Touch,
	kPointerSource_Gamepad,			// also keyboard/D-pad menu navigation
} PointerSource;

float				gMouseDeltaX = 0;
float				gMouseDeltaY = 0;
float				gMouseDPIScaleX = 1;
float				gMouseDPIScaleY = 1;
SInt32				gScrollWheelDelta = 0;

Boolean				gUserPrefersGamepad = false;

static Boolean		gGamepadPlayerMappingLocked = false;
Gamepad				gGamepads[MAX_LOCAL_PLAYERS];

static KeyState		gKeyboardStates[SDL_SCANCODE_COUNT];
static KeyState		gMouseButtonStates[NUM_SUPPORTED_MOUSE_BUTTONS];
static KeyState		gNeedStates[NUM_CONTROL_NEEDS];
static KeyState		gPadButtonStates[SDL_GAMEPAD_BUTTON_COUNT];		// first open gamepad, for text entry

Boolean				gMouseMotionNow = false;
char				gTextInput[64];

		/* VIRTUAL POINTER (TOUCH & GAMEPAD) */

static PointerSource	gPointerSource = kPointerSource_Mouse;
static float			gMouseReclaimMotion = 0.0f;		// mouse travel since touch/gamepad last moved the pointer
static OGLPoint2D		gVirtualPointer = {320, 240};		// logical coords
static bool				gVirtualLeftButton = false;
static float			gGamepadEdgePush = 0;
static int				gLastInputDevice = kInputDevice_KeyboardMouse;

static OGLPoint2D		gSnapTargets[MAX_SNAP_TARGETS];
static int				gNumSnapTargets = 0;

		/* TOUCH OVERLAY */

static TouchControllerState	gTouchState;
static TouchLayout			gTouchLayout;
static TouchConfig			gTouchConfig;
static TouchContext			gTouchContext = kTouchContext_Pointer;

		/* APP LIFECYCLE (written from SDL's event-watch thread on Android) */

static SDL_AtomicInt		gAppInBackground;
static SDL_AtomicInt		gBackgroundPauseRequested;
static SDL_AtomicInt		gTouchResetRequested;

static void OnJoystickRemoved(SDL_JoystickID which);
static SDL_Gamepad* TryOpenGamepadFromJoystick(SDL_JoystickID joystickID);
static SDL_Gamepad* TryOpenAnyUnusedGamepad(bool showMessage);
static int GetGamepadSlotFromSDLJoystickID(SDL_JoystickID joystickID);
static void HandleSDLEvent(const SDL_Event* event, int* wheelX, int* wheelY);
static void UpdateGamepadButtonStates(void);

static inline const InputBinding* GetBinding(int need)
{
	return &kDefaultBindings[need];
}

#pragma mark -

/************************* APP LIFECYCLE *********************************/

static bool IsGameplayTouchContext(TouchContext context)
{
	return context != kTouchContext_Pointer;
}

static bool SDLCALL HandleAppLifecycleEvent(void* userdata, SDL_Event* event)
{
	(void) userdata;

	switch (event->type)
	{
		case SDL_EVENT_WILL_ENTER_BACKGROUND:
		case SDL_EVENT_DID_ENTER_BACKGROUND:
			// Stop issuing GL commands right away (iOS kills apps that render in the
			// background), drop any fingers the OS will never lift for us, and pause
			// a level in progress so the player doesn't come back mid-gunfight.
			SDL_SetAtomicInt(&gAppInBackground, 1);
			SDL_SetAtomicInt(&gTouchResetRequested, 1);
			SDL_SetAtomicInt(&gBackgroundPauseRequested, 1);
			break;

		case SDL_EVENT_DID_ENTER_FOREGROUND:
			SDL_SetAtomicInt(&gAppInBackground, 0);
			break;

		default:
			break;
	}

	return true;
}

static void WaitWhileInBackground(void)
{
	if (!SDL_GetAtomicInt(&gAppInBackground))
		return;

	SDL_Log("App in background: pausing render loop");

	while (SDL_GetAtomicInt(&gAppInBackground))
	{
		SDL_Event event;
		int wheelX = 0, wheelY = 0;
		if (SDL_WaitEventTimeout(&event, 200))
		{
			HandleSDLEvent(&event, &wheelX, &wheelY);
		}
	}

	SDL_Log("App back in foreground");

	InvalidateAllInputs();				// don't act on anything held across the suspension
}

#pragma mark -

/************************* INIT INPUT *********************************/

void InitInput(void)
{
	SDL_memset(gGamepads, 0, sizeof(gGamepads));
	gUserPrefersGamepad = false;
	gGamepadPlayerMappingLocked = false;
	gPointerSource = kPointerSource_Mouse;
	gVirtualLeftButton = false;
	gNumSnapTargets = 0;
	gTouchContext = kTouchContext_Pointer;
	TouchControls_Reset(&gTouchState);
	SDL_memset(gPadButtonStates, 0, sizeof(gPadButtonStates));
	SDL_SetAtomicInt(&gAppInBackground, 0);
	SDL_SetAtomicInt(&gBackgroundPauseRequested, 0);
	SDL_SetAtomicInt(&gTouchResetRequested, 0);

	// Remove-then-add is idempotent and survives an SDL_Quit/SDL_Init cycle
	// (Android may reuse the process and re-run main).
	SDL_RemoveEventWatch(HandleAppLifecycleEvent, NULL);
	if (!SDL_AddEventWatch(HandleAppLifecycleEvent, NULL))
		SDL_Log("SDL_AddEventWatch failed: %s", SDL_GetError());

	InvalidateAllInputs();
}

/**************** READ KEYBOARD *************/

void ReadKeyboard(void)
{
	DoSDLMaintenance();
}

/***************** GET MOUSE COORD *****************/

OGLPoint2D GetLogicalMouseCoord(void)
{
	if (gPointerSource != kPointerSource_Mouse)
		return gVirtualPointer;

	float windowX = 0;
	float windowY = 0;
	GetMousePixelCoord(&windowX, &windowY);
	OGLPoint2D windowPt =
	{
		0.5f + windowX,
		0.5f + windowY
	};

	return WindowPointToLogical(windowPt);
}

void GetMousePixelCoord(float *x, float *y)
{
	if (gPointerSource != kPointerSource_Mouse)
	{
		OGLPoint2D px = LogicalPointToWindow(gVirtualPointer);
		*x = px.x;
		*y = px.y;
		return;
	}

	float windowX = 0;
	float windowY = 0;
	SDL_GetMouseState(&windowX, &windowY);

	*x = windowX * gMouseDPIScaleX;
	*y = windowY * gMouseDPIScaleY;
}

Boolean IsPointerFromMouse(void)
{
	return gPointerSource == kPointerSource_Mouse;
}

Boolean IsPointerFocused(void)
{
	if (gPointerSource != kPointerSource_Mouse)
		return true;
	return 0 != (SDL_GetWindowFlags(gSDLWindow) & SDL_WINDOW_MOUSE_FOCUS);
}

float GetPointerEdgePush(void)
{
	return gGamepadEdgePush;
}

int GetLastInputDevice(void)
{
	return gLastInputDevice;
}

/***************** POINTER SNAP TARGETS *****************/
//
// Screens whose buttons are only reachable by pointing (main menu, big board) register the
// logical centers of their hotspots so the D-pad, arrow keys and Siri Remote can hop between them.
//

void SetPointerSnapTargets(const OGLPoint2D* targets, int numTargets)
{
	if (!targets || numTargets < 0)
		numTargets = 0;
	if (numTargets > MAX_SNAP_TARGETS)
		numTargets = MAX_SNAP_TARGETS;

	gNumSnapTargets = numTargets;
	for (int i = 0; i < numTargets; i++)
		gSnapTargets[i] = targets[i];
}

static float LogicalLeftEdge(void)
{
	return -0.5f * (g2DLogicalWidth - 640.0f);
}

static void SetVirtualPointer(OGLPoint2D pt, PointerSource source)
{
	float left = LogicalLeftEdge();
	pt.x = GAME_CLAMP(pt.x, left, left + g2DLogicalWidth - 1.0f);
	pt.y = GAME_CLAMP(pt.y, 0.0f, g2DLogicalHeight - 1.0f);

	OGLPoint2D oldPt = GetLogicalMouseCoord();		// where the game believes the pointer was

	gPointerSource = source;
	gVirtualPointer = pt;
	gMouseReclaimMotion = 0.0f;

	// Report the jump as mouse motion so hover-driven screens (pause menu) notice it.
	float dx = (pt.x - oldPt.x) * (gGameWindowWidth / g2DLogicalWidth);
	float dy = (pt.y - oldPt.y) * (gGameWindowHeight / g2DLogicalHeight);
	if (dx == 0.0f && dy == 0.0f)
		dy = 0.001f;
	gMouseDeltaX += dx;
	gMouseDeltaY += dy;
	gMouseMotionNow = true;
}

static void UpdateSnapNavigation(void)
{
	if (gNumSnapTargets <= 0 || gTouchContext != kTouchContext_Pointer)
		return;

	float dirX = 0, dirY = 0;
	if (GetNewNeedState(kNeed_UIUp))			dirY = -1;
	else if (GetNewNeedState(kNeed_UIDown))		dirY = 1;
	else if (GetNewNeedState(kNeed_UILeft))		dirX = -1;
	else if (GetNewNeedState(kNeed_UIRight))	dirX = 1;
	else
		return;

	OGLPoint2D from = GetLogicalMouseCoord();

	int best = -1;
	float bestScore = 1e30f;
	for (int i = 0; i < gNumSnapTargets; i++)
	{
		float vx = gSnapTargets[i].x - from.x;
		float vy = gSnapTargets[i].y - from.y;
		float along = vx * dirX + vy * dirY;
		float perp = fabsf(vx * dirY - vy * dirX);
		if (along < 4.0f)
			continue;
		float score = along + 2.5f * perp;
		if (score < bestScore)
		{
			bestScore = score;
			best = i;
		}
	}

	if (best < 0 && dirY != 0)			// wrap around vertical lists
	{
		float bestAlong = 0;
		for (int i = 0; i < gNumSnapTargets; i++)
		{
			float along = -(gSnapTargets[i].y - from.y) * dirY;
			if (along > bestAlong)
			{
				bestAlong = along;
				best = i;
			}
		}
	}

	if (best >= 0)
		SetVirtualPointer(gSnapTargets[best], kPointerSource_Gamepad);
}

#pragma mark - Touch

TouchContext SetTouchControlsContext(TouchContext context)
{
	TouchContext prev = gTouchContext;
	gTouchContext = context;
	return prev;
}

TouchContext GetTouchControlsContext(void)
{
	return gTouchContext;
}

Boolean IsTouchOverlayVisible(void)
{
	return gTouchState.visible
		&& TouchControls_ContextHasButtons(gTouchContext)
		&& gTouchConfig.overlayMode != kTouchOverlayMode_Off;
}

const TouchLayout* GetTouchLayout(void)
{
	return &gTouchLayout;
}

const TouchControllerState* GetTouchState(void)
{
	return &gTouchState;
}

const TouchConfig* GetTouchConfig(void)
{
	return &gTouchConfig;
}

Boolean ConsumeTouchTap(void)
{
	return TouchControls_ConsumeFreshTap(&gTouchState);
}

static void RefreshTouchLayout(void)
{
	gTouchConfig.overlayMode	= gGamePrefs.touchOverlayMode;
	gTouchConfig.opacity		= gGamePrefs.touchOpacity;
	gTouchConfig.scale			= gGamePrefs.touchScale;

	TouchSafeInsets insets = {0, 0, 0, 0};
	int windowW = 0, windowH = 0;
	SDL_Rect safe;
	if (SDL_GetWindowSize(gSDLWindow, &windowW, &windowH)
		&& windowW > 0 && windowH > 0
		&& SDL_GetWindowSafeArea(gSDLWindow, &safe))
	{
		insets.left		= (float) safe.x / (float) windowW;
		insets.top		= (float) safe.y / (float) windowH;
		insets.right	= (float) (windowW - (safe.x + safe.w)) / (float) windowW;
		insets.bottom	= (float) (windowH - (safe.y + safe.h)) / (float) windowH;
	}

	TouchLayoutFlags flags =
	{
		.canTurn		= gShootoutMode == SHOOTOUT_MODE_BATTLE,
		.canContinue	= gShootoutCanProceedToNextStopPoint,
	};

	TouchControls_ComputeLayout(g2DLogicalWidth, g2DLogicalHeight, &insets,
								gTouchContext, &flags, &gTouchConfig, &gTouchLayout);
}

static void PruneGhostFingers(void)
{
	TouchLiveFinger live[TOUCH_MAX_FINGERS];
	int numLive = 0;

	int numDevices = 0;
	SDL_TouchID* devices = SDL_GetTouchDevices(&numDevices);
	if (devices)
	{
		for (int d = 0; d < numDevices && numLive < TOUCH_MAX_FINGERS; d++)
		{
			int numFingers = 0;
			SDL_Finger** fingers = SDL_GetTouchFingers(devices[d], &numFingers);
			if (!fingers)
				continue;
			for (int f = 0; f < numFingers && numLive < TOUCH_MAX_FINGERS; f++)
			{
				live[numLive].touchId = devices[d];
				live[numLive].fingerId = fingers[f]->id;
				numLive++;
			}
			SDL_free(fingers);
		}
		SDL_free(devices);
	}

	TouchControls_PruneMissingFingers(&gTouchState, live, numLive, kTouchGhostFrames);
}

static void UpdateTouchControls(void)
{
	if (SDL_GetAtomicInt(&gTouchResetRequested))
	{
		SDL_SetAtomicInt(&gTouchResetRequested, 0);
		TouchControls_ClearFingers(&gTouchState);
	}

	PruneGhostFingers();

	if (gSmokeTestTouch)						// unattended smoke run: draw the overlay without a finger
		gTouchState.visible = true;

	TouchControls_Evaluate(&gTouchState, &gTouchConfig, &gTouchLayout);

	const TouchOutputState* out = &gTouchState.output;

	if (gTouchLayout.pointerEnabled && (out->pointerActive || out->pointerMoved))
	{
		SetVirtualPointer((OGLPoint2D) { out->pointerX, out->pointerY }, kPointerSource_Touch);
		gLastInputDevice = kInputDevice_Touch;
	}

	gVirtualLeftButton = (gPointerSource == kPointerSource_Touch) && out->pointerActive;
}

static bool GetTouchNeed(int need)
{
	const TouchOutputState* out = &gTouchState.output;

	switch (need)
	{
		case kNeed_UIPause:		return out->pause;
		case kNeed_Duck:		return out->duck;
		case kNeed_Continue:	return out->cont;
		case kNeed_Left:		return out->moveLeft;
		case kNeed_Right:		return out->moveRight;
		case kNeed_Jump:		return out->jump;
		case kNeed_UIUp:		return out->arrowUp;
		case kNeed_UIDown:		return out->arrowDown;
		case kNeed_UILeft:		return out->arrowLeft || out->turnLeft;
		case kNeed_UIRight:		return out->arrowRight || out->turnRight;
		default:				return false;
	}
}

#pragma mark - Gamepad pointer

static SDL_Gamepad* GetFirstOpenGamepad(void)
{
	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		if (gGamepads[i].open)
			return gGamepads[i].sdlGamepad;
	}
	return NULL;
}

static void ReadStick(SDL_Gamepad* pad, SDL_GamepadAxis axisX, SDL_GamepadAxis axisY, float* x, float* y)
{
	*x = SDL_GetGamepadAxis(pad, axisX) / 32767.0f;
	*y = SDL_GetGamepadAxis(pad, axisY) / 32767.0f;
}

static void UpdateGamepadPointer(void)
{
	gGamepadEdgePush = 0;

	if (!TouchControls_ContextUsesPointer(gTouchContext))
		return;

	SDL_Gamepad* pad = GetFirstOpenGamepad();
	if (!pad)
		return;

			/* EITHER STICK MOVES THE POINTER */

	float lx, ly, rx, ry;
	ReadStick(pad, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, &lx, &ly);
	ReadStick(pad, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, &rx, &ry);

	float x = lx, y = ly;
	if (rx * rx + ry * ry > lx * lx + ly * ly)
	{
		x = rx;
		y = ry;
	}

	float mag = sqrtf(x * x + y * y);
	if (mag > kPointerStickDeadZone)
	{
		float m = (GAME_MIN(mag, 1.0f) - kPointerStickDeadZone) / (1.0f - kPointerStickDeadZone);
		float speed = kPointerStickMinSpeed + (kPointerStickMaxSpeed - kPointerStickMinSpeed) * m * m;
		float step = speed * GAME_MIN(gFramesPerSecondFrac, 0.1f);

		OGLPoint2D pt = GetLogicalMouseCoord();
		pt.x += x / mag * step;
		pt.y += y / mag * step;
		SetVirtualPointer(pt, kPointerSource_Gamepad);
		gLastInputDevice = kInputDevice_Gamepad;
		TouchControls_HandleOtherDeviceInput(&gTouchState);

				/* PUSHING AGAINST THE SIDE OF THE SCREEN TURNS IN THE SHOOTOUT */

		float left = LogicalLeftEdge();
		float right = left + g2DLogicalWidth - 1.0f;
		if (gVirtualPointer.x <= left + 0.5f && x < -0.5f)
			gGamepadEdgePush = x;
		else if (gVirtualPointer.x >= right - 0.5f && x > 0.5f)
			gGamepadEdgePush = x;
	}

			/* A BUTTON CLICKS WHERE THE POINTER IS */

	if (gPointerSource == kPointerSource_Gamepad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH))
	{
		gVirtualLeftButton = true;
	}
}

static bool IsRawConfirmDown(void)
{
	const InputBinding* kb = GetBinding(kNeed_UIConfirm);

	for (int j = 0; j < MAX_BINDINGS_PER_NEED; j++)
	{
		int16_t scancode = kb->key[j];
		if (scancode && scancode < SDL_SCANCODE_COUNT && (gKeyboardStates[scancode] & KEYSTATE_ACTIVE_BIT))
			return true;
	}

	SDL_Gamepad* pad = GetFirstOpenGamepad();
	if (pad)
	{
		for (int j = 0; j < MAX_BINDINGS_PER_NEED; j++)
		{
			const PadBinding* pb = &kb->pad[j];
			if (pb->type == kInputTypeButton && SDL_GetGamepadButton(pad, pb->id))
				return true;
		}
	}

	return false;
}

static void UpdateVirtualClick(void)
{
	// On screens you shoot your way through (main menu, big board), Enter/Space/A
	// fire at the pointer wherever the D-pad or arrow keys parked it.
	if (gNumSnapTargets > 0 && gTouchContext == kTouchContext_Pointer && IsRawConfirmDown())
		gVirtualLeftButton = true;
}

#pragma mark -

/**********************/

static inline void UpdateKeyState(KeyState* state, bool downNow)
{
	switch (*state)	// look at prev state
	{
		case KEYSTATE_HELD:
		case KEYSTATE_PRESSED:
			*state = downNow ? KEYSTATE_HELD : KEYSTATE_UP;
			break;

		case KEYSTATE_OFF:
		case KEYSTATE_UP:
		default:
			*state = downNow ? KEYSTATE_PRESSED : KEYSTATE_OFF;
			break;

		case KEYSTATE_IGNOREHELD:
			*state = downNow ? KEYSTATE_IGNOREHELD : KEYSTATE_OFF;
			break;
	}
}

static void UpdateGamepadButtonStates(void)
{
	SDL_Gamepad* pad = GetFirstOpenGamepad();
	for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
		UpdateKeyState(&gPadButtonStates[i], pad && SDL_GetGamepadButton(pad, (SDL_GamepadButton) i));
}

void InvalidateNeedState(int need)
{
	gNeedStates[need] = KEYSTATE_IGNOREHELD;
}

void InvalidateAllInputs(void)
{
	_Static_assert(1 == sizeof(KeyState), "sizeof(KeyState) has changed -- Rewrite this function without memset()!");

	SDL_memset(gNeedStates, KEYSTATE_IGNOREHELD, NUM_CONTROL_NEEDS);
	SDL_memset(gKeyboardStates, KEYSTATE_IGNOREHELD, SDL_SCANCODE_COUNT);
	SDL_memset(gMouseButtonStates, KEYSTATE_IGNOREHELD, NUM_SUPPORTED_MOUSE_BUTTONS);

	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		SDL_memset(gGamepads[i].needStates, KEYSTATE_IGNOREHELD, NUM_CONTROL_NEEDS);
	}

	SDL_memset(gPadButtonStates, KEYSTATE_IGNOREHELD, SDL_GAMEPAD_BUTTON_COUNT);

	TouchControls_ClearFingers(&gTouchState);
	gVirtualLeftButton = false;
}

static void UpdateRawKeyboardStates(void)
{
	int numkeys = 0;
	const bool* keystate = SDL_GetKeyboardState(&numkeys);

	int minNumKeys = GAME_MIN(numkeys, SDL_SCANCODE_COUNT);

	for (int i = 0; i < minNumKeys; i++)
		UpdateKeyState(&gKeyboardStates[i], keystate[i]);

	// fill out the rest
	for (int i = minNumKeys; i < SDL_SCANCODE_COUNT; i++)
		UpdateKeyState(&gKeyboardStates[i], false);
}

static void ParseAltEnter(void)
{
	if (GetNewKeyState(SDL_SCANCODE_RETURN)
		&& (GetKeyState(SDL_SCANCODE_LALT) || GetKeyState(SDL_SCANCODE_RALT)))
	{
		gGamePrefs.fullscreen = !gGamePrefs.fullscreen;
		SetFullscreenMode(false);

		InvalidateAllInputs();
	}

}

static void UpdateMouseButtonStates(int mouseWheelDelta)
{
	uint32_t mouseButtons = SDL_GetMouseState(NULL, NULL);

	for (int i = 1; i < NUM_SUPPORTED_MOUSE_BUTTONS_PURESDL; i++)	// SDL buttons start at 1!
	{
		bool buttonBit = 0 != (mouseButtons & SDL_BUTTON_MASK(i));

		if (i == SDL_BUTTON_LEFT)
			buttonBit |= gVirtualLeftButton;					// touch pointer / gamepad A

		UpdateKeyState(&gMouseButtonStates[i], buttonBit);
	}

	// Fake buttons for mouse wheel up/down
	UpdateKeyState(&gMouseButtonStates[SDL_BUTTON_WHEELUP], mouseWheelDelta < 0);
	UpdateKeyState(&gMouseButtonStates[SDL_BUTTON_WHEELDOWN], mouseWheelDelta > 0);
}

static void UpdateInputNeeds(void)
{
	bool backgroundPause = false;
	if (SDL_GetAtomicInt(&gBackgroundPauseRequested) && !SDL_GetAtomicInt(&gAppInBackground))
	{
		SDL_SetAtomicInt(&gBackgroundPauseRequested, 0);
		backgroundPause = IsGameplayTouchContext(gTouchContext);
	}

	for (int i = 0; i < NUM_CONTROL_NEEDS; i++)
	{
		const InputBinding* kb = GetBinding(i);

		bool downNow = false;

		for (int j = 0; j < MAX_BINDINGS_PER_NEED; j++)
		{
			int16_t scancode = kb->key[j];
			if (scancode && scancode < SDL_SCANCODE_COUNT)
			{
				downNow |= gKeyboardStates[scancode] & KEYSTATE_ACTIVE_BIT;
			}
		}

		downNow |= gMouseButtonStates[kb->mouseButton] & KEYSTATE_ACTIVE_BIT;

		downNow |= GetTouchNeed(i);

		if (i == kNeed_UIPause && backgroundPause)
		{
			gNeedStates[i] = KEYSTATE_PRESSED;					// auto-pause after returning to the app
			continue;
		}

		UpdateKeyState(&gNeedStates[i], downNow);
	}
}

static bool IsPointerStickAxis(int axis)
{
	return axis == SDL_GAMEPAD_AXIS_LEFTX || axis == SDL_GAMEPAD_AXIS_LEFTY
		|| axis == SDL_GAMEPAD_AXIS_RIGHTX || axis == SDL_GAMEPAD_AXIS_RIGHTY;
}

static void UpdateGamepadSpecificInputNeeds(int gamepadNum)
{
	if (!gGamepads[gamepadNum].open)
	{
		return;
	}

	SDL_Gamepad* sdlGamepad = gGamepads[gamepadNum].sdlGamepad;

	// While the sticks steer the pointer, they must not also turn the gunslinger or
	// navigate menus behind the player's back.
	bool sticksDrivePointer = TouchControls_ContextUsesPointer(gTouchContext);

	for (int needNum = 0; needNum < NUM_CONTROL_NEEDS; needNum++)
	{
		const InputBinding* kb = GetBinding(needNum);

		int16_t deadZone = needNum >= NUM_REMAPPABLE_NEEDS
						   ? kJoystickDeadZone_UI
						   : kJoystickDeadZone;

		bool downNow = false;

		for (int buttonNum = 0; buttonNum < MAX_BINDINGS_PER_NEED; buttonNum++)
		{
			const PadBinding* pb = &kb->pad[buttonNum];

			switch (pb->type)
			{
				case kInputTypeButton:
					downNow |= 0 != SDL_GetGamepadButton(sdlGamepad, pb->id);
					break;

				case kInputTypeAxisPlus:
					if (sticksDrivePointer && IsPointerStickAxis(pb->id))
						break;
					downNow |= SDL_GetGamepadAxis(sdlGamepad, pb->id) > deadZone;
					break;

				case kInputTypeAxisMinus:
					if (sticksDrivePointer && IsPointerStickAxis(pb->id))
						break;
					downNow |= SDL_GetGamepadAxis(sdlGamepad, pb->id) < -deadZone;
					break;

				default:
					break;
			}
		}

		UpdateKeyState(&gGamepads[gamepadNum].needStates[needNum], downNow);
	}
}

#pragma mark -

/**********************/
/* PUBLIC FUNCTIONS   */
/**********************/

static void NoteNonTouchInput(int device)
{
	gLastInputDevice = device;
	TouchControls_HandleOtherDeviceInput(&gTouchState);
}

static void HandleSDLEvent(const SDL_Event* event, int* wheelX, int* wheelY)
{
	switch (event->type)
	{
		case SDL_EVENT_QUIT:
			CleanQuit();			// throws Pomme::QuitRequest
			return;

		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			CleanQuit();	// throws Pomme::QuitRequest
			return;

		case SDL_EVENT_WINDOW_RESIZED:
			// QD3D_OnWindowResized(event.window.data1, event.window.data2);
			break;

		case SDL_EVENT_TEXT_INPUT:
			SDL_snprintf(gTextInput, sizeof(gTextInput), "%s", event->text.text);
			break;

		case SDL_EVENT_MOUSE_MOTION:
			if (event->motion.which == SDL_TOUCH_MOUSEID || event->motion.which == SDL_PEN_MOUSEID)
				break;											// synthesized; fingers are handled below
			gMouseMotionNow = true;
			gMouseDeltaX += event->motion.xrel * gMouseDPIScaleX;
			gMouseDeltaY += event->motion.yrel * gMouseDPIScaleY;
			if (gPointerSource != kPointerSource_Mouse)
			{
				// Add up the travel so a slow mouse (one-pixel events) also takes the pointer back
				gMouseReclaimMotion += fabsf(event->motion.xrel) + fabsf(event->motion.yrel);
				if (gMouseReclaimMotion >= 2.0f)
				{
					gPointerSource = kPointerSource_Mouse;		// real mouse takes the pointer back
					gVirtualLeftButton = false;
					gMouseReclaimMotion = 0.0f;
				}
			}
			if (gPointerSource == kPointerSource_Mouse)
				gLastInputDevice = kInputDevice_KeyboardMouse;
			TouchControls_HandleMouseMotion(&gTouchState, event->motion.xrel, event->motion.yrel);
			break;

		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			if (event->button.which == SDL_TOUCH_MOUSEID || event->button.which == SDL_PEN_MOUSEID)
				break;
			gPointerSource = kPointerSource_Mouse;
			gVirtualLeftButton = false;
			NoteNonTouchInput(kInputDevice_KeyboardMouse);
			break;

		case SDL_EVENT_MOUSE_WHEEL:
			if (event->wheel.which == SDL_TOUCH_MOUSEID)
				break;
			*wheelX += event->wheel.x;
			*wheelY += event->wheel.y;
			NoteNonTouchInput(kInputDevice_KeyboardMouse);
			break;

		case SDL_EVENT_FINGER_DOWN:
		{
			SDL_TouchID touchID = event->tfinger.touchID;
			if (TouchControls_HandleFingerDown(&gTouchState, &gTouchConfig, &gTouchLayout,
												touchID, SDL_GetTouchDeviceType(touchID), SDL_GetTouchDeviceName(touchID),
												event->tfinger.fingerID, event->tfinger.x, event->tfinger.y))
			{
				gLastInputDevice = kInputDevice_Touch;
				gUserPrefersGamepad = false;
			}
			break;
		}

		case SDL_EVENT_FINGER_MOTION:
		{
			SDL_TouchID touchID = event->tfinger.touchID;
			TouchControls_HandleFingerMotion(&gTouchState, &gTouchLayout,
											 touchID, SDL_GetTouchDeviceType(touchID), SDL_GetTouchDeviceName(touchID),
											 event->tfinger.fingerID, event->tfinger.x, event->tfinger.y);
			break;
		}

		case SDL_EVENT_FINGER_UP:
		case SDL_EVENT_FINGER_CANCELED:
			TouchControls_HandleFingerUp(&gTouchState, event->tfinger.touchID, event->tfinger.fingerID);
			break;

		case SDL_EVENT_GAMEPAD_ADDED:
			TryOpenGamepadFromJoystick(event->gdevice.which);
			break;

		case SDL_EVENT_GAMEPAD_REMOVED:
			OnJoystickRemoved(event->gdevice.which);
			break;

		case SDL_EVENT_GAMEPAD_REMAPPED:
			SDL_Log("Gamepad device remapped! %d", event->gdevice.which);
			break;

		case SDL_EVENT_KEY_DOWN:
			gUserPrefersGamepad = false;
			if (event->key.scancode != SDL_SCANCODE_AC_BACK			// Android back gesture isn't a keyboard
				&& !SDL_TextInputActive(gSDLWindow))					// soft keyboard typing
			{
				NoteNonTouchInput(kInputDevice_KeyboardMouse);
			}
			break;

		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
			gUserPrefersGamepad = true;
			NoteNonTouchInput(kInputDevice_Gamepad);
			break;

		case SDL_EVENT_GAMEPAD_BUTTON_UP:
			gUserPrefersGamepad = true;
			break;

		case SDL_EVENT_GAMEPAD_AXIS_MOTION:
			if (SDL_abs(event->gaxis.value) > kJoystickDeadZone_UI)
			{
				gUserPrefersGamepad = true;
				NoteNonTouchInput(kInputDevice_Gamepad);
			}
			break;
	}
}

void DoSDLMaintenance(void)
{
	gTextInput[0] = '\0';
	gMouseMotionNow = false;
	gMouseDeltaX = 0;
	gMouseDeltaY = 0;

	int mouseWheelDeltaX = 0;
	int mouseWheelDeltaY = 0;

	// Update mouse DPI scale
	{
		int windowW = 1;
		int windowH = 1;
		SDL_GetWindowSize(gSDLWindow, &windowW, &windowH);  // NOT in pixels
		if (windowW < 1) windowW = 1;
		if (windowH < 1) windowH = 1;
		gMouseDPIScaleX = (float) gGameWindowWidth / (float) windowW;		// gGameWindowWidth is in actual pixels
		gMouseDPIScaleY = (float) gGameWindowHeight / (float) windowH;		// gGameWindowHeight is in actual pixels
	}

	// Fingers are hit-tested against the layout of the screen they were placed on
	RefreshTouchLayout();
	TouchControls_SyncContext(&gTouchState, &gTouchConfig, &gTouchLayout);	// before this frame's fingers arrive

			/**********************/
			/* DO SDL MAINTENANCE */
			/**********************/

	SDL_PumpEvents();
	SDL_Event event;
	while (SDL_PollEvent(&event))
	{
		HandleSDLEvent(&event, &mouseWheelDeltaX, &mouseWheelDeltaY);
	}

	// Don't touch GL while the OS has us in the background
	WaitWhileInBackground();


	// Refresh the state of each individual keyboard key
	UpdateRawKeyboardStates();

	// On ALT+ENTER, toggle fullscreen, and ignore ENTER until keyup
	ParseAltEnter();

	// Touch overlay & touch/gamepad-driven pointer
	UpdateTouchControls();
	UpdateGamepadPointer();
	UpdateVirtualClick();
	UpdateGamepadButtonStates();

	// Refresh the state of each mouse button
	UpdateMouseButtonStates(mouseWheelDeltaY);
	gScrollWheelDelta = mouseWheelDeltaX - mouseWheelDeltaY;	// for edge scrolling in-game

	// Refresh the state of each input need
	UpdateInputNeeds();

	//-------------------------------------------------------------------------
	// Multiplayer gamepad input
	//-------------------------------------------------------------------------

	for (int gamepadNum = 0; gamepadNum < MAX_LOCAL_PLAYERS; gamepadNum++)
	{
		UpdateGamepadSpecificInputNeeds(gamepadNum);
	}

	// D-pad/arrow keys hop between hotspots on point-and-shoot screens
	UpdateSnapNavigation();
}

#pragma mark -

Boolean GetKeyState(uint16_t sdlScancode)
{
	if (sdlScancode >= SDL_SCANCODE_COUNT)
		return false;
	return 0 != (gKeyboardStates[sdlScancode] & KEYSTATE_ACTIVE_BIT);
}

Boolean GetNewKeyState(uint16_t sdlScancode)
{
	if (sdlScancode >= SDL_SCANCODE_COUNT)
		return false;
	return gKeyboardStates[sdlScancode] == KEYSTATE_PRESSED;
}

#pragma mark -

Boolean GetClickState(int mouseButton)
{
	if (mouseButton >= NUM_SUPPORTED_MOUSE_BUTTONS)
		return false;
	return 0 != (gMouseButtonStates[mouseButton] & KEYSTATE_ACTIVE_BIT);
}

Boolean GetNewClickState(int mouseButton)
{
	if (mouseButton >= NUM_SUPPORTED_MOUSE_BUTTONS)
		return false;
	return gMouseButtonStates[mouseButton] == KEYSTATE_PRESSED;
}

#pragma mark -

Boolean GetNeedStateP(int needID, int playerID)
{
	const Gamepad* gamepad = &gGamepads[playerID];

	GAME_ASSERT(playerID >= 0);
	GAME_ASSERT(playerID < MAX_LOCAL_PLAYERS);
	GAME_ASSERT(needID >= 0);
	GAME_ASSERT(needID < NUM_CONTROL_NEEDS);

	if (gamepad->open && (gamepad->needStates[needID] & KEYSTATE_ACTIVE_BIT))
	{
		return true;
	}

	// Fallback to KB/M
	if (gNumLocalPlayers <= 1 || gamepad->fallbackToKeyboard)
	{
		return gNeedStates[needID] & KEYSTATE_ACTIVE_BIT;
	}

	return false;
}

Boolean GetNeedState(int needID)
{
	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		if (gGamepads[i].open
			&& (gGamepads[i].needStates[needID] & KEYSTATE_ACTIVE_BIT))
		{
			return true;
		}
	}

	// Fallback to KB/M
	return gNeedStates[needID] & KEYSTATE_ACTIVE_BIT;
}

Boolean GetNewNeedStateP(int needID, int playerID)
{
	const Gamepad* gamepad = &gGamepads[playerID];

	GAME_ASSERT(playerID >= 0);
	GAME_ASSERT(playerID < MAX_LOCAL_PLAYERS);
	GAME_ASSERT(needID >= 0);
	GAME_ASSERT(needID < NUM_CONTROL_NEEDS);

	if (gamepad->open && gamepad->needStates[needID] == KEYSTATE_PRESSED)
	{
		return true;
	}

	// Fallback to KB/M
    if (gNumLocalPlayers <= 1 || gamepad->fallbackToKeyboard)
	{
		return gNeedStates[needID] == KEYSTATE_PRESSED;
	}

	return false;
}

Boolean GetNewNeedState(int needID)
{
	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		if (gGamepads[i].open
			&& (gGamepads[i].needStates[needID] == KEYSTATE_PRESSED))
		{
			return true;
		}
	}

	// Fallback to KB/M
	return gNeedStates[needID] == KEYSTATE_PRESSED;
}

Boolean GetNewGamepadButtonState(int button)
{
	if (button < 0 || button >= SDL_GAMEPAD_BUTTON_COUNT)
		return false;
	return gPadButtonStates[button] == KEYSTATE_PRESSED;
}

Boolean UserWantsOut(void)
{
	return GetNewNeedState(kNeed_UIConfirm)
		|| GetNewNeedState(kNeed_UIBack)
		|| GetNewNeedState(kNeed_UIPause)
//		|| GetNewClickState(SDL_BUTTON_LEFT)
		;
}

Boolean IsCheatKeyComboDown(void)
{
	return (GetKeyState(SDL_SCANCODE_LGUI) || GetKeyState(SDL_SCANCODE_RGUI))
		&& (GetKeyState(SDL_SCANCODE_F10));
}

#pragma mark -

float GetGamepadAnalogSteeringAxis(SDL_Gamepad* sdlController, SDL_GamepadAxis axis)
{
			/****************************/
			/* SET PLAYER AXIS CONTROLS */
			/****************************/

	float steer = 0; 											// assume no control input

			/* FIRST CHECK ANALOG AXES */

	if (sdlController)
	{
		Sint16 dxRaw = SDL_GetGamepadAxis(sdlController, axis);

		steer = dxRaw / 32767.0f;
		float steerMag = fabsf(steer);

		if (steerMag < kJoystickDeadZoneFrac)
		{
			steer = 0;
		}
		else if (steer < -1.0f)
		{
			steer = -1.0f;
		}
		else if (steer > 1.0f)
		{
			steer = 1.0f;
		}
		else
		{
			// Avoid magnitude bump when thumbstick is pushed past dead zone:
			// Bring magnitude from [kJoystickDeadZoneFrac, 1.0] to [0.0, 1.0].
			float steerSign = steer < 0 ? -1.0f : 1.0f;
			steer = steerSign * (steerMag - kJoystickDeadZoneFrac) / (1.0f - kJoystickDeadZoneFrac);
		}
	}

	return steer;
}


OGLVector2D GetAnalogSteering(int playerID)
{
	OGLVector2D steer = {0, 0};								// assume no control input

	SDL_Gamepad* sdlGamepad = SDL_GetGamepadFromPlayerIndex(playerID);

			/****************************/
			/* SET PLAYER AXIS CONTROLS */
			/****************************/

			/* FIRST CHECK ANALOG AXES */

	if (sdlGamepad)
	{
		steer.x = GetGamepadAnalogSteeringAxis(sdlGamepad, SDL_GAMEPAD_AXIS_LEFTX);
		steer.y = GetGamepadAnalogSteeringAxis(sdlGamepad, SDL_GAMEPAD_AXIS_LEFTY);
	}

			/* NEXT CHECK THE DIGITAL KEYS */

	if (GetNeedStateP(kNeed_UILeft, playerID))					// is Left Key pressed?
	{
		steer.x = -1.0f;
	}
	else if (GetNeedStateP(kNeed_UIRight, playerID))			// is Right Key pressed?
	{
		steer.x = 1.0f;
	}

	if (GetNeedStateP(kNeed_UIUp, playerID))					// is Up Key pressed?
	{
		steer.y = -1.0f;
	}
	else if (GetNeedStateP(kNeed_UIDown, playerID))				// is Down Key pressed?
	{
		steer.y = 1.0f;
	}

	return steer;
}

#pragma mark -

/****************************** SDL JOYSTICK FUNCTIONS ********************************/

int GetNumControllers(void)
{
	int count = 0;

#if 0
	for (int i = 0; i < SDL_NumJoysticks(); ++i)
	{
		if (SDL_IsGameController(i))
		{
			count++;
		}
	}
#else
	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		if (gGamepads[i].open)
		{
			count++;
		}
	}
#endif

	return count;
}

static SDL_Gamepad* GetGamepad(int n)
{
	if (gGamepads[n].open)
	{
		return gGamepads[n].sdlGamepad;
	}
	else
	{
		return NULL;
	}
}

static int FindFreeGamepadSlot()
{
	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		if (!gGamepads[i].open)
		{
			return i;
		}
	}

	return -1;
}

static int GetGamepadSlotFromJoystick(SDL_JoystickID joystickID)
{
	for (int slot = 0; slot < MAX_LOCAL_PLAYERS; slot++)
	{
		if (gGamepads[slot].open &&
			SDL_GetGamepadID(gGamepads[slot].sdlGamepad) == joystickID)
		{
			return slot;
		}
	}

	return -1;
}

static SDL_Gamepad* TryOpenGamepadFromJoystick(SDL_JoystickID joystickID)
{
	int gamepadSlot = -1;

	// First, check that it's not in use already
	gamepadSlot = GetGamepadSlotFromJoystick(joystickID);
	if (gamepadSlot >= 0)	// in use
	{
		return gGamepads[gamepadSlot].sdlGamepad;
	}
	
	// If we can't get an SDL_Gamepad from that joystick, don't bother
	if (!SDL_IsGamepad(joystickID))
	{
		return NULL;
	}

	// Reserve a controller slot
	gamepadSlot = FindFreeGamepadSlot();
	if (gamepadSlot < 0)
	{
		SDL_Log("All gamepad slots used up.");
		// TODO: when a controller is unplugged, if all controller slots are used up, re-scan connected joysticks and try to open any unopened joysticks.
		return NULL;
	}

	// Use this one
	SDL_Gamepad* sdlGamepad = SDL_OpenGamepad(joystickID);

	// Assign player ID
	SDL_SetGamepadPlayerIndex(sdlGamepad, gamepadSlot);

	gGamepads[gamepadSlot] = (Gamepad)
	{
		.open = true,
		.sdlGamepad = sdlGamepad,
	};

	SDL_Log("Opened joystick %d as gamepad: %s",
			joystickID,
			SDL_GetGamepadName(gGamepads[gamepadSlot].sdlGamepad));

	return gGamepads[gamepadSlot].sdlGamepad;
}

static SDL_Gamepad* TryOpenAnyUnusedGamepad(bool showMessage)
{
	int numJoysticks = 0;
	int numJoysticksAlreadyInUse = 0;

	SDL_JoystickID* joysticks = SDL_GetJoysticks(&numJoysticks);
	SDL_Gamepad* newGamepad = NULL;

	for (int i = 0; i < numJoysticks; ++i)
	{
		SDL_JoystickID joystickID = joysticks[i];
		
		// Usable as an SDL_Gamepad?
		if (!SDL_IsGamepad(joystickID))
		{
			continue;
		}

		// Already in use?
		if (GetGamepadSlotFromJoystick(joystickID) >= 0)
		{
			numJoysticksAlreadyInUse++;
			continue;
		}

		// Use this one
		newGamepad = TryOpenGamepadFromJoystick(joystickID);
		if (newGamepad)
		{
			break;
		}
	}

	if (newGamepad)
	{
		// OK
	}
	else if (numJoysticksAlreadyInUse == numJoysticks)
	{
		// No-op; All joysticks already in use (or there might be zero joysticks)
	}
	else
	{
		SDL_Log("%d joysticks found, but none is suitable as an SDL_Gamepad.", numJoysticks);
		if (showMessage)
		{
			char messageBuf[1024];
			SDL_snprintf(messageBuf, sizeof(messageBuf),
					"The game does not support your controller yet (\"%s\").\n\n"
					"You can play with the keyboard and mouse instead. Sorry!",
					 SDL_GetJoystickNameForID(joysticks[0]));
			SDL_ShowSimpleMessageBox(
					SDL_MESSAGEBOX_WARNING,
					"Controller not supported",
					messageBuf,
					gSDLWindow);
		}
	}
	
	SDL_free(joysticks);

	return newGamepad;
}

void Rumble(float strength, uint32_t ms)
{
#if 0	// TODO: Rumble for specific player
	if (NULL == gSDLController || !gGamePrefs.gamepadRumble)
		return;

	SDL_GameControllerRumble(gSDLController, (Uint16)(strength * 65535), (Uint16)(strength * 65535), ms);
#else
	(void) strength;
	(void) ms;
#endif
}

static int GetGamepadSlotFromSDLJoystickID(SDL_JoystickID joystickID)
{
	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		if (gGamepads[i].open && SDL_GetGamepadID(gGamepads[i].sdlGamepad) == joystickID)
		{
			return i;
		}
	}

	return -1;
}

static void CloseGamepad(int gamepadSlot)
{
	GAME_ASSERT(gGamepads[gamepadSlot].open);
	GAME_ASSERT(gGamepads[gamepadSlot].sdlGamepad);

	SDL_CloseGamepad(gGamepads[gamepadSlot].sdlGamepad);
	gGamepads[gamepadSlot].open = false;
	gGamepads[gamepadSlot].sdlGamepad = NULL;
}

static void MoveGamepad(int oldSlot, int newSlot)
{
	if (oldSlot == newSlot)
		return;

	SDL_Log("Remapping player gamepad %d ---> %d\n", oldSlot, newSlot);

	gGamepads[newSlot] = gGamepads[oldSlot];
	
	// TODO: Does this actually work??
	if (gGamepads[newSlot].open)
	{
		SDL_SetGamepadPlayerIndex(gGamepads[newSlot].sdlGamepad, newSlot);
	}

	// Clear duplicate slot so we don't read it by mistake in the future
	gGamepads[oldSlot].open = false;
	gGamepads[oldSlot].sdlGamepad = NULL;
}

static void CompactGamepadSlots(void)
{
	int writeIndex = 0;

	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		GAME_ASSERT(writeIndex <= i);

		if (gGamepads[i].open)
		{
			MoveGamepad(i, writeIndex);
			writeIndex++;
		}
	}
}

static void TryFillUpVacantGamepadSlots(void)
{
	while (TryOpenAnyUnusedGamepad(false) != NULL)
	{
		// Successful; there might be more joysticks available, keep going
	}
}

static void OnJoystickRemoved(SDL_JoystickID joystickID)
{
	int gamepadSlot = GetGamepadSlotFromSDLJoystickID(joystickID);

	if (gamepadSlot >= 0)		// we're using this joystick
	{
		SDL_Log("Joystick %d was removed, was used by gamepad slot #%d", joystickID, gamepadSlot);

		// Nuke reference to this controller+joystick
		CloseGamepad(gamepadSlot);
	}

	if (!gGamepadPlayerMappingLocked)
	{
		CompactGamepadSlots();
	}

	// Fill up any controller slots that are vacant
	TryFillUpVacantGamepadSlots();
}

void LockPlayerGamepadMapping(void)
{
	int keyboardPlayer = gNumLocalPlayers-1;

	for (int i = 0; i < MAX_LOCAL_PLAYERS; i++)
	{
		gGamepads[i].fallbackToKeyboard = (i == keyboardPlayer);
	}

	gGamepadPlayerMappingLocked = true;
}

void UnlockPlayerGamepadMapping(void)
{
	gGamepadPlayerMappingLocked = false;
	CompactGamepadSlots();
	TryFillUpVacantGamepadSlots();
}

#if 0
const char* GetPlayerName(int whichPlayer)
{
	static char playerName[64];

	SDL_snprintf(playerName, sizeof(playerName),
			"%s %d", Localize(STR_PLAYER), whichPlayer+1);

	return playerName;
}

const char* GetPlayerNameWithInputDeviceHint(int whichPlayer)
{
	static char playerName[128];

	playerName[0] = '\0';

	snprintfcat(playerName, sizeof(playerName),
			"%s %d", Localize(STR_PLAYER), whichPlayer+1);

	if (gGameMode == GAME_MODE_CAPTUREFLAG)
	{
		snprintfcat(playerName, sizeof(playerName),
			", %s", Localize(gPlayerInfo[whichPlayer].team == 0 ? STR_RED_TEAM : STR_GREEN_TEAM));
	}

	bool enoughControllers = GetNumControllers() >= gNumLocalPlayers;

	if (!enoughControllers)
	{
		bool hasGamepad = gControllers[whichPlayer].open;
		snprintfcat(playerName, sizeof(playerName),
					"\n[%s]", Localize(hasGamepad? STR_GAMEPAD: STR_KEYBOARD));
	}

	return playerName;
}
#endif

#pragma mark -

#if 0
void ResetDefaultKeyboardBindings(void)
{
	for (int i = 0; i < NUM_CONTROL_NEEDS; i++)
	{
		SDL_memcpy(gGamePrefs.bindings[i].key, kDefaultInputBindings[i].key, sizeof(gGamePrefs.bindings[i].key));
	}
}

void ResetDefaultGamepadBindings(void)
{
	for (int i = 0; i < NUM_CONTROL_NEEDS; i++)
	{
		SDL_memcpy(gGamePrefs.bindings[i].pad, kDefaultInputBindings[i].pad, sizeof(gGamePrefs.bindings[i].pad));
	}
}

void ResetDefaultMouseBindings(void)
{
	for (int i = 0; i < NUM_CONTROL_NEEDS; i++)
	{
		gGamePrefs.bindings[i].mouseButton = kDefaultInputBindings[i].mouseButton;
	}
}
#endif

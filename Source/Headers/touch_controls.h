//
// touch_controls.h
// Context-aware frontier touch overlay: layout, direct-touch device filtering,
// and the finger state machine. Kept GL/window-free so unit tests exercise every path.
//
// Coordinates are Billy Frontier's logical 2D space: Y runs 0..480 top to bottom, and
// X runs 0..640 across the centered 4:3 area, extending past both ends on wider screens
// (the same space as GetLogicalMouseCoord and the infobar).
//

#pragma once

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TOUCH_MAX_FINGERS			10
#define TOUCH_MAX_LAYOUT_BUTTONS	8
#define TOUCH_LOGICAL_HEIGHT		480.0f
#define TOUCH_LOGICAL_BASE_WIDTH	640.0f

typedef enum
{
	kTouchOverlayMode_Auto = 0,		// Buttons appear on the first direct touchscreen press, hide on other devices
	kTouchOverlayMode_Off = 1,		// No on-screen buttons; taps still aim, shoot and pick menu items
	NUM_TOUCH_OVERLAY_MODES
} TouchOverlayMode;

typedef enum
{
	kTouchOpacity_Low = 0,
	kTouchOpacity_Medium = 1,
	kTouchOpacity_High = 2,
	NUM_TOUCH_OPACITY_LEVELS
} TouchOpacityLevel;

typedef enum
{
	kTouchScale_Small = 0,
	kTouchScale_Medium = 1,
	kTouchScale_Large = 2,
	NUM_TOUCH_SCALE_LEVELS
} TouchScaleLevel;

typedef enum
{
	kTouchContext_Pointer = 0,		// Menus, big board, pause, scores: every finger is the pointer (tap = click)
	kTouchContext_Shootout,			// Tap to aim+shoot; Duck, Turn, Walk On and Pause buttons
	kTouchContext_TargetPractice,	// Touch to aim+shoot, hold for rapid fire, drag to track; Pause button
	kTouchContext_Stampede,			// Left/Right and Jump buttons, Pause button; no pointer
	kTouchContext_Duel,				// Up/Right/Down/Left arrow keys for the face-off sequence; Pause button
	NUM_TOUCH_CONTEXTS
} TouchContext;

typedef enum
{
	kTouchControl_None = 0,
	kTouchControl_Pause,
	kTouchControl_Duck,
	kTouchControl_TurnLeft,
	kTouchControl_TurnRight,
	kTouchControl_Continue,
	kTouchControl_MoveLeft,
	kTouchControl_MoveRight,
	kTouchControl_Jump,
	kTouchControl_ArrowUp,
	kTouchControl_ArrowRight,
	kTouchControl_ArrowDown,
	kTouchControl_ArrowLeft,
	NUM_TOUCH_CONTROLS
} TouchControlId;

typedef struct
{
	uint8_t		overlayMode;		// TouchOverlayMode
	uint8_t		opacity;			// TouchOpacityLevel
	uint8_t		scale;				// TouchScaleLevel
} TouchConfig;

// Per-frame game state that changes which buttons exist in a context.
typedef struct
{
	bool		canTurn;			// Shootout: battle mode (turning allowed)
	bool		canContinue;		// Shootout: stop point cleared, player may walk on
} TouchLayoutFlags;

// Safe-area insets as normalized fractions [0, 0.40] of the full window dimensions.
typedef struct
{
	float		left;
	float		right;
	float		top;
	float		bottom;
} TouchSafeInsets;

typedef struct
{
	TouchControlId	control;
	int				spriteId;		// TOUCH_SObjType_*
	float			cx;
	float			cy;
	float			diameter;
	float			hitRadius;
} TouchButtonSpec;

typedef struct
{
	TouchContext	context;
	bool			pointerEnabled;	// fingers that miss every button drive the game's pointer
	float			logicalWidth;
	float			logicalHeight;
	float			left;			// logical X of the window's left edge
	float			safeLeft;
	float			safeRight;
	float			safeTop;
	float			safeBottom;
	int				numButtons;
	TouchButtonSpec	buttons[TOUCH_MAX_LAYOUT_BUTTONS];
} TouchLayout;

typedef struct
{
	SDL_TouchID		touchId;
	SDL_FingerID	fingerId;
} TouchLiveFinger;

typedef enum
{
	kTouchFingerRole_Free = 0,
	kTouchFingerRole_Button,		// started on (or slid onto) an overlay button
	kTouchFingerRole_Pointer,		// drives the game pointer
	kTouchFingerRole_ShowOnly,		// revealed a hidden overlay; inert until lifted
	kTouchFingerRole_Ignored,		// e.g. second finger in a pointer context
} TouchFingerRole;

typedef struct
{
	SDL_TouchID		touchId;
	SDL_FingerID	id;
	float			normX;
	float			normY;
	bool			active;
	uint8_t			role;			// TouchFingerRole
	int				ghostFrames;
} TouchFingerSlot;

typedef struct
{
	bool		pause;
	bool		duck;
	bool		turnLeft;
	bool		turnRight;
	bool		cont;
	bool		moveLeft;
	bool		moveRight;
	bool		jump;
	bool		arrowUp;
	bool		arrowRight;
	bool		arrowDown;
	bool		arrowLeft;

	bool		pointerActive;		// the pointer finger is down (or a tap was latched this frame)
	bool		pointerMoved;		// pointer position changed since the last evaluation
	float		pointerX;			// logical coords of the pointer finger
	float		pointerY;
} TouchOutputState;

typedef struct
{
	bool			visible;
	bool			freshTapPending;
	float			mouseMotionAccum;
	TouchContext	lastContext;
	TouchFingerSlot	fingers[TOUCH_MAX_FINGERS];

	bool			controlPressed[NUM_TOUCH_CONTROLS];
	bool			latchedControlPressed[NUM_TOUCH_CONTROLS];

	bool			pointerTapLatched;	// pointer finger went down and up between two evaluations
	bool			pointerHasPosition;
	float			pointerX;
	float			pointerY;
	float			lastReportedPointerX;
	float			lastReportedPointerY;

	TouchOutputState output;
} TouchControllerState;

void TouchControls_Reset(TouchControllerState* state);
void TouchControls_ClearFingers(TouchControllerState* state);
void TouchControls_Hide(TouchControllerState* state);

// Returns true ONLY for authentic direct touchscreens (rejecting mouse/pen
// synthesized touch, indirect trackpads, Steam Controller / DualSense pads, etc.).
bool TouchControls_IsDirectTouchDeviceAllowed(SDL_TouchID touchID,
											  SDL_TouchDeviceType deviceType,
											  const char* deviceName);

bool TouchControls_ContextUsesPointer(TouchContext context);
bool TouchControls_ContextHasButtons(TouchContext context);

float TouchControls_GetOpacityAlpha(uint8_t opacityLevel, bool pressed);
float TouchControls_GetScaleMultiplier(uint8_t scaleLevel);

// Default overlay scale: Large on phones, Medium on tablets/Chromebooks/laptops.
uint8_t TouchControls_ResolveDefaultScale(bool isMobilePlatform, bool isTabletOrDesktopFormFactor);
uint8_t TouchControls_GetDefaultScale(void);

// Convert a normalized window position to logical coordinates for a given layout.
void TouchControls_NormToLogical(const TouchLayout* layout, float normX, float normY, float* outLx, float* outLy);

// Compute exact logical coordinates for every control in the given context.
// Both rendering and hit-testing consume this exact layout (zero drift).
void TouchControls_ComputeLayout(float logicalWidth, float logicalHeight,
								 const TouchSafeInsets* insets,
								 TouchContext context,
								 const TouchLayoutFlags* flags,
								 const TouchConfig* config,
								 TouchLayout* outLayout);

// Handle a direct touchscreen finger press. Returns true if accepted as a direct touch.
bool TouchControls_HandleFingerDown(TouchControllerState* state,
									const TouchConfig* config,
									const TouchLayout* layout,
									SDL_TouchID touchID,
									SDL_TouchDeviceType deviceType,
									const char* deviceName,
									SDL_FingerID fingerID,
									float normX, float normY);

// Handle motion for already-tracked fingers only (motion NEVER reveals the overlay).
void TouchControls_HandleFingerMotion(TouchControllerState* state,
									  const TouchLayout* layout,
									  SDL_TouchID touchID,
									  SDL_TouchDeviceType deviceType,
									  const char* deviceName,
									  SDL_FingerID fingerID,
									  float normX, float normY);

void TouchControls_HandleFingerUp(TouchControllerState* state,
								  SDL_TouchID touchID,
								  SDL_FingerID fingerID);

// Hide immediately on keyboard, physical gamepad, or real mouse click/wheel.
void TouchControls_HandleOtherDeviceInput(TouchControllerState* state);

// Accumulate real (non-touch) mouse motion and hide once it looks intentional.
void TouchControls_HandleMouseMotion(TouchControllerState* state, float dx, float dy);

// Drop ghost fingers absent from SDL's live finger list for > maxGhostFrames.
void TouchControls_PruneMissingFingers(TouchControllerState* state,
									   const TouchLiveFinger* liveFingers,
									   int numLiveFingers, int maxGhostFrames);

// Call once the frame's layout is known and before its touch events: on a context
// switch (e.g. gameplay -> pause menu) this drops the fingers held on the old screen,
// so a tap on the new screen in that same frame is kept.
void TouchControls_SyncContext(TouchControllerState* state,
							   const TouchConfig* config,
							   const TouchLayout* layout);

// Evaluate active fingers against the current layout to produce the output state.
void TouchControls_Evaluate(TouchControllerState* state,
							const TouchConfig* config,
							const TouchLayout* layout);

// Consume a pending direct-touch tap (used to skip splash screens).
bool TouchControls_ConsumeFreshTap(TouchControllerState* state);

#ifdef __cplusplus
}
#endif

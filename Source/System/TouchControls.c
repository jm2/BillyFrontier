//
// TouchControls.c
// Pure layout, direct-touch filtering, and finger state machine for Billy Frontier's
// context-aware touch overlay. No GL, window, or game globals: see touch_controls.h.
//

#include "touch_controls.h"
#include "sobjtypes.h"
#include <ctype.h>
#include <math.h>
#include <string.h>

static float ClampFloat(float v, float lo, float hi)
{
	if (v < lo)
		return lo;
	if (v > hi)
		return hi;
	return v;
}

static bool ContainsCaseInsensitive(const char* haystack, const char* needle)
{
	if (!haystack || !needle || !needle[0])
		return false;
	for (const char* h = haystack; *h; h++)
	{
		const char* p = h;
		const char* q = needle;
		while (*p && *q && tolower((unsigned char) *p) == tolower((unsigned char) *q))
		{
			p++;
			q++;
		}
		if (*q == '\0')
			return true;
	}
	return false;
}

static bool EqualsCaseInsensitive(const char* a, const char* b)
{
	if (!a || !b)
		return false;
	while (*a && *b)
	{
		if (tolower((unsigned char) *a) != tolower((unsigned char) *b))
			return false;
		a++;
		b++;
	}
	return *a == '\0' && *b == '\0';
}

static bool ContainsWordCaseInsensitive(const char* haystack, const char* word)
{
	if (!haystack || !word || !word[0])
		return false;
	size_t wlen = strlen(word);
	for (const char* h = haystack; *h; h++)
	{
		bool startBoundary = (h == haystack) || !isalnum((unsigned char) h[-1]);
		if (!startBoundary)
			continue;
		size_t i = 0;
		while (i < wlen && h[i] && tolower((unsigned char) h[i]) == tolower((unsigned char) word[i]))
			i++;
		if (i == wlen && (!h[i] || !isalnum((unsigned char) h[i])))
			return true;
	}
	return false;
}

#pragma mark - State

void TouchControls_Reset(TouchControllerState* state)
{
	if (!state)
		return;
	memset(state, 0, sizeof(*state));
}

void TouchControls_ClearFingers(TouchControllerState* state)
{
	if (!state)
		return;
	// pointerX/Y and pointerHasPosition survive so the crosshair stays where it was, but
	// count that position as reported: motion of a dropped finger must not be replayed
	// (it would take the pointer back from a mouse that clicked in the same frame).
	state->lastReportedPointerX = state->pointerX;
	state->lastReportedPointerY = state->pointerY;
	memset(state->fingers, 0, sizeof(state->fingers));
	memset(state->controlPressed, 0, sizeof(state->controlPressed));
	memset(state->latchedControlPressed, 0, sizeof(state->latchedControlPressed));
	state->pointerTapLatched = false;
	memset(&state->output, 0, sizeof(state->output));
}

void TouchControls_Hide(TouchControllerState* state)
{
	if (!state)
		return;
	state->visible = false;
	state->freshTapPending = false;
	state->mouseMotionAccum = 0.0f;
	TouchControls_ClearFingers(state);
}

bool TouchControls_IsDirectTouchDeviceAllowed(SDL_TouchID touchID,
											  SDL_TouchDeviceType deviceType,
											  const char* deviceName)
{
	if (touchID == 0 || touchID == SDL_MOUSE_TOUCHID || touchID == SDL_PEN_TOUCHID)
		return false;

	// Reject trackpads (MacBook, laptops, Chromebooks, iPad Magic Keyboard) and
	// indirect controller surfaces (Steam Controller, DualSense touchpads).
	if (deviceType != SDL_TOUCH_DEVICE_DIRECT)
		return false;

	// Belt-and-suspenders guard against external controllers / trackpads / pens
	// whose OS driver or XInput2/evdev layer misreports them as direct touch.
	// Do NOT block "virtual" (SDL3 Wayland names wl_touch "Virtual core touch (seat0)")
	// or "wacom" (2-in-1 laptops use Wacom finger digitizers such as
	// "Wacom Pen and multitouch sensor Finger").
	if (deviceName && deviceName[0] != '\0')
	{
		if (EqualsCaseInsensitive(deviceName, "pen") || EqualsCaseInsensitive(deviceName, "pen_input"))
			return false;

		static const char* const kBlockedSubstrings[] =
		{
			"touchpad",			"trackpad",			"clickpad",
			"steam",			"valve",			"dualsense",
			"dualshock",		"playstation",		"wireless controller",
			"game controller",	"pro controller",	"xbox",
			"gamepad",			"joystick",			"stylus",
			"eraser",			"mouse",			"intuos",
			"bamboo",
		};
		for (size_t i = 0; i < sizeof(kBlockedSubstrings) / sizeof(kBlockedSubstrings[0]); i++)
		{
			if (ContainsCaseInsensitive(deviceName, kBlockedSubstrings[i]))
				return false;
		}

		// Reject standalone pen nodes (e.g. "Wacom HID 5266 Pen") while allowing
		// combo touchscreens whose finger node is named "... Pen and multitouch sensor Finger".
		if (ContainsWordCaseInsensitive(deviceName, "pen") && !ContainsWordCaseInsensitive(deviceName, "finger"))
			return false;
	}

	return true;
}

bool TouchControls_ContextUsesPointer(TouchContext context)
{
	switch (context)
	{
		case kTouchContext_Pointer:
		case kTouchContext_Shootout:
		case kTouchContext_TargetPractice:
			return true;
		default:
			return false;
	}
}

bool TouchControls_ContextHasButtons(TouchContext context)
{
	return context != kTouchContext_Pointer && context < NUM_TOUCH_CONTEXTS;
}

float TouchControls_GetOpacityAlpha(uint8_t opacityLevel, bool pressed)
{
	switch (opacityLevel)
	{
		case kTouchOpacity_Low:		return pressed ? 0.85f : 0.40f;
		case kTouchOpacity_High:	return pressed ? 1.00f : 0.85f;
		case kTouchOpacity_Medium:
		default:					return pressed ? 0.95f : 0.62f;
	}
}

float TouchControls_GetScaleMultiplier(uint8_t scaleLevel)
{
	switch (scaleLevel)
	{
		case kTouchScale_Small:		return 0.85f;
		case kTouchScale_Large:		return 1.20f;
		case kTouchScale_Medium:
		default:					return 1.00f;
	}
}

uint8_t TouchControls_ResolveDefaultScale(bool isMobilePlatform, bool isTabletOrDesktopFormFactor)
{
	if (isMobilePlatform && !isTabletOrDesktopFormFactor)
		return kTouchScale_Large;
	return kTouchScale_Medium;
}

uint8_t TouchControls_GetDefaultScale(void)
{
#if defined(__ANDROID__)
	bool largeScreen = SDL_IsTablet() || SDL_IsChromebook() || SDL_IsDeXMode();
	return TouchControls_ResolveDefaultScale(true, largeScreen);
#elif defined(__IOS__)
	return TouchControls_ResolveDefaultScale(true, SDL_IsTablet());
#else
	return TouchControls_ResolveDefaultScale(false, true);
#endif
}

#pragma mark - Layout

static void AddButton(TouchLayout* layout, TouchControlId control, int spriteId,
					  float cx, float cy, float diameter, float hitScale)
{
	if (layout->numButtons >= TOUCH_MAX_LAYOUT_BUTTONS)
		return;
	TouchButtonSpec* b = &layout->buttons[layout->numButtons++];
	b->control = control;
	b->spriteId = spriteId;
	b->cx = cx;
	b->cy = cy;
	b->diameter = diameter;
	b->hitRadius = diameter * 0.5f * hitScale;
}

void TouchControls_NormToLogical(const TouchLayout* layout, float normX, float normY, float* outLx, float* outLy)
{
	*outLx = layout->left + normX * layout->logicalWidth;
	*outLy = normY * layout->logicalHeight;
}

void TouchControls_ComputeLayout(float logicalWidth, float logicalHeight,
								 const TouchSafeInsets* insets,
								 TouchContext context,
								 const TouchLayoutFlags* flags,
								 const TouchConfig* config,
								 TouchLayout* outLayout)
{
	if (!outLayout)
		return;
	memset(outLayout, 0, sizeof(*outLayout));

	float lw = logicalWidth > 1.0f ? logicalWidth : TOUCH_LOGICAL_BASE_WIDTH;
	float lh = logicalHeight > 1.0f ? logicalHeight : TOUCH_LOGICAL_HEIGHT;
	float left = -0.5f * (lw - TOUCH_LOGICAL_BASE_WIDTH);		// logical X of the window's left edge
	float right = left + lw;

	float inLeft	= insets ? ClampFloat(insets->left, 0.0f, 0.40f) : 0.0f;
	float inRight	= insets ? ClampFloat(insets->right, 0.0f, 0.40f) : 0.0f;
	float inTop		= insets ? ClampFloat(insets->top, 0.0f, 0.40f) : 0.0f;
	float inBottom	= insets ? ClampFloat(insets->bottom, 0.0f, 0.40f) : 0.0f;

	const float padX = 8.0f;
	const float padTop = 6.0f;
	const float padBottom = 10.0f;
	float safeLeft		= left + lw * inLeft + padX;
	float safeRight		= right - lw * inRight - padX;
	float safeTop		= lh * inTop + padTop;
	float safeBottom	= lh - lh * inBottom - padBottom;

	if (safeRight <= safeLeft + 200.0f)
	{
		safeLeft = left + padX;
		safeRight = right - padX;
	}
	if (safeBottom <= safeTop + 200.0f)
	{
		safeTop = padTop;
		safeBottom = lh - padBottom;
	}

	float s = TouchControls_GetScaleMultiplier(config ? config->scale : kTouchScale_Medium);

	outLayout->context			= context;
	outLayout->pointerEnabled	= TouchControls_ContextUsesPointer(context);
	outLayout->logicalWidth		= lw;
	outLayout->logicalHeight	= lh;
	outLayout->left				= left;
	outLayout->safeLeft			= safeLeft;
	outLayout->safeRight		= safeRight;
	outLayout->safeTop			= safeTop;
	outLayout->safeBottom		= safeBottom;

	if (!TouchControls_ContextHasButtons(context))
		return;

	// Pause: top-right corner, dropped just below the infobar's timer/score row.
	const float pauseSize = 46.0f * s;
	AddButton(outLayout, kTouchControl_Pause, TOUCH_SObjType_Pause,
			  safeRight - pauseSize * 0.5f, safeTop + 40.0f + pauseSize * 0.5f, pauseSize, 1.20f);

	switch (context)
	{
		case kTouchContext_Shootout:
		{
			// Turn arrows hug the left & right screen edges (where the mouse edge-scrolls).
			if (!flags || flags->canTurn)
			{
				float turnSize = 64.0f * s;
				AddButton(outLayout, kTouchControl_TurnLeft, TOUCH_SObjType_TurnLeft,
						  safeLeft + turnSize * 0.5f, lh * 0.52f, turnSize, 1.15f);
				AddButton(outLayout, kTouchControl_TurnRight, TOUCH_SObjType_TurnRight,
						  safeRight - turnSize * 0.5f, lh * 0.52f, turnSize, 1.15f);
			}

			// Duck: big thumb key in the bottom-right corner.
			float duckSize = 80.0f * s;
			AddButton(outLayout, kTouchControl_Duck, TOUCH_SObjType_Duck,
					  safeRight - duckSize * 0.5f, safeBottom - duckSize * 0.5f, duckSize, 1.12f);

			// Walk On: where the desktop build shows its "press Alt/Cmd" key prompt.
			if (flags && flags->canContinue)
			{
				float contSize = 96.0f * s;
				AddButton(outLayout, kTouchControl_Continue, TOUCH_SObjType_Continue,
						  0.5f * TOUCH_LOGICAL_BASE_WIDTH, safeBottom - contSize * 0.5f, contSize, 0.62f);
			}
			break;
		}

		case kTouchContext_TargetPractice:
			break;

		case kTouchContext_Stampede:
		{
			float moveSize = 78.0f * s;
			float moveY = safeBottom - moveSize * 0.5f;
			AddButton(outLayout, kTouchControl_MoveLeft, TOUCH_SObjType_MoveLeft,
					  safeLeft + moveSize * 0.5f, moveY, moveSize, 1.14f);
			AddButton(outLayout, kTouchControl_MoveRight, TOUCH_SObjType_MoveRight,
					  safeLeft + moveSize * 1.62f, moveY, moveSize, 1.14f);

			float jumpSize = 88.0f * s;
			AddButton(outLayout, kTouchControl_Jump, TOUCH_SObjType_Jump,
					  safeRight - jumpSize * 0.5f, safeBottom - jumpSize * 0.5f, jumpSize, 1.12f);
			break;
		}

		case kTouchContext_Duel:
		{
			// Diamond of arrow keys on the right, above the duel's bottom stat bar.
			float keySize = 58.0f * s;
			float spread = keySize * 0.98f;
			float cx = safeRight - keySize * 0.5f - spread;
			float cy = lh * 0.80f - keySize * 0.5f - spread;
			if (cy - spread - keySize * 0.5f < safeTop + 96.0f)		// keep clear of the pause key
				cy = safeTop + 96.0f + spread + keySize * 0.5f;
			AddButton(outLayout, kTouchControl_ArrowUp,		TOUCH_SObjType_ArrowUp,		cx, cy - spread, keySize, 1.0f);
			AddButton(outLayout, kTouchControl_ArrowRight,	TOUCH_SObjType_ArrowRight,	cx + spread, cy, keySize, 1.0f);
			AddButton(outLayout, kTouchControl_ArrowDown,	TOUCH_SObjType_ArrowDown,	cx, cy + spread, keySize, 1.0f);
			AddButton(outLayout, kTouchControl_ArrowLeft,	TOUCH_SObjType_ArrowLeft,	cx - spread, cy, keySize, 1.0f);
			break;
		}

		default:
			break;
	}
}

#pragma mark - Fingers

static TouchControlId HitTestButton(const TouchLayout* layout, float lx, float ly)
{
	int bestBtn = -1;
	float bestDistSq = 1e30f;
	for (int b = 0; b < layout->numButtons; b++)
	{
		const TouchButtonSpec* btn = &layout->buttons[b];
		float dx = lx - btn->cx;
		float dy = ly - btn->cy;
		float distSq = dx * dx + dy * dy;
		if (distSq <= btn->hitRadius * btn->hitRadius && distSq < bestDistSq)
		{
			bestDistSq = distSq;
			bestBtn = b;
		}
	}
	if (bestBtn >= 0)
	{
		TouchControlId ctrl = layout->buttons[bestBtn].control;
		if (ctrl > kTouchControl_None && ctrl < NUM_TOUCH_CONTROLS)
			return ctrl;
	}
	return kTouchControl_None;
}

static int FindFinger(const TouchControllerState* state, SDL_TouchID touchID, SDL_FingerID fingerID)
{
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (state->fingers[i].active && state->fingers[i].touchId == touchID && state->fingers[i].id == fingerID)
			return i;
	}
	return -1;
}

static bool HasPointerFinger(const TouchControllerState* state)
{
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (state->fingers[i].active && state->fingers[i].role == kTouchFingerRole_Pointer)
			return true;
	}
	return false;
}

static void ReleaseSlot(TouchFingerSlot* slot)
{
	memset(slot, 0, sizeof(*slot));
}

bool TouchControls_HandleFingerDown(TouchControllerState* state,
									const TouchConfig* config,
									const TouchLayout* layout,
									SDL_TouchID touchID,
									SDL_TouchDeviceType deviceType,
									const char* deviceName,
									SDL_FingerID fingerID,
									float normX, float normY)
{
	if (!state)
		return false;
	if (!TouchControls_IsDirectTouchDeviceAllowed(touchID, deviceType, deviceName))
		return false;

	bool buttonsAllowed = layout && TouchControls_ContextHasButtons(layout->context)
						  && !(config && config->overlayMode == kTouchOverlayMode_Off);
	bool pointerAllowed = layout && layout->pointerEnabled;

	// Off mode in a button-only context (Stampede, Duel): touches are not ours.
	if (layout && !buttonsAllowed && !pointerAllowed)
		return false;

	bool wasVisible = state->visible;
	if (buttonsAllowed || (layout && layout->context == kTouchContext_Pointer))
		state->visible = true;
	state->freshTapPending = true;
	state->mouseMotionAccum = 0.0f;
	if (!wasVisible && layout)
		state->lastContext = layout->context;

	int slot = FindFinger(state, touchID, fingerID);
	if (slot < 0)
	{
		for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
		{
			if (!state->fingers[i].active)
			{
				slot = i;
				break;
			}
		}
	}
	if (slot < 0)
		return true;

	TouchFingerSlot* f = &state->fingers[slot];
	f->touchId = touchID;
	f->id = fingerID;
	f->normX = normX;
	f->normY = normY;
	f->active = true;
	f->ghostFrames = 0;
	f->role = kTouchFingerRole_Ignored;

	if (!layout)
		return true;

	float lx = 0.0f, ly = 0.0f;
	TouchControls_NormToLogical(layout, normX, normY, &lx, &ly);

	TouchControlId ctrl = buttonsAllowed ? HitTestButton(layout, lx, ly) : kTouchControl_None;
	if (ctrl != kTouchControl_None)
	{
		if (!wasVisible)
		{
			// This touch only revealed the hidden overlay: don't press the
			// invisible button underneath it.
			f->role = kTouchFingerRole_ShowOnly;
		}
		else
		{
			f->role = kTouchFingerRole_Button;
			// Latch so same-frame FINGER_DOWN + FINGER_UP taps still register.
			state->latchedControlPressed[ctrl] = true;
		}
	}
	else if (pointerAllowed && !HasPointerFinger(state))
	{
		f->role = kTouchFingerRole_Pointer;
		state->pointerX = lx;
		state->pointerY = ly;
		state->pointerHasPosition = true;
		state->pointerTapLatched = true;
	}

	return true;
}

void TouchControls_HandleFingerMotion(TouchControllerState* state,
									  const TouchLayout* layout,
									  SDL_TouchID touchID,
									  SDL_TouchDeviceType deviceType,
									  const char* deviceName,
									  SDL_FingerID fingerID,
									  float normX, float normY)
{
	if (!state)
		return;
	if (!TouchControls_IsDirectTouchDeviceAllowed(touchID, deviceType, deviceName))
		return;

	int i = FindFinger(state, touchID, fingerID);
	if (i < 0)
		return;

	TouchFingerSlot* f = &state->fingers[i];
	f->normX = normX;
	f->normY = normY;
	f->ghostFrames = 0;

	if (f->role == kTouchFingerRole_Pointer && layout)
	{
		TouchControls_NormToLogical(layout, normX, normY, &state->pointerX, &state->pointerY);
		state->pointerHasPosition = true;
	}
}

void TouchControls_HandleFingerUp(TouchControllerState* state, SDL_TouchID touchID, SDL_FingerID fingerID)
{
	if (!state)
		return;
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (state->fingers[i].active && state->fingers[i].touchId == touchID && state->fingers[i].id == fingerID)
			ReleaseSlot(&state->fingers[i]);
	}
}

void TouchControls_HandleOtherDeviceInput(TouchControllerState* state)
{
	TouchControls_Hide(state);
}

void TouchControls_HandleMouseMotion(TouchControllerState* state, float dx, float dy)
{
	if (!state || !state->visible)
		return;
	state->mouseMotionAccum += fabsf(dx) + fabsf(dy);
	if (state->mouseMotionAccum >= 10.0f)
		TouchControls_Hide(state);
}

void TouchControls_PruneMissingFingers(TouchControllerState* state,
									   const TouchLiveFinger* liveFingers,
									   int numLiveFingers, int maxGhostFrames)
{
	if (!state)
		return;
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (!state->fingers[i].active)
			continue;
		bool found = false;
		for (int j = 0; j < numLiveFingers; j++)
		{
			if (liveFingers[j].touchId == state->fingers[i].touchId && liveFingers[j].fingerId == state->fingers[i].id)
			{
				found = true;
				break;
			}
		}
		if (found)
		{
			state->fingers[i].ghostFrames = 0;
		}
		else if (++state->fingers[i].ghostFrames > maxGhostFrames)
		{
			ReleaseSlot(&state->fingers[i]);
		}
	}
}

#pragma mark - Evaluate

void TouchControls_SyncContext(TouchControllerState* state, const TouchConfig* config, const TouchLayout* layout)
{
	if (!state || !layout || state->lastContext == layout->context)
		return;

	bool buttonsAllowed = TouchControls_ContextHasButtons(layout->context)
						  && !(config && config->overlayMode == kTouchOverlayMode_Off);

	// Switching contexts (e.g. gameplay -> pause menu) drops held fingers so a held
	// gameplay key cannot click into the newly opened screen.
	TouchControls_ClearFingers(state);
	state->lastContext = layout->context;
	if (!buttonsAllowed && layout->context != kTouchContext_Pointer)
		state->visible = false;
}

void TouchControls_Evaluate(TouchControllerState* state, const TouchConfig* config, const TouchLayout* layout)
{
	if (!state || !layout)
		return;

	bool buttonsAllowed = TouchControls_ContextHasButtons(layout->context)
						  && !(config && config->overlayMode == kTouchOverlayMode_Off);

	// Input.c syncs before the frame's events; this catches a layout that changed since.
	TouchControls_SyncContext(state, config, layout);

	if (!buttonsAllowed && TouchControls_ContextHasButtons(layout->context))
		state->visible = false;			// Off mode: no buttons to show in gameplay

	memset(state->controlPressed, 0, sizeof(state->controlPressed));

	TouchOutputState* out = &state->output;
	float prevX = state->lastReportedPointerX;
	float prevY = state->lastReportedPointerY;
	memset(out, 0, sizeof(*out));

	bool pointerDown = false;

	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		TouchFingerSlot* f = &state->fingers[i];
		if (!f->active)
			continue;

		float lx = 0.0f, ly = 0.0f;
		TouchControls_NormToLogical(layout, f->normX, f->normY, &lx, &ly);

		switch (f->role)
		{
			case kTouchFingerRole_Pointer:
				if (layout->pointerEnabled)
					pointerDown = true;
				break;

			case kTouchFingerRole_Button:
			{
				// Let a thumb slide between neighboring keys (e.g. Left <-> Right).
				TouchControlId ctrl = buttonsAllowed ? HitTestButton(layout, lx, ly) : kTouchControl_None;
				if (ctrl != kTouchControl_None)
					state->controlPressed[ctrl] = true;
				break;
			}

			default:
				break;
		}
	}

	// Consume same-frame FINGER_DOWN + FINGER_UP taps latched since the last tick.
	for (int c = 0; c < NUM_TOUCH_CONTROLS; c++)
	{
		if (state->latchedControlPressed[c])
		{
			if (buttonsAllowed)
				state->controlPressed[c] = true;
			state->latchedControlPressed[c] = false;
		}
	}

	if (layout->pointerEnabled && state->pointerTapLatched)
		pointerDown = true;
	state->pointerTapLatched = false;

	out->pause		= state->controlPressed[kTouchControl_Pause];
	out->duck		= state->controlPressed[kTouchControl_Duck];
	out->turnLeft	= state->controlPressed[kTouchControl_TurnLeft];
	out->turnRight	= state->controlPressed[kTouchControl_TurnRight];
	out->cont		= state->controlPressed[kTouchControl_Continue];
	out->moveLeft	= state->controlPressed[kTouchControl_MoveLeft];
	out->moveRight	= state->controlPressed[kTouchControl_MoveRight];
	out->jump		= state->controlPressed[kTouchControl_Jump];
	out->arrowUp	= state->controlPressed[kTouchControl_ArrowUp];
	out->arrowRight	= state->controlPressed[kTouchControl_ArrowRight];
	out->arrowDown	= state->controlPressed[kTouchControl_ArrowDown];
	out->arrowLeft	= state->controlPressed[kTouchControl_ArrowLeft];

	out->pointerActive = pointerDown;
	out->pointerX = state->pointerX;
	out->pointerY = state->pointerY;
	out->pointerMoved = state->pointerHasPosition && (state->pointerX != prevX || state->pointerY != prevY);
	if (state->pointerHasPosition)
	{
		state->lastReportedPointerX = state->pointerX;
		state->lastReportedPointerY = state->pointerY;
	}
}

bool TouchControls_ConsumeFreshTap(TouchControllerState* state)
{
	if (!state || !state->freshTapPending)
		return false;
	state->freshTapPending = false;
	return true;
}

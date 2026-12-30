/****************************/
/*   	TOUCH OVERLAY.C		*/
/****************************/
//
// Draws the context-aware touch buttons (brushed-steel keys in the style of the duel's
// arrow keys) on top of the frame. Layout and pressed state come from Input.c, which hit-tests
// fingers against the very same TouchLayout, so what you see is exactly what you can press.
//

#include "game.h"

void DrawTouchControls(void)
{
	if (!IsTouchOverlayVisible())
		return;

	const TouchLayout* layout = GetTouchLayout();
	const TouchControllerState* state = GetTouchState();
	const TouchConfig* config = GetTouchConfig();

	if (layout->numButtons <= 0)
		return;

	LoadSpriteGroup(SPRITE_GROUP_TOUCH);				// no-op once loaded; kept for the whole session

	OGL_PushState();
	SetInfobarSpriteState(0);

	if (gGamePrefs.anaglyph)								// draw over both eyes; grayscale anaglyph never
		glColorMask(GL_TRUE, gGamePrefs.anaglyphColor, GL_TRUE, GL_TRUE);	// clears green, so leave it alone
	glDisable(GL_FOG);

	for (int i = 0; i < layout->numButtons; i++)
	{
		const TouchButtonSpec* b = &layout->buttons[i];
		bool pressed = b->control > kTouchControl_None
					&& b->control < NUM_TOUCH_CONTROLS
					&& state->controlPressed[b->control];

		float size = b->diameter * (pressed ? 0.94f : 1.0f);		// key travels "in" when pushed

		gGlobalTransparency = TouchControls_GetOpacityAlpha(config->opacity, pressed);
		gGlobalColorFilter.r = gGlobalColorFilter.g = gGlobalColorFilter.b = pressed ? 0.82f : 1.0f;

		DrawInfobarSprite2_Centered(b->cx, b->cy, size, SPRITE_GROUP_TOUCH, b->spriteId);
	}

	gGlobalTransparency = 1.0f;
	gGlobalColorFilter.r = gGlobalColorFilter.g = gGlobalColorFilter.b = 1.0f;

	OGL_PopState();
}

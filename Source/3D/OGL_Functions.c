#include <SDL3/SDL.h>

#include "game.h"

#if BF_USE_GL4ES
#include <gl4esinit.h>
#endif

PFNGLACTIVETEXTUREARBPROC			procptr_glActiveTextureARB			= NULL;
PFNGLCLIENTACTIVETEXTUREARBPROC		procptr_glClientActiveTextureARB	= NULL;

void OGL_InitFunctions(void)
{
#if BF_USE_GL4ES
	// The native GLES driver has no ARB entry points; ask gl4es for its own implementations.
	procptr_glActiveTextureARB			= (PFNGLACTIVETEXTUREARBPROC) gl4es_GetProcAddress("glActiveTextureARB");
	procptr_glClientActiveTextureARB	= (PFNGLCLIENTACTIVETEXTUREARBPROC) gl4es_GetProcAddress("glClientActiveTextureARB");
#else
	procptr_glActiveTextureARB			= (PFNGLACTIVETEXTUREARBPROC) SDL_GL_GetProcAddress("glActiveTextureARB");
	procptr_glClientActiveTextureARB	= (PFNGLCLIENTACTIVETEXTUREARBPROC) SDL_GL_GetProcAddress("glClientActiveTextureARB");
#endif

	GAME_ASSERT(procptr_glActiveTextureARB);
	GAME_ASSERT(procptr_glClientActiveTextureARB);
}

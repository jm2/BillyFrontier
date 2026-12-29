#pragma once

// Desktop builds talk to the system's compatibility-profile OpenGL directly.
// Mobile builds (Android/iOS/tvOS) link gl4es, which implements the same
// fixed-function desktop GL API on top of OpenGL ES 2.0.

#if BF_USE_GL4ES
	#include <GL/gl.h>
	#include <GL/glext.h>
	#ifndef GL_BGRA
		#define GL_BGRA GL_BGRA_EXT
	#endif
#else
	#include <SDL3/SDL_opengl.h>
#endif

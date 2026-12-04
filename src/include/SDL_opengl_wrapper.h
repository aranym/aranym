#ifndef SDL_OPENGL_WRAPPER_H
#define SDL_OPENGL_WRAPPER_H

#if defined(ENABLE_OPENGL)

/*
 * on 32-bit Cygwin we need the WIN32 version of the api (for its
 * __stdcall APIENTRY). Not on 64-bit, where there is just one calling
 * convention, and where pretending to be MinGW makes its 64-bit time_t
 * clash with Cygwin's.
 */
#if defined(__CYGWIN__) && !defined(__x86_64__)
#  include <wchar.h>
#  define __WIN32__ 1
#  define _WIN32 1
#  define __MINGW32__ 1
#  ifndef _DLL
#    define _DLL 1
#    define __dll_defined_here
#  endif
#  undef __CYGWIN__
#  define __cygwin_undefined_here
#  define __STRALIGN_H_ 1
#elif defined(__CYGWIN__)
/* GL/glu.h of w32api uses CALLBACK from windows.h, which is empty on x86_64 */
#  ifndef CALLBACK
#    define CALLBACK
#  endif
#endif

#define GL_GLEXT_LEGACY
#include <SDL_opengl.h>

#if defined(__MACOSX__)
#include <OpenGL/gl.h>	/* Header File For The OpenGL Library */
#include <OpenGL/glu.h>	/* Header File For The GLU Library */
#elif defined(__MACOS__)
#include <gl.h>		/* Header File For The OpenGL Library */
#include <glu.h>	/* Header File For The GLU Library */
#else
#include <GL/gl.h>	/* Header File For The OpenGL Library */
#include <GL/glu.h>	/* Header File For The GLU Library */
#endif
#include "glenums.h"

/*	On darwin/Mac OS X systems SDL_opengl.h includes OpenGL/gl.h instead of GL/gl.h, 
   	which does not define GLAPI and GLAPIENTRY used by GL/osmesa.h
*/
#if defined(__gl_h_) 
	#if !defined(GLAPI)
		#define GLAPI
	#endif
	#if !defined(GLAPIENTRY)
		#define GLAPIENTRY
	#endif
#endif

#ifdef __cygwin_undefined_here
#  undef __WIN32__
#  undef _WIN32
#  undef __MINGW32__
#  ifdef __dll_defined_here
#    undef _DLL
#    undef __dll_defined_here
#  endif
#  define __CYGWIN__ 1
#  undef __cygwin_undefined_here
#endif

#endif /* ENABLE_OPENGL */

#endif /* SDL_OPENGL_WRAPPER_H */

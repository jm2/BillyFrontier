// BILLY FRONTIER ENTRY POINT
// (C) 2025 Iliyas Jorio
// This file is part of Billy Frontier. https://github.com/jorio/billyfrontier

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include "Pomme.h"
#include "PommeInit.h"
#include "PommeFiles.h"
#include "assetextract.h"

extern "C"
{
	#include "game.h"

	SDL_Window* gSDLWindow = nullptr;
	int gSmokeTestFrames = 0;
	int gSmokeTestArea = -1;
	Boolean gSmokeTestTouch = false;
	Boolean gSmokeTestFailed = false;
	FSSpec gDataSpec;
	int gCurrentAntialiasingLevel;
}

static fs::path FindGameData(const char* executablePath)
{
	fs::path dataPath;

	int attemptNum = 0;

#if defined(__ANDROID__)
	// Android assets live inside the APK; Boot() extracts them into app-private storage.
	char* prefPath = SDL_GetPrefPath("Pangea Software", GAME_NAME);
	if (prefPath)
	{
		dataPath = AndroidAssetExtractionRoot(prefPath) / "Data";
		SDL_free(prefPath);
		attemptNum = 3;
		goto verify;
	}
#endif

#if !(__APPLE__)
	attemptNum++;		// skip macOS special case #0
#endif

	if (!executablePath)
		attemptNum = 2;

tryAgain:
	switch (attemptNum)
	{
		case 0:			// special case for Apple app bundles
			dataPath = executablePath;
#if defined(__IOS__) || defined(__TVOS__)
			dataPath = dataPath.parent_path() / "Data";				// iOS/tvOS bundles are flat
#else
			dataPath = dataPath.parent_path().parent_path() / "Resources";
#endif
			break;

		case 1:
			dataPath = executablePath;
			dataPath = dataPath.parent_path() / "Data";
			break;

		case 2:
			dataPath = "Data";
			break;

		default:
			throw std::runtime_error("Couldn't find the Data folder.");
	}

#if defined(__ANDROID__)
verify:
#endif
	attemptNum++;

	dataPath = dataPath.lexically_normal();

	// Set data spec -- Lets the game know where to find its asset files
	gDataSpec = Pomme::Files::HostPathToFSSpec(dataPath / "System");

	FSSpec someDataFileSpec;
	OSErr iErr = FSMakeFSSpec(gDataSpec.vRefNum, gDataSpec.parID, ":System:gamecontrollerdb.txt", &someDataFileSpec);
	if (iErr)
	{
		goto tryAgain;
	}

	return dataPath;
}

/****************** COMMAND LINE *********************/

static constexpr int kSmokeTestMaxFrames = 100000;
static constexpr int kSmokeTestLastArea = 11;			// AREA_TARGETPRACTICE2

static int ParseIntArgument(const char* flag, const char* value, int minValue, int maxValue)
{
	if (!value)
		throw std::invalid_argument(std::string(flag) + " requires a value");

	char* end = nullptr;
	errno = 0;
	long n = std::strtol(value, &end, 10);
	if (errno != 0 || end == value || *end != '\0' || n < minValue || n > maxValue)
	{
		throw std::invalid_argument(std::string(flag) + " expects an integer from "
			+ std::to_string(minValue) + " to " + std::to_string(maxValue) + ", got \"" + value + "\"");
	}
	return (int) n;
}

static void ParseCommandLine(int argc, char** argv)
{
	for (int i = 1; i < argc; i++)
	{
		const std::string arg = argv[i];
		const char* next = (i + 1 < argc) ? argv[i + 1] : nullptr;

		if (arg == "--smoke-test-frames")
		{
			gSmokeTestFrames = ParseIntArgument(argv[i], next, 1, kSmokeTestMaxFrames);
			i++;
		}
		else if (arg == "--smoke-test-area")
		{
			gSmokeTestArea = ParseIntArgument(argv[i], next, 0, kSmokeTestLastArea);
			i++;
		}
		else if (arg == "--smoke-test-touch")
		{
			gSmokeTestTouch = true;
		}
		else if (arg.rfind("-psn_", 0) == 0)
		{
			// macOS may pass a process serial number to apps launched from Finder
		}
		else
		{
			SDL_Log("Ignoring unknown command line argument: %s", argv[i]);
		}
	}

	if ((gSmokeTestArea >= 0 || gSmokeTestTouch) && gSmokeTestFrames == 0)
		throw std::invalid_argument("--smoke-test-area and --smoke-test-touch require --smoke-test-frames");
}

static void Boot(int argc, char** argv)
{
	SDL_SetAppMetadata(GAME_FULL_NAME, GAME_VERSION, GAME_IDENTIFIER);
#if _DEBUG
	SDL_SetLogPriorities(SDL_LOG_PRIORITY_VERBOSE);
#else
	SDL_SetLogPriorities(SDL_LOG_PRIORITY_INFO);
#endif

	// Start our "machine"
	Pomme::Init();

	// Find path to game data folder
	const char* executablePath = argc > 0 ? argv[0] : NULL;

#if defined(__ANDROID__)
	// The APK's assets can't be opened as a regular directory tree, so unpack them once
	// (and again whenever their content identity changes) into app-private storage.
	{
		char* prefPath = SDL_GetPrefPath("Pangea Software", GAME_NAME);
		if (!prefPath)
			throw std::runtime_error("Couldn't locate Android asset storage.");
		fs::path assetRoot = AndroidAssetExtractionRoot(prefPath);
		SDL_free(prefPath);
		ExtractAndroidAssets(assetRoot);
	}
#endif

	fs::path dataPath = FindGameData(executablePath);

	// Load game prefs before starting
	LoadPrefs();

	// Keep touch and mouse/pen input streams strictly separated. Touch input is handled
	// directly (see Input.c / TouchControls.c), so SDL must not synthesize mouse clicks
	// from fingers (they would fire shots under on-screen buttons), nor fake touches
	// from the mouse.
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#if defined(__IOS__) || defined(__ANDROID__)
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif
#if defined(__ANDROID__)
	SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");		// back button -> Escape key (pause/back)
#endif

retryVideo:
	// Initialize SDL video subsystem
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		throw std::runtime_error("Couldn't initialize SDL video subsystem.");
	}

	// Create window
#if BF_USE_GL4ES
	// gl4es translates the game's fixed-function GL calls to OpenGL ES 2.0.
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);		// avoid z-fighting on 16-bit default depth buffers
#else
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif

	gCurrentAntialiasingLevel = gGamePrefs.antialiasingLevel;
	if (gCurrentAntialiasingLevel != 0)
	{
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 1 << gCurrentAntialiasingLevel);
	}

	SDL_WindowFlags windowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
	windowFlags |= SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS;
#endif

	gSDLWindow = SDL_CreateWindow(
			GAME_FULL_NAME " " GAME_VERSION,
			640, 480,
			windowFlags);

	if (!gSDLWindow)
	{
		if (gCurrentAntialiasingLevel != 0)
		{
			SDL_Log("Couldn't create SDL window with the requested MSAA level. Retrying without MSAA...");

			// retry without MSAA
			gGamePrefs.antialiasingLevel = 0;
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
			goto retryVideo;
		}
		else
		{
			throw std::runtime_error("Couldn't create SDL window.");
		}
	}

	// Init gamepad subsystem
	SDL_Init(SDL_INIT_GAMEPAD);
	auto gamecontrollerdbPath8 = (dataPath / "System" / "gamecontrollerdb.txt").u8string();
	if (-1 == SDL_AddGamepadMappingsFromFile((const char*)gamecontrollerdbPath8.c_str()))
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, GAME_FULL_NAME, "Couldn't load gamecontrollerdb.txt!", gSDLWindow);
	}
}

static void Shutdown()
{
	// Always restore the user's mouse acceleration before exiting.
	// SetMacLinearMouse(false);

	Pomme::Shutdown();

	if (gSDLWindow)
	{
		SDL_DestroyWindow(gSDLWindow);
		gSDLWindow = NULL;
	}

	SDL_Quit();
}

int main(int argc, char** argv)
{
	bool success = true;
	std::string uncaught = "";

	try
	{
		ParseCommandLine(argc, argv);
	}
	catch (std::invalid_argument& ex)
	{
		std::fprintf(stderr, "%s\n", ex.what());
		return 2;
	}

	try
	{
		Boot(argc, argv);
		GameMain();
	}
	catch (Pomme::QuitRequest&)
	{
		// no-op, the game may throw this exception to shut us down cleanly
	}
#if !(_DEBUG)
	// In release builds, catch anything that might be thrown by GameMain
	// so we can show an error dialog to the user.
	catch (std::exception& ex)		// Last-resort catch
	{
		success = false;
		uncaught = ex.what();
	}
	catch (...)						// Last-resort catch
	{
		success = false;
		uncaught = "unknown";
	}
#endif

	Shutdown();

	if (!success)
	{
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Uncaught exception: %s", uncaught.c_str());
		if (!gSmokeTestFrames)							// unattended smoke runs must not block on a dialog
			SDL_ShowSimpleMessageBox(0, GAME_FULL_NAME, uncaught.c_str(), nullptr);
	}

	if (gSmokeTestFailed)
	{
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Smoke test failed.");
		return 1;
	}

	return success ? 0 : 1;
}

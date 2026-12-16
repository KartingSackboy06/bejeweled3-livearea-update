/* Milestone 0: proves the toolchain, title ID and packaging, and probes for the user's game data.
 * Green screen = ux0:data/bejeweled3/default.xex found, red = missing. START exits. */
#include <SDL2/SDL.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/stat.h>

#define DATA_DIR "ux0:data/bejeweled3"

void vita_runtime_init(void);

static int file_exists(const char *path)
{
	SceIoStat st;
	return sceIoGetstat(path, &st) >= 0;
}

int main(int argc, char *argv[])
{
	(void)argc; (void)argv;
	vita_runtime_init();

	int have_data = file_exists(DATA_DIR "/default.xex");
	sceClibPrintf("bejeweled3: data %s at " DATA_DIR "\n", have_data ? "found" : "MISSING");

	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) {
		sceClibPrintf("SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	SDL_Window *win = SDL_CreateWindow("Bejeweled 3", 0, 0, 960, 544, 0);
	SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
	SDL_GameController *pad = SDL_NumJoysticks() > 0 ? SDL_GameControllerOpen(0) : NULL;

	for (int running = 1; running;) {
		SDL_Event e;
		while (SDL_PollEvent(&e))
			if (e.type == SDL_QUIT ||
			    (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_START))
				running = 0;
		if (have_data) SDL_SetRenderDrawColor(ren, 0x10, 0x90, 0x40, 0xFF);
		else           SDL_SetRenderDrawColor(ren, 0xA0, 0x18, 0x18, 0xFF);
		SDL_RenderClear(ren);
		SDL_RenderPresent(ren);
	}

	if (pad) SDL_GameControllerClose(pad);
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}

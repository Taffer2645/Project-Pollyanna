#include "engine/sched.h"
#include <SDL3/SDL.h>

static SDL_Thread *s_thread;
static SDL_Semaphore *s_to_game, *s_to_host;
static GameMain s_main;
static volatile int s_running, s_stop;

static int SDLCALL game_thread(void *arg) {
    (void)arg;
    SDL_WaitSemaphore(s_to_game);
    if (!s_stop) s_main();
    s_running = 0;
    SDL_SignalSemaphore(s_to_host);
    return 0;
}

int sched_start(GameMain main_fn) {
    s_main = main_fn;
    s_to_game = SDL_CreateSemaphore(0);
    s_to_host = SDL_CreateSemaphore(0);
    s_running = 1;
    s_stop = 0;
    /* The ported code recurses like the original call stack; give it room. */
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)game_thread);
    SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, "game");
    SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 8 * 1024 * 1024);
    s_thread = SDL_CreateThreadWithProperties(props);
    SDL_DestroyProperties(props);
    return s_thread != NULL;
}

int sched_run_until_frame(void) {
    if (!s_running) return 0;
    SDL_SignalSemaphore(s_to_game);
    SDL_WaitSemaphore(s_to_host);
    return s_running;
}

/* Game thread unwinds by longjmp-free means: on stop, every wait returns
 * into a thread exit. */
uint32_t g_game_frames;

static void (*s_jump)(void);
void sched_request_jump(void (*fn)(void)) { s_jump = fn; }

void (*g_frame_hook)(void);
static int s_in_hook;

void sched_wait_frame(void) {
    g_game_frames++;
    SDL_SignalSemaphore(s_to_host);
    SDL_WaitSemaphore(s_to_game);
    if (g_frame_hook && !s_in_hook && !s_stop) {
        s_in_hook = 1;
        g_frame_hook();
        s_in_hook = 0;
    }
    if (s_jump && !s_stop) {
        void (*fn)(void) = s_jump;
        s_jump = NULL;
        s_in_hook = 0; /* (fn may leave from inside the hook, for good) */
        fn();
    }
    if (s_stop) {
        s_running = 0;
        SDL_SignalSemaphore(s_to_host);
        SDL_DetachThread(s_thread);
        s_thread = NULL;
        /* Park forever; the process is exiting. */
        for (;;) SDL_Delay(1000);
    }
}

void sched_stop(void) {
    if (!s_thread) return;
    s_stop = 1;
    if (s_running) {
        SDL_SignalSemaphore(s_to_game);
        SDL_WaitSemaphore(s_to_host);
    }
}

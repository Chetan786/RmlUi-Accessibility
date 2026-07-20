#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

namespace {

struct Application {
    SDL_Window* window = nullptr;
};

} // namespace

SDL_AppResult SDL_AppInit(void** app_state, int /*argc*/, char** /*argv*/) {
    auto* application = new Application{};

    application->window = SDL_CreateWindow(
        "Lower Elements Game Engine",
        1280,
        720,
        SDL_WINDOW_RESIZABLE);
    if (application->window == nullptr) {
        SDL_Log("Could not create window: %s", SDL_GetError());
        delete application;
        return SDL_APP_FAILURE;
    }

    *app_state = application;
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* /*app_state*/, SDL_Event* event) {
    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* /*app_state*/) {
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* app_state, SDL_AppResult /*result*/) {
    const auto* application = static_cast<Application*>(app_state);
    if (application == nullptr) {
        return;
    }

    SDL_DestroyWindow(application->window);
    delete application;
}

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL_main.h>

#include "application.hpp"

SDL_AppResult SDL_AppInit(void** app_state, int /*argc*/, char** /*argv*/) {
    auto* application = new Application{};
    *app_state = application;

    return application->IsReady() ? SDL_APP_CONTINUE : SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppEvent(void* app_state, SDL_Event* event) {
    auto* application = static_cast<Application*>(app_state);
    if (application == nullptr || event == nullptr) {
        return SDL_APP_FAILURE;
    }

    return application->OnEvent(*event);
}

SDL_AppResult SDL_AppIterate(void* app_state) {
    auto* application = static_cast<Application*>(app_state);
    if (application == nullptr) {
        return SDL_APP_FAILURE;
    }

    const SDL_AppResult update_result = application->OnUpdate();
    return update_result == SDL_APP_CONTINUE ? application->OnRender() : update_result;
}

void SDL_AppQuit(void* app_state, SDL_AppResult /*result*/) {
    auto* application = static_cast<Application*>(app_state);
    delete application;
}

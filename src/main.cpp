#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#if defined(__clang__) || defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core.h>

#include "RmlUi_Platform_SDL.h"
#include "RmlUi_Renderer_SDL_GPU.h"

#if defined(__clang__) || defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif

#include <optional>
#include <string>

namespace {

struct Application {
    SDL_Window* window = nullptr;
    SDL_GPUDevice* gpu_device = nullptr;
    Rml::Context* context = nullptr;
    std::optional<SystemInterface_SDL> system_interface;
    std::optional<RenderInterface_SDL_GPU> render_interface;
    bool gpu_window_claimed = false;
    bool rmlui_initialised = false;
};

[[nodiscard]] std::string AssetPath(const char* relative_path) {
    const char* base_path = SDL_GetBasePath();
    return std::string{base_path != nullptr ? base_path : ""} + relative_path;
}

[[nodiscard]] bool CreateWindowAndGpuDevice(Application& application) {
    application.window = SDL_CreateWindow(
        "Lower Elements Game Engine",
        1280,
        720,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );

    if (application.window == nullptr) {
        SDL_Log("Could not create window: %s", SDL_GetError());
        return false;
    }

    SDL_PropertiesID properties = SDL_CreateProperties();
    if (properties == 0) {
        SDL_Log("Could not create GPU device properties: %s", SDL_GetError());
        return false;
    }

    SDL_SetBooleanProperty(properties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    SDL_SetBooleanProperty(properties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN, true);
    SDL_SetBooleanProperty(properties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true);
    application.gpu_device = SDL_CreateGPUDeviceWithProperties(properties);
    SDL_DestroyProperties(properties);

    if (application.gpu_device == nullptr) {
        SDL_Log("Could not create GPU device: %s", SDL_GetError());
        return false;
    }

    application.gpu_window_claimed = SDL_ClaimWindowForGPUDevice(application.gpu_device, application.window);
    if (!application.gpu_window_claimed) {
        SDL_Log("Could not claim window for GPU device: %s", SDL_GetError());
        return false;
    }

    return true;
}

constexpr auto hello_world_document = R"RML(
<rml>
<head>
    <style>
        body {
            display: flex;
            width: 100%;
            height: 100%;
            align-items: center;
            justify-content: center;
            margin: 0;
            background-color: #111827;
            color: #f9fafb;
            font-family: LEGE;
        }

        h1 {
            padding: 24px 32px;
            border: 2px #60a5fa;
            border-radius: 8px;
            font-size: 42px;
        }
    </style>
</head>
<body>
    <h1>Hello world</h1>
</body>
</rml>
)RML";

} // namespace

SDL_AppResult SDL_AppInit(void** app_state, int /*argc*/, char** /*argv*/) {
    auto* application = new Application{};
    *app_state = application;

    if (!CreateWindowAndGpuDevice(*application)) {
        return SDL_APP_FAILURE;
    }

    application->system_interface.emplace(application->window);
    application->render_interface.emplace(application->gpu_device, application->window);
    Rml::SetSystemInterface(&*application->system_interface);
    Rml::SetRenderInterface(&*application->render_interface);

    if (!Rml::Initialise()) {
        SDL_Log("Could not initialise RmlUi");
        return SDL_APP_FAILURE;
    }
    application->rmlui_initialised = true;

    int width = 0;
    int height = 0;
    if (!SDL_GetWindowSizeInPixels(application->window, &width, &height)) {
        SDL_Log("Could not get window size: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    application->context = Rml::CreateContext("main", {width, height});
    if (application->context == nullptr) {
        SDL_Log("Could not create RmlUi context");
        return SDL_APP_FAILURE;
    }
    application->context->SetDensityIndependentPixelRatio(SDL_GetWindowDisplayScale(application->window));

    if (!Rml::LoadFontFace(
            AssetPath("assets/fonts/LatoLatin-Regular.ttf"),
            "LEGE",
            Rml::Style::FontStyle::Normal,
            Rml::Style::FontWeight::Normal)) {
        SDL_Log("Could not load the bundled RmlUi font");
        return SDL_APP_FAILURE;
    }

    Rml::ElementDocument* document = application->context->LoadDocumentFromMemory(hello_world_document, "hello.rml");
    if (document == nullptr) {
        SDL_Log("Could not load RmlUi hello-world document");
        return SDL_APP_FAILURE;
    }
    document->Show();

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* app_state, SDL_Event* event) {
    auto* application = static_cast<Application*>(app_state);
    if (application == nullptr || application->context == nullptr) {
        return SDL_APP_FAILURE;
    }

    if (event->type == SDL_EVENT_QUIT || event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        return SDL_APP_SUCCESS;
    }

    RmlSDL::InputEventHandler(application->context, application->window, *event);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* app_state) {
    auto* application = static_cast<Application*>(app_state);
    if (application == nullptr || application->context == nullptr) {
        return SDL_APP_FAILURE;
    }

    application->context->Update();

    SDL_GPUCommandBuffer* command_buffer = SDL_AcquireGPUCommandBuffer(application->gpu_device);
    if (command_buffer == nullptr) {
        SDL_Log("Could not acquire GPU command buffer: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    SDL_GPUTexture* swapchain_texture = nullptr;
    Uint32 width = 0;
    Uint32 height = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(
            command_buffer,
            application->window,
            &swapchain_texture,
            &width,
            &height)) {
        SDL_Log("Could not acquire GPU swapchain texture: %s", SDL_GetError());
        SDL_CancelGPUCommandBuffer(command_buffer);
        return SDL_APP_FAILURE;
    }

    if (swapchain_texture == nullptr || width == 0 || height == 0) {
        SDL_CancelGPUCommandBuffer(command_buffer);
        return SDL_APP_CONTINUE;
    }

    SDL_GPUColorTargetInfo color_target{};
    color_target.texture = swapchain_texture;
    color_target.clear_color = {0.067f, 0.094f, 0.157f, 1.0f};
    color_target.load_op = SDL_GPU_LOADOP_CLEAR;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* clear_pass = SDL_BeginGPURenderPass(command_buffer, &color_target, 1, nullptr);
    SDL_EndGPURenderPass(clear_pass);

    application->render_interface->BeginFrame(command_buffer, swapchain_texture, width, height);
    application->context->Render();
    application->render_interface->EndFrame();

    if (!SDL_SubmitGPUCommandBuffer(command_buffer)) {
        SDL_Log("Could not submit GPU command buffer: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* app_state, SDL_AppResult /*result*/) {
    auto* application = static_cast<Application*>(app_state);
    if (application == nullptr) {
        return;
    }

    if (application->rmlui_initialised) {
        Rml::Shutdown();
    }
    application->render_interface.reset();
    application->system_interface.reset();
    if (application->gpu_window_claimed) {
        SDL_ReleaseWindowFromGPUDevice(application->gpu_device, application->window);
    }
    SDL_DestroyGPUDevice(application->gpu_device);
    SDL_DestroyWindow(application->window);
    delete application;
}

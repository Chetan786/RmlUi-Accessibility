#pragma once

#include <SDL3/SDL.h>

#if defined(__clang__) || defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core.h>

#include "RmlUi_Platform_SDL.h"
#include "RmlUi_Renderer_SDL_GPU.h"
#include <RmlUi/Accessibility/AccessibilityBridge.h>

#if defined(__clang__) || defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif

#include <optional>

class Application : private Rml::EventListener {
public:
    Application();
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

    [[nodiscard]] bool IsReady() const noexcept;
    [[nodiscard]] SDL_AppResult OnEvent(SDL_Event& event);
    [[nodiscard]] SDL_AppResult OnUpdate();
    [[nodiscard]] SDL_AppResult OnRender();

private:
    void ProcessEvent(Rml::Event& event) override;
    static void WakeAccessibility(void* userdata);
    [[nodiscard]] bool CreateWindowAndGpuDevice();
    [[nodiscard]] bool InitialiseRmlUi();
    [[nodiscard]] bool LoadPrototypeDocument();
    void Shutdown();

    SDL_Window* window_ = nullptr;
    SDL_GPUDevice* gpu_device_ = nullptr;
    Uint32 accessibility_event_type_ = 0;
    Rml::Context* context_ = nullptr;
    Rml::ObserverPtr<Rml::Element> document_;
    Rml::ObserverPtr<Rml::Element> overlay_document_;
    std::optional<SystemInterface_SDL> system_interface_;
    std::optional<RenderInterface_SDL_GPU> render_interface_;
    std::optional<Rml::AccessibilityBridge> accessibility_bridge_;
    bool alternate_content_visible_ = false;
    bool visibility_content_visible_ = true;
    bool radio_group_member_visible_ = true;
    bool relation_content_alternate_ = false;
    bool overlay_document_in_front_ = true;
    unsigned int status_update_count_ = 0;
    enum class State {
        Uninitialised,
        WindowCreated,
        GpuDeviceCreated,
        GpuWindowClaimed,
        RmlUiInitialised,
        Ready,
    } state_ = State::Uninitialised;
};

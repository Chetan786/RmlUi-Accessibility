#include "AccessKitPlatformAdapter.h"

#include "Detail/ContextAccessibilityState.h"

#include <accesskit.h>

#if ((defined(__linux__) || defined(__DragonFly__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)) && !defined(__ANDROID__))
	#define RMLUI_ACCESSKIT_UNIX
#endif

namespace Rml::Detail {

AccessKitPlatformAdapter::~AccessKitPlatformAdapter()
{
	Detach();
}

bool AccessKitPlatformAdapter::Attach(void* native_host, void* native_environment)
{
	(void)native_host;
	(void)native_environment;
	if (adapter)
		return false;

#if defined(RMLUI_ACCESSKIT_UNIX)
	adapter = accesskit_unix_adapter_new(ContextAccessibilityState::HandleAccessKitActivation, &state,
		ContextAccessibilityState::HandleAccessKitAction, &state,
		ContextAccessibilityState::HandleAccessKitDeactivation, &state);
	accesskit_unix_adapter_update_window_focus_state(
		static_cast<accesskit_unix_adapter*>(adapter), state.window_focused);
#elif defined(_WIN32)
	if (!native_host)
		return false;
	adapter = accesskit_windows_subclassing_adapter_new(static_cast<HWND>(native_host),
		ContextAccessibilityState::HandleAccessKitActivation, &state,
		ContextAccessibilityState::HandleAccessKitAction, &state);
#elif defined(ACCESSKIT_MACOS)
	if (!native_host)
		return false;
	adapter = accesskit_macos_subclassing_adapter_for_window(native_host,
		ContextAccessibilityState::HandleAccessKitActivation, &state,
		ContextAccessibilityState::HandleAccessKitAction, &state);
#elif defined(ACCESSKIT_IOS) || defined(ACCESSKIT_TVOS) || defined(ACCESSKIT_VISIONOS) || defined(ACCESSKIT_WATCHOS)
	if (!native_host)
		return false;
	adapter = accesskit_ios_subclassing_adapter_for_window(native_host,
		ContextAccessibilityState::HandleAccessKitActivation, &state,
		ContextAccessibilityState::HandleAccessKitAction, &state,
		ContextAccessibilityState::HandleAccessKitDeactivation, &state);
#elif defined(__ANDROID__)
	if (!native_host || !native_environment)
		return false;
	adapter = accesskit_android_injecting_adapter_new(
		static_cast<JNIEnv*>(native_environment), static_cast<jobject>(native_host),
		ContextAccessibilityState::HandleAccessKitActivation, &state,
		ContextAccessibilityState::HandleAccessKitAction, &state);
#else
	return false;
#endif
	return adapter != nullptr;
}

void AccessKitPlatformAdapter::Detach()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (adapter)
		accesskit_unix_adapter_free(static_cast<accesskit_unix_adapter*>(adapter));
#elif defined(_WIN32)
	if (adapter)
		accesskit_windows_subclassing_adapter_free(
			static_cast<accesskit_windows_subclassing_adapter*>(adapter));
#elif defined(ACCESSKIT_MACOS)
	if (adapter)
		accesskit_macos_subclassing_adapter_free(
			static_cast<accesskit_macos_subclassing_adapter*>(adapter));
#elif defined(ACCESSKIT_IOS) || defined(ACCESSKIT_TVOS) || defined(ACCESSKIT_VISIONOS) || defined(ACCESSKIT_WATCHOS)
	if (adapter)
		accesskit_ios_subclassing_adapter_free(
			static_cast<accesskit_ios_subclassing_adapter*>(adapter));
#elif defined(__ANDROID__)
	if (adapter)
		accesskit_android_injecting_adapter_free(
			static_cast<accesskit_android_injecting_adapter*>(adapter));
#endif
	adapter = nullptr;
}

void AccessKitPlatformAdapter::SetWindowFocus(bool focused)
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (adapter)
		accesskit_unix_adapter_update_window_focus_state(
			static_cast<accesskit_unix_adapter*>(adapter), focused);
#elif defined(ACCESSKIT_MACOS)
	if (adapter)
	{
		accesskit_macos_queued_events* events =
			accesskit_macos_subclassing_adapter_update_view_focus_state(
				static_cast<accesskit_macos_subclassing_adapter*>(adapter), focused);
		if (events)
			accesskit_macos_queued_events_raise(events);
	}
#else
	(void)focused;
#endif
}

void AccessKitPlatformAdapter::UpdateIfActive()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (adapter)
		accesskit_unix_adapter_update_if_active(static_cast<accesskit_unix_adapter*>(adapter),
			ContextAccessibilityState::HandleAccessKitUpdate, &state);
#elif defined(_WIN32)
	if (adapter)
	{
		accesskit_windows_queued_events* events =
			accesskit_windows_subclassing_adapter_update_if_active(
				static_cast<accesskit_windows_subclassing_adapter*>(adapter),
				ContextAccessibilityState::HandleAccessKitUpdate, &state);
		if (events)
			accesskit_windows_queued_events_raise(events);
	}
#elif defined(ACCESSKIT_MACOS)
	if (adapter)
	{
		accesskit_macos_queued_events* events =
			accesskit_macos_subclassing_adapter_update_if_active(
				static_cast<accesskit_macos_subclassing_adapter*>(adapter),
				ContextAccessibilityState::HandleAccessKitUpdate, &state);
		if (events)
			accesskit_macos_queued_events_raise(events);
	}
#elif defined(ACCESSKIT_IOS) || defined(ACCESSKIT_TVOS) || defined(ACCESSKIT_VISIONOS) || defined(ACCESSKIT_WATCHOS)
	if (adapter)
	{
		accesskit_ios_queued_events* events =
			accesskit_ios_subclassing_adapter_update_if_active(
				static_cast<accesskit_ios_subclassing_adapter*>(adapter),
				ContextAccessibilityState::HandleAccessKitUpdate, &state);
		if (events)
			accesskit_ios_queued_events_raise(events);
	}
#elif defined(__ANDROID__)
	if (adapter)
		accesskit_android_injecting_adapter_update_if_active(
			static_cast<accesskit_android_injecting_adapter*>(adapter),
			ContextAccessibilityState::HandleAccessKitUpdate, &state);
#endif
}

} // namespace Rml::Detail

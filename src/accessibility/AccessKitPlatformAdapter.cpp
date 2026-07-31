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
	return true;
#else
	return false;
#endif
}

void AccessKitPlatformAdapter::Detach()
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (adapter)
		accesskit_unix_adapter_free(static_cast<accesskit_unix_adapter*>(adapter));
#endif
	adapter = nullptr;
}

void AccessKitPlatformAdapter::SetWindowFocus(bool focused)
{
#if defined(RMLUI_ACCESSKIT_UNIX)
	if (adapter)
		accesskit_unix_adapter_update_window_focus_state(
			static_cast<accesskit_unix_adapter*>(adapter), focused);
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
#endif
}

} // namespace Rml::Detail

#include "AccessibilityContext.h"

#include "Detail/ContextAccessibilityState.h"

namespace Rml {

Context& AccessibilityContext::GetContext() const
{
	return state->context;
}

void AccessibilityContext::SetWindowFocus(bool focused)
{
	state->SetWindowFocus(focused);
}

bool AccessibilityContext::IsActive() const
{
	return state->accesskit_active.load();
}

bool AccessibilityContext::Announce(StringView message, AccessibilityAnnouncementPriority priority)
{
	return state->Announce(message, priority);
}

bool AccessibilityContext::ProcessPendingActions()
{
	return state->ProcessPendingActions();
}

void AccessibilityContext::Update()
{
	state->Update();
}

} // namespace Rml

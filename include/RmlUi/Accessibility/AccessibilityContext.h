#pragma once

#include <RmlUi/Core/Types.h>

namespace Rml {

class Context;

namespace Detail {
class ContextAccessibilityState;
}

enum class AccessibilityAnnouncementPriority { Polite, Assertive };

/// Application-facing operations for one accessible RmlUi context.
///
/// Instances are owned by AccessibilityBridge and remain valid until either
/// the corresponding RmlUi context or the bridge is destroyed.
class AccessibilityContext {
public:
	/// Return the RmlUi context represented by this accessibility interface.
	Context& GetContext() const;
	/// Inform the platform adapter whether this context's physical window has input focus.
	void SetWindowFocus(bool focused);
	/// Return true while assistive technology is using this context's platform adapter.
	[[nodiscard]] bool IsActive() const;
	/// Submit a transient announcement through this context's platform adapter.
	[[nodiscard]] bool Announce(StringView message,
		AccessibilityAnnouncementPriority priority = AccessibilityAnnouncementPriority::Polite);
	/// Handle queued AccessKit actions on the RmlUi thread.
	/// Call after Context::Update(). If this returns true, update the RmlUi context once more
	/// before calling Update() below so action-driven mutations are published immediately.
	bool ProcessPendingActions();
	/// Publish incremental accessibility changes for this context.
	void Update();

	AccessibilityContext(const AccessibilityContext&) = delete;
	AccessibilityContext& operator=(const AccessibilityContext&) = delete;

private:
	friend class Detail::ContextAccessibilityState;

	explicit AccessibilityContext(Detail::ContextAccessibilityState& context_state) : state(&context_state) {}

	Detail::ContextAccessibilityState* state = nullptr;
};

} // namespace Rml

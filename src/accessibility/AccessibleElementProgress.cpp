#include "AccessibleElementProgress.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/PropertyIdSet.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

AccessibleElementProgress::AccessibleElementProgress(const String& element_tag) :
	AccessibleElementAdapter(element_tag)
{}

AccessibleElementProgress::~AccessibleElementProgress() = default;

void AccessibleElementProgress::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementProgress::OnAttributeChange(changed_attributes);

	AccessibilityDirtyFlag dirty_flags = AccessibilityDirtyFlag::Semantics;
	if (changed_attributes.count("id") || changed_attributes.count("data-a11y-role") ||
		changed_attributes.count("data-a11y-labelledby") || changed_attributes.count("data-a11y-describedby"))
	{
		dirty_flags |= AccessibilityDirtyFlag::Subtree;
	}
	accessibility_state.MarkDirty(dirty_flags);
}

} // namespace Rml

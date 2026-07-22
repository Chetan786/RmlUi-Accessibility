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

namespace {

constexpr AccessibilityDirtyFlag geometry_and_semantics =
	AccessibilityDirtyFlag::Geometry | AccessibilityDirtyFlag::Semantics;

AccessibilityDirtyFlag GetPropertyDirtyFlags(const PropertyIdSet& changed_properties)
{
	AccessibilityDirtyFlag result = geometry_and_semantics;
	if (changed_properties.Contains(PropertyId::Display) || changed_properties.Contains(PropertyId::Visibility))
		result |= AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree;
	return result;
}

} // namespace

AccessibleElementProgress::AccessibleElementProgress(const String& element_tag) :
	ElementProgress(element_tag), accessibility_state(*this)
{}

AccessibleElementProgress::~AccessibleElementProgress() = default;

void AccessibleElementProgress::OnResize()
{
	ElementProgress::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementProgress::OnLayout()
{
	ElementProgress::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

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

void AccessibleElementProgress::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementProgress::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(GetPropertyDirtyFlags(changed_properties));
}

void AccessibleElementProgress::OnChildAdd(Element* child)
{
	ElementProgress::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
}

void AccessibleElementProgress::OnChildRemove(Element* child)
{
	ElementProgress::OnChildRemove(child);
	accessibility_state.OnChildRemove(child);
}

} // namespace Rml

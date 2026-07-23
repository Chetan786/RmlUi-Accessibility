#include "AccessibleElementSupport.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/PropertyIdSet.h>

namespace Rml {

namespace {

constexpr AccessibilityDirtyFlag geometry_and_semantics =
	AccessibilityDirtyFlag::Geometry | AccessibilityDirtyFlag::Semantics;

} // namespace

AccessibilityDirtyFlag GetAccessibilityPropertyDirtyFlags(const PropertyIdSet& changed_properties)
{
	AccessibilityDirtyFlag flags = geometry_and_semantics;
	if (changed_properties.Contains(PropertyId::Display) || changed_properties.Contains(PropertyId::Visibility))
		flags |= AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree;
	return flags;
}

void AccessibleElementSupport::OnResize()
{
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementSupport::OnLayout()
{
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementSupport::OnAttributeChange()
{
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementSupport::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	accessibility_state.MarkDirty(GetAccessibilityPropertyDirtyFlags(changed_properties));
}

void AccessibleElementSupport::OnPseudoClassChange(const String& pseudo_class)
{
	if (pseudo_class == "focus" || pseudo_class == "checked" || pseudo_class == "selected" ||
		pseudo_class == "disabled")
	{
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
	}
}

void AccessibleElementSupport::OnChildAdd(Element* child)
{
	accessibility_state.OnChildAdd(child);
}

void AccessibleElementSupport::OnChildRemove(Element* child)
{
	accessibility_state.OnChildRemove(child);
}

} // namespace Rml

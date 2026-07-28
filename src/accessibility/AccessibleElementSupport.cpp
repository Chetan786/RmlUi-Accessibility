#include "AccessibleElementSupport.h"
#include "AccessibleElement.h"

#include <RmlUi/Core/Element.h>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/PropertyIdSet.h>

namespace Rml {

ElementDocument* AccessibleElementSupport::GetOwnerDocument() const
{
	return GetOwnerElement().GetOwnerDocument();
}

AccessibleElementDocument* AccessibleElementSupport::GetAccessibleDocument() const
{
	return rmlui_dynamic_cast<AccessibleElementDocument*>(GetOwnerDocument());
}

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
	GetAccessibilityState().MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementSupport::OnLayout()
{
	GetAccessibilityState().MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementSupport::OnAttributeChange()
{
	GetAccessibilityState().MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementSupport::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	GetAccessibilityState().MarkDirty(GetAccessibilityPropertyDirtyFlags(changed_properties));
}

void AccessibleElementSupport::OnPseudoClassChange(const String& pseudo_class)
{
	if (pseudo_class == "focus" || pseudo_class == "checked" || pseudo_class == "selected" ||
		pseudo_class == "disabled")
	{
	GetAccessibilityState().MarkDirty(AccessibilityDirtyFlag::Semantics);
	}
}

void AccessibleElementSupport::OnChildAdd(Element* child)
{
	GetAccessibilityState().OnChildAdd(child);
}

void AccessibleElementSupport::OnChildRemove(Element* child)
{
	GetAccessibilityState().OnChildRemove(child);
}

} // namespace Rml

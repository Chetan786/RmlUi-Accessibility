#include "AccessibleElementFormControlSelect.h"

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

AccessibleElementFormControlSelect::AccessibleElementFormControlSelect(const String& element_tag) :
	ElementFormControlSelect(element_tag), accessibility_state(*this)
{}

AccessibleElementFormControlSelect::~AccessibleElementFormControlSelect() = default;

void AccessibleElementFormControlSelect::OnUpdate()
{
	ElementFormControlSelect::OnUpdate();
	UpdateAccessibilityState();
}

void AccessibleElementFormControlSelect::UpdateAccessibilityState()
{
	const int selection = GetSelection();
	const String value = GetValue();
	const bool expanded = IsSelectBoxVisible();
	if (!state_initialised || observed_selection != selection || observed_value != value || observed_expanded != expanded)
	{
		AccessibilityDirtyFlag dirty_flags = AccessibilityDirtyFlag::Semantics;
		if (!state_initialised || observed_expanded != expanded)
			dirty_flags |= AccessibilityDirtyFlag::Children | AccessibilityDirtyFlag::Subtree;

		observed_selection = selection;
		observed_value = value;
		observed_expanded = expanded;
		state_initialised = true;
		accessibility_state.MarkDirty(dirty_flags);
	}
}

void AccessibleElementFormControlSelect::OnResize()
{
	ElementFormControlSelect::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementFormControlSelect::OnLayout()
{
	ElementFormControlSelect::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementFormControlSelect::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementFormControlSelect::OnAttributeChange(changed_attributes);
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementFormControlSelect::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementFormControlSelect::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(GetPropertyDirtyFlags(changed_properties));
}

void AccessibleElementFormControlSelect::OnPseudoClassChange(const String& pseudo_class, bool activate)
{
	ElementFormControlSelect::OnPseudoClassChange(pseudo_class, activate);

	if (pseudo_class == "focus" || pseudo_class == "checked" || pseudo_class == "selected" || pseudo_class == "disabled")
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
}

void AccessibleElementFormControlSelect::OnChildAdd(Element* child)
{
	ElementFormControlSelect::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
}

void AccessibleElementFormControlSelect::OnChildRemove(Element* child)
{
	ElementFormControlSelect::OnChildRemove(child);
	accessibility_state.OnChildRemove(child);
}

} // namespace Rml

#include "AccessibleElementFormControlTextArea.h"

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

AccessibleElementFormControlTextArea::AccessibleElementFormControlTextArea(const String& element_tag) :
	ElementFormControlTextArea(element_tag), accessibility_state(*this)
{}

AccessibleElementFormControlTextArea::~AccessibleElementFormControlTextArea() = default;

void AccessibleElementFormControlTextArea::OnUpdate()
{
	ElementFormControlTextArea::OnUpdate();

	int selection_start = 0;
	int selection_end = 0;
	GetSelection(&selection_start, &selection_end, nullptr);
	const String value = GetValue();
	if (!state_initialised || observed_value != value || observed_selection_start != selection_start ||
		observed_selection_end != selection_end)
	{
		observed_value = value;
		observed_selection_start = selection_start;
		observed_selection_end = selection_end;
		state_initialised = true;
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
	}
}

void AccessibleElementFormControlTextArea::OnResize()
{
	ElementFormControlTextArea::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementFormControlTextArea::OnLayout()
{
	ElementFormControlTextArea::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementFormControlTextArea::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementFormControlTextArea::OnAttributeChange(changed_attributes);

	AccessibilityDirtyFlag dirty_flags = AccessibilityDirtyFlag::Semantics;
	if (changed_attributes.count("id") || changed_attributes.count("data-a11y-role") ||
		changed_attributes.count("data-a11y-labelledby") || changed_attributes.count("data-a11y-describedby"))
	{
		dirty_flags |= AccessibilityDirtyFlag::Subtree;
	}
	accessibility_state.MarkDirty(dirty_flags);
}

void AccessibleElementFormControlTextArea::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementFormControlTextArea::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(GetPropertyDirtyFlags(changed_properties));
}

void AccessibleElementFormControlTextArea::OnPseudoClassChange(const String& pseudo_class, bool activate)
{
	ElementFormControlTextArea::OnPseudoClassChange(pseudo_class, activate);

	if (pseudo_class == "focus" || pseudo_class == "disabled")
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
}

void AccessibleElementFormControlTextArea::OnChildAdd(Element* child)
{
	ElementFormControlTextArea::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
}

void AccessibleElementFormControlTextArea::OnChildRemove(Element* child)
{
	ElementFormControlTextArea::OnChildRemove(child);
	accessibility_state.OnChildRemove(child);
}

} // namespace Rml

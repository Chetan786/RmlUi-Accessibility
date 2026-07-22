#include "AccessibleElementFormControlInput.h"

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

AccessibleElementFormControlInput::AccessibleElementFormControlInput(const String& element_tag) :
	ElementFormControlInput(element_tag), accessibility_state(*this)
{}

AccessibleElementFormControlInput::~AccessibleElementFormControlInput() = default;

void AccessibleElementFormControlInput::OnUpdate()
{
	ElementFormControlInput::OnUpdate();

	const String input_type = GetAttribute<String>("type", "text");
	if (input_type == "range")
	{
		selection_initialised = false;
		const String value = GetValue();
		if (!range_value_initialised || observed_range_value != value)
		{
			observed_range_value = value;
			range_value_initialised = true;
			accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
		}
		return;
	}

	range_value_initialised = false;
	if (input_type != "text" && input_type != "password")
	{
		selection_initialised = false;
		return;
	}

	int selection_start = 0;
	int selection_end = 0;
	GetSelection(&selection_start, &selection_end, nullptr);
	const bool selection_changed = !selection_initialised || observed_selection_start != selection_start ||
		observed_selection_end != selection_end;
	// An accessibility selection action may temporarily disagree with the native
	// widget while RmlUi processes its next update. Reapply only when the native
	// value is still the pre-action selection; otherwise accept the new native
	// selection as the authoritative user-driven change.
	const bool reapply_selection = accessibility_state.ReapplyTextSelectionOverride(selection_start, selection_end);
	if (selection_changed || reapply_selection)
	{
		observed_selection_start = selection_start;
		observed_selection_end = selection_end;
		selection_initialised = true;
		if (!reapply_selection)
			accessibility_state.SetNativeTextSelection(selection_start, selection_end);
		if (reapply_selection)
			SetSelectionRange(accessibility_state.GetTextSelectionAnchor(), accessibility_state.GetTextSelectionFocus());
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
	}
}

void AccessibleElementFormControlInput::OnResize()
{
	ElementFormControlInput::OnResize();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementFormControlInput::OnLayout()
{
	ElementFormControlInput::OnLayout();
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Geometry);
}

void AccessibleElementFormControlInput::OnAttributeChange(const ElementAttributes& changed_attributes)
{
	ElementFormControlInput::OnAttributeChange(changed_attributes);

	AccessibilityDirtyFlag dirty_flags = AccessibilityDirtyFlag::Semantics;
	if (changed_attributes.count("type") || changed_attributes.count("id") ||
		changed_attributes.count("data-a11y-role") || changed_attributes.count("data-a11y-labelledby") ||
		changed_attributes.count("data-a11y-describedby"))
	{
		dirty_flags |= AccessibilityDirtyFlag::Subtree;
	}
	if (changed_attributes.count("type") || changed_attributes.count("name"))
		accessibility_state.InvalidateRadioGroupMembership();

	accessibility_state.MarkDirty(dirty_flags);
}

void AccessibleElementFormControlInput::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementFormControlInput::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(GetPropertyDirtyFlags(changed_properties));
}

void AccessibleElementFormControlInput::OnPseudoClassChange(const String& pseudo_class, bool activate)
{
	ElementFormControlInput::OnPseudoClassChange(pseudo_class, activate);

	if (pseudo_class == "focus" || pseudo_class == "checked" || pseudo_class == "selected" || pseudo_class == "disabled")
		accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics);
}

void AccessibleElementFormControlInput::OnChildAdd(Element* child)
{
	ElementFormControlInput::OnChildAdd(child);
	accessibility_state.OnChildAdd(child);
}

void AccessibleElementFormControlInput::OnChildRemove(Element* child)
{
	ElementFormControlInput::OnChildRemove(child);
	accessibility_state.OnChildRemove(child);
}

} // namespace Rml

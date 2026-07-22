#include "AccessibleElementFormControlInput.h"

namespace Rml {

namespace {

constexpr AccessibilityDirtyFlag geometry_and_semantics =
	AccessibilityDirtyFlag::Geometry | AccessibilityDirtyFlag::Semantics;

} // namespace

AccessibleElementFormControlInput::AccessibleElementFormControlInput(const String& element_tag) :
	ElementFormControlInput(element_tag), accessibility_state(*this)
{}

AccessibleElementFormControlInput::~AccessibleElementFormControlInput() = default;

void AccessibleElementFormControlInput::OnUpdate()
{
	ElementFormControlInput::OnUpdate();

	if (GetAttribute<String>("type", "text") != "text")
	{
		selection_initialised = false;
		return;
	}

	int selection_start = 0;
	int selection_end = 0;
	GetSelection(&selection_start, &selection_end, nullptr);
	if (!selection_initialised || observed_selection_start != selection_start || observed_selection_end != selection_end)
	{
		observed_selection_start = selection_start;
		observed_selection_end = selection_end;
		selection_initialised = true;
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
	accessibility_state.MarkDirty(AccessibilityDirtyFlag::Semantics | AccessibilityDirtyFlag::Subtree);
}

void AccessibleElementFormControlInput::OnPropertyChange(const PropertyIdSet& changed_properties)
{
	ElementFormControlInput::OnPropertyChange(changed_properties);
	accessibility_state.MarkDirty(geometry_and_semantics);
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

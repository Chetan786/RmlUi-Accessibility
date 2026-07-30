#include "AccessibleElementSupport.h"
#include "AccessibleElement.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/PropertyIdSet.h>

namespace Rml {

AccessibleElementDocument* AccessibleElementSupport::GetAccessibleDocument() const
{
	return rmlui_dynamic_cast<AccessibleElementDocument*>(GetOwnerElement().GetOwnerDocument());
}

void AccessibleElementSupport::SetAccessibilityRole(String role)
{
	GetOwnerElement().SetAttribute("role", std::move(role));
}

String AccessibleElementSupport::GetAccessibilityRole() const
{
	return GetAccessibilityState().GetRole();
}

void AccessibleElementSupport::SetAccessibleLabel(String label)
{
	GetOwnerElement().SetAttribute("aria-label", std::move(label));
}

String AccessibleElementSupport::GetAccessibleLabel() const
{
	return GetOwnerElement().GetAttribute<String>("aria-label", "");
}

String AccessibleElementSupport::GetAccessibleName() const
{
	return GetAccessibilityState().GetName();
}

void AccessibleElementSupport::SetAccessibleDescription(String description)
{
	GetOwnerElement().SetAttribute("aria-description", std::move(description));
}

String AccessibleElementSupport::GetAccessibleDescription() const
{
	return GetAccessibilityState().GetDescription();
}

String AccessibleElementSupport::GetAccessibleText(bool include_hidden) const
{
	return GetAccessibilityState().GetText(include_hidden);
}

void AccessibleElementSupport::SetAccessibilityHidden(bool hidden)
{
	GetOwnerElement().SetAttribute("aria-hidden", hidden);
}

bool AccessibleElementSupport::IsAccessibilityHidden() const
{
	return GetOwnerElement().GetAttribute<bool>("aria-hidden", false);
}

void AccessibleElementSupport::SetAccessibilityDisabled(bool disabled)
{
	GetOwnerElement().SetAttribute("aria-disabled", disabled);
}

bool AccessibleElementSupport::IsAccessibilityDisabled() const
{
	return GetOwnerElement().GetAttribute<bool>("aria-disabled", false);
}

void AccessibleElementSupport::SetAccessibilityRequired(bool required)
{
	GetOwnerElement().SetAttribute("aria-required", required);
}

bool AccessibleElementSupport::IsAccessibilityRequired() const
{
	return GetOwnerElement().GetAttribute<bool>("aria-required", false);
}

void AccessibleElementSupport::SetAccessibilityReadOnly(bool read_only)
{
	GetOwnerElement().SetAttribute("aria-readonly", read_only);
}

bool AccessibleElementSupport::IsAccessibilityReadOnly() const
{
	return GetOwnerElement().GetAttribute<bool>("aria-readonly", false);
}

void AccessibleElementSupport::SetAccessibilitySelected(bool selected)
{
	GetOwnerElement().SetAttribute("aria-selected", selected);
}

bool AccessibleElementSupport::IsAccessibilitySelected() const
{
	return GetOwnerElement().GetAttribute<bool>("aria-selected", false);
}

void AccessibleElementSupport::SetAccessibilityExpanded(bool expanded)
{
	GetOwnerElement().SetAttribute("aria-expanded", expanded);
}

bool AccessibleElementSupport::IsAccessibilityExpanded() const
{
	return GetOwnerElement().GetAttribute<bool>("aria-expanded", false);
}

void AccessibleElementSupport::SetAccessibilityChecked(bool checked)
{
	GetOwnerElement().SetAttribute("aria-checked", checked);
}

bool AccessibleElementSupport::IsAccessibilityChecked() const
{
	return GetOwnerElement().GetAttribute<bool>("aria-checked", false);
}

void AccessibleElementSupport::SetAccessibilityLabelledBy(String element_ids)
{
	GetOwnerElement().SetAttribute("aria-labelledby", std::move(element_ids));
}

String AccessibleElementSupport::GetAccessibilityLabelledBy() const
{
	return GetOwnerElement().GetAttribute<String>("aria-labelledby", "");
}

void AccessibleElementSupport::SetAccessibilityDescribedBy(String element_ids)
{
	GetOwnerElement().SetAttribute("aria-describedby", std::move(element_ids));
}

String AccessibleElementSupport::GetAccessibilityDescribedBy() const
{
	return GetOwnerElement().GetAttribute<String>("aria-describedby", "");
}

void AccessibleElementSupport::SetAccessibilityControls(String element_ids)
{
	GetOwnerElement().SetAttribute("aria-controls", std::move(element_ids));
}

String AccessibleElementSupport::GetAccessibilityControls() const
{
	return GetOwnerElement().GetAttribute<String>("aria-controls", "");
}

void AccessibleElementSupport::SetAccessibilityValue(double value)
{
	GetOwnerElement().SetAttribute("aria-valuenow", value);
}

void AccessibleElementSupport::SetAccessibilityValueRange(double minimum, double maximum)
{
	GetOwnerElement().SetAttribute("aria-valuemin", minimum);
	GetOwnerElement().SetAttribute("aria-valuemax", maximum);
}

void AccessibleElementSupport::SetAccessibilityValueText(String text)
{
	GetOwnerElement().SetAttribute("aria-valuetext", std::move(text));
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
